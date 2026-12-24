/* Fixed-buffer indexed window: ownership, view cache, record form (AI-assisted), ISC. */
#include "render_draw_window.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef DC_RENDER_BLOCK_CACHE_TEST
extern void *dc_rbc_test_malloc(size_t);
extern void dc_rbc_test_free(void *);
#define ALLOC dc_rbc_test_malloc
#define FREE dc_rbc_test_free
#else
#define ALLOC malloc
#define FREE free
#endif

static int finite32(float value) {
 uint32_t bits;__builtin_memcpy(&bits,&value,4);
 return (bits&UINT32_C(0x7fffffff))<UINT32_C(0x7f800000);
}
static int target32(float value) {
 uint32_t bits;__builtin_memcpy(&bits,&value,4);
 return (bits&UINT32_C(0x7fffffff))<=UINT32_C(0x49742400); /* 1,000,000 */
}
const char *dc_render_draw_window_make(dc_render_draw_window *out,uint32_t face_cap,
    uint32_t vertex_cap,uint32_t remap_cap) {
 dc_render_draw_window made;
 if(!out||out->faces||out->vertices||out->screen||out->order||out->remap)return "draw window owned output";
 if(!face_cap||face_cap>65535u||!vertex_cap||vertex_cap>65535u||!remap_cap||remap_cap>65535u)return "draw window capacity";
 memset(&made,0,sizeof made);
 made.face_cap=face_cap;made.vertex_cap=vertex_cap;made.remap_cap=remap_cap;
 made.faces=ALLOC((size_t)face_cap*sizeof(*made.faces));
 made.vertices=ALLOC((size_t)vertex_cap*DC_RENDER_DRAW_VERTEX_BYTES);
 made.screen=ALLOC((size_t)vertex_cap*sizeof(*made.screen));
 made.order=ALLOC((size_t)face_cap*sizeof(*made.order));
 made.remap=ALLOC((size_t)remap_cap*sizeof(*made.remap));
 if(!made.faces||!made.vertices||!made.screen||!made.order||!made.remap) {
  dc_render_draw_window_free(&made);return "draw window allocation";
 }
 *out=made;return NULL;
}
void dc_render_draw_window_free(dc_render_draw_window *window) {
 if(!window)return;
 FREE(window->faces);FREE(window->vertices);FREE(window->screen);FREE(window->order);FREE(window->remap);
 memset(window,0,sizeof(*window));
}
#ifdef _arch_dreamcast
#include <dc/matrix.h>
#endif
/* The planes a vertex is clearly outside of (AI-assisted), from its view
 * position with the viewport folded in: X = 390x+320z, Y = 260z-390y, z. Three
 * corners outside one plane are a face dc_render_clip_viewport returns empty,
 * and its tests, 390x+320z < -(|390x|+|320z|)*4 epsilon and alike, are the
 * signs of X, 640z-X, Y and 480z-Y; the margin is over twice the clipper's,
 * for the rounding of the folded terms. Too large for the clipper, or a NaN:
 * no plane. */
