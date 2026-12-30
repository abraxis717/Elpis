#include "gm_a5.h"

#include <math.h>
#include <stddef.h>

#define GM_FRAME_TOL 1e-8

typedef struct {
    double x[3];
    double y[3];
    double z[3];
} gm_frame;

static double dot(
    const double a[3],
    const double b[3]
)
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

static void cross(
    const double a[3],
    const double b[3],
    double out[3]
)
{
    out[0]=a[1]*b[2]-a[2]*b[1];
    out[1]=a[2]*b[0]-a[0]*b[2];
    out[2]=a[0]*b[1]-a[1]*b[0];
}

static int unit(double v[3])
{
    double n=sqrt(dot(v,v));
    unsigned i;

    if (!isfinite(n) || n<=0.0)
        return 0;

    for (i=0;i<3u;++i)
        v[i]/=n;

    return 1;
}

static int frame(
    const gd_index *g,
    const gm_physical_port *p,
    gm_frame *out
)
{
    double radial;
    unsigned i;

    if (gd_xyz(g,p->anchor,out->z)!=GD_OK ||
        gd_xyz(g,p->neighbor,out->x)!=GD_OK ||
        !unit(out->z))
        return 0;

    radial=dot(out->x,out->z);

    for (i=0;i<3u;++i)
        out->x[i]-=radial*out->z[i];

    if (!unit(out->x))
        return 0;

    cross(out->z,out->x,out->y);

    return unit(out->y);
}

/*
 * Rotate v from the reference frame into the
 * destination frame: R = destination * reference^T.
 */
static void rotate(
    const gm_frame *reference,
    const gm_frame *destination,
    const double v[3],
    double out[3]
)
{
    double a=dot(reference->x,v);
    double b=dot(reference->y,v);
    double c=dot(reference->z,v);

    unsigned i;

    for (i=0;i<3u;++i)
        out[i]=a*destination->x[i]+
               b*destination->y[i]+
               c*destination->z[i];
}

static int near(
    const double a[3],
    const double b[3]
)
{
    double d0=a[0]-b[0];
    double d1=a[1]-b[1];
    double d2=a[2]-b[2];

    return d0*d0+d1*d1+d2*d2 <
        GM_FRAME_TOL*GM_FRAME_TOL;
}

static int row_valid(
    const uint8_t row[GM_PORT_COUNT]
)
{
    uint64_t seen=0;
    unsigned p;

    for (p=0;p<GM_PORT_COUNT;++p) {
        unsigned q=row[p];
        uint64_t bit;

        if (q>=GM_PORT_COUNT)
            return 0;

        bit=UINT64_C(1)<<q;

        if ((seen&bit)!=0u)
            return 0;

        seen|=bit;
    }

    return 1;
}

int gm_a5_build(
    const gd_index *g,
    gm_a5_action *out
)
{
    gm_a5_action next;
    gm_frame frames[GM_PORT_COUNT];

    unsigned r,p,q;

    if (!g || !out)
        return GM_INVALID;

    /*
     * Derive all frames from the existing geometry.
     * No generated coordinates or duplicate topology.
     */
    for (p=0;p<GM_PORT_COUNT;++p) {
        gm_port_key key;
        gm_physical_port port;

        if (gm_port_decode(p,&key)!=GM_OK ||
            gm_port_resolve(g,key,&port)!=GM_OK ||
            !frame(g,&port,&frames[p]))
            return GM_GEOMETRY;
    }

    for (r=0;r<GM_A5_ORDER;++r) {
        for (p=0;p<GM_PORT_COUNT;++p) {
            double z[3];
            double x[3];

            unsigned found=GM_PORT_COUNT;
            unsigned matches=0;

            rotate(
                &frames[0],&frames[r],
                frames[p].z,z
            );

            rotate(
                &frames[0],&frames[r],
                frames[p].x,x
            );

            for (q=0;q<GM_PORT_COUNT;++q) {
                if (near(z,frames[q].z) &&
                    near(x,frames[q].x)) {
                    found=q;
                    ++matches;
                }
            }

            if (matches!=1u)
                return GM_GEOMETRY;

            next.image[r][p]=(uint8_t)found;
        }

        if (next.image[r][0]!=r ||
            !row_valid(next.image[r]))
            return GM_GEOMETRY;
    }

    /* Identity and local orientation. */
    for (p=0;p<GM_PORT_COUNT;++p)
        if (next.image[0][p]!=p)
            return GM_GEOMETRY;

    for (r=0;r<GM_A5_ORDER;++r) {
        for (p=0;p<GM_PORT_COUNT;++p) {
            unsigned successor=
                (p/5u)*5u+(p+1u)%5u;

            unsigned image=next.image[r][p];

            unsigned image_successor=
                (image/5u)*5u+(image+1u)%5u;

            if (next.image[r][successor]!=
                image_successor)
                return GM_GEOMETRY;
        }
    }

    /*
     * Exhaustive closure proof before publication.
     * A rotation is uniquely identified by its image
     * of reference port zero.
     */
    for (r=0;r<GM_A5_ORDER;++r) {
        for (q=0;q<GM_A5_ORDER;++q) {
            unsigned composed=next.image[q][r];

            for (p=0;p<GM_PORT_COUNT;++p) {
                if (next.image[composed][p]!=
                    next.image[q][next.image[r][p]])
                    return GM_GEOMETRY;
            }
        }
    }

    *out=next;

    return GM_OK;
}

int gm_a5_apply(
    const gm_a5_action *a,
    uint32_t element,
    uint32_t port,
    uint32_t *out
)
{
    uint32_t next;

    if (!a || !out ||
        element>=GM_A5_ORDER ||
        port>=GM_PORT_COUNT)
        return GM_INVALID;

    next=a->image[element][port];

    if (next>=GM_PORT_COUNT)
        return GM_GEOMETRY;

    *out=next;

    return GM_OK;
}

int gm_a5_then(
    const gm_a5_action *a,
    uint32_t p,
    uint32_t q,
    uint32_t *out
)
{
    if (p>=GM_A5_ORDER || q>=GM_A5_ORDER)
        return GM_INVALID;

    return gm_a5_apply(a,q,p,out);
}

int gm_a5_inverse(
    const gm_a5_action *a,
    uint32_t element,
    uint32_t *out
)
{
    unsigned i;

    if (!a || !out || element>=GM_A5_ORDER)
        return GM_INVALID;

    for (i=0;i<GM_A5_ORDER;++i) {
        if (a->image[element][i]==0u) {
            if (a->image[i][element]!=0u)
                return GM_GEOMETRY;

            *out=i;
            return GM_OK;
        }
    }

    return GM_GEOMETRY;
}
