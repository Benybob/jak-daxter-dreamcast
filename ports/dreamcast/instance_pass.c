/* Instanced TIE/shrub pass over a DCI1 package (AI-assisted), ISC. */
#include "instance_pass.h"
#include "scene_projection.h"
#include <math.h>
#include <string.h>
#ifdef _arch_dreamcast
#include <kos.h>
#include "render_frustum.h"
#endif

static const char *palette_read(const unsigned char *,size_t,const dc_instance_package *,dc_instance_palette *);
static const dc_instance_package *palette_package;
static const dc_instance_palette *palette_active;

/* one load when aligned: memcpy is a library call under -fno-builtin (AI-assisted) */
static uint32_t rd32(const unsigned char *p){uint32_t v;if(!((uintptr_t)p&3u))return *(const uint32_t __attribute__((may_alias)) *)(const void *)p;memcpy(&v,p,4);return v;}

const char *dc_instance_package_open(const void *data,size_t size,dc_instance_package *out) {
 const unsigned char *p=data;dc_instance_package made;uint32_t np,ng,ni,i,nv=0,nx=0,maxv=0;size_t head,at,need,stride;int v2,v3,v4;
 if(!data||!out||((uintptr_t)data&3))return "DCI1 arguments";
 if(size<12)return "DCI1 magic";
 v4=!memcmp(p,"DCI4",4);v3=v4||!memcmp(p,"DCI3",4);v2=v3||!memcmp(p,"DCI2",4);stride=v3?16u:24u;
 if(!v2&&memcmp(p,"DCI1",4))return "DCI1 magic";
 if(v2&&size<16)return "DCI1 magic";
 np=rd32(p+4);ng=v2?rd32(p+8):np;ni=rd32(p+(v2?12:8));head=v2?16u:12u;
 if(np==0||np>65535u||ng==0||ng>65535u||ni>1000000u)return "DCI1 counts";
 if(size<head+52u*(size_t)ng+(v2?24u*(size_t)np:0u))return "DCI1 prototype table";
 for(i=0;i<ng;++i){
  const unsigned char *q=p+head+52*i;uint32_t vc=rd32(q),ic=rd32(q+4),fv=rd32(q+8),fi=rd32(q+12);
  if(fv!=nv||fi!=nx||vc==0||vc>65536u||ic==0||ic%3)return "DCI1 prototype ranges";
  if(q[20+31])return "DCI1 prototype name";
  nv+=vc;nx+=ic;if(vc>maxv)maxv=vc;
  if(nv>(1u<<24)||nx>(1u<<26))return "DCI1 prototype ranges";
 }
 at=head+52u*ng+(v2?24u*np:0u)+(v3?16u*ng:0u);need=at+stride*(size_t)nv+2u*(size_t)nx;
 need=(need+3u)&~(size_t)3u;/* indices pad to 4 bytes */
 if(v4){uint32_t bytes;
  if(size<need||size-need<16||memcmp(p+need,"DCP4",4))return "DCI4 extension";
  bytes=rd32(p+need+4);if(bytes<16||(bytes&3)||bytes>size-need)return "DCI4 extension";
  need+=bytes;
 }
 if(size<need||size-need!=52u*(size_t)ni)return "DCI1 size";
 made.protos=(const dc_instance_proto *)(p+head);
 made.lods=v2?(const dc_instance_lod *)(p+head+52u*ng):NULL;made.lod_count=v2?np:0;made.bounds=NULL;
 made.verts=v3?NULL:(const dc_instance_vertex *)(p+at);
 made.cverts=v3?(const dc_instance_cvertex *)(p+at):NULL;
 made.quant=v3?(const float (*)[4])(p+at-16u*ng):NULL;
 made.indices=(const uint16_t *)(p+at+stride*nv);
 made.instances=(const dc_instance *)(p+need);
 if(v3){
  for(i=0;i<ng;++i){const float *q=made.quant[i];
   if(!isfinite(q[0])||!isfinite(q[1])||!isfinite(q[2])||fabsf(q[0])>1e6f||fabsf(q[1])>1e6f||fabsf(q[2])>1e6f
      ||!(q[3]>0)||q[3]>100.f)return "DCI3 quantization";}
  for(i=0;!v4&&i<nv;++i)if(made.cverts[i].pad)return "DCI1 vertex value";
 }else for(i=0;i<nv;++i){const dc_instance_vertex *v=&made.verts[i];
  if(!isfinite(v->x)||!isfinite(v->y)||!isfinite(v->z)||!isfinite(v->u)||!isfinite(v->v))return "DCI1 vertex value";}
 for(i=0;i<ng;++i){const dc_instance_proto *q=&made.protos[i];uint32_t k;
  for(k=0;k<q->indices;++k)if(made.indices[q->first_index+k]>=q->verts)return "DCI1 index range";}
 for(i=0;v2&&i<np;++i){const dc_instance_lod *l=&made.lods[i];unsigned k;
  if(l->geometry[0]>=ng)return "DCI2 prototype LODs";
  for(k=0;k<4;++k){
   if(l->geometry[k]==0xffffu){if(l->count[k])return "DCI2 prototype LODs";continue;}
   if((uint32_t)l->geometry[k]+l->count[k]>=ng)return "DCI2 prototype LODs";}
  for(k=0;k<3;++k)if(!isfinite(l->plane[k])||!(l->plane[k]>=0)||l->plane[k]>1e18f||(k&&l->plane[k]<l->plane[k-1]))return "DCI2 prototype planes";}
 for(i=0;i<ni;++i){const dc_instance *q=&made.instances[i];unsigned k;
  if(q->proto>=np)return "DCI1 instance prototype";
  for(k=0;k<12;++k)if(!isfinite(q->m[k])||fabsf(q->m[k])>1e6f)return "DCI1 instance matrix";}
 made.proto_count=ng;made.instance_count=ni;made.vert_count=nv;made.index_count=nx;made.max_proto_verts=maxv;
 if(v4){dc_instance_palette lighting;const char *error=palette_read(p,size,&made,&lighting);if(error)return error;}
 *out=made;
 return NULL;
}

