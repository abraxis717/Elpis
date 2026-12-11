/* Trusted DEV host seam. No public model opcode, no publication. */
#include "pc_r7d2_r7f0_include.c"
#define RAW (4u+2u*Q+6u*S)
#define GOALS 280u
#define BOUND 9580u
#define RESULT (OUTPUT+FREC*S)
extern int pc_goal_source(uint32_t id,uint8_t out[1029]);
static int prepare(const uint8_t *in,uint8_t *full,uint8_t *goals){
 uint32_t id=get32(in);uint8_t canonical[1029];
 const uint8_t *a=in+4,*b=a+Q,*p=b+Q;
 if(pc_goal_source(id,canonical)||memcmp(canonical,in,4)||memcmp(canonical+4,a,1025)||memcmp(canonical+4,b,1025))return 1;
 if(!valid_prog(p,a[0])||!valid_prog(p+3*S,S))return 1;
 for(unsigned h=0;h<2;h++){
  const uint8_t *q=h?b:a;uint8_t *dst=full+h*(Q+R),*g=goals+140*h;
  memcpy(dst,q,Q);if(solve(q,dst+Q))return 1;
  memset(g,0,140);memcpy(g,"PCG1",4);put32(g+4,id);put32(g+8,1);put32(g+12,2048);
  unsigned n=q[0];for(unsigned i=0;i<n;i++)for(unsigned j=i+1;j<n;j++){
   unsigned k=ix(i,j,n),d=dst[Q+DP+k];
   if(d==255)g[16+k/8]|=(uint8_t)(1u<<(k%8));
   if(!d)g[78+k/8]|=(uint8_t)(1u<<(k%8));
  }
 }
 memcpy(full+2*(Q+R),p,6*S);return 0;
}
int pc_orch_prepare(const uint8_t in[RAW],uint8_t out[GOALS]){
 uint8_t full[INPUT],g[GOALS];if(!in||!out||prepare(in,full,g))return 1;memcpy(out,g,GOALS);return 0;
}
/* Only fresh/revalidated records from the trusted Rust host reach this path.
 * This function is not a record-authentication or authorization API. */
int pc_orch_execute(const uint8_t in[RAW],const uint8_t records[2*BOUND],uint8_t out[RESULT]){
 uint8_t full[INPUT],g[GOALS],r[RESULT]={0};
 if(!in||!records||!out||prepare(in,full,g))return 1;
 if(memcmp(records+4,records+BOUND+4,144))return 2; /* scope, coordinate, source commitment */
 for(unsigned h=0;h<2;h++){
  const uint8_t *b=records+h*BOUND,*v=b+288,*p=full+h*(Q+R)+Q;
  if(memcmp(b,"PGB1",4)||memcmp(b+148,g+140*h,140)||get32(v)!=1||get32(v+4)!=get32(in)||get32(v+8)!=in[4]||get32(v+12)!=1||get32(v+16)>2048||!get32(v+16)||get32(v+20)!=p[0]||get32(v+24)!=1||memcmp(v+44,p+2,32))return 2;
 }
 if(run(full,r))return 3;
 const uint8_t *pb=full+2*Q+R,*a=pb+R,*b=a+3*S;uint8_t bp[N]={0};uint32_t rel[N]={0};setup(full,r,bp,rel);
 feedback(full[0],pb[0],full+1,pb+QT,bp,pb+OBS,rel,r+4+4*N,a,b,r+OUTPUT,128);
 memcpy(out,r,RESULT);return 0;
}
#ifdef PC_ORCH_FIXTURE
/* Synthetic scope only; actual mathematical source and frontier engine linked. */
extern int pc_goal_execute(const uint8_t q[140],uint8_t out[9260]);
int main(void){
 uint8_t in[RAW],g[GOALS],rec[2*BOUND],r[RESULT];size_t n;
 while((n=fread(in,1,RAW,stdin))!=0){if(n!=RAW)return 2;memset(r,0xa5,sizeof r);memset(g,0xa5,sizeof g);
  uint8_t rc=(uint8_t)pc_orch_prepare(in,g);
  if(!rc){memset(rec,0,sizeof rec);for(unsigned i=0;i<2;i++){uint8_t *b=rec+i*BOUND;memcpy(b,"PGB1",4);memset(b+4,7,144);memcpy(b+148,g+i*140,140);if(pc_goal_execute(b+148,b+288))return 3;}
   rc=(uint8_t)pc_orch_execute(in,rec,r);if(rc)return 4;
   const unsigned offsets[]={0,4,36,116,148,288,292,296,300,307,308,312,332};
   for(unsigned i=0;i<sizeof offsets/sizeof offsets[0];i++){uint8_t refused[RESULT];memset(refused,0xa5,sizeof refused);rec[offsets[i]]^=0x80;
    if(!pc_orch_execute(in,rec,refused))return 5;
    for(unsigned j=0;j<RESULT;j++)if(refused[j]!=0xa5)return 6;
    rec[offsets[i]]^=0x80;
   }
  }
  if(fwrite(&rc,1,1,stdout)!=1||fwrite(g,1,GOALS,stdout)!=GOALS||fwrite(r,1,RESULT,stdout)!=RESULT)return 7;
 }return ferror(stdin)?2:0;
}
#endif
