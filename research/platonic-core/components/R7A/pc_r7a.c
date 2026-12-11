/* DEV observation-conditioned quotient compiler. No owner, I/O or publication API. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define N 32u
#define PAIRS 496u
#define Q 1089u
#define R 2114u
#define DP 34u
#define ACT (DP+PAIRS)
#define QT (ACT+PAIRS)
#define OBS (QT+1024u)
static unsigned ix(unsigned a,unsigned b,unsigned n){if(a>b){unsigned s=a;a=b;b=s;}return a*(2*n-a-1)/2+b-a-1;}
static unsigned tr(const uint8_t*t,unsigned n,unsigned a,unsigned k){return k<n?t[a*n+k]:t[(k-n)*n+a];}
static int same(const uint8_t*t,const uint8_t*p,unsigned n,unsigned a,unsigned b){
 if(p[a]!=p[b])return 0;
 for(unsigned k=0;k<2*n;k++)if(p[tr(t,n,a,k)]!=p[tr(t,n,b,k)])return 0;
 return 1;
}
static int solve(const uint8_t*q,uint8_t*out){
 unsigned n=q[0];const uint8_t*t=q+1,*obs=q+1025;uint8_t p[N]={0},v[N]={0};
 if(!n||n>N)return 1;
 for(unsigned i=0;i<1024;i++)if(i<n*n?t[i]>=n:t[i]!=0)return 1;
 for(unsigned h=0;h<2;h++)for(unsigned i=n;i<N;i++)if(obs[h*N+i])return 1;
 uint8_t r[R]={0};memset(r+DP,255,2*PAIRS);
 for(unsigned a=0;a<n;a++){unsigned b=0;while(b<a&&(obs[a]!=obs[b]||obs[N+a]!=obs[N+b]))b++;p[a]=(uint8_t)b;}
 for(unsigned a=0;a<n;a++)for(unsigned b=a+1;b<n;b++)if(p[a]!=p[b])r[DP+ix(a,b,n)]=0;
 unsigned round=0;
 for(;;){
  for(unsigned a=0;a<n;a++){unsigned b=0;while(b<a&&!same(t,p,n,a,b))b++;v[a]=(uint8_t)b;}
  if(!memcmp(v,p,n))break;
  if(++round>=n)return 2;
  for(unsigned a=0;a<n;a++)for(unsigned b=a+1;b<n;b++)if(p[a]==p[b]&&v[a]!=v[b]){
   unsigned j=ix(a,b,n),k=0;
   for(;k<2*n;k++){unsigned x=tr(t,n,a,k),y=tr(t,n,b,k);if(p[x]!=p[y]){if(r[DP+ix(x,y,n)]!=round-1)return 2;break;}}
   if(k==2*n)return 2;
   r[DP+j]=(uint8_t)round;r[ACT+j]=(uint8_t)k;
  }
  memcpy(p,v,n);
 }
 unsigned k=0;uint8_t reps[N]={0},dense[N]={0};
 for(unsigned i=0;i<n;i++)if(p[i]==i){dense[i]=(uint8_t)k;reps[k++]=(uint8_t)i;}
 for(unsigned i=0;i<k;i++){r[OBS+i]=obs[reps[i]];r[OBS+N+i]=obs[N+reps[i]];for(unsigned j=0;j<k;j++)r[QT+i*k+j]=dense[p[t[reps[i]*n+reps[j]]]];}
 for(unsigned a=0;a<n;a++){unsigned x=dense[p[a]];if(r[OBS+x]!=obs[a]||r[OBS+N+x]!=obs[N+a])return 2;for(unsigned b=0;b<n;b++)if(r[QT+x*k+dense[p[b]]]!=dense[p[t[a*n+b]]])return 2;}
 r[0]=(uint8_t)k;r[1]=(uint8_t)round;memcpy(r+2,p,n);memcpy(out,r,R);return 0;
}
int main(void){uint8_t q[Q],r[R];size_t n;while((n=fread(q,1,Q,stdin))!=0){if(n!=Q)return 2;memset(r,0xa5,R);int rc=solve(q,r);uint8_t status=(uint8_t)rc;if(fwrite(&status,1,1,stdout)!=1||fwrite(r,1,R,stdout)!=R)return 3;}return ferror(stdin)?2:0;}
