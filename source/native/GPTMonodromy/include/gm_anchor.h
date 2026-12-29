#ifndef ELPIS_GM_ANCHOR_H
#define ELPIS_GM_ANCHOR_H

#include "elpis/geodome.h"
#include <stdint.h>

enum {
    GM_AXES=6,
    GM_ANCHORS=12,
    GM_WORD_CAP=512
};

enum {
    GM_OK=0,
    GM_INVALID=1,
    GM_GEOMETRY=2,
    GM_STALLED=3
};

typedef struct {
    uint32_t destination;
    uint32_t endpoint;
    uint32_t length;
    uint32_t complete;
    uint32_t arcs[GM_WORD_CAP];
} gm_anchor_route;

int gm_anchor_vertex(
    uint32_t axis,uint32_t polarity,uint32_t *out);

int gm_anchor_descriptor(
    const gd_index *g,uint32_t vertex,int8_t out[GM_AXES]);

int gm_anchor_step(
    const gd_index *g,uint32_t vertex,uint32_t axis,
    uint32_t polarity,uint32_t *next,uint32_t *arc);

int gm_anchor_word(
    const gd_index *g,uint32_t origin,uint32_t axis,
    uint32_t polarity,uint32_t budget,gm_anchor_route *out);

#endif