/* Palette parsing and lookups (AI-assisted), ISC. No heap or vertex scratch. */
const char *dc_instance_palette_table(const dc_instance_palette *p,uint32_t proto,const void *data,size_t size) {
 const unsigned char *t=data;uint32_t i,n,width,entries;
 if(!p||proto>=p->proto_count||!data)return "DCI4 table arguments";
 n=p->protos[proto].slots;entries=p->protos[proto].entries;width=entries<=256?1u:2u;
 if(size<(size_t)n*width)return "DCI4 table range";
 for(i=0;i<n;++i){uint32_t index=t[i*width];if(width==2)index|=(uint32_t)t[i*width+1]<<8;
  if(index>=entries)return "DCI4 palette index";}
 return NULL;
}
static const char *palette_read(const unsigned char *data,size_t size,const dc_instance_package *pkg,dc_instance_palette *out) {
 dc_instance_palette p;uint32_t i,k;size_t at=(const unsigned char *)pkg->indices-data+2u*pkg->index_count,minimum;
 at=(at+3u)&~(size_t)3u;
 if(size<at||size-at<16||memcmp(data+at,"DCP4",4))return "DCI4 extension";
 memset(&p,0,sizeof p);p.data=data+at;p.size=rd32(p.data+4);p.resident=rd32(p.data+8);p.count=rd32(p.data+12);
 p.proto_count=pkg->lod_count;p.geometry_count=pkg->proto_count;
 minimum=16u+8u*(size_t)p.proto_count+16u*(size_t)p.geometry_count;
 if(p.size>size-at||p.size<minimum||p.resident<minimum||p.resident>p.size||(p.size&3)||(p.resident&3)
    ||p.count!=pkg->instance_count||4u*(size_t)p.count>p.size-p.resident)return "DCI4 ranges";
 p.protos=(const dc_instance_palette_proto *)(p.data+16);
 p.geometries=(const dc_instance_palette_geometry *)(p.data+16+8u*p.proto_count);
 for(i=0;i<p.proto_count;++i){const dc_instance_palette_proto *r=&p.protos[i];
  if(!r->slots||r->slots>65536||!r->entries||r->entries>65536)return "DCI4 counts";
  for(k=0;k<4;++k){const dc_instance_lod *l=&pkg->lods[i];uint32_t g;
   if(l->geometry[k]==0xffffu)continue;
   for(g=l->geometry[k];g<=l->geometry[k]+l->count[k];++g){const dc_instance_palette_geometry *q=&p.geometries[g];
    if(q->slots!=r->slots||q->entries!=r->entries)return "DCI4 prototype palette";}}}
 for(i=0;i<p.geometry_count;++i){const dc_instance_palette_geometry *q=&p.geometries[i];const dc_instance_proto *g=&pkg->protos[i];
  if(!q->entries||q->entries>65536||!q->slots||q->slots>65536||q->width!=(q->entries<=256?1u:2u)
     ||q->offset<minimum||(q->offset&3)||q->offset>p.resident||4u*(size_t)q->entries>p.resident-q->offset)return "DCI4 palette range";
  for(k=0;k<q->entries;++k)if(rd32(p.data+q->offset+4*k)&0xff000000u)return "DCI4 RGB";
  for(k=0;k<g->verts;++k)if(pkg->cverts[g->first_vert+k].pad>=q->slots)return "DCI4 slot";
 }
 for(i=0;i<p.count;++i){uint32_t offset=rd32(p.data+p.resident+4*i);const char *error;
  if((offset&3)||offset<p.resident+4u*p.count||offset>p.size)return "DCI4 table offset";
  error=dc_instance_palette_table(&p,pkg->instances[i].proto,p.data+offset,p.size-offset);if(error)return error;
 }
 *out=p;return NULL;
}
const char *dc_instance_palette_open(const void *data,size_t size,dc_instance_package *pkg,dc_instance_palette *out) {
 dc_instance_package made;dc_instance_palette p;const char *error;
 if(!data||size<4||memcmp(data,"DCI4",4)||!pkg||!out)return "DCI4 arguments";
 error=dc_instance_package_open(data,size,&made);if(error)return error;
 error=palette_read(data,size,&made,&p);if(error)return error;
 *pkg=made;*out=p;return NULL;
}
uint32_t dc_instance_palette_colour(const dc_instance_package *pkg,const dc_instance_palette *p,
                                  const unsigned char *table,uint32_t geometry,uint32_t vertex) {
 const dc_instance_palette_geometry *g=&p->geometries[geometry];
 const dc_instance_cvertex *v=&pkg->cverts[pkg->protos[geometry].first_vert+vertex];
 uint32_t index=table[(uint32_t)v->pad*g->width];
 if(g->width==2)index|=(uint32_t)table[(uint32_t)v->pad*2+1]<<8;
 return (v->argb&0xff000000u)|rd32(p->data+g->offset+4*index);
}
void dc_instance_palette_bind(const dc_instance_package *pkg,const dc_instance_palette *p) {
 palette_package=pkg;palette_active=p;
}

void dc_instance_vertex_get(const dc_instance_package *pkg,uint32_t g,uint32_t k,float o[5],uint32_t *argb) {
 const dc_instance_proto *p=&pkg->protos[g];
 if(pkg->cverts){const dc_instance_cvertex *v=&pkg->cverts[p->first_vert+k];const float *q=pkg->quant[g];
  o[0]=q[0]+v->x*q[3];o[1]=q[1]+v->y*q[3];o[2]=q[2]+v->z*q[3];o[3]=v->u*(1.f/2048.f);o[4]=v->v*(1.f/2048.f);*argb=v->argb;}
 else{const dc_instance_vertex *v=&pkg->verts[p->first_vert+k];
  o[0]=v->x;o[1]=v->y;o[2]=v->z;o[3]=v->u;o[4]=v->v;*argb=v->argb;}
}

