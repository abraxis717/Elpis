/* DEV amortized source replay. Cache and fuel scoped to one validated program pair. */
#include "pc_r7d_r7d1_include.c"
#define ARMS 4u
#define EOUT (DOUT+ARMS*8u*S)
static void cached(unsigned n,const uint8_t *t,const uint8_t *bp,const uint8_t *obs,const uint8_t *a,const uint8_t *b,const uint8_t *joint_frame,uint8_t *out,unsigned fuel,unsigned parity){
 uint64_t ac[S]={0},bc[S]={0},src[S]={0},am=0,bm=0;
 uint8_t av[S]={0},bv[S]={0};
 for(unsigned i=0;i<S;i++){unsigned x=a[3*i+1],y=a[3*i+2];ac[i]=b64(i)|(a[3*i]?ac[x]|ac[y]:0);}
 for(unsigned i=0;i<S;i++){
  unsigned x=b[3*i+1],y=b[3*i+2];bc[i]=b64(i);if(b[3*i]){bc[i]|=bc[x]|bc[y];src[i]=src[x]|src[y];}else src[i]=ac[x];
  uint8_t *r=out+8*i;readouts(N,obs,get32(joint_frame+16*i),r+4);r[3]=(uint8_t)fuel;
  if(r[4]&&r[6])continue;
  uint64_t ma=src[i]&~am,mb=bc[i]&~bm;unsigned cost=count64(ma)+count64(mb),full=count64(src[i])+count64(bc[i]);
  if((parity?full:cost)>REPLAY_CAP){r[0]=2;continue;}
  if(cost>fuel){r[0]=3;continue;}
  /* Charge before evaluation; rejected attempts never mutate cache or fuel. */
  fuel-=cost;r[2]=(uint8_t)cost;r[3]=(uint8_t)fuel;
  for(unsigned j=0;j<S;j++)if(ma&b64(j)){unsigned u=a[3*j+1],v=a[3*j+2];av[j]=a[3*j]?t[av[u]*n+av[v]]:(uint8_t)u;}
  for(unsigned j=0;j<=i;j++)if(mb&b64(j)){unsigned u=b[3*j+1],v=b[3*j+2];bv[j]=b[3*j]?t[bv[u]*n+bv[v]]:av[u];}
  am|=ma;bm|=mb;r[0]=1;r[1]=bp[bv[i]];readouts(N,obs,bit(r[1]),r+4);
 }
}
static int e_run(const uint8_t *q,uint8_t *out){
 uint8_t r[EOUT]={0};int rc=d_run(q,r);if(rc)return rc;
 const uint8_t *qb=q+Q+R,*pb=qb+Q,*a=pb+R,*b=a+3*S;unsigned n=q[0];uint8_t bp[N]={0};projection(pb,n,bp);
 const unsigned budgets[ARMS]={128,32,64,128};
 for(unsigned j=0;j<ARMS;j++)cached(n,q+1,bp,pb+OBS,a,b,r+OUTPUT,r+DOUT+j*8*S,budgets[j],j==0);
 memcpy(out,r,EOUT);return 0;
}
int pc_r7d1_parent_main(void){uint8_t q[INPUT],r[EOUT];size_t n;while((n=fread(q,1,INPUT,stdin))!=0){if(n!=INPUT)return 2;memset(r,0xa5,EOUT);uint8_t rc=(uint8_t)e_run(q,r);if(fwrite(&rc,1,1,stdout)!=1||fwrite(r,1,EOUT,stdout)!=EOUT)return 3;}return ferror(stdin)?2:0;}
