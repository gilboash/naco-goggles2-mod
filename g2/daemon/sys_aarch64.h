/* sys_aarch64 — freestanding aarch64 syscall + usbfs + ODJI-transport layer,
 * extracted from goggles/daemon/s2_sdr_daemon.c (MIT). Shared by the radio
 * backends so the transport is written once. No libc.
 *
 * Receive-only helpers only here; backends issue the specific commands. */
#ifndef SYS_AARCH64_H
#define SYS_AARCH64_H
typedef unsigned char u8; typedef signed char s8; typedef unsigned short u16;
typedef unsigned int u32; typedef int s32; typedef unsigned long u64; typedef long s64;

#define AT_FDCWD (-100)
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  0100
#define O_TRUNC  01000
#define O_APPEND 02000
#define O_DIRECTORY 040000
#define CLOCK_MONOTONIC 1

#define USBDEVFS_BULK             0xc0185502UL
#define USBDEVFS_CLAIMINTERFACE   0x8004550fUL
#define USBDEVFS_RELEASEINTERFACE 0x80045510UL

struct usbdevfs_bulktransfer { u32 ep; u32 len; u32 timeout; u32 _pad; void *data; };
struct timespec { s64 tv_sec; s64 tv_nsec; };
struct linux_dirent64 { u64 d_ino; s64 d_off; u16 d_reclen; u8 d_type; char d_name[]; };

