/* Dependency-sensitive bounded joint evaluation and explicit source replay. DEV only. */
#include "pc_r7c_r7d_include.c"
#define JOINT_CAP 128u
#define REPLAY_CAP 32u
#define DOUT (OUTPUT+16u*S)
static uint64_t b64(unsigned i){return UINT64_C(1)<<i;}
static unsigned count64(uint64_t x){unsigned n=0;while(x){x&=x-1;n++;}return n;}
static uint32_t get32(const uint8_t *p){uint32_t x=0;for(unsigned i=0;i<4;i++)x|=(uint32_t)p[i]<<(8*i);return x;}
static void readouts(unsigned k,const uint8_t *obs,uint32_t m,uint8_t *o){
 for(unsigned h=0;h<2;h++){unsigned v=0,seen=0,ok=1;for(unsigned j=0;j<k;j++)if(m&bit(j)){unsigned w=obs[h*N+j];if(!seen){v=w;seen=1;}else if(v!=w)ok=0;}o[2*h]=(uint8_t)(seen&&ok);o[2*h+1]=(uint8_t)(seen&&ok?v:0);}
}
/* Dependencies are stage-one NODE identities, never class identity. Distinct nodes are independent in this model. */
static void joint(unsigned k,const uint8_t *t,const uint8_t *obs,const uint32_t *rel,const uint8_t *states,const uint8_t *p,const uint8_t *base,uint8_t *out){
 uint64_t leaves[S]={0},cone[S]={0};
 for(unsigned i=0;i<S;i++){
  unsigned a=p[3*i+1],b=p[3*i+2];cone[i]=b64(i);if(!p[3*i])leaves[i]=b64(a);else{leaves[i]=leaves[a]|leaves[b];cone[i]|=cone[a]|cone[b];}
  uint8_t *r=out+16*i;uint32_t m=get32(base+8*i);unsigned status=0,work=0;
  if(p[3*i]&&!single(m)){
   unsigned ids[S],rad[S],digits[S]={0},num=0,total=1;uint8_t choices[S][N];
   for(unsigned j=0;j<S;j++)if(leaves[i]&b64(j)){
    ids[num]=j;rad[num]=0;for(unsigned v=0;v<k;v++)if(rel[states[j]]&bit(v))choices[num][rad[num]++]=(uint8_t)v;
    if(!rad[num]||total>JOINT_CAP/rad[num]){total=JOINT_CAP+1;break;}total*=rad[num++];
   }
   if(total>JOINT_CAP)status=2;
   else{status=1;m=0;for(unsigned w=0;w<total;w++){
    uint8_t assignment[S]={0},vals[S]={0};for(unsigned j=0;j<num;j++)assignment[ids[j]]=choices[j][digits[j]];
    for(unsigned j=0;j<=i;j++)if(cone[i]&b64(j)){unsigned x=p[3*j+1],y=p[3*j+2];vals[j]=p[3*j]?t[vals[x]*k+vals[y]]:assignment[x];}
    m|=bit(vals[i]);for(unsigned j=0;j<num;j++){if(++digits[j]<rad[j])break;digits[j]=0;}
   }work=total;}
  }
  put32(r,m);r[4]=(uint8_t)status;r[5]=(uint8_t)work;r[6]=(uint8_t)(work>>8);readouts(k,obs,m,r+10);
 }
}
/* Explicit source-backed readout recovery. Preflight cone size before any raw evaluation. */
static void recover(unsigned n,const uint8_t *t,const uint8_t *bp,const uint8_t *obs,const uint8_t *a,const uint8_t *b,uint8_t *out){
 uint64_t ac[S]={0},bc[S]={0},src[S]={0};
 for(unsigned i=0;i<S;i++){unsigned x=a[3*i+1],y=a[3*i+2];ac[i]=b64(i)|(a[3*i]?ac[x]|ac[y]:0);}
 for(unsigned i=0;i<S;i++){
  unsigned x=b[3*i+1],y=b[3*i+2];bc[i]=b64(i);if(b[3*i]){bc[i]|=bc[x]|bc[y];src[i]=src[x]|src[y];}else src[i]=ac[x];
  uint8_t *r=out+16*i;if(r[10]&&r[12])continue;
  unsigned cost=count64(src[i])+count64(bc[i]);r[9]=(uint8_t)cost;
  if(cost>REPLAY_CAP){r[7]=2;continue;}
  uint8_t av[S]={0},bv[S]={0};
  for(unsigned j=0;j<S;j++)if(src[i]&b64(j)){unsigned u=a[3*j+1],v=a[3*j+2];av[j]=a[3*j]?t[av[u]*n+av[v]]:(uint8_t)u;}
  for(unsigned j=0;j<=i;j++)if(bc[i]&b64(j)){unsigned u=b[3*j+1],v=b[3*j+2];bv[j]=b[3*j]?t[bv[u]*n+bv[v]]:av[u];}
  unsigned c=bp[bv[i]];r[7]=1;r[8]=(uint8_t)c;readouts(N,obs,bit(c),r+10);
 }
}
static int d_run(const uint8_t *q,uint8_t *out){
 uint8_t r[DOUT]={0};int rc=run(q,r);if(rc)return rc;
 const uint8_t *qb=q+Q+R,*pb=qb+Q,*a=pb+R,*b=a+3*S;unsigned n=q[0],k=pb[0];uint32_t rel[N]={0};for(unsigned i=0;i<r[0];i++)rel[i]=get32(r+4+4*i);
 const uint8_t *states=r+4+4*N;joint(k,pb+QT,pb+OBS,rel,states,b,states+S,r+OUTPUT);
 uint8_t bp[N]={0};projection(pb,n,bp);recover(n,q+1,bp,pb+OBS,a,b,r+OUTPUT);
 memcpy(out,r,DOUT);return 0;
}
int pc_r7d_parent_main(void){uint8_t q[INPUT],r[DOUT];size_t n;while((n=fread(q,1,INPUT,stdin))!=0){if(n!=INPUT)return 2;memset(r,0xa5,DOUT);uint8_t rc=(uint8_t)d_run(q,r);if(fwrite(&rc,1,1,stdout)!=1||fwrite(r,1,DOUT,stdout)!=DOUT)return 3;}return ferror(stdin)?2:0;}
