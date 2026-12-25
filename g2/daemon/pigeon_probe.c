/* pigeon_probe — receive-only characterization of the Pigeon (2ca3:5002) bulk IN
 * endpoints on the G2 e3t. Answers the option-A-vs-B gate: does any stock bulk
 * endpoint already stream something host-readable, and is it raw-ish or
 * compressed/encrypted?
 *
 * It ONLY drains IN endpoints (USBDEVFS_BULK read). It never writes an OUT
 * endpoint and never sends a command, so it cannot retune, transmit, or change
 * radio state — strictly read-only on the radio.
 *
 * Runs from the adb su shell (open of the known /dev/bus/usb leaf node is
 * permitted; only directory listing is denied). Static aarch64, no argv: it
 * loops over a built-in list of (interface, ep) candidates and reports each.
 *
 * Freestanding (nostdlib). Transport modeled on goggles/daemon/s2_sdr_daemon.c
 * (MIT). Receive-only. Prints to stdout and appends /data/odji/pigeon_probe.log.
 */
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long u64;
typedef int s32; typedef long s64;

#define AT_FDCWD (-100)
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  0100
#define O_APPEND 02000
#define O_DIRECTORY 040000
#define CLOCK_MONOTONIC 1
#define USBDEVFS_BULK             0xc0185502UL
#define USBDEVFS_CLAIMINTERFACE   0x8004550fUL
#define USBDEVFS_RELEASEINTERFACE 0x80045510UL
#define VID_DJI   0x2ca3u
#define PID_PIGEON 0x5002u

struct usbdevfs_bulktransfer { u32 ep; u32 len; u32 timeout; u32 _pad; void *data; };
struct timespec { s64 tv_sec; s64 tv_nsec; };
struct linux_dirent64 { u64 d_ino; s64 d_off; unsigned short d_reclen; u8 d_type; char d_name[]; };

