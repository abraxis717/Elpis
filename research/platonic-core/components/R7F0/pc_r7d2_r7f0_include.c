/* DEV feedback: recovered facts refine future imports and shared dependency evaluation. */
#include "pc_r7d1_r7d2_include.c"
#include <time.h>
#define FREC 24u
#define FARMS 3u
#define FOUT (EOUT+FARMS*FREC*S)
static void feedback(unsigned n,unsigned k,const uint8_t *t,const uint8_t *qt,const uint8_t *bp,const uint8_t *obs,const uint32_t *rel,const uint8_t *states,const uint8_t *a,const uint8_t *b,uint8_t *out,unsigned fuel){
 uint64_t ac[S]={0},bc[S]={0},src[S]={0},leaves[S]={0},am=0,bm=0;
 uint8_t av[S]={0},bv[S]={0};uint32_t masks[S]={0};
 for(unsigned i=0;i<S;i++){unsigned x=a[3*i+1],y=a[3*i+2];ac[i]=b64(i)|(a[3*i]?ac[x]|ac[y]:0);}
 for(unsigned i=0;i<S;i++){
  unsigned x=b[3*i+1],y=b[3*i+2],pairs=0,work=0,steps=0,js=0,rs=0,cost=0;uint32_t m=0;
  bc[i]=b64(i);if(b[3*i]){bc[i]|=bc[x]|bc[y];src[i]=src[x]|src[y];leaves[i]=leaves[x]|leaves[y];
   /* Exact cached values override sound but older overapproximations. */
   uint32_t l=(bm&b64(x))?bit(bp[bv[x]]):masks[x],r=(bm&b64(y))?bit(bp[bv[y]]):masks[y];
   for(unsigned u=0;u<k;u++)if(l&bit(u))for(unsigned v=0;v<k;v++)if(r&bit(v)){m|=bit(qt[u*k+v]);pairs++;}
  }else{src[i]=ac[x];leaves[i]=b64(x);m=(am&b64(x))?bit(bp[av[x]]):rel[states[x]];}
  if(b[3*i]&&!single(m)){
   unsigned ids[S],rad[S],digits[S]={0},num=0,total=1;uint8_t choices[S][N];
   for(unsigned j=0;j<S;j++)if(leaves[i]&b64(j)){
    uint32_t domain=(am&b64(j))?bit(bp[av[j]]):rel[states[j]];
    ids[num]=j;rad[num]=0;for(unsigned v=0;v<k;v++)if(domain&bit(v))choices[num][rad[num]++]=(uint8_t)v;
    if(!rad[num]||total>JOINT_CAP/rad[num]){total=JOINT_CAP+1;break;}total*=rad[num++];
   }
   if(total>JOINT_CAP)js=2;
   else{uint32_t exact=0;js=1;work=total;
    for(unsigned w=0;w<total;w++){
     uint8_t assignment[S]={0},vals[S]={0};for(unsigned j=0;j<num;j++)assignment[ids[j]]=choices[j][digits[j]];
     for(unsigned j=0;j<=i;j++)if(bc[i]&b64(j)){unsigned u=b[3*j+1],v=b[3*j+2];vals[j]=b[3*j]?qt[vals[u]*k+vals[v]]:assignment[u];steps++;}
     exact|=bit(vals[i]);for(unsigned j=0;j<num;j++){if(++digits[j]<rad[j])break;digits[j]=0;}
    }m&=exact;
   }
  }
  uint8_t *r=out+FREC*i;put32(r,m);readouts(k,obs,m,r+16);
  if(!(r[16]&&r[18])){
   uint64_t ma=src[i]&~am,mb=bc[i]&~bm;unsigned missing=count64(ma)+count64(mb);
   if(missing>REPLAY_CAP)rs=2;else if(missing>fuel)rs=3;else{
    rs=1;cost=missing;fuel-=cost;
    for(unsigned j=0;j<S;j++)if(ma&b64(j)){unsigned u=a[3*j+1],v=a[3*j+2];av[j]=a[3*j]?t[av[u]*n+av[v]]:(uint8_t)u;}
    for(unsigned j=0;j<=i;j++)if(mb&b64(j)){unsigned u=b[3*j+1],v=b[3*j+2];bv[j]=b[3*j]?t[bv[u]*n+bv[v]]:av[u];}
    am|=ma;bm|=mb;m=bit(bp[bv[i]]);readouts(k,obs,m,r+16);
   }
  }
  masks[i]=m;put32(r+4,m);r[8]=(uint8_t)js;r[9]=(uint8_t)work;r[10]=(uint8_t)rs;r[11]=(uint8_t)cost;r[12]=(uint8_t)fuel;
  r[13]=(uint8_t)pairs;r[14]=(uint8_t)(pairs>>8);r[15]=0;put32(r+20,steps);
 }
}
static void setup(const uint8_t *q,const uint8_t *base,uint8_t *bp,uint32_t *rel){const uint8_t *pb=q+2*Q+R;projection(pb,q[0],bp);for(unsigned i=0;i<base[0];i++)rel[i]=get32(base+4+4*i);}
static int f_run(const uint8_t *q,uint8_t *out){
 uint8_t r[FOUT]={0};int rc=e_run(q,r);if(rc)return rc;
 const uint8_t *pb=q+2*Q+R,*a=pb+R,*b=a+3*S,*states=r+4+4*N;uint8_t bp[N]={0};uint32_t rel[N]={0};setup(q,r,bp,rel);
 for(unsigned j=0;j<FARMS;j++)feedback(q[0],pb[0],q+1,pb+QT,bp,pb+OBS,rel,states,a,b,r+EOUT+j*FREC*S,32u<<j);
 memcpy(out,r,FOUT);return 0;
}
/* CPU time of stage-two kernels only, after verified admission/stage one. Full raw
 * reference includes both DAGs. Output checksum prevents dead-code elimination. */
