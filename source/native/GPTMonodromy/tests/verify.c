#include "m0.h"
#include "elpis/cgc_pool.h"
#include "elpis/geodome_state.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t queue[GD_VERTICES],parent[GD_VERTICES];
static uint8_t incidence[GD_EDGES],link[GD_VERTICES][6];
static const uint32_t loops[2][3]={{0,122,3},{4,2496,7}};
static unsigned then(unsigned p,unsigned q){
    unsigned x;
    assert(!m0_then(p,q,&x));
    return x;
}
static unsigned inverse(unsigned p){
    unsigned x;
    assert(!m0_inverse(p,&x));
    return x;
}
static unsigned apply(unsigned p,unsigned s){
    unsigned x;
    assert(!m0_apply(p,s,&x));
    return x;
}
static unsigned label(gd_index *g,unsigned p,unsigned a){
    unsigned x;
    assert(!m0_label(g,p,a,&x));
    return x;
}
static void topology(gd_index *g){
    memset(parent,255,sizeof parent);
    memset(link,0,sizeof link);
    memset(incidence,0,sizeof incidence);
    parent[0]=0;
    unsigned tail=1;
    for(unsigned i=0;i<tail;i++){
        uint32_t v=queue[i],c,u,ns[6],n,code;
        int32_t digits[GD_DEPTH][2];
        assert(!gd_vertex_code(g,v,&c)&&!gd_resolve_code(g,c,&u)&&u==v);
        assert(!gd_address_decode(GD_DEPTH,c,digits));
        assert(!gd_address_encode(GD_DEPTH,(const int32_t (*)[2])digits,&code)&&code==c);
        assert(!gd_neighbors(g,v,ns,&n));
        for(unsigned j=0;j<n;j++){
            if(parent[ns[j]]==GD_NONE){
                parent[ns[j]]=v;
                queue[tail++]=ns[j];
            }
        }
        if(i) {
            uint32_t last;
            assert(!gd_vertex_code(g,queue[i-1],&last)&&last<c);
        }
    }
    assert(tail==GD_VERTICES);
    for(unsigned d=0,power=1;d<=GD_DEPTH;d++,power*=7){
        unsigned total=0;
        for(unsigned prefix=0;prefix<power;prefix++){
            uint32_t n;
            assert(!gd_prefix_count(g,d,prefix,&n));
            for(unsigned k=0;k<n;k+=GD_PAGE_MAX){
                uint32_t page[GD_PAGE_MAX],written;
                assert(!gd_prefix_page(g,d,prefix,k,GD_PAGE_MAX,page,&written));
                assert(written==(n-k>GD_PAGE_MAX?GD_PAGE_MAX:n-k));
                for(unsigned j=0;j<written;j++)assert(page[j]==queue[total++]);
            }
        }
        assert(total==GD_VERTICES);
    }
    for(unsigned a=0;a<GD_ARCS;a++){
        uint32_t u,v,b;
        assert(!gd_arc_endpoints(g,a,&u,&v)&&!gd_arc_id(g,v,u,&b)&&b==(a^1u));
        for(unsigned p=1;p<=3;p++)assert(inverse(label(g,p,a))==label(g,p,b));
        if(label(g,M0_M,a)){
            assert(parent[u]==0&&parent[v]==0);
            assert((a/2==61&&label(g,3,a)==2)||(a/2==1248&&label(g,3,a)==1));
        }
    }
    unsigned nonflat=0;
    for(unsigned f=0;f<GD_FACES;f++){
        uint32_t tri[3],op[4]={0};
        assert(!gd_face(g,f,tri));
        for(int i=0;i<3;i++){
            uint32_t v=tri[i],w=tri[(i+1)%3],z=tri[(i+2)%3],a,ns[6],n,x=6,y=6;
            assert(!gd_arc_id(g,v,w,&a));
            assert(++incidence[a/2]<=2);
            assert(!gd_neighbors(g,v,ns,&n));
            for(unsigned j=0;j<n;j++){
                if(ns[j]==w)x=j;
                if(ns[j]==z)y=j;
            }
            assert(x<n&&y<n&&x!=y&&!(link[v][x]&(1u<<y)));
            link[v][x]|=1u<<y;
            link[v][y]|=1u<<x;
            for(unsigned p=1;p<=3;p++)op[p]=then(op[p],label(g,p,a));
        }
        assert(!op[1]&&!op[2]);
        if(op[3]){
            printf("NONFLAT face=%u operator=%u\n",f,op[3]);
            nonflat++;
        }
    }
    assert(nonflat==4);
    for(unsigned a=0;a<GD_EDGES;a++)assert(incidence[a]==2);
    for(unsigned v=0;v<GD_VERTICES;v++){
        uint32_t ns[6],n,seen=1;
        assert(!gd_neighbors(g,v,ns,&n));
        for(unsigned i=0;i<n;i++){
            unsigned bits=link[v][i],degree=0;
            while(bits){degree+=bits&1;bits>>=1;}
            assert(degree==2);
            for(unsigned j=0;j<n;j++)if(seen&(1u<<j))seen|=link[v][j];
        }
        assert(seen+1==(1u<<n));
    }
    printf("V=%u E=%u F=%u arcs=%u components=1 chi=%u rank=%u links=cycles\n",
           GD_VERTICES,GD_EDGES,GD_FACES,GD_ARCS,GD_VERTICES+GD_FACES-GD_EDGES,GD_EDGES+1-GD_VERTICES);
}
static m0_route resolve(gd_index *g,unsigned p,unsigned c,unsigned s,unsigned n,const uint32_t *a){
    m0_route r;
    assert(!m0_resolve(g,&(m0_request){1,p,c,s,n,a},&r));
    return r;
}
static void algebra(gd_index *g){
    for(unsigned p=0;p<6;p++){
        assert(!then(p,inverse(p))&&!then(inverse(p),p)&&then(p,0)==p&&then(0,p)==p);
        for(unsigned q=0;q<6;q++){
            printf("TABLE %u %u %u %u %u %u %u\n",p,q,then(p,q),inverse(p),apply(p,0),apply(p,1),apply(p,2));
            for(unsigned r=0;r<6;r++)assert(then(then(p,q),r)==then(p,then(q,r)));
        }
    }
    assert(inverse(3)==4&&inverse(4)==3&&then(1,2)!=then(2,1));
    unsigned count=0;
    for(unsigned n=0;n<=8;n++)for(unsigned w=0;w<(1u<<n);w++){
        uint32_t a[52]={0};
        for(unsigned j=0;j<n;j++)memcpy(a+3*j,loops[(w>>j)&1],sizeof loops[0]);
        unsigned len=3*n;
        for(unsigned j=0;j<len;j++)a[len+j]=a[len-1-j]^1u;
        for(unsigned s=0;s<3;s++){
            unsigned expected=s;
            for(unsigned j=0;j<n;j++){
                unsigned lo=(w>>j)&1;
                if(expected==lo)expected++;
                else if(expected==lo+1)expected--;
            }
            m0_route r=resolve(g,3,0,s,len,a);
            assert(!r.vertex&&!r.code&&r.sheet==expected);
            for(unsigned k=0;k<=len;k++){
                m0_route x=resolve(g,3,0,s,k,a),y=resolve(g,3,x.code,x.sheet,len-k,a+k);
                assert(y.sheet==r.sheet&&y.code==0&&then(x.op,y.op)==r.op);
            }
            assert(!resolve(g,3,0,s,2*len,a).op);
            assert(!resolve(g,2,0,s,len,a).op);
            printf("WORD %u %u %u %u %u\n",n,w,s,r.sheet,r.op);
            count++;
        }
    }
    assert(count==1533);
    const uint32_t cancel[]={0,1,0,122,3};
    assert(resolve(g,3,0,0,5,cancel).op==2);
    uint32_t longpath[512];
    for(unsigned i=0;i<256;i++){
        uint32_t u,v,ns[6],n;
        if(!i)v=0;
        else assert(!gd_arc_endpoints(g,longpath[i-1],&u,&v));
        assert(!gd_neighbors(g,v,ns,&n));
        assert(!gd_arc_id(g,v,ns[(17*i+1)%n],&longpath[i]));
        longpath[511-i]=longpath[i]^1u;
    }
    for(unsigned p=1;p<=3;p++)assert(!resolve(g,p,0,0,512,longpath).op);
    unsigned sentinel=42;
    assert(m0_then(6,0,&sentinel)&&m0_inverse(6,&sentinel)&&m0_apply(6,0,&sentinel)&&
           m0_apply(1,3,&sentinel)&&sentinel==42);
    uint32_t hole=0,v,invalid[]={GD_ARCS};
    while(hole<GD_CAPACITY&&!gd_resolve_code(g,hole,&v))hole++;
    assert(gd_resolve_code(g,hole,&v)==GD_UNOCCUPIED);
    m0_request bad[]={{1,3,hole,0,0,NULL},{1,3,GD_CAPACITY,0,0,NULL},{1,3,0,0,1,invalid},
        {1,3,0,0,1,cancel+1},{1,3,0,0,1,loops[0]+1},{1,3,0,3,0,NULL},{1,4,0,0,0,NULL},
        {2,3,0,0,0,NULL},{1,3,0,0,513,longpath},{1,3,0,0,1,NULL}};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        m0_route x={11,12,13,14},y=x;
        assert(m0_resolve(g,&bad[i],&x)&&!memcmp(&x,&y,sizeof x));
    }
}
static void lifecycle(void){
    gds_state *st;
    cgp_pool *pool;
    cgp_handle a,b;
    gds_handle u,v;
    cgr_info info;
    double initial[CGR_PARAMS]={0},row[3];
    assert(!cgp_create(1,&pool)&&!gds_create(3,GDS_F64,1,&st));
    assert(!cgp_acquire(pool,0,initial,&a)&&!gds_acquire(st,0,&u));
    assert(!cgp_release(pool,&a)&&!gds_release(st,&u));
    assert(!cgp_acquire(pool,0,initial,&b)&&!gds_acquire(st,0,&v));
    assert(cgp_inspect(pool,&a,&info)&&gds_read(st,&u,row,3));
    cgp_destroy(pool);gds_destroy(st);
    assert(!cgp_create(1,&pool)&&!gds_create(3,GDS_F64,1,&st));
    assert(!cgp_acquire(pool,0,initial,&a)&&!gds_acquire(st,0,&u));
    assert(a.owner!=b.owner&&u.owner!=v.owner);
    assert(cgp_inspect(pool,&b,&info)&&gds_read(st,&v,row,3));
    cgp_destroy(pool);gds_destroy(st);
}
int main(void){
    lifecycle();
    for(unsigned i=0;i<2;i++){
        gd_index *g;
        assert(!gd_create(&g));
        topology(g);
        algebra(g);
        gd_destroy(g);
    }
    puts("VERIFY=PASS");
}