void dc_instance_bounds(const dc_instance_package *pkg,float (*out)[4]) {
 uint32_t g,k,argb;
 for(g=0;g<pkg->proto_count;++g){
  const dc_instance_proto *p=&pkg->protos[g];float v[5],lo[3],hi[3],c[3],r2=0;
  dc_instance_vertex_get(pkg,g,0,v,&argb);memcpy(lo,v,sizeof lo);memcpy(hi,v,sizeof hi);
  for(k=1;k<p->verts;++k){unsigned a;dc_instance_vertex_get(pkg,g,k,v,&argb);
   for(a=0;a<3;++a){if(v[a]<lo[a])lo[a]=v[a];if(v[a]>hi[a])hi[a]=v[a];}}
  for(k=0;k<3;++k)c[k]=.5f*(lo[k]+hi[k]);
  for(k=0;k<p->verts;++k){float dx,dy,dz,d;dc_instance_vertex_get(pkg,g,k,v,&argb);
   dx=v[0]-c[0];dy=v[1]-c[1];dz=v[2]-c[2];d=dx*dx+dy*dy+dz*dz;if(d>r2)r2=d;}
  out[g][0]=c[0];out[g][1]=c[1];out[g][2]=c[2];out[g][3]=sqrtf(r2)*1.0001f+1e-4f;
 }
}

/* A sphere (view space, view units) wholly behind the near plane or outside one
 * of the planes through the eye and the viewport edges of x=320+390x/z,
 * y=260-390y/z on 640x480. */
int dc_instance_sphere_outside(const float c[3],float r) {
 if(c[2]+r<DC_SCENE_NEAR)return 1;
 if(390.f*c[0]-320.f*c[2]>r*504.48f)return 1;   /* right: |(390,0,-320)| */
 if(-390.f*c[0]-320.f*c[2]>r*504.48f)return 1;  /* left */
 if(390.f*c[1]-260.f*c[2]>r*468.72f)return 1;   /* top: |(390,-260)| */
 if(-390.f*c[1]-220.f*c[2]>r*447.77f)return 1;  /* bottom: |(390,220)| */
 return 0;
}

uint32_t dc_instance_run(const dc_instance_package *pkg,const dc_instance *in,float d2,unsigned *lod,unsigned *count) {
 const dc_instance_lod *l;unsigned n=0,k;
 if(!pkg->lods){*lod=0;*count=1;return in->proto;}
 l=&pkg->lods[in->proto];
 for(k=0;k<3;++k){float p=l->plane[k]*l->plane[k];if(d2>p)++n;}
 while(l->geometry[n]==0xffffu)--n;
 *lod=n;*count=1u+l->count[n];return l->geometry[n];
}
uint32_t dc_instance_geometry(const dc_instance_package *pkg,const dc_instance *in,float d2,unsigned *lod) {
 unsigned count;return dc_instance_run(pkg,in,d2,lod,&count);
}

void dc_instance_view(const dc_instance_camera *c,float b[10]) {
 /* the last answer, kept by the angles' and distance's bits (AI-assisted):
  * the passes ask for the frame's one camera several times, four libm
  * calls each */
 static uint32_t last[3]={0xffffffffu,0xffffffffu,0xffffffffu};static float kept[10];
 uint32_t now[3];unsigned i;
 __builtin_memcpy(&now[0],&c->yaw,4);__builtin_memcpy(&now[1],&c->pitch,4);__builtin_memcpy(&now[2],&c->distance,4);
 if(now[0]!=last[0]||now[1]!=last[1]||now[2]!=last[2]){
  const float s=0.25f;/* DC_RENDER_WORLD_SCALE */
  float cy=cosf(c->yaw),sy=sinf(c->yaw),cp=cosf(c->pitch),sp=sinf(c->pitch);
  kept[0]=cy*s;kept[1]=0;kept[2]=sy*s;
  kept[3]=sp*sy*s;kept[4]=cp*s;kept[5]=-sp*cy*s;
  kept[6]=-cp*sy*s;kept[7]=sp*s;kept[8]=cp*cy*s;kept[9]=c->distance*s;
  last[0]=now[0];last[1]=now[1];last[2]=now[2];
 }
 for(i=0;i<10;++i)b[i]=kept[i];
}
void dc_instance_to_view(const float b[10],const dc_instance_camera *c,const float w[3],float v[3]) {
 float x=w[0]-c->tx,y=w[1]-c->ty,z=w[2]-c->tz;
 v[0]=b[0]*x+b[1]*y+b[2]*z;v[1]=b[3]*x+b[4]*y+b[5]*z;v[2]=b[6]*x+b[7]*y+b[8]*z+b[9];
}

#ifdef _arch_dreamcast
/* Vertices and headers go straight to the TA through the store queues (KOS
 * direct rendering): each is written once, at its queue address, and flushed.
 * A buffer of 96 vertices handed to pvr_prim wrote every vertex twice; the
 * copy and pvr_prim's locking were a tenth of the level's draw. The caller
 * has a list open (pvr_list_begin), which holds the queues. */
static inline void header_out(pvr_dr_state_t *state,const void *header) {
 uint32_t *out=(uint32_t *)(void *)pvr_dr_target(*state);const uint32_t *in=header;unsigned i;
 for(i=0;i<8;++i)out[i]=in[i];
 pvr_dr_commit(out);
}
static pvr_poly_hdr_t colour_hdr __attribute__((aligned(32)));
/* The instance matrix and the camera as one 4x4 for XMTRX (column-major,
 * matrix_t[column][row]): view = B (M p + t - target) + (0, 0, distance), with
 * the translation taken relative to the target before the rotation. */
static void compose(const float b[10],const dc_instance_camera *cam,const float *m,matrix_t out) {
 const float t[3]={m[9]-cam->tx,m[10]-cam->ty,m[11]-cam->tz};unsigned c,r;
 for(c=0;c<3;++c)for(r=0;r<3;++r)out[c][r]=b[3*r]*m[3*c]+b[3*r+1]*m[3*c+1]+b[3*r+2]*m[3*c+2];
 for(r=0;r<3;++r)out[3][r]=b[3*r]*t[0]+b[3*r+1]*t[1]+b[3*r+2]*t[2];
 out[3][2]+=b[9];
 out[0][3]=out[1][3]=out[2][3]=0;out[3][3]=1;
}
/* A geometry's vertices are shared by its triangles. One viewport test, one
 * perspective divide and one colour per vertex serve every triangle whose three
 * corners are in front of the near plane and within the guard band. Inside the
 * viewport the arithmetic is the per-triangle path's, so those vertices are
 * the same; a triangle that crosses a screen edge goes to the PVR whole, which
 * clips it to the screen, instead of through the binary64 clipper. Triangles
 * that cross the near plane or leave the guard band, and geometries larger
 * than the cache, take the clipper path. */
