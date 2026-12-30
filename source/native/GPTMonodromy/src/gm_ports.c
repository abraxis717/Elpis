#include "gm_ports.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static double dot(
    const double a[3],
    const double b[3]
)
{
    return a[0]*b[0] +
           a[1]*b[1] +
           a[2]*b[2];
}

static void cross(
    const double a[3],
    const double b[3],
    double out[3]
)
{
    out[0] = a[1]*b[2] - a[2]*b[1];
    out[1] = a[2]*b[0] - a[0]*b[2];
    out[2] = a[0]*b[1] - a[1]*b[0];
}

static int unit(double v[3])
{
    double n = sqrt(dot(v,v));
    unsigned i;

    if (!isfinite(n) || n <= 0.0)
        return 0;

    for (i = 0; i < 3u; ++i)
        v[i] /= n;

    return 1;
}

static int tangent(
    const gd_index *g,
    uint32_t vertex,
    const double normal[3],
    double out[3]
)
{
    double radial;
    unsigned i;

    if (gd_xyz(g,vertex,out) != GD_OK)
        return 0;

    radial = dot(out,normal);

    for (i = 0; i < 3u; ++i)
        out[i] -= radial*normal[i];

    return unit(out);
}

int gm_port_encode(
    gm_port_key key,
    uint32_t *out
)
{
    if (!out ||
        key.axis >= GM_AXES ||
        key.polarity >= 2u ||
        key.port >= GM_PORTS_PER_ANCHOR)
        return GM_INVALID;

    *out = key.axis*10u +
           key.polarity*5u +
           key.port;

    return GM_OK;
}

int gm_port_decode(
    uint32_t index,
    gm_port_key *out
)
{
    gm_port_key key;

    if (!out || index >= GM_PORT_COUNT)
        return GM_INVALID;

    key.axis = index/10u;
    key.polarity = (index%10u)/5u;
    key.port = index%5u;

    *out = key;

    return GM_OK;
}

int gm_ports_at(
    const gd_index *g,
    uint32_t axis,
    uint32_t polarity,
    gm_physical_port out[GM_PORTS_PER_ANCHOR]
)
{
    gm_physical_port next[GM_PORTS_PER_ANCHOR] = {0};

    uint32_t anchor;
    uint32_t neighbors[6];
    uint32_t arcs[6];
    uint32_t count = 0;

    double normal[3];
    double basis_x[3];
    double basis_y[3];

    double angles[GM_PORTS_PER_ANCHOR];

    unsigned first = 0;
    unsigned i;

    const double tau =
        6.283185307179586476925286766559;

    if (!g || !out)
        return GM_INVALID;

    if (gm_anchor_vertex(axis,polarity,&anchor) != GM_OK)
        return GM_INVALID;

    if (gd_adjacency(
            g,anchor,neighbors,arcs,&count) != GD_OK ||
        count != GM_PORTS_PER_ANCHOR)
        return GM_GEOMETRY;

    if (gd_xyz(g,anchor,normal) != GD_OK ||
        !unit(normal))
        return GM_GEOMETRY;

    for (i = 1; i < count; ++i)
        if (arcs[i] < arcs[first])
            first = i;

    if (!tangent(g,neighbors[first],normal,basis_x))
        return GM_GEOMETRY;

    cross(normal,basis_x,basis_y);

    if (!unit(basis_y))
        return GM_GEOMETRY;

    for (i = 0; i < count; ++i) {
        double t[3];
        double angle;

        if (!tangent(g,neighbors[i],normal,t))
            return GM_GEOMETRY;

        if (i == first) {
            angle = 0.0;
        } else {
            angle = atan2(
                dot(t,basis_y),
                dot(t,basis_x)
            );

            if (!isfinite(angle))
                return GM_GEOMETRY;

            if (angle < 0.0)
                angle += tau;
        }

        angles[i] = angle;

        next[i].key = (gm_port_key){
            axis,polarity,0u
        };

        next[i].anchor = anchor;
        next[i].neighbor = neighbors[i];
        next[i].arc = arcs[i];
    }

    /* Fixed five-element insertion sort. */
    for (i = 1; i < count; ++i) {
        gm_physical_port item = next[i];
        double angle = angles[i];
        unsigned j = i;

        while (j > 0u && angle < angles[j-1u]) {
            next[j] = next[j-1u];
            angles[j] = angles[j-1u];
            --j;
        }

        next[j] = item;
        angles[j] = angle;
    }

    if (next[0].arc != arcs[first])
        return GM_GEOMETRY;

    /*
     * Refuse degenerate angular order.
     * Each cyclic gap must be strictly positive
     * and smaller than pi.
     */
    for (i = 0; i < count; ++i) {
        double gap = i+1u < count
            ? angles[i+1u]-angles[i]
            : tau-angles[i];

        if (!(gap > 1e-12 && gap < tau/2.0))
            return GM_GEOMETRY;

        next[i].key.port = i;
    }

    memcpy(out,next,sizeof(next));

    return GM_OK;
}

int gm_port_resolve(
    const gd_index *g,
    gm_port_key key,
    gm_physical_port *out
)
{
    gm_physical_port ports[GM_PORTS_PER_ANCHOR];
    int status;

    if (!out || key.port >= GM_PORTS_PER_ANCHOR)
        return GM_INVALID;

    status = gm_ports_at(
        g,key.axis,key.polarity,ports
    );

    if (status != GM_OK)
        return status;

    *out = ports[key.port];

    return GM_OK;
}

int gm_port_from_arc(
    const gd_index *g,
    uint32_t arc,
    gm_physical_port *out
)
{
    uint32_t source;
    uint32_t destination;
    unsigned axis;
    unsigned polarity;

    if (!g || !out || arc >= GD_ARCS)
        return GM_INVALID;

    if (gd_arc_endpoints(
            g,arc,&source,&destination) != GD_OK)
        return GM_GEOMETRY;

    for (axis = 0; axis < GM_AXES; ++axis) {
        for (polarity = 0; polarity < 2u; ++polarity) {
            uint32_t anchor;
            gm_physical_port ports[GM_PORTS_PER_ANCHOR];
            unsigned i;
            int status;

            if (gm_anchor_vertex(
                    axis,polarity,&anchor) != GM_OK)
                return GM_GEOMETRY;

            if (source != anchor)
                continue;

            status = gm_ports_at(
                g,axis,polarity,ports
            );

            if (status != GM_OK)
                return status;

            for (i = 0; i < GM_PORTS_PER_ANCHOR; ++i) {
                if (ports[i].arc == arc &&
                    ports[i].neighbor == destination) {
                    *out = ports[i];
                    return GM_OK;
                }
            }

            return GM_GEOMETRY;
        }
    }

    return GM_INVALID;
}
