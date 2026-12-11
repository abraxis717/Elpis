/* DEV cross-task quotient migration. Candidate sets are conservative, not joint distributions. */
#define main pc_r7a_parent_main
#include "pc_r7a.c"
#undef main
#define S 64u
#define INPUT (2u*(Q+R)+6u*S)
#define OUTPUT (4u+4u*N+S+8u*S)
static uint32_t bit(unsigned i){return UINT32_C(1)<<i;}
static void put32(uint8_t *p,uint32_t x){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(x>>(8*i));}
static int single(uint32_t x){return x && !(x&(x-1));}
static void projection(const uint8_t *proof,unsigned n,uint8_t *p){
 uint8_t dense[N]={0};unsigned k=0;
 for(unsigned i=0;i<n;i++)if(proof[2+i]==i)dense[i]=(uint8_t)k++;
 for(unsigned i=0;i<n;i++)p[i]=dense[proof[2+i]];
}
static int valid_prog(const uint8_t *p,unsigned limit){
 for(unsigned i=0;i<S;i++){unsigned op=p[3*i],a=p[3*i+1],b=p[3*i+2];
  if(op==0){if(a>=limit||b)return 0;}else if(op!=1||a>=i||b>=i)return 0;
 }return 1;
}
/* Stage one uses only projected literal operands and a quotient table. */
static void first(unsigned k,const uint8_t *t,const uint8_t *p,uint8_t *states){
 for(unsigned i=0;i<S;i++){unsigned a=p[3*i+1],b=p[3*i+2];states[i]=p[3*i]?t[states[a]*k+states[b]]:(uint8_t)a;}
}
/* No source table, raw state or source expression is available to this executor. */
static void second(unsigned k,const uint8_t *t,const uint8_t *obs,const uint32_t *rel,const uint8_t *states,const uint8_t *p,uint8_t *out){
 uint32_t m[S]={0};
 for(unsigned i=0;i<S;i++){
  unsigned a=p[3*i+1],b=p[3*i+2];uint32_t x=0;
  if(!p[3*i])x=rel[states[a]];
  else for(unsigned u=0;u<k;u++)if(m[a]&bit(u))for(unsigned v=0;v<k;v++)if(m[b]&bit(v))x|=bit(t[u*k+v]);
  m[i]=x;uint8_t *r=out+8*i;put32(r,x);
  for(unsigned h=0;h<2;h++){
   unsigned val=0,seen=0,known=1;
   for(unsigned u=0;u<k;u++)if(x&bit(u)){unsigned v=obs[h*N+u];if(!seen){val=v;seen=1;}else if(v!=val)known=0;}
   r[4+2*h]=(uint8_t)(seen&&known);r[5+2*h]=(uint8_t)(seen&&known?val:0);
  }
 }
}
static int run(const uint8_t *q,uint8_t *out){
 const uint8_t *qb=q+Q+R,*pa=q+Q,*pb=qb+Q,*a=pb+R,*b=a+3*S;
 uint8_t ra[R],rb[R];if(solve(q,ra)||solve(qb,rb)||memcmp(ra,pa,R)||memcmp(rb,pb,R)||memcmp(q,qb,1025))return 1;
 unsigned n=q[0],ka=ra[0],kb=rb[0];if(!valid_prog(a,n)||!valid_prog(b,S))return 1;
 uint8_t ap[N]={0},bp[N]={0};projection(ra,n,ap);projection(rb,n,bp);
 uint32_t rel[N]={0};for(unsigned i=0;i<n;i++)rel[ap[i]]|=bit(bp[i]);
 uint8_t r[OUTPUT]={0};r[0]=(uint8_t)ka;r[1]=(uint8_t)kb;r[2]=1;r[3]=255;
 for(unsigned i=0;i<ka;i++){put32(r+4+4*i,rel[i]);if(!single(rel[i])){r[2]=0;if(r[3]==255)r[3]=(uint8_t)i;}}
 if(r[2]){ /* Verify global transition homomorphism. */
  unsigned f[N]={0};for(unsigned i=0;i<ka;i++)while(!(rel[i]&bit(f[i])))f[i]++;
  for(unsigned i=0;i<ka;i++)for(unsigned j=0;j<ka;j++)if(f[ra[QT+i*ka+j]]!=rb[QT+f[i]*kb+f[j]])return 2;
 }
 uint8_t projected[3*S];memcpy(projected,a,sizeof projected);for(unsigned i=0;i<S;i++)if(!projected[3*i])projected[3*i+1]=ap[projected[3*i+1]];
 uint8_t *states=r+4+4*N;first(ka,ra+QT,projected,states);second(kb,rb+QT,rb+OBS,rel,states,b,states+S);
 memcpy(out,r,OUTPUT);return 0;
}
int pc_r7c_parent_main(void){uint8_t q[INPUT],r[OUTPUT];size_t n;while((n=fread(q,1,INPUT,stdin))!=0){if(n!=INPUT)return 2;memset(r,0xa5,OUTPUT);uint8_t rc=(uint8_t)run(q,r);if(fwrite(&rc,1,1,stdout)!=1||fwrite(r,1,OUTPUT,stdout)!=OUTPUT)return 3;}return ferror(stdin)?2:0;}
