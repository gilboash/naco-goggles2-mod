/* kpeek.c - READ-ONLY physical memory reader (own device). Never writes. Maps /dev/mem one page at a time
 * (large maps are refused for RAM), with a 2-page window so a needle may cross a page boundary.
 *   kpeek find <hex-needle> <start_hex> <end_hex>
 *   kpeek read <pa_hex> <n>
 *   kpeek dump <pa_hex> <len_hex> <outpath>   (raw bytes to a file; pages that fail to map are written as zeros) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
static int hexb(const char*s,uint8_t*o){int n=0;for(;s[0]&&s[1];s+=2){unsigned v;sscanf(s,"%2x",&v);o[n++]=(uint8_t)v;}return n;}
int main(int c,char**v){
  int fd=open("/dev/mem",O_RDONLY); if(fd<0){perror("open");return 2;}
  long ps=sysconf(_SC_PAGESIZE);
  if(c>=5&&!strcmp(v[1],"find")){
    uint8_t ndl[256]; int nl=hexb(v[2],ndl);
    uint64_t a=strtoull(v[3],0,16)&~(ps-1),b=strtoull(v[4],0,16);
    uint64_t mapped=0,hits=0;
    for(uint64_t p=a; p<b; p+=ps){
      uint8_t*m=mmap(0,ps*2,PROT_READ,MAP_SHARED,fd,p);
      if(m==MAP_FAILED){ m=mmap(0,ps,PROT_READ,MAP_SHARED,fd,p); if(m==MAP_FAILED) continue; mapped++;
        for(long i=0;i+nl<=ps;i++) if(!memcmp(m+i,ndl,nl)){printf("%llx\n",(unsigned long long)(p+i));hits++;} munmap(m,ps); continue; }
      mapped++;
      for(long i=0;i<ps && i+nl<=2*ps;i++) if(!memcmp(m+i,ndl,nl)){printf("%llx\n",(unsigned long long)(p+i));hits++;}
      munmap(m,ps*2);
    }
    fprintf(stderr,"[kpeek] pages mapped %llu, hits %llu\n",(unsigned long long)mapped,(unsigned long long)hits);
    return 0;
  }
  if(c>=5&&!strcmp(v[1],"dump")){
    uint64_t pa=strtoull(v[2],0,16)&~(ps-1), len=strtoull(v[3],0,16);
    FILE*o=fopen(v[4],"wb"); if(!o){perror("fopen");return 2;}
    uint8_t*zero=calloc(1,ps); uint64_t ok=0,bad=0;
    for(uint64_t off=0; off<len; off+=ps){
      uint8_t*m=mmap(0,ps,PROT_READ,MAP_SHARED,fd,pa+off);
      if(m==MAP_FAILED){ fwrite(zero,1,ps,o); bad++; continue; }
      fwrite(m,1,ps,o); munmap(m,ps); ok++;
    }
    fclose(o); fprintf(stderr,"[kpeek] dump %llu pages ok, %llu zero-filled\n",(unsigned long long)ok,(unsigned long long)bad);
    return 0;
  }
  if(c>=4&&!strcmp(v[1],"read")){
    uint64_t pa=strtoull(v[2],0,16); int n=atoi(v[3]); if(n<1||n>8192)n=16;
    uint64_t mo=pa&~(ps-1); uint8_t*m=mmap(0,ps*2,PROT_READ,MAP_SHARED,fd,mo); if(m==MAP_FAILED){m=mmap(0,ps,PROT_READ,MAP_SHARED,fd,mo); if(m==MAP_FAILED){perror("mmap");return 2;}}
    uint8_t*pp=m+(pa-mo); for(int i=0;i<n;i++) printf("%02x%s",pp[i],(i%16==15)?"\n":" "); if(n%16)printf("\n");
    return 0;
  }
  return 1;
}
