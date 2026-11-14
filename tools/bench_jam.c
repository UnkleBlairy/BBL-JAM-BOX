/* Where the audio's time goes in a busy jam: each track's cost per control block (host time, relative only:
 * the AC791's flash fetches are not modelled), the worst blocks with their step.
 *   cc -O2 -ffp-contract=off -w -Ibuild/gen -Ifirmware/src -Iweb/emu -o build/bench_jam tools/bench_jam.c -lm
 *   build/bench_jam [bars] */
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
static double bj_now(void){ struct timespec a; clock_gettime(CLOCK_MONOTONIC,&a); return a.tv_sec*1e9+a.tv_nsec; }
static double bj_t0; static int bj_cur=-1; static double bj_part[8]; static int bj_on;
#define BJ_NB 200000
static float bj_cost[BJ_NB][7]; static int bj_step[BJ_NB]; static int bj_n;
struct track;
static void bj_hook(const void *t, int k);
#define BENCH_PART(t, k) bj_hook((const void *)(t), k)
#include "felucca_web.c"
uint32_t audio_trk_acc[NPART];   /* (the firmware's own per-track timing is off here) */
static void bj_hook(const void *tp, int k){ (void)k; double now=bj_now();
  if(!bj_on) return;
  if(bj_cur>=0) bj_part[bj_cur]+=now-bj_t0;
  if(tp){ bj_cur=(int)((const track_t*)tp-trk); bj_t0=now; }
  else { bj_cur=-1; if(bj_n<BJ_NB){ for(int i=0;i<6;i++) bj_cost[bj_n][i]=bj_part[i]; bj_step[bj_n]=trk[0].seq_idx; bj_n++; } for(int i=0;i<8;i++) bj_part[i]=0; } }
static void run(double ms){ uint32_t n=(uint32_t)(ms*44.1), k; for(k=0;k<n;k+=128) web_render(128); }
static void put(int t,int s,int nn,const int *notes){ step_t *st=&trk[t].step[s]; st->n=(uint8_t)nn; for(int i=0;i<nn;i++) st->note[i]=(uint8_t)notes[i]; st->time=ST_NOTE; st->vel=100; }
int main(int argc,char**argv){
  int bars=argc>1?atoi(argv[1]):8;
  web_nor_erase(); web_boot(); run(3000);
  { int n=22050; for(int i=0;i<n;i++){ double v=20000*sin(6.283185307*220*i/22050.0)*exp(-i/8000.0); int b=0,bd=1<<30; for(int k=0;k<256;k++){int e=abs(SMP_ULAW[k]-(int)v); if(e<bd){bd=e;b=k;}} ((uint8_t*)nor)[SMP_DATA+i]=(uint8_t)b; }
    for(int s=0;s<8;s++){ smp_tab[s].off=SMP_DATA; smp_tab[s].len=n; smp_tab[s].rate=22050; } smp_n=8; }
  static const int MACH[6]={0,2,8,15,14,13};
  for(int t=0;t<6;t++) machine_set(&trk[t],(uint32_t)MACH[t]);
  run(300);
  for(int t=0;t<6;t++){ trk[t].p[P_SLEN]=16; for(int s=0;s<NSTEP;s++){ trk[t].step[s].n=0; trk[t].step[s].time=ST_REST; } }
  int an[1]={AN_NOTE}, sn[1]={SMP_NOTE}, mono[1]={36}, ch[4]={60,64,67,71};
  int K[]={0,6,10}, S[]={4,12}, H[]={0,2,4,6,8,10,14}, P[]={0,3,8,11}, M[]={0,4,8,12}, C[]={0,4,8,12};
  for(int i=0;i<3;i++) put(0,K[i],1,an);
  for(int i=0;i<2;i++) put(1,S[i],1,an);
  for(int i=0;i<7;i++) put(2,H[i],1,an);
  for(int i=0;i<4;i++) put(3,P[i],1,sn);
  for(int i=0;i<4;i++) put(4,M[i],1,mono);
  for(int i=0;i<4;i++) put(5,C[i],4,ch);
  seq_start(); run(500); bj_on=1;
  run(bars*4*60000.0/(song.g[G_BPM]?song.g[G_BPM]:120));
  bj_on=0;
  printf("bpm %d, %d blocks of %u frames\n", song.g[G_BPM], bj_n, (unsigned)CTL);
  const char *nm[6]={"8BD","8SD","8HH","SMPL","MONO","FMSYN"};
  double mean[6]={0}, mx[6]={0}, tot=0, tmax=0; int imax=0;
  for(int b=0;b<bj_n;b++){ double s=0; for(int i=0;i<6;i++){ mean[i]+=bj_cost[b][i]; if(bj_cost[b][i]>mx[i]) mx[i]=bj_cost[b][i]; s+=bj_cost[b][i]; } tot+=s; if(s>tmax){tmax=s;imax=b;} }
  for(int i=0;i<6;i++) printf("T%d %-6s mean %7.0f ns  max %7.0f ns\n", i+1, nm[i], mean[i]/bj_n, mx[i]);
  printf("all tracks: mean %.0f ns, max %.0f ns (block %d)\n", tot/bj_n, tmax, imax);
  /* the same place in the bar (step, block since it began) across bars: the median (host noise drops out) */
  { static float g[16][64][64][7]; static int gn[16][64]; int off=0;
    for(int b=0;b<bj_n;b++){ if(b && bj_step[b]!=bj_step[b-1]) off=0; int s2=bj_step[b]&15; if(off<64 && gn[s2][off]<64){ int k=gn[s2][off]++; double tt=0; for(int i=0;i<6;i++){ g[s2][off][k][i]=bj_cost[b][i]; tt+=bj_cost[b][i]; } g[s2][off][k][6]=(float)tt; } off++; }
    int fc(const void*a,const void*b){ float x=*(const float*)a,y=*(const float*)b; return x<y?-1:x>y; }
    static float med[16][64][7];
    for(int s2=0;s2<16;s2++) for(int o=0;o<64;o++){ int n2=gn[s2][o]; if(n2<3){ for(int i=0;i<7;i++) med[s2][o][i]=0; continue; }
      for(int i=0;i<7;i++){ float v[64]; for(int k=0;k<n2;k++) v[k]=g[s2][o][k][i]; qsort(v,n2,sizeof(float),fc); med[s2][o][i]=v[n2/2]; } }
    double base=0; int nb=0; for(int s2=0;s2<16;s2++) for(int o=8;o<64;o++) if(gn[s2][o]>=3){ base+=med[s2][o][6]; nb++; }
    printf("typical block (median): %.0f ns\n", base/nb);
    for(int r=0;r<15;r++){ float best=-1; int bs=0,bo=0; for(int s2=0;s2<16;s2++) for(int o=0;o<64;o++) if(med[s2][o][6]>best){best=med[s2][o][6];bs=s2;bo=o;}
      printf("step %2d block %2d: %6.0f ns =", bs, bo, best); for(int i=0;i<6;i++) printf(" %s %.0f", nm[i], med[bs][bo][i]); printf("\n"); med[bs][bo][6]=-2; }
  }
  return 0; }