static s64 sc6(s64 n,s64 a,s64 b,s64 c,s64 d,s64 e,s64 f){
    register s64 x8 __asm__("x8")=n,x0 __asm__("x0")=a,x1 __asm__("x1")=b,
        x2 __asm__("x2")=c,x3 __asm__("x3")=d,x4 __asm__("x4")=e,x5 __asm__("x5")=f;
    __asm__ volatile("svc #0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"memory");
    return x0;
}
static inline s64 sys_open(const char*p,int fl,int m){return sc6(56,AT_FDCWD,(s64)p,fl,m,0,0);}
static inline s64 sys_close(int fd){return sc6(57,fd,0,0,0,0,0);}
static inline s64 sys_read(int fd,void*b,u64 n){return sc6(63,fd,(s64)b,(s64)n,0,0,0);}
static inline s64 sys_write(int fd,const void*b,u64 n){return sc6(64,fd,(s64)b,(s64)n,0,0,0);}
static inline s64 sys_ioctl(int fd,u64 r,void*a){return sc6(29,fd,(s64)r,(s64)a,0,0,0);}
static inline s64 sys_getdents64(int fd,void*b,u64 n){return sc6(61,fd,(s64)b,(s64)n,0,0,0);}
static inline s64 sys_clock(struct timespec*t){return sc6(113,CLOCK_MONOTONIC,(s64)t,0,0,0,0);}
static inline void sys_nanosleep(u64 ns){struct timespec t={(s64)(ns/1000000000ull),(s64)(ns%1000000000ull)};sc6(101,(s64)&t,0,0,0,0,0);}
static inline void sleep_ms(u32 ms){sys_nanosleep((u64)ms*1000000ull);}

static inline void scpy(char*d,const char*s){while((*d++=*s++));}
static inline void scat(char*d,const char*s){while(*d)d++;while((*d++=*s++));}
static inline int has_colon(const char*s){while(*s){if(*s==':')return 1;s++;}return 0;}
static inline u32 phex(const char*s){u32 v=0;while(*s){char c=*s++;u32 d;if(c>='0'&&c<='9')d=c-'0';else if(c>='a'&&c<='f')d=c-'a'+10;else if(c>='A'&&c<='F')d=c-'A'+10;else break;v=v*16+d;}return v;}
static inline u32 pdec(const char*s){u32 v=0;while(*s>='0'&&*s<='9')v=v*10+(*s++-'0');return v;}
static inline int rd_str(const char*p,char*b,u64 max){s64 fd=sys_open(p,O_RDONLY,0);if(fd<0)return -1;s64 n=sys_read((int)fd,b,max-1);sys_close((int)fd);if(n<=0)return -1;b[n]=0;return 0;}

/* ---- ODJI USB protocol (MIT). The CMD_IQ_* opcodes are provided by the radio
 * hook, not stock; the daemon/backend only *speaks* the protocol. ---- */
#define VID_DJI          0x2ca3u
#define ODJI_MAGIC       0x494a444fu
#define CMD_PING         1u
#define CMD_R32          2u
#define CMD_W32          3u
#define CMD_READ_MEM     4u
#define CMD_IQ_ARM_ONLY  7u
#define CMD_TUNE_5G      9u
#define CMD_SCAN_CH      11u
#define CMD_RESTORE_DIGITAL  14u
#define CMD_IQ_FIELD_FM      15u
#define CMD_SET_RX_GAIN      16u
#define CMD_CONT_RX          17u

struct __attribute__((packed)) odji_req { u32 magic, cmd, a0, a1, a2, a3; };
struct __attribute__((packed)) odji_rsp { u32 magic, cmd, status, len; };

static inline void fmt3(char*d,u32 v){d[0]='0'+(v/100)%10;d[1]='0'+(v/10)%10;d[2]='0'+v%10;d[3]=0;}

/* Find a DJI device by product id and open /dev/bus/usb/BBB/DDD, claiming iface. */
static int odji_open(u32 pid, u32 iface)
{
    s64 dfd = sys_open("/sys/bus/usb/devices", O_RDONLY|O_DIRECTORY, 0);
    if (dfd < 0) return -1;
    static u8 db[8192]; char devpath[64]; devpath[0]=0;
    for(;;){
        s64 n=sys_getdents64((int)dfd,db,sizeof(db)); if(n<=0)break;
        s64 pos=0;
        while(pos<n){
            struct linux_dirent64*de=(struct linux_dirent64*)(db+pos); pos+=de->d_reclen;
            const char*nm=de->d_name; if(nm[0]=='.'||has_colon(nm))continue;
            char p[160],t[32];
            scpy(p,"/sys/bus/usb/devices/");scat(p,nm);scat(p,"/idVendor");
            if(rd_str(p,t,sizeof t)||phex(t)!=VID_DJI)continue;
            scpy(p,"/sys/bus/usb/devices/");scat(p,nm);scat(p,"/idProduct");
            if(rd_str(p,t,sizeof t)||phex(t)!=pid)continue;
            scpy(p,"/sys/bus/usb/devices/");scat(p,nm);scat(p,"/busnum");
            if(rd_str(p,t,sizeof t))continue; u32 bus=pdec(t);
            scpy(p,"/sys/bus/usb/devices/");scat(p,nm);scat(p,"/devnum");
            if(rd_str(p,t,sizeof t))continue; u32 dev=pdec(t);
            char b3[4],d3[4]; fmt3(b3,bus); fmt3(d3,dev);
            scpy(devpath,"/dev/bus/usb/");scat(devpath,b3);scat(devpath,"/");scat(devpath,d3);
            break;
        }
        if(devpath[0])break;
    }
    sys_close((int)dfd);
    if(!devpath[0]) return -1;
    s64 fd=sys_open(devpath,O_RDWR,0);
    if(fd<0) return -1;
    u32 i=iface;
    if(sys_ioctl((int)fd,USBDEVFS_CLAIMINTERFACE,&i)<0){ sys_close((int)fd); return -1; }
    return (int)fd;
}

static inline s64 bulk_xfer(int fd,u32 ep,void*buf,u32 len,u32 tmo){
    struct usbdevfs_bulktransfer bt={ep,len,tmo,0,buf};
    return sys_ioctl(fd,USBDEVFS_BULK,&bt);
}
static inline int bulk_read_exact(int fd,u32 ep_in,u8*dst,u32 total,u32 tmo){
    u32 got=0;
    while(got<total){ u32 rem=total-got, ch=rem>65536u?65536u:rem;
        s64 n=bulk_xfer(fd,ep_in,dst+got,ch,tmo); if(n<0)return -1; if(n==0)continue; got+=(u32)n; }
    return 0;
}
/* One ODJI request/response round-trip. ep_out/ep_in are the command pair. */
static int odji_cmd(int fd,u32 ep_out,u32 ep_in,u32 cmd,u32 a0,u32 a1,u32 a2,u32 a3,
                    struct odji_rsp*rsp,void*payload,u32 max_len,u32 tmo){
    struct odji_req req={ODJI_MAGIC,cmd,a0,a1,a2,a3};
    if(bulk_xfer(fd,ep_out,&req,sizeof req,2000)!=(s64)sizeof req) return -1;
    if(bulk_read_exact(fd,ep_in,(u8*)rsp,sizeof *rsp,tmo)!=0) return -1;
    if(rsp->magic!=ODJI_MAGIC||rsp->cmd!=cmd) return -1;
    if(rsp->len>0){ if(!payload||rsp->len>max_len) return -1;
        if(bulk_read_exact(fd,ep_in,(u8*)payload,rsp->len,tmo)!=0) return -1; }
    return 0;
}

/* 5.8 GHz channel-centre MHz -> radio NF code. Shared by Sparrow2 and Pigeon
 * (both: Band4 = 0x08ec + (MHz-5470)). From s2_sdr_daemon.c mhz_to_nf (MIT). */
static inline u32 mhz_to_nf(u32 mhz){
    if(mhz>=5130u&&mhz<=5249u) return 2064u+(mhz-5130u); /* Band1 0x0810..0x0887 */
    if(mhz>=5470u&&mhz<=5969u) return 2284u+(mhz-5470u); /* Band4 0x08ec..0x0adf */
    return 0u;
}
#endif /* SYS_AARCH64_H */