#define VERTEX_CACHE 1024u
/* Laid out as a pvr_vertex_t (flags, x, y, z, u, v, argb, oargb) with inside
 * and out in the flags and oargb words, so a vertex goes to the store queue as
 * word copies (emit_cached) instead of a float load and store per field. */
struct vertex_cache {uint32_t inside;union {struct {float px,py,inv,u,v;};uint32_t w[5];};uint32_t argb,out;};
static struct vertex_cache vertex_cache[VERTEX_CACHE] __attribute__((aligned(32)));
/* An inside entry written whole, last word first (AI-assisted): on the SH-4,
 * eight pre-decrement stores from one pointer, where GCC builds each field's
 * address with a move and an add (fmov has no displacement form). */
static inline __attribute__((always_inline)) void cache_put(struct vertex_cache *c,float px,float py,float inv,float u,float v,uint32_t argb){
#if defined(__SH4__)||defined(__SH4_SINGLE__)||defined(__SH4_SINGLE_ONLY__)
 uint32_t *e=(uint32_t *)(c+1);
 __asm__ volatile("mov.l %2,@-%0\n\tmov.l %3,@-%0\n\tfmov.s %4,@-%0\n\tfmov.s %5,@-%0\n\t"
                  "fmov.s %6,@-%0\n\tfmov.s %7,@-%0\n\tfmov.s %8,@-%0\n\tmov.l %9,@-%0"
  :"+&r"(e),"=m"(*c)
  :"r"(0u),"r"(argb),"f"(v),"f"(u),"f"(inv),"f"(py),"f"(px),"r"((uint32_t)PVR_CMD_VERTEX));
#else
 c->out=0;c->argb=argb;c->v=v;c->u=u;c->inv=inv;c->py=py;c->px=px;c->inside=PVR_CMD_VERTEX;
#endif
}
/* Each cached vertex's planes clearly outside (bits 0-4) or, inside the guard
 * band, bit 5: the triangle loop ANDs three bytes instead of reading two words
 * from each of three entries (AI-assisted). The same tests as the entries'. */
enum {VFLAG_INSIDE=32u};
static uint8_t vertex_flag[VERTEX_CACHE];
static inline void emit_cached(pvr_dr_state_t *state,const struct vertex_cache *c,uint32_t flags){
 uint32_t *d=(uint32_t *)(void *)pvr_dr_target(*state);
 d[0]=flags;d[1]=c->w[0];d[2]=c->w[1];d[3]=c->w[2];d[4]=c->w[3];d[5]=c->w[4];d[6]=c->argb;d[7]=0;
 pvr_dr_commit(d);
}
/* A triangle of cached vertices (AI-assisted). An inside entry holds
 * PVR_CMD_VERTEX in its first word and 0 in its last, so it is the whole
 * pvr_vertex_t: with FPSCR.SZ=1 (fschg) four 64-bit moves read it and four
 * write it to the store queue, half the moves of word copies. The third
 * vertex's first word is then made PVR_CMD_VERTEX_EOL. Its target is the
 * first's half again, as three pvr_dr_target calls give. */
static inline void emit_triangle(pvr_dr_state_t *state,const struct vertex_cache *c0,
                                 const struct vertex_cache *c1,const struct vertex_cache *c2){
#if defined(__sh__) && defined(__SH_FPU_DOUBLE__)
 char *d0=(char *)(void *)pvr_dr_target(*state),*d1=(char *)(void *)pvr_dr_target(*state);
 char *e0=d0+32,*e1=d1+32,*e2;
 (void)pvr_dr_target(*state);e2=d0+32;
 __asm__ volatile(
  "fschg\n\t"
  "fmov @%0+,dr0\n\tfmov @%0+,dr2\n\tfmov @%0+,dr4\n\tfmov @%0,dr6\n\t"
  "fmov dr6,@-%3\n\tfmov dr4,@-%3\n\tfmov dr2,@-%3\n\tfmov dr0,@-%3\n\tpref @%3\n\t"
  "fmov @%1+,dr0\n\tfmov @%1+,dr2\n\tfmov @%1+,dr4\n\tfmov @%1,dr6\n\t"
  "fmov dr6,@-%4\n\tfmov dr4,@-%4\n\tfmov dr2,@-%4\n\tfmov dr0,@-%4\n\tpref @%4\n\t"
  "fmov @%2+,dr0\n\tfmov @%2+,dr2\n\tfmov @%2+,dr4\n\tfmov @%2,dr6\n\t"
  "fmov dr6,@-%5\n\tfmov dr4,@-%5\n\tfmov dr2,@-%5\n\tfmov dr0,@-%5\n\t"
  "mov.l %6,@%5\n\tpref @%5\n\t"
  "fschg"
  :"+r"(c0),"+r"(c1),"+r"(c2),"+r"(e0),"+r"(e1),"+r"(e2)
  :"r"((uint32_t)PVR_CMD_VERTEX_EOL)
  :"fr0","fr1","fr2","fr3","fr4","fr5","fr6","fr7","memory");
#else
 emit_cached(state,c0,PVR_CMD_VERTEX);emit_cached(state,c1,PVR_CMD_VERTEX);emit_cached(state,c2,PVR_CMD_VERTEX_EOL);
#endif
}
/* Every triangle of a geometry whose vertices are all in the cache and inside
 * (AI-assisted): emit_triangle's moves in one loop, with FPSCR.SZ set once
 * around it (KOS saves and sets FPSCR at every interrupt), the entry's address
 * from its index in two instructions, and one store-queue address that only
 * goes up. Bit 5 still picks the queue and the bits above it stay in the TA's
 * 8 MB of address: a batch is at most 32768 triangles, 6 MB. */
