/* Standalone bounded congruence generation. No production ABI or owner access. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define N 32
#define CAP 256
#define FUEL 20000
_Static_assert(N<=255,"byte labels");
typedef struct { unsigned n; uint8_t t[N][N]; } algebra;
typedef struct { uint8_t a,b; } pair;
typedef struct { pair e; unsigned reason, index, x; } step;
typedef struct { unsigned len; step s[N-1]; } cert;
typedef struct { uint8_t p[N]; unsigned parent; pair edge; } node;
static unsigned calls, merges, translations, corrupt;
static void identity(uint8_t *p,unsigned n){ for(unsigned i=0;i<n;i++)p[i]=(uint8_t)i; }
static unsigned root(const uint8_t *p,unsigned i){while(p[i]!=i)i=p[i];return i;}
static int unite(uint8_t *p,unsigned a,unsigned b){a=root(p,a);b=root(p,b);if(a==b)return 0;if(a>b){unsigned t=a;a=b;b=t;}p[b]=(uint8_t)a;return 1;}
static void add(uint8_t *p,cert *c,unsigned a,unsigned b,unsigned r,unsigned i,unsigned x){
 if(!unite(p,a,b))return;
 assert(c->len<N-1);c->s[c->len++]=(step){{(uint8_t)a,(uint8_t)b},r,i,x};
}
/* Every successful edge is translated on both sides. Transitivity supplies the rest. */
static void closeq(const algebra *a,const pair *seed,unsigned ns,uint8_t *out,cert *c){
 identity(out,a->n);c->len=0;
 for(unsigned i=0;i<ns;i++){assert(seed[i].a<a->n&&seed[i].b<a->n);add(out,c,seed[i].a,seed[i].b,0,i,0);}
 for(unsigned i=0;i<c->len;i++){
  unsigned u=c->s[i].e.a,v=c->s[i].e.b;
  for(unsigned x=0;x<a->n;x++){
   add(out,c,a->t[u][x],a->t[v][x],1,i,x);
   add(out,c,a->t[x][u],a->t[x][v],2,i,x);
  }
 }
 for(unsigned i=0;i<a->n;i++)out[i]=(uint8_t)root(out,i);
}
/* Independent certificate replay: flat partition labels, not the closure DSU. */
static int replay(const algebra *a,const pair *seed,unsigned ns,const uint8_t *out,const cert *c){
 uint8_t p[N];identity(p,a->n);if(c->len>=a->n)return 0;
 for(unsigned i=0;i<c->len;i++){
  step s=c->s[i];unsigned u=s.e.a,v=s.e.b,eu,ev;
  if(u>=a->n||v>=a->n)return 0;
  if(s.reason==0){if(s.index>=ns||s.x!=0)return 0;eu=seed[s.index].a;ev=seed[s.index].b;}
  else {if(s.reason>2||s.index>=i||s.x>=a->n)return 0;unsigned l=c->s[s.index].e.a,r=c->s[s.index].e.b;
   if(s.reason==1){eu=a->t[l][s.x];ev=a->t[r][s.x];}else{eu=a->t[s.x][l];ev=a->t[s.x][r];}}
  if(u!=eu||v!=ev||p[u]==p[v])return 0;
  unsigned hi=p[u]>p[v]?p[u]:p[v],lo=p[u]<p[v]?p[u]:p[v];
  for(unsigned j=0;j<a->n;j++)if(p[j]==hi)p[j]=(uint8_t)lo;
 }
 if(memcmp(out,p,a->n))return 0;
 for(unsigned i=0;i<ns;i++)if(seed[i].a>=a->n||seed[i].b>=a->n||p[seed[i].a]!=p[seed[i].b])return 0;
 for(unsigned i=0;i<a->n;i++)for(unsigned j=0;j<a->n;j++)if(p[a->t[i][j]]!=p[a->t[p[i]][p[j]]])return 0;
 return 1;
}
static void checked(const algebra *a,const pair *s,unsigned ns,uint8_t *p,cert *c){
 closeq(a,s,ns,p,c);assert(replay(a,s,ns,p,c));calls++;merges+=c->len;translations+=2*a->n*c->len;
 if(c->len){cert bad=*c;bad.s[0].reason=3;assert(!replay(a,s,ns,p,&bad));corrupt++;bad=*c;bad.len--;assert(!replay(a,s,ns,p,&bad));corrupt++;}
}
static void hex(const uint8_t *p,unsigned n){for(unsigned i=0;i<n;i++)printf("%02x",p[i]);}
static void printnode(const algebra *a,const node *v,unsigned i){
 unsigned k=0;uint8_t reps[N],label[N],q[N*N];
 for(unsigned j=0;j<a->n;j++)if(v->p[j]==j){reps[k]=(uint8_t)j;label[j]=(uint8_t)k++;}
 for(unsigned j=0;j<a->n;j++)label[j]=label[v->p[j]];
 for(unsigned x=0;x<k;x++)for(unsigned y=0;y<k;y++)q[x*k+y]=label[a->t[reps[x]][reps[y]]];
 for(unsigned x=0;x<a->n;x++)for(unsigned y=0;y<a->n;y++)assert(label[a->t[x][y]]==q[label[x]*k+label[y]]);
 printf("NODE %u %u %u %u ",i,v->parent,v->edge.a,v->edge.b);hex(v->p,a->n);printf(" %u ",k);hex(q,k*k);puts("");
}
static void enumerate(const algebra *a,unsigned cap,unsigned fuel){
 node v[CAP]={0};unsigned count=1,used=0,expanded=0;const char *status="COMPLETE";identity(v[0].p,a->n);printnode(a,&v[0],0);
 for(unsigned i=0;i<count;i++){
  for(unsigned x=0;x<a->n;x++)for(unsigned y=x+1;y<a->n;y++){
   if(v[i].p[x]==v[i].p[y])continue;
   if(used==fuel){status="FUEL";goto done;}
   pair seeds[N];unsigned ns=0;for(unsigned j=0;j<a->n;j++)if(v[i].p[j]!=j)seeds[ns++]=(pair){(uint8_t)j,v[i].p[j]};
   seeds[ns++]=(pair){(uint8_t)x,(uint8_t)y};uint8_t p[N];cert c;checked(a,seeds,ns,p,&c);used++;
   unsigned j=0;while(j<count&&memcmp(p,v[j].p,a->n))j++;if(j<count)continue;
   if(count==cap){status="CAPACITY";goto done;}
   memcpy(v[count].p,p,a->n);v[count].parent=i;v[count].edge=seeds[ns-1];printnode(a,&v[count],count);count++;
  }
  expanded++;
 }
 done:printf("ENUM %s %u %u %u\n",status,count,used,expanded);
}
static algebra make(unsigned id){
 algebra a={0};unsigned kind=id,n=4;uint8_t pi[N],inv[N];
 if(id<12){kind=id%6;n=kind==5?2:4;}
 else if(id<28){n=2;kind=6;}
 else{switch(id){case 28:n=8;kind=0;break;case 29:n=16;kind=0;break;case 30:n=32;kind=0;break;case 31:n=8;kind=1;break;case 32:n=16;kind=1;break;case 33:n=8;kind=2;break;case 34:n=16;kind=2;break;case 35:n=8;kind=4;break;case 36:n=6;kind=4;break;case 37:n=32;kind=0;break;case 38:n=6;kind=7;break;default:assert(0);}}
 a.n=n;identity(pi,n);if(id>=6&&id<12){if(n==2){pi[0]=1;pi[1]=0;}else{uint8_t p[]={2,0,3,1};memcpy(pi,p,4);}}
 for(unsigned i=0;i<n;i++)inv[pi[i]]=(uint8_t)i;
 for(unsigned i=0;i<n;i++)for(unsigned j=0;j<n;j++){unsigned x=inv[i],y=inv[j],z=0;switch(kind){case 0:case 5:z=(x+y)%n;break;case 1:z=x^y;break;case 2:z=x<y?x:y;break;case 3:z=x>y?x:y;break;case 4:z=x;break;case 6:z=((id-12)>>(2*x+y))&1;break;case 7:z=(x*x+3*y+x*y+1)%n;break;}a.t[i][j]=pi[z];}
 return a;
}
int main(void){
 for(unsigned i=0;i<39;i++){
  algebra a=make(i);unsigned cap=(i==34||i==35)?128:CAP,fuel=i==37?1:FUEL;
  printf("FORM %u %u %u %u ",i,a.n,cap,fuel);for(unsigned j=0;j<a.n;j++)hex(a.t[j],a.n);puts("");
  unsigned c0=calls,m0=merges,t0=translations,b0=corrupt;enumerate(&a,cap,fuel);
  for(unsigned j=0;j<4;j++){
   pair seeds[2]={{0,1},{0,(uint8_t)(a.n/2)}};unsigned ns=j==0?0:j==3?2:1;if(j==2)seeds[0]=seeds[1];
   uint8_t p[N];cert c;checked(&a,seeds,ns,p,&c);printf("PROBE %u %u ",j,ns);hex(p,a.n);printf(" %u",c.len);
   for(unsigned k=0;k<c.len;k++){step s=c.s[k];printf(" %u,%u,%u,%u,%u",s.e.a,s.e.b,s.reason,s.index,s.x);}puts("");
  }
  printf("WORK %u %u %u %u\n",calls-c0,merges-m0,translations-t0,corrupt-b0);
 }
 printf("TOTAL %u %u %u %u\n",calls,merges,translations,corrupt);return 0;
}