static s64 syscall6(s64 n,s64 a,s64 b,s64 c,s64 d,s64 e,s64 f){
    register s64 x8 __asm__("x8")=n,x0 __asm__("x0")=a,x1 __asm__("x1")=b,
        x2 __asm__("x2")=c,x3 __asm__("x3")=d,x4 __asm__("x4")=e,x5 __asm__("x5")=f;
    __asm__ volatile("svc #0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"memory");
    return x0;
}
static s64 s_openat(const char*p,int fl,int m){return syscall6(56,AT_FDCWD,(s64)p,fl,m,0,0);}
static s64 s_close(int fd){return syscall6(57,fd,0,0,0,0,0);}
static s64 s_read(int fd,void*b,u64 n){return syscall6(63,fd,(s64)b,(s64)n,0,0,0);}
static s64 s_write(int fd,const void*b,u64 n){return syscall6(64,fd,(s64)b,(s64)n,0,0,0);}
static s64 s_ioctl(int fd,u64 r,void*a){return syscall6(29,fd,(s64)r,(s64)a,0,0,0);}
static s64 s_getdents64(int fd,void*b,u64 n){return syscall6(61,fd,(s64)b,(s64)n,0,0,0);}
static s64 s_clock(struct timespec*t){return syscall6(113,CLOCK_MONOTONIC,(s64)t,0,0,0,0);}
static void s_exit(int c){syscall6(94,c,0,0,0,0,0);}

static void scpy(char*d,const char*s){while((*d++=*s++));}
static void scat(char*d,const char*s){while(*d)d++;while((*d++=*s++));}
static int has_colon(const char*s){while(*s){if(*s==':')return 1;s++;}return 0;}
static u32 phex(const char*s){u32 v=0;while(*s){char c=*s++;u32 d;if(c>='0'&&c<='9')d=c-'0';else if(c>='a'&&c<='f')d=c-'a'+10;else if(c>='A'&&c<='F')d=c-'A'+10;else break;v=v*16+d;}return v;}
static u32 pdec(const char*s){u32 v=0;while(*s>='0'&&*s<='9')v=v*10+(*s++-'0');return v;}
static int rd_str(const char*p,char*b,u64 max){s64 fd=s_openat(p,O_RDONLY,0);if(fd<0)return -1;s64 n=s_read((int)fd,b,max-1);s_close((int)fd);if(n<=0)return -1;b[n]=0;return 0;}

static char obuf[8192]; static u32 olen;
static void o_s(const char*s){while(*s&&olen<sizeof(obuf)-1)obuf[olen++]=*s++;}
static void o_u(u64 v){char t[24];int i=0;if(!v)t[i++]='0';while(v){t[i++]='0'+v%10;v/=10;}while(i)if(olen<sizeof(obuf)-1)obuf[olen++]=t[--i];}
static void o_hex2(u8 v){const char*h="0123456789abcdef";if(olen<sizeof(obuf)-2){obuf[olen++]=h[v>>4];obuf[olen++]=h[v&15];}}

static int find_pigeon(char*devpath){
    s64 dfd=s_openat("/sys/bus/usb/devices",O_RDONLY|O_DIRECTORY,0);
    if(dfd<0)return -1;
    static u8 db[8192]; devpath[0]=0;
    for(;;){
        s64 n=s_getdents64((int)dfd,db,sizeof(db)); if(n<=0)break;
        s64 pos=0;
        while(pos<n){
            struct linux_dirent64*de=(struct linux_dirent64*)(db+pos); pos+=de->d_reclen;
            const char*nm=de->d_name; if(nm[0]=='.'||has_colon(nm))continue;
            char p[160],t[32];
            scpy(p,"/sys/bus/usb/devices/");scat(p,nm);scat(p,"/idVendor");
            if(rd_str(p,t,sizeof t)||phex(t)!=VID_DJI)continue;
            scpy(p,"/sys/bus/usb/devices/");scat(p,nm);scat(p,"/idProduct");
            if(rd_str(p,t,sizeof t)||phex(t)!=PID_PIGEON)continue;
            scpy(p,"/sys/bus/usb/devices/");scat(p,nm);scat(p,"/busnum");
            if(rd_str(p,t,sizeof t))continue; u32 bus=pdec(t);
            scpy(p,"/sys/bus/usb/devices/");scat(p,nm);scat(p,"/devnum");
            if(rd_str(p,t,sizeof t))continue; u32 dev=pdec(t);
            char b3[4],d3[4];
            b3[0]='0'+(bus/100)%10;b3[1]='0'+(bus/10)%10;b3[2]='0'+bus%10;b3[3]=0;
            d3[0]='0'+(dev/100)%10;d3[1]='0'+(dev/10)%10;d3[2]='0'+dev%10;d3[3]=0;
            scpy(devpath,"/dev/bus/usb/");scat(devpath,b3);scat(devpath,"/");scat(devpath,d3);
            break;
        }
        if(devpath[0])break;
    }
    s_close((int)dfd);
    return devpath[0]?0:-1;
}

/* candidate (interface, bulk-IN ep) pairs. iface 1.10/ep 0x8b = unbound SDR drain;
 * 1.7/0x88 = log mux; others are the vendor bulk ifaces. */
static const u32 IFACE[] = { 10, 7, 9, 6, 8, 3, 4, 2, 5 };
static const u32 EP[]    = {0x8b,0x88,0x8a,0x87,0x89,0x84,0x85,0x83,0x86};
#define NCAND (sizeof(IFACE)/sizeof(IFACE[0]))

static void drain_one(int fd,u32 iface,u32 ep){
    u32 i=iface;
    o_s("iface ");o_u(iface);o_s(" ep 0x");o_hex2((u8)ep);o_s(": ");
    if(s_ioctl(fd,USBDEVFS_CLAIMINTERFACE,&i)<0){o_s("claim EBUSY/denied (stock daemon holds it)\n");return;}
    static u8 buf[65536]; static u32 hist[256]; for(int k=0;k<256;k++)hist[k]=0;
    static u8 first[32]; u32 firstn=0;
    u64 total=0; u32 reads=0,empties=0;
    struct timespec t0,t1; s_clock(&t0);
    while(total<524288u){
        struct usbdevfs_bulktransfer bt={ep,sizeof(buf),800,0,buf};
        s64 n=s_ioctl(fd,USBDEVFS_BULK,&bt);
        if(n<0){ break; }
        if(n==0){ if(++empties>4)break; continue; }
        reads++;
        for(s64 j=0;j<n;j++){u8 b=buf[j];hist[b]++;if(firstn<32)first[firstn++]=b;}
        total+=(u64)n;
    }
    s_clock(&t1);
    u32 rel=iface; s_ioctl(fd,USBDEVFS_RELEASEINTERFACE,&rel);
    if(total==0){o_s("0 bytes (idle/no stream)\n");return;}
    u64 ns=(u64)(t1.tv_sec-t0.tv_sec)*1000000000ull+(u64)(t1.tv_nsec-t0.tv_nsec); if(!ns)ns=1;
    u32 distinct=0,maxbin=0; for(int k=0;k<256;k++){if(hist[k])distinct++;if(hist[k]>maxbin)maxbin=hist[k];}
    u32 permille=(u32)((u64)maxbin*1000ull/total);
    o_s("");o_u(total);o_s(" B in ");o_u(reads);o_s(" rd, ");o_u(ns/1000000ull);o_s(" ms, distinct ");o_u(distinct);
    o_s("/256 topbin ");o_u(permille);o_s("permille  first: ");
    for(u32 k=0;k<firstn;k++){o_hex2(first[k]);o_s(" ");}o_s("\n");
}

void _start(void){
    char devpath[64];
    if(find_pigeon(devpath)){o_s("pigeon 2ca3:5002 not found\n");s_write(1,obuf,olen);s_exit(1);}
    o_s("pigeon ");o_s(devpath);o_s("\n");
    s64 fd=s_openat(devpath,O_RDWR,0);
    if(fd<0){o_s("open failed\n");s_write(1,obuf,olen);s_exit(2);}
    for(u32 c=0;c<NCAND;c++) drain_one((int)fd,IFACE[c],EP[c]);
    s_close((int)fd);
    s_write(1,obuf,olen);
    s64 lf=s_openat("/data/odji/pigeon_probe.log",O_WRONLY|O_CREAT|O_APPEND,0644);
    if(lf>=0){s_write((int)lf,obuf,olen);s_close((int)lf);}
    s_exit(0);
}