static inline __attribute__((always_inline)) void emit_triangles(pvr_dr_state_t *state,const uint16_t *ix,uint32_t left){
#if defined(__sh__) && defined(__SH_FPU_DOUBLE__)
 while(left){uint32_t n=left<32768u?left:32768u,a,b,c;char *e=(char *)(void *)pvr_dr_target(*state)+32;
  left-=n;
  *state^=(3u*n-1u)<<5&32u;  /* as 3n targets leave it */
  __asm__ volatile(
   "fschg\n"
   "1:\n\t"
   "mov.w @%[ix]+,%[a]\n\tmov.w @%[ix]+,%[b]\n\t"
   "shld %[s],%[a]\n\tmov.w @%[ix]+,%[c]\n\t"
   "shld %[s],%[b]\n\tadd %[v],%[a]\n\t"
   "shld %[s],%[c]\n\tadd %[v],%[b]\n\t"
   "fmov @%[a]+,dr0\n\tadd %[v],%[c]\n\t"
   "fmov @%[a]+,dr2\n\tfmov @%[a]+,dr4\n\tfmov @%[a],dr6\n\t"
   "fmov dr6,@-%[e]\n\tfmov dr4,@-%[e]\n\tfmov dr2,@-%[e]\n\tfmov dr0,@-%[e]\n\tpref @%[e]\n\tadd #64,%[e]\n\t"
   "fmov @%[b]+,dr0\n\tfmov @%[b]+,dr2\n\tfmov @%[b]+,dr4\n\tfmov @%[b],dr6\n\t"
   "fmov dr6,@-%[e]\n\tfmov dr4,@-%[e]\n\tfmov dr2,@-%[e]\n\tfmov dr0,@-%[e]\n\tpref @%[e]\n\tadd #64,%[e]\n\t"
   "fmov @%[c]+,dr0\n\tfmov @%[c]+,dr2\n\tfmov @%[c]+,dr4\n\tfmov @%[c],dr6\n\t"
   "fmov dr6,@-%[e]\n\tfmov dr4,@-%[e]\n\tfmov dr2,@-%[e]\n\tfmov dr0,@-%[e]\n\t"
   "mov.l %[eol],@%[e]\n\tdt %[n]\n\tpref @%[e]\n\t"
   "bf.s 1b\n\tadd #64,%[e]\n\t"
   "fschg"
   :[ix]"+r"(ix),[n]"+r"(n),[e]"+r"(e),[a]"=&r"(a),[b]"=&r"(b),[c]"=&r"(c)
   :[s]"r"(5),[v]"r"(vertex_cache),[eol]"r"((uint32_t)PVR_CMD_VERTEX_EOL)
   :"fr0","fr1","fr2","fr3","fr4","fr5","fr6","fr7","t","memory");}
#else
 for(;left;--left,ix+=3)emit_triangle(state,&vertex_cache[ix[0]],&vertex_cache[ix[1]],&vertex_cache[ix[2]]);
#endif
}
/* inside: in front of the near plane and within the guard band around the
 * viewport (the PVR clips those triangles to the screen itself). */
/* The planes a vertex is clearly outside of, by dc_render_clip_viewport's own
 * single-precision test (render_frustum.c outside()): three corners outside one
 * plane are a triangle the clipper returns empty. A vertex the clipper would
 * refuse as out of range, or would decide in binary64, reports no plane. */
static inline __attribute__((always_inline)) uint32_t clearly_outside(float x,float y,float z) {
 uint32_t mask=z<DC_SCENE_NEAR;unsigned plane;
 if(!dc_float_within(x,4000000.f)||!dc_float_within(y,4000000.f)||!dc_float_within(z,4000000.f))return 0;
 for(plane=1;plane<5;++plane){float a,b2;
  switch(plane){
  case 1:a=390.f*x;b2=320.f*z;break;
  case 2:a=-390.f*x;b2=320.f*z;break;
  case 3:a=-390.f*y;b2=260.f*z;break;
  default:a=390.f*y;b2=220.f*z;break;
  }
  if(a+b2< -((__builtin_fabsf(a)+__builtin_fabsf(b2))*(4.f*1.1920928955078125e-7f)))mask|=1u<<plane;
 }
 return mask;
}
/* Geometries drawn by the wholly-inside path, checked, and checked ones with a
 * vertex the original test puts outside the guard band (AI-assisted). */
volatile uint32_t dc_instance_whole[3];
/* Every LOD-0 geometry's bounding sphere, carried by the instance's matrix,
 * wholly past sized_distance horizontally (AI-assisted). The radius takes the
 * largest row length, which bounds the matrix's stretch along any axis only
 * for rows that are orthogonal, so it is padded to the Frobenius norm. */
