/* A terrain window of shared vertices in fixed buffers (AI-assisted), ISC. */
#ifndef DC_RENDER_DRAW_WINDOW_H
#define DC_RENDER_DRAW_WINDOW_H
#include "render_world_view.h"

#define DC_RENDER_DRAW_VERTEX_BYTES 24u
/* id: source face, ascending; v: vertices; material: catalog material. */
typedef struct {uint32_t id;uint16_t v[3];uint16_t material;} dc_render_draw_face;
/* Every buffer is allocated once by make, so retargets cannot move the heap's
 * top; faces and vertices are rewritten in place. Never free or rewrite while
 * PVR or a frame still borrows them. */
typedef struct {
 dc_render_draw_face *faces;unsigned char *vertices;dc_view_vertex *screen;
 uint16_t *order,*remap;
 uint32_t count,vertex_count,face_cap,vertex_cap,remap_cap,catalog_crc,valid,prepared;
 dc_render_query coverage;
 float m[12],tx,ty,tz;  /* prepare's view matrix and camera target */
} dc_render_draw_window;
/* A shared vertex in view space (AI-assisted): the same float operations, in
 * the same order, as prepare's (-std=c99: GCC contracts no multiply-add), so
 * the same bits it once stored. Valid once prepared. */
static inline dc_view_vertex dc_render_draw_window_view(const dc_render_draw_window *w,uint32_t i){
 const float *f=(const float *)(const void *)(w->vertices+(size_t)i*DC_RENDER_DRAW_VERTEX_BYTES);
 const float *m=w->m;const float x=f[0]-w->tx,y=f[1]-w->ty,z=f[2]-w->tz;dc_view_vertex v;
 v.x=m[0]*x+m[2]*z;v.y=m[4]*x+m[5]*y+m[6]*z;v.z=m[8]*x+m[9]*y+m[10]*z+m[11];
 return v;
}
/* Zeroed/unowned output. face_cap 1..65535, vertex_cap 1..65535, remap_cap 1..
 * 65535: vertices of every block a window touches, together, which it must hold.
 * Failure leaves the output zero. */
const char *dc_render_draw_window_make(dc_render_draw_window *,uint32_t face_cap,
    uint32_t vertex_cap,uint32_t remap_cap);
void dc_render_draw_window_free(dc_render_draw_window *);
/* The matrix of render_world_view.c's scalar build. Each shared
 * vertex is projected once (AI-assisted): screen x, y and 1/z, as the draw's
 * fast path computed them per face corner. A vertex not in front (z >= near
 * and < 4e6) or outside the guard band (x -1024..1664, y -1024..1504, a NaN
 * passing as it did) has instead a z word of the sign bit and the planes it is
 * clearly outside of (bits 0-4), never above zero as a float; faces that need view positions get
 * them from dc_render_draw_window_view. Returns 1, or 0 on a bad camera with view unwritten.
 * Any failure, and any rebuild of the window, leaves it unprepared, and a frame
 * over an unprepared window refuses to draw. */
int dc_render_draw_window_prepare(dc_render_draw_window *,const dc_render_camera *);
/* The 116-byte record of a face with zero normals, as a checked window holds. */
void dc_render_draw_window_face(const dc_render_draw_window *,uint32_t index,unsigned char *out);
#endif
