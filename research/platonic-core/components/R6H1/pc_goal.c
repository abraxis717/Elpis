/* Private DEV mathematical engine; no owner, evidence or publication effects. */
#define main r6h_parent_main
static int r6h_parent_main(void);
#include "pc_r6e.c"
#undef main
#define QSIZE 140u
#define RSIZE 9260u
#define MAXCALL 2048u
static uint32_t rd(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void wr(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static int clash(const uint8_t *p,const pair *d,unsigned nd){for(unsigned i=0;i<nd;i++)if(p[d[i].a]==p[d[i].b])return 1;return 0;}
static unsigned card(const uint8_t *p,unsigned n){unsigned k=0;for(unsigned i=0;i<n;i++)k+=p[i]==i;return k;}
static int derived(const algebra *a,const pair *s,unsigned ns,uint8_t *p){cert c;closeq(a,s,ns,p,&c);return replay(a,s,ns,p,&c);}
/* Status 1 complete, 2 impossible, 3 capacity, 4 fuel. Return code !=0 leaves output untouched. */
int pc_goal_execute(const uint8_t q[QSIZE],uint8_t out[RSIZE]){
 if(!q||!out||memcmp(q,"PCG1",4))return 1;
 unsigned id=rd(q+4),cap=rd(q+8),fuel=rd(q+12);
 if(id>=39||!cap||cap>CAP||!fuel||fuel>MAXCALL)return 1;
 algebra a=make(id);unsigned n=a.n,ne=0,nd=0,bit=0;
 pair e[496],d[496];
 for(unsigned x=0;x<n;x++)for(unsigned y=x+1;y<n;y++,bit++){
  if(q[16+bit/8]&(1u<<(bit%8)))e[ne++]=(pair){(uint8_t)x,(uint8_t)y};
  if(q[78+bit/8]&(1u<<(bit%8)))d[nd++]=(pair){(uint8_t)x,(uint8_t)y};
 }
 for(;bit<496;bit++)if((q[16+bit/8]|q[78+bit/8])&(1u<<(bit%8)))return 1;
 node v[CAP]={0};unsigned count=0,used=1,pre=0,post=0,dup=0,expanded=0,status=1;
 if(!derived(&a,e,ne,v[0].p))return 2;
 if(clash(v[0].p,d,nd)){status=2;goto done;}
 count=1;
 for(unsigned i=0;i<count;i++){
  const uint8_t *p=v[i].p;
  for(unsigned x=0;x<n;x++)if(p[x]==x)for(unsigned y=x+1;y<n;y++)if(p[y]==y){
   int forbidden=0;for(unsigned j=0;j<nd;j++){unsigned u=p[d[j].a],w=p[d[j].b];if((u==x&&w==y)||(u==y&&w==x)){forbidden=1;break;}}
   if(forbidden){pre++;continue;}
   if(used==fuel){status=4;goto done;}
   pair seeds[N];unsigned ns=0;for(unsigned j=0;j<n;j++)if(p[j]!=j)seeds[ns++]=(pair){(uint8_t)j,p[j]};
   seeds[ns++]=(pair){(uint8_t)x,(uint8_t)y};uint8_t p2[N];if(!derived(&a,seeds,ns,p2))return 2;used++;
   if(clash(p2,d,nd)){post++;continue;}
   unsigned j=0;while(j<count&&memcmp(p2,v[j].p,n))j++;if(j<count){dup++;continue;}
   if(count==cap){status=3;goto done;}
   memcpy(v[count].p,p2,n);v[count].parent=i;v[count].edge=seeds[ns-1];count++;
  }
  expanded++;
 }
 done:;
 unsigned best=n+1,ties=0;
 memset(out,0,RSIZE);
 for(unsigned i=0;i<count;i++){
  unsigned k=card(v[i].p,n);if(k<best){best=k;ties=0;}if(k==best)ties++;
  uint8_t *b=out+44+i*36;memcpy(b,v[i].p,n);b[32]=(uint8_t)v[i].parent;b[33]=(uint8_t)(v[i].parent>>8);b[34]=v[i].edge.a;b[35]=v[i].edge.b;
 }
 const unsigned hdr[]={status,id,n,count,used,count?best:0,ties,expanded,pre,post,dup};
 for(unsigned i=0;i<11;i++)wr(out+4*i,hdr[i]);
 return 0;
}
#ifdef PC_GOAL_STANDALONE
int main(void){uint8_t q[QSIZE],out[RSIZE];size_t n;while((n=fread(q,1,QSIZE,stdin))!=0){if(n!=QSIZE)return 2;memset(out,0xa5,sizeof out);int rc=pc_goal_execute(q,out);uint8_t r[4];wr(r,(uint32_t)rc);if(fwrite(r,1,4,stdout)!=4||fwrite(out,1,RSIZE,stdout)!=RSIZE)return 3;}return ferror(stdin)?2:0;}
#endif

/* Canonical fixture identity: LE ordinal, carrier length, packed row-major table, zero fill. */
int pc_goal_source(uint32_t id,uint8_t out[1029]){
    if(id>=39||!out)return 1;
    algebra a=make(id);memset(out,0,1029);wr(out,id);out[4]=(uint8_t)a.n;
    for(unsigned i=0;i<a.n;i++)memcpy(out+5+i*a.n,a.t[i],a.n);
    return 0;
}