static volatile uint64_t sink;
static void raw(const uint8_t *q,const uint8_t *a,const uint8_t *b,const uint8_t *bp,const uint8_t *obs,uint8_t *out){
 unsigned n=q[0];const uint8_t *t=q+1;uint8_t av[S],bv[S];first(n,t,a,av);
 for(unsigned i=0;i<S;i++){unsigned x=b[3*i+1],y=b[3*i+2];bv[i]=b[3*i]?t[bv[x]*n+bv[y]]:av[x];out[2*i]=obs[bp[bv[i]]];out[2*i+1]=obs[N+bp[bv[i]]];}
}
static int bench(void){uint8_t q[INPUT],base[OUTPUT];size_t n;clock_t ticks[3]={0};unsigned count=0;
 while((n=fread(q,1,INPUT,stdin))!=0){if(n!=INPUT)return 2;if(run(q,base))continue;count++;
  const uint8_t *pb=q+2*Q+R,*a=pb+R,*b=a+3*S,*states=base+4+4*N;uint8_t bp[N]={0};uint32_t rel[N]={0};setup(q,base,bp,rel);
  for(unsigned rep=0;rep<4;rep++)for(unsigned ii=0;ii<3;ii++){unsigned arm=(ii+rep+count)%3;uint8_t tmp[16*S]={0},o[FREC*S]={0},s[8*S]={0};clock_t start=clock();
   if(arm==0){second(pb[0],pb+QT,pb+OBS,rel,states,b,s);joint(pb[0],pb+QT,pb+OBS,rel,states,b,s,tmp);cached(q[0],q+1,bp,pb+OBS,a,b,tmp,o,128,0);}
   else if(arm==1)feedback(q[0],pb[0],q+1,pb+QT,bp,pb+OBS,rel,states,a,b,o,128);
   else raw(q,a,b,bp,pb+OBS,o);
   ticks[arm]+=clock()-start;for(unsigned j=0;j<(arm==0?8*S:arm==1?FREC*S:2*S);j++)sink+=o[j];
  }
 }
 printf("BENCH_CASES=%u REPS=4 BASELINE_CPU_MS=%.3f FEEDBACK_CPU_MS=%.3f RAW_CPU_MS=%.3f CHECKSUM=%llu\n",count,1000.0*ticks[0]/CLOCKS_PER_SEC,1000.0*ticks[1]/CLOCKS_PER_SEC,1000.0*ticks[2]/CLOCKS_PER_SEC,(unsigned long long)sink);return ferror(stdin)?2:0;
}
int pc_r7d2_parent_main(int argc,char **argv){if(argc==2&&strcmp(argv[1],"--bench")==0)return bench();if(argc!=1)return 2;uint8_t q[INPUT],r[FOUT];size_t n;while((n=fread(q,1,INPUT,stdin))!=0){if(n!=INPUT)return 2;memset(r,0xa5,FOUT);uint8_t rc=(uint8_t)f_run(q,r);if(fwrite(&rc,1,1,stdout)!=1||fwrite(r,1,FOUT,stdout)!=FOUT)return 3;}return ferror(stdin)?2:0;}