static int beyond(const dc_instance_package *pkg,const dc_instance *in,const dc_instance_camera *cam){
 const float *m=in->m,lim=cam->sized_distance;uint32_t g,first,n;
 const float scale=__builtin_sqrtf(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]+m[3]*m[3]+m[4]*m[4]+m[5]*m[5]+m[6]*m[6]+m[7]*m[7]+m[8]*m[8]);
 if(pkg->lods){const dc_instance_lod *l=&pkg->lods[in->proto];first=l->geometry[0];n=1u+l->count[0];}
 else{first=in->proto;n=1;}
 for(g=first;g<first+n;++g){const float *s=pkg->bounds[g];
  const float wx=s[0]*m[0]+s[1]*m[3]+s[2]*m[6]+m[9]-cam->tx,wz=s[0]*m[2]+s[1]*m[5]+s[2]*m[8]+m[11]-cam->tz;
  const float reach=lim+s[3]*scale;
  if(wx*wx+wz*wz<=reach*reach)return 0;}
 return 1;
}
static int draw(const dc_instance_package *pkg,const dc_instance_camera *cam,float (*view)[3],dc_instance_stats *st,
                int list,const dc_instance_material *materials,uint32_t material_count) {
 float b[10];uint32_t i;const void *current=NULL;pvr_poly_cxt_t cxt;int counting=list==PVR_LIST_OP_POLY;
 pvr_dr_state_t dr;  /* a local: the store-queue toggle stays in a register */
 if(!pkg||!cam||!view||!st||!(cam->distance>=0)||!(cam->draw_distance>0))return 0;
 dc_instance_view(cam,b);
 pvr_dr_init(&dr);
 pvr_poly_cxt_col(&cxt,PVR_LIST_OP_POLY);cxt.gen.culling=PVR_CULLING_NONE;pvr_poly_compile(&colour_hdr,&cxt);
 for(i=0;i<pkg->instance_count;++i){
  const dc_instance *in=&pkg->instances[i];
  const dc_instance_palette *lighting=palette_package==pkg?palette_active:NULL;
  const unsigned char *table=NULL;
  const float *m=in->m;float dx=m[9]-cam->tx,dz=m[11]-cam->tz,dx2=dx*dx,dz2=dz*dz,d2=dx2+dz2;
  uint32_t first,g;unsigned lod,count;int composed=0;
  if(counting)++st->instances;
  if(d2>cam->draw_distance*cam->draw_distance)continue;
  if(cam->sized_distance>0 && pkg->bounds && d2>cam->sized_distance*cam->sized_distance && beyond(pkg,in,cam))continue;
  if(lighting)table=lighting->tables?lighting->tables[i]:lighting->data+rd32(lighting->data+lighting->resident+4*i);
  first=dc_instance_run(pkg,in,cam->lod_bias>1.f?d2*cam->lod_bias*cam->lod_bias:d2,&lod,&count);
  if(counting){++st->drawn_instances;++st->lod_instances[lod];}
  static matrix_t mv __attribute__((aligned(32)));
  for(g=first;g<first+count;++g){
   const dc_instance_proto *p=&pkg->protos[g];const void *header=NULL;uint32_t k,all_out;int textured=0,single=0,cached,whole=0;
   if(materials&&p->material<material_count&&materials[p->material].header){
    if(materials[p->material].list!=(uint32_t)list)continue;
    header=materials[p->material].header;textured=1;single=materials[p->material].single_sided!=0;
   }else{
    if(list!=PVR_LIST_OP_POLY)continue;
    header=&colour_hdr;
   }
   if(pkg->bounds){const float *s=pkg->bounds[g];float w[3],c[3],r0,r1,r2;
    w[0]=s[0]*m[0]+s[1]*m[3]+s[2]*m[6]+m[9];w[1]=s[0]*m[1]+s[1]*m[4]+s[2]*m[7]+m[10];w[2]=s[0]*m[2]+s[1]*m[5]+s[2]*m[8]+m[11];
    /* dc_instance_to_view's arithmetic, inline (AI-assisted): a call per geometry */
    {const float x=w[0]-cam->tx,y=w[1]-cam->ty,z=w[2]-cam->tz;
     c[0]=b[0]*x+b[1]*y+b[2]*z;c[1]=b[3]*x+b[4]*y+b[5]*z;c[2]=b[6]*x+b[7]*y+b[8]*z+b[9];}
    r0=m[0]*m[0]+m[1]*m[1]+m[2]*m[2];r1=m[3]*m[3]+m[4]*m[4]+m[5]*m[5];r2=m[6]*m[6]+m[7]*m[7]+m[8]*m[8];
    /* Wholly inside (AI-assisted): a sphere past the near plane and inside
     * the guard band's four planes, each by its normalised distance, has
     * every vertex inside, so the per-vertex and per-triangle tests are
     * skipped (whole_fast below). The radius takes the matrix's Frobenius
     * norm, which bounds any stretch including shear, with 1% and 0.01 to
     * spare for rounding. Guard band: px in [-1024,1664], py in [-1024,1504]. */
    {const float R=s[3]*__builtin_sqrtf(r0+r1+r2)*0.25f*1.01f+0.01f;
     whole=c[2]-R>=DC_SCENE_NEAR+0.01f&&c[2]+R<1e6f&&390.f*c[0]+1344.f*c[2]>=1399.5f*R&&-390.f*c[0]+1344.f*c[2]>=1399.5f*R
           &&1284.f*c[2]-390.f*c[1]>=1342.f*R&&390.f*c[1]+1244.f*c[2]>=1304.f*R;}
    if(r1>r0){r0=r1;}
    if(r2>r0){r0=r2;}
    if(dc_instance_sphere_outside(c,s[3]*__builtin_sqrtf(r0)*0.25f/* DC_RENDER_WORLD_SCALE */)){st->triangles+=p->indices/3u;++st->sphere_culled;continue;}}
   if(header!=current){header_out(&dr,header);current=header;}
   /* the instance's matrix only once a geometry of it is drawn in this list */
   if(!composed){compose(b,cam,m,mv);if(!pkg->quant)mat_load(&mv);composed=1;}
   /* every vertex through XMTRX: one ftrv each. DCI3 folds the geometry's
    * centre and scale into the matrix, leaving the 16-bit steps to convert. */
   if(pkg->quant){static matrix_t mq __attribute__((aligned(32)));const float *q=pkg->quant[g];unsigned c,r;
    for(c=0;c<3;++c)for(r=0;r<4;++r)mq[c][r]=mv[c][r]*q[3];
    for(r=0;r<4;++r)mq[3][r]=mv[0][r]*q[0]+mv[1][r]*q[1]+mv[2][r]*q[2]+mv[3][r];
    if(whole&&p->verts<=VERTEX_CACHE){
     /* the viewport folded in (AI-assisted): px = 320+390x/z = (390x+320z)/z
      * and py = 260-390y/z alike, so a vertex is its ftrv, 1/z and two products */
     for(c=0;c<4;++c){mq[c][0]=390.f*mq[c][0]+320.f*mq[c][2];mq[c][1]=260.f*mq[c][2]-390.f*mq[c][1];}
     mat_load(&mq);
     /* every vertex inside: the cached path's entries without its tests, and
      * every triangle as its all-inside case (AI-assisted) */
     const dc_instance_cvertex *const cs=pkg->cverts+p->first_vert;const uint32_t nv=p->verts;
     const uint16_t *const tri=pkg->indices+p->first_index;const uint32_t ni=p->indices;
     uint32_t culled=0,submitted=0,back_faces=0;
     if(dc_instance_whole[1]<256u){uint32_t bad=0;  /* the first 256 checked with the original test */
      ++dc_instance_whole[1];
      for(k=0;k<nv;++k){float x=cs[k].x,y=cs[k].y,z=cs[k].z;int inside=0;
       mat_trans_single3_nodiv(x,y,z);
       if(!(z<DC_SCENE_NEAR)&&z<4e6f){const float inv=1.f/z,px=x*inv,py=y*inv;
        inside=!(px< -1024.f)&&!(px>1664.f)&&!(py< -1024.f)&&!(py>1504.f);}
       bad|=!inside;}
      dc_instance_whole[2]+=bad;}
     ++dc_instance_whole[0];
     if(textured&&!lighting){  /* the common case in a loop of its own */
      const dc_instance_cvertex *s=cs;struct vertex_cache *c=vertex_cache;
      for(k=nv;k;--k,++s,++c){float x=s->x,y=s->y,z=s->z,inv;
       mat_trans_single3_nodiv(x,y,z);inv=1.f/z;
       {const float u=s->u*(1.f/2048.f),v=s->v*(1.f/2048.f);const uint32_t argb=s->argb;
        cache_put(c,x*inv,y*inv,inv,u,v,argb);}}
     }else for(k=0;k<nv;++k){struct vertex_cache *c=&vertex_cache[k];const dc_instance_cvertex *s=&cs[k];
      float x=s->x,y=s->y,z=s->z,inv;
      mat_trans_single3_nodiv(x,y,z);inv=1.f/z;
      {const uint32_t argb=lighting?dc_instance_palette_colour(pkg,lighting,table,g,k):s->argb;
       float u=0,v=0;
       if(textured){u=s->u*(1.f/2048.f);v=s->v*(1.f/2048.f);}
       cache_put(c,x*inv,y*inv,inv,u,v,argb);}
     }
     /* the store-queue toggle in a register copy and one loop per sidedness
      * (AI-assisted): dr's address goes to pvr_dr_init, so GCC kept it, and
      * single, on the stack, a load and a store a triangle */
     {pvr_dr_state_t t=dr;const uint16_t *ix=tri;const uint16_t *const end=tri+ni;
      if(single){
       for(;ix<end;ix+=3){const struct vertex_cache *c0=&vertex_cache[ix[0]],*c1=&vertex_cache[ix[1]],*c2=&vertex_cache[ix[2]];
        const float area=(c1->px-c0->px)*(c2->py-c0->py)-(c1->py-c0->py)*(c2->px-c0->px);
        if(area==0){++culled;continue;}
        if(area<0){++culled;++back_faces;continue;}
        emit_triangle(&t,c0,c1,c2);++submitted;
       }
      }else{
       submitted=(ni+2u)/3u;
       emit_triangles(&t,ix,submitted);
      }
      dr=t;}
     st->triangles+=ni/3u;st->culled+=culled;st->submitted+=submitted;st->back_faces+=back_faces;
     continue;
    }
    mat_load(&mq);
    if(p->verts<=VERTEX_CACHE){
     /* the transform and the cache entry in one pass (AI-assisted): the view
      * position stays in registers instead of a store and a reload per vertex
      * between two loops; view still gets it for the clipper path. The same
      * operations as the two loops below. */
     const dc_instance_cvertex *const cs=pkg->cverts+p->first_vert;float (*const dst)[3]=view;const uint32_t nv=p->verts;
     all_out=31u;
     for(k=0;k<nv;++k){struct vertex_cache *c=&vertex_cache[k];const dc_instance_cvertex *s=&cs[k];
      float x=s->x,y=s->y,z=s->z;uint32_t inside=0;float px=0,py=0,inv=0;
      mat_trans_single3_nodiv(x,y,z);dst[k][0]=x;dst[k][1]=y;dst[k][2]=z;
      /* one compare a bound (AI-assisted): !(z<near) is z>=near for any z the
       * second test passes; z<4e6 fails for NaN as z<=4e6 did, and differs
       * from it only at 4e6 itself, which then takes the clipper path */
      if(!(z<DC_SCENE_NEAR)&&z<4e6f){inv=1.f/z;px=320.f+390.f*x*inv;py=260.f-390.f*y*inv;
       inside=!(px< -1024.f)&&!(px>1664.f)&&!(py< -1024.f)&&!(py>1504.f);}  /* px, py finite here: one compare each */
      if(!inside){const uint32_t o=clearly_outside(x,y,z);all_out&=o;vertex_flag[k]=(uint8_t)o;continue;}
      all_out=0;vertex_flag[k]=VFLAG_INSIDE;
      /* the whole entry, last word first (AI-assisted): stores back from the
       * end of the entry instead of an address add before each float store */
      {const uint32_t argb=lighting?dc_instance_palette_colour(pkg,lighting,table,g,k):s->argb;
       float u=0,v=0;
       if(textured){u=s->u*(1.f/2048.f);v=s->v*(1.f/2048.f);}
       cache_put(c,px,py,inv,u,v,argb);}
     }
     cached=1;goto vertices_done;
    }
    {const dc_instance_cvertex *const src=pkg->cverts+p->first_vert;float (*const dst)[3]=view;const uint32_t nv=p->verts;
     for(k=0;k<nv;++k){float x=src[k].x,y=src[k].y,z=src[k].z;
      mat_trans_single3_nodiv(x,y,z);dst[k][0]=x;dst[k][1]=y;dst[k][2]=z;}}
   }else{const dc_instance_vertex *const src=pkg->verts+p->first_vert;float (*const dst)[3]=view;const uint32_t nv=p->verts;
    for(k=0;k<nv;++k){float x=src[k].x,y=src[k].y,z=src[k].z;
     mat_trans_single3_nodiv(x,y,z);dst[k][0]=x;dst[k][1]=y;dst[k][2]=z;}}
   cached=p->verts<=VERTEX_CACHE;all_out=31u;
   if(cached){const float (*const vw)[3]=(const float (*)[3])view;const uint32_t nv=p->verts;
    const dc_instance_cvertex *const cs=pkg->cverts?pkg->cverts+p->first_vert:NULL;
    const dc_instance_vertex *const fs=pkg->cverts?NULL:pkg->verts+p->first_vert;
    for(k=0;k<nv;++k){struct vertex_cache *c=&vertex_cache[k];const float x=vw[k][0],y=vw[k][1],z=vw[k][2];
     uint32_t inside=0;float px=0,py=0,inv=0;
     if(z>=DC_SCENE_NEAR&&z<=4e6f){inv=1.f/z;px=320.f+390.f*x*inv;py=260.f-390.f*y*inv;
      inside=!(px< -1024.f)&&!(px>1664.f)&&!(py< -1024.f)&&!(py>1504.f);}  /* px, py finite here: one compare each */
     c->inside=inside;
     if(!inside){c->out=cs?clearly_outside(x,y,z):0;all_out&=c->out;vertex_flag[k]=(uint8_t)c->out;continue;}
     c->inside=PVR_CMD_VERTEX;c->out=0;all_out=0;vertex_flag[k]=VFLAG_INSIDE;
     c->px=px;c->py=py;c->inv=inv;c->u=0;c->v=0;
     if(cs){const dc_instance_cvertex *s=&cs[k];
      c->argb=lighting?dc_instance_palette_colour(pkg,lighting,table,g,k):s->argb;
      if(textured){c->u=s->u*(1.f/2048.f);c->v=s->v*(1.f/2048.f);}}
     else{const dc_instance_vertex *s=&fs[k];c->argb=s->argb;if(textured){c->u=s->u;c->v=s->v;}}
    }
   }
  vertices_done:
   /* every vertex clearly outside the same plane: no triangle of it is drawn */
   if(cached&&all_out){st->triangles+=p->indices/3u;st->culled+=p->indices/3u;continue;}
   {const uint16_t *const tri=pkg->indices+p->first_index;const uint32_t ni=p->indices;
    uint32_t tris=0,culled=0,submitted=0,back_faces=0;  /* in registers; added to st after the loop */
   for(k=0;k<ni;k+=3){
    const uint16_t *ix=tri+k;dc_clip_vertex input[3],poly[DC_RENDER_CLIP_CAP];
    unsigned j,front=0;int n,fan;float px[DC_RENDER_CLIP_CAP],py[DC_RENDER_CLIP_CAP],pz[DC_RENDER_CLIP_CAP];
    ++tris;
    if(cached){
     const unsigned f=vertex_flag[ix[0]]&vertex_flag[ix[1]]&vertex_flag[ix[2]];
     /* all three inside first (the common case; an inside vertex has no
      * outside bits). Only a single-sided material needs the screen area
      * (AI-assisted): a double-sided triangle of zero area covers no pixel,
      * and the area was a tenth of Robot Cave's instance pass. */
     if(f&VFLAG_INSIDE){
      const struct vertex_cache *c0=&vertex_cache[ix[0]],*c1=&vertex_cache[ix[1]],*c2=&vertex_cache[ix[2]];
      if(single){
       const float area=(c1->px-c0->px)*(c2->py-c0->py)-(c1->py-c0->py)*(c2->px-c0->px);
       if(area==0){++culled;continue;}
       if(area<0){++culled;++back_faces;continue;}
      }
      emit_triangle(&dr,c0,c1,c2);
      ++submitted;
      continue;
     }
     /* wholly outside one plane: the clipper's own early return, without the call */
     if(f&31u){++culled;continue;}
    }
    for(j=0;j<3;++j){const float *v=view[ix[j]];float u=0,w=0;uint32_t argb;
     if(pkg->cverts){const dc_instance_cvertex *s=&pkg->cverts[p->first_vert+ix[j]];argb=lighting?dc_instance_palette_colour(pkg,lighting,table,g,ix[j]):s->argb;
      if(textured){u=s->u*(1.f/2048.f);w=s->v*(1.f/2048.f);}}
     else{const dc_instance_vertex *s=&pkg->verts[p->first_vert+ix[j]];argb=s->argb;if(textured){u=s->u;w=s->v;}}
     front+=v[2]>=DC_SCENE_NEAR;
     input[j]=(dc_clip_vertex){v[0],v[1],v[2],u,w,argb};}
    /* wholly inside the near plane and the viewport, which dc_render_clip_viewport
     * returns unchanged: no clip call. The planes are pulled in by 0.1 pixel so
     * float rounding cannot accept what the clipper's exact test would cut. */
    {int inside=1;
     for(j=0;j<3&&inside;++j){const float x=input[j].x,y=input[j].y,z=input[j].z;
      inside=z>=DC_SCENE_NEAR&&z<=4e6f&&390.f*x<=319.9f*z&&-390.f*x<=319.9f*z&&390.f*y<=259.9f*z&&-390.f*y<=219.9f*z;}
     if(inside){poly[0]=input[0];poly[1]=input[1];poly[2]=input[2];n=3;}
     else n=dc_render_clip_viewport(input,poly);}
    if(n<0){st->triangles+=tris;st->culled+=culled;st->submitted+=submitted;st->back_faces+=back_faces;++st->invalid;return 0;}
    if(n<3){++culled;continue;}
    if(front<3)++st->near_clipped;
    for(j=0;j<(unsigned)n;++j){float inv=1.f/poly[j].z;px[j]=320.f+390.f*poly[j].x*inv;py[j]=260.f-390.f*poly[j].y*inv;pz[j]=inv;}
    for(fan=1;fan<n-1;++fan){
     unsigned ids[3]={0,(unsigned)fan,(unsigned)fan+1};
     {float area=(px[fan]-px[0])*(py[fan+1]-py[0])-(py[fan]-py[0])*(px[fan+1]-px[0]);
      if(area==0){++culled;continue;}
      if(single&&area<0){++culled;++st->back_faces;continue;}}
     for(j=0;j<3;++j){unsigned q=ids[j];pvr_vertex_t *v=pvr_dr_target(dr);
      v->flags=j==2?PVR_CMD_VERTEX_EOL:PVR_CMD_VERTEX;v->x=px[q];v->y=py[q];v->z=pz[q];
      v->u=poly[q].u;v->v=poly[q].v;v->argb=poly[q].argb;v->oargb=0;pvr_dr_commit(v);}
     ++submitted;
    }
   }
   st->triangles+=tris;st->culled+=culled;st->submitted+=submitted;st->back_faces+=back_faces;}
  }
 }
 return 1;
}
int dc_instance_draw(const dc_instance_package *pkg,const dc_instance_camera *cam,float (*view)[3],dc_instance_stats *st) {
 return draw(pkg,cam,view,st,PVR_LIST_OP_POLY,NULL,0);
}
int dc_instance_draw_list(const dc_instance_package *pkg,const dc_instance_camera *cam,float (*view)[3],dc_instance_stats *st,
                          int list,const dc_instance_material *materials,uint32_t material_count) {
 if(!materials||(list!=PVR_LIST_OP_POLY&&list!=PVR_LIST_PT_POLY))return 0;
 return draw(pkg,cam,view,st,list,materials,material_count);
}
#endif
