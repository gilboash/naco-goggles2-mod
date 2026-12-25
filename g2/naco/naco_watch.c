/* naco_watch.c - standalone touchpad watcher for the Goggles 2 (own device). Opens /dev/input/event7 as its own evdev
 * client (the kernel delivers each event to every open client, so this does not disturb the UI's own reading) and
 * detects the 3-second hold with g2/naco/touch_g2.h. On the hold it runs the action command (naco toggle); with no
 * command it only logs, for validation. Needs permission to open /dev/input (SELinux permissive, or a domain allowed
 * input_device). This is the G2 analog of goggles/boot/keywatch.c. License: MIT.
 *
 *   naco_watch /dev/input/event7 ["<shell command to run on hold>"]
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <poll.h>
#include <stdarg.h>
#include <errno.h>
#include "touch_g2.h"

#define LOG "/data/local/tmp/naco/watch.log"
struct ievent { long sec, usec; uint16_t type, code; int32_t value; };

static long now_us(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000000L+t.tv_nsec/1000; }
static void lg(const char*fmt,...){ va_list ap; FILE*f=fopen(LOG,"a"); if(!f)return;
    fprintf(f,"%ld ",now_us()/1000); va_start(ap,fmt); vfprintf(f,fmt,ap); va_end(ap); fputc('\n',f); fclose(f); }

int main(int argc,char**argv)
{
    int ai=1, daemonize=0;
    if(argc>ai && !strcmp(argv[ai],"-d")){ daemonize=1; ai++; }   /* -d: detach fully (double-fork) so it survives the shell */
    const char *dev = argc>ai?argv[ai]:"/dev/input/event7"; ai++;
    const char *action = argc>ai?argv[ai]:NULL;
    if(daemonize){
        if(fork()>0) _exit(0);          /* parent leaves */
        setsid();                        /* new session, no controlling tty */
        if(fork()>0) _exit(0);          /* can't reacquire a tty */
        chdir("/");
        int nul=open("/dev/null",O_RDWR); if(nul>=0){ dup2(nul,0); dup2(nul,1); dup2(nul,2); if(nul>2) close(nul); }
    }
    int fd=open(dev,O_RDONLY);
    if(fd<0){ lg("open %s failed (%s)",dev,strerror(errno)); fprintf(stderr,"open %s: %s\n",dev,strerror(errno)); return 1; }
    lg("watch up: dev=%s action=%s",dev,action?action:"(log only)");
    tg_t g; tg_init(&g);
    int down=0, fired=0;
    struct ievent ev[64];
    for(;;){
        struct pollfd p={fd,POLLIN,0};
        int pr=poll(&p,1,100);                 /* 100 ms tick so the still-hold fires even with no events */
        long t=now_us();
        if(pr>0 && (p.revents&POLLIN)){
            ssize_t n=read(fd,ev,sizeof ev);
            for(size_t i=0;i*sizeof(struct ievent)<(size_t)n;i++){
                int r=tg_feed(&g,ev[i].type,ev[i].code,ev[i].value,t);
                if(ev[i].type==EV_SYN&&ev[i].code==SYN_REPORT) down=g.n>0;
                if(r && r!=TG_NONE && r!=TG_HOLD) lg("gesture=%d",r);
                if(r==TG_HOLD && !fired){ fired=1; lg("GESTURE: 3s hold"); if(action) system(action); }
            }
        }
        if(down && !fired){ if(tg_tick(&g,t)==TG_HOLD){ fired=1; lg("GESTURE: 3s hold (tick)"); if(action) system(action); } }
        if(!down) fired=0;                      /* re-arm after all fingers up */
    }
    return 0;
}
