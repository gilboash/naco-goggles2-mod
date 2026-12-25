#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "w.h"
#include "fm_net.h"
#define FN_N 11520
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e6+t.tv_nsec/1e3; }
static fn_t f;
int main(int c,char**v){ static int8_t s[FN_N*3],o[FN_N*3]; if(c>1){ FILE*i=fopen(v[1],"rb"); fread(s,1,sizeof s,i); fclose(i); } else for(int i=0;i<(int)sizeof s;i++) s[i]=(int8_t)(rand()%80-40);
 double b=1e9,t=now(); for(int k=0;k<200;k++){ double a=now(); fn_run(&f,s+FN_N,o,FN_N); a=now()-a; if(a<b)b=a; } printf("S%d C%d L%d: mean %.0f us, best %.0f us a record of 1500 us\n",FN_S,FN_C,FN_L,(now()-t)/200,b); if(c>2){ fn_t g={0}; fn_run(&g,s,o,FN_N*3); FILE*q=fopen(v[2],"wb"); fwrite(o+FN_N+FN_DELAY,1,FN_N,q); fclose(q);} }