static inline uint32_t raw_planes(float x,float y,float z) {
 const float size=__builtin_fabsf(x)+__builtin_fabsf(y)+700.f*__builtin_fabsf(z),margin=size*-1.2e-6f;uint32_t mask;
 if(!(size<4000000.f))return 0;
 mask=x<margin;
 mask|=(uint32_t)(640.f*z-x<margin)<<1;
 mask|=(uint32_t)(y<margin)<<2;
 mask|=(uint32_t)(480.f*z-y<margin)<<3;
 return mask<<1|(z<DC_SCENE_NEAR);
}
int dc_render_draw_window_prepare(dc_render_draw_window *window,const dc_render_camera *camera) {
 uint32_t i;float cy,sy,cp,sp,m[12];const float scale=DC_RENDER_WORLD_SCALE;const unsigned char *point;
 if(!window)return 0;
 window->prepared=0;
 if(!camera||!window->valid)return 0;
 if(!target32(camera->target.x)||!target32(camera->target.y)||!target32(camera->target.z)||
    !finite32(camera->yaw)||!finite32(camera->pitch)||!finite32(camera->distance)||
    camera->distance<0.f||camera->distance>1000000.f)return 0;
 cy=cosf(camera->yaw);sy=sinf(camera->yaw);cp=cosf(camera->pitch);sp=sinf(camera->pitch);
 m[0]=cy*scale;m[1]=0;m[2]=sy*scale;m[3]=0;
 m[4]=sp*sy*scale;m[5]=cp*scale;m[6]=-sp*cy*scale;m[7]=0;
 m[8]=-cp*sy*scale;m[9]=sp*scale;m[10]=cp*cy*scale;m[11]=camera->distance*scale;
 point=window->vertices;
 for(i=0;i<12;++i)window->m[i]=m[i];
 window->tx=camera->target.x;window->ty=camera->target.y;window->tz=camera->target.z;
 /* the target in locals: the view stores could alias the camera (AI-assisted) */
 const float tx=camera->target.x,ty=camera->target.y,tz=camera->target.z;
 /* The view matrix with the viewport folded in (AI-assisted), a column a row
  * as XMTRX takes it: 320+390x/z is (390x+320z)/z, so a vertex is the
  * subtraction, one ftrv, 1/z and two products. The target is taken off
  * first, as before, so the products stay small. */
 float fold[4][4] __attribute__((aligned(32)));
 for(i=0;i<4;++i){const float vx=m[i],vy=m[4+i],vz=m[8+i];
  fold[i][0]=390.f*vx+320.f*vz;fold[i][1]=260.f*vz-390.f*vy;fold[i][2]=vz;fold[i][3]=0.f;}
#ifdef _arch_dreamcast
 mat_load((const matrix_t *)&fold);
#endif
 {dc_view_vertex *out=window->screen;const uint32_t count=window->vertex_count;
 for(i=0;i<count;++i,point+=DC_RENDER_DRAW_VERTEX_BYTES,++out) {
  /* word loads (AI-assisted): the vertex buffer is malloc'd and its records
   * are 24 bytes, so word aligned */
  const float *f=(const float *)(const void *)point;const float x=f[0]-tx,y=f[1]-ty,z=f[2]-tz;float qx,qy,qz;
#ifdef _arch_dreamcast
  {register float a __asm__("fr0")=x,b __asm__("fr1")=y,c __asm__("fr2")=z,d __asm__("fr3")=1.f;
   __asm__ volatile("ftrv xmtrx,fv0":"+f"(a),"+f"(b),"+f"(c),"+f"(d));qx=a;qy=b;qz=c;}
#else
  qx=fold[0][0]*x+fold[1][0]*y+fold[2][0]*z+fold[3][0];
  qy=fold[0][1]*x+fold[1][1]*y+fold[2][1]*z+fold[3][1];
  qz=fold[0][2]*x+fold[1][2]*y+fold[2][2]*z+fold[3][2];
#endif
  if(!(qz<DC_SCENE_NEAR)&&qz<4e6f){const float inv=1.f/qz,px=qx*inv,py=qy*inv;
   if(!(px< -1024.f)&&!(px>1664.f)&&!(py< -1024.f)&&!(py>1504.f)){out->x=px;out->y=py;out->z=inv;continue;}}
  {union {uint32_t u;float f;} mark;mark.u=UINT32_C(0x80000000)|raw_planes(qx,qy,qz);out->x=0;out->y=0;out->z=mark.f;}
 }}
 window->prepared=1;return 1;
}
void dc_render_draw_window_face(const dc_render_draw_window *window,uint32_t index,unsigned char *out) {
 const dc_render_draw_face *f=&window->faces[index];uint32_t material=f->material;unsigned j;
 memset(out,0,116);
 out[0]=(unsigned char)f->id;out[1]=(unsigned char)(f->id>>8);out[2]=(unsigned char)(f->id>>16);out[3]=(unsigned char)(f->id>>24);
 out[4]=(unsigned char)material;out[5]=(unsigned char)(material>>8);
 for(j=0;j<3;++j) {
  const unsigned char *v=window->vertices+(size_t)f->v[j]*DC_RENDER_DRAW_VERTEX_BYTES;
  memcpy(out+8+j*36,v,20);memcpy(out+8+j*36+32,v+20,4);
 }
}
