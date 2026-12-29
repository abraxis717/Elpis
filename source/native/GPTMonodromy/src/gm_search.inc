#include "../include/gm_search.h"
#include <string.h>

unsigned m0_known_arc_label(
    uint32_t,uint32_t,uint32_t
);

_Static_assert(sizeof(gms_node)==16,"node ABI");
_Static_assert(GMS_CAP<UINT16_MAX,"parent capacity");
_Static_assert(
    (GMS_HASH_CAP&(GMS_HASH_CAP-1))==0,
    "hash power of two"
);
_Static_assert(
    GMS_HASH_CAP>=2*GMS_CAP,
    "hash load bound"
);

static uint32_t gms_private_hash_state(
    uint32_t vertex,uint32_t op)
{
    uint32_t key=vertex*6u+op;

    return (key*UINT32_C(2654435761))&
           (GMS_HASH_CAP-1u);
}

/*
 * Hash entries contain node index + 1.
 * Zero is the empty-slot sentinel.
 */
static int gms_private_find_slot(
    const gms_workspace *w,
    uint32_t vertex,
    uint32_t op,
    uint32_t *slot,
    int *exists)
{
    uint32_t h=gms_private_hash_state(vertex,op);

    for(uint32_t i=0;i<GMS_HASH_CAP;++i){

        uint16_t entry=w->slots[h];

        if(entry==0){
            *slot=h;
            *exists=0;
            return GMS_OK;
        }

        const gms_node *n=&w->nodes[entry-1u];

        if(n->vertex==vertex && n->op==op){
            *slot=h;
            *exists=1;
            return GMS_OK;
        }

        h=(h+1u)&(GMS_HASH_CAP-1u);
    }

    return GMS_INVARIANT;
}

static void gms_private_sort_arcs(
    uint32_t arcs[6],
    uint32_t neighbors[6],
    uint32_t count)
{
    for(uint32_t i=1;i<count;++i){
        uint32_t a=arcs[i];
        uint32_t v=neighbors[i];
        uint32_t j=i;

        while(j>0 && arcs[j-1]>a){
            arcs[j]=arcs[j-1];
            neighbors[j]=neighbors[j-1];
            --j;
        }

        arcs[j]=a;
        neighbors[j]=v;
    }
}

int gms_search_metered(
    const gd_index *g,
    const gms_request *q,
    gms_workspace *w,
    gms_result *out,
    gms_meter_fn meter,
    void *context)
{
    if(!g||!q||!w||!out||
       q->initial_sheet>=3||
       q->required_op>=6||
       q->max_depth>M0_CAP||
       q->max_states==0||
       q->max_states>GMS_CAP)
        return GMS_INVALID;

    int fuel_rc;

    if(meter){
        fuel_rc=meter(context,2,0);
        if(fuel_rc)return fuel_rc;
    }

    uint32_t origin,target;

    if(gd_resolve_code(
        g,q->origin_code,&origin)!=GD_OK||
       gd_resolve_code(
        g,q->target_code,&target)!=GD_OK)
        return GMS_INVALID;

    memset(w->slots,0,sizeof(w->slots));

    gms_result next;

    memset(&next,0,sizeof(next));

    w->nodes[0]=(gms_node){
        origin,UINT32_MAX,
        UINT16_MAX,0,0,{0,0,0}
    };

    w->slots[gms_private_hash_state(origin,0)]=1;

    uint32_t count=1;
    uint32_t head=0;

    next.outcome=GMS_EXHAUSTED;

    while(head<count){

        const uint32_t current=head++;
        const gms_node n=w->nodes[current];

        if(n.vertex==target &&
           n.op==q->required_op){

            next.length=n.depth;

            uint32_t index=current;

            for(uint32_t j=n.depth;j>0;--j){

                if(index>=count)
                    return GMS_INVARIANT;

                const gms_node *p=&w->nodes[index];

                next.arcs[j-1]=p->arc;
                index=p->parent;
            }

            if(index!=0)
                return GMS_INVARIANT;

            if(meter){
                fuel_rc=meter(
                    context,2u+next.length,next.length
                );
                if(fuel_rc)return fuel_rc;
            }

            const m0_request word={
                M0_ABI,M0_M,
                q->origin_code,
                q->initial_sheet,
                next.length,
                next.arcs
            };

            if(m0_resolve(
                g,&word,&next.route)!=0)
                return GMS_INVARIANT;

            if(next.route.vertex!=target||
               next.route.code!=q->target_code||
               next.route.op!=q->required_op)
                return GMS_INVARIANT;

            next.outcome=GMS_FOUND;
            break;
        }

        if(n.depth>=q->max_depth)
            continue;

        ++next.expanded;

        if(meter){
            fuel_rc=meter(context,1,0);
            if(fuel_rc)return fuel_rc;
        }

        uint32_t neighbors[6],arcs[6],degree;

        if(gd_neighbors(
            g,n.vertex,neighbors,&degree)!=GD_OK||
           degree>6)
            return GMS_INVARIANT;

        if(meter){
            fuel_rc=meter(context,degree,degree);
            if(fuel_rc)return fuel_rc;
        }

        for(uint32_t i=0;i<degree;++i){

            if(gd_arc_id(
                g,n.vertex,neighbors[i],
                &arcs[i])!=GD_OK)
                return GMS_INVARIANT;
        }

        gms_private_sort_arcs(arcs,neighbors,degree);

        for(uint32_t i=0;i<degree;++i){

            if(next.examined_arcs==q->max_arcs){
                next.outcome=GMS_ARC_LIMIT;
                goto done;
            }

            if(meter){
                fuel_rc=meter(context,0,1);
                if(fuel_rc)return fuel_rc;
            }

            ++next.examined_arcs;

            const uint32_t v=neighbors[i];

            const unsigned label=
                m0_known_arc_label(
                    arcs[i],n.vertex,v
                );

            unsigned op;

            if(m0_then(n.op,label,&op)!=0||
               op>=6)
                return GMS_INVARIANT;

            uint32_t slot;
            int exists;

            if(gms_private_find_slot(
                w,v,op,&slot,&exists)!=GMS_OK)
                return GMS_INVARIANT;

            if(exists)
                continue;

            if(count==q->max_states){
                next.outcome=GMS_STATE_LIMIT;
                goto done;
            }

            w->nodes[count]=(gms_node){
                v,arcs[i],
                (uint16_t)current,
                (uint16_t)(n.depth+1u),
                (uint8_t)op,{0,0,0}
            };

            w->slots[slot]=(uint16_t)(count+1u);

            ++count;
        }
    }

done:

    next.discovered=count;

    *out=next;

    return GMS_OK;
}

int gms_search(
    const gd_index *g,
    const gms_request *q,
    gms_workspace *w,
    gms_result *out)
{
    return gms_search_metered(
        g,q,w,out,NULL,NULL
    );
}
