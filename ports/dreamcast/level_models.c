/* Skinned merc models of the level ELF's processes (AI-assisted), ISC.
 * See level_models.h. GOAL layouts (retail offsets less the 4-byte type word):
 * process-tree brother +12, child +16 ((pointer process-tree) to the self
 * slot); process-drawable node-list +112, draw +116; draw-control status +0,
 * mgeo +12, origin +108; art name +4; string chars +4; cspace-array length +0,
 * data +12, 32-byte cspaces with joint +4 and bone +16; joint number +4,
 * bind-pose +12; bone transform +0. Not compiled with the slab redirect: the
 * models live in the KOS heap and VRAM, beside the renderer's slab. */
#ifdef DC_LEVEL_DRAW
#include "level_models.h"
#include <kos.h>
#include <dc/fmath_base.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
void *sbrk(ptrdiff_t); /* hidden from unistd.h by -std=c99 */
#include <zlib.h>
#include "render_frustum.h"
#include "scene_projection.h"

enum {MAX_MODELS=80,MAX_KEPT=32,MAX_JOINTS=255,MAX_BATCHES=64,MAX_TEXTURES=64,MAX_CSPACES=256,
      MAX_VERTICES=32768,MAX_TEXTURE_BYTES=1024*1024*2,WALK_NODES=1024,WALK_DEPTH=64};
volatile dc_level_model_metrics_t dc_level_model_metrics;

/* same (make_skin_models.py group_order): 1 when the vertex before has the same
 * position, joints and weights, its skinned result copied; 2 when it has the
 * same joints and weights, its matrix still in XMTRX; 0 otherwise */
typedef struct {int16_t x,y,z,u,v;uint8_t joint[3],weight[2],same;uint32_t argb;} dsk_vertex;
typedef struct {uint32_t first,count;uint16_t texture,flags;} dsk_batch;
typedef struct {
 char name[64];uint32_t offset,bytes,crc;
 int state; /* 0 not loaded, 1 loaded, -1 failed */
 uint32_t joints,verts,indices,batch_count,lists; /* lists: bit per list index 0 op, 1 pt, 2 tr */
 float centre[3],scale,radius;
 const float *ibm;const dsk_vertex *v;const uint16_t *ix;const dsk_batch *batches;
 pvr_poly_hdr_t *headers;int *batch_list;
 uint32_t used[8]; /* joints the vertices name */
 int bind_checked;
 int bad_bind; /* its skeleton's bind pose is not the bundle's: never drawn */
 void *geometry;
 int geo_vram; /* geometry is in VRAM (the KOS heap had no room): pvr_mem_free it */
 pvr_ptr_t *tex;uint32_t tex_count;  /* its VRAM textures (allocated when it loads), to give back (dc_level_models_close) */
 uint32_t last_used; /* the model pass frame it was last within the draw distance */
 uint32_t geometry_bytes;
} model;
/* mult: the draw control's color-mult (r, g, b, a), 256 for 1.0; tinted when it is not all ones. */
/* hud: drawn by dma-add-process-drawable-hud (a HUD or progress menu icon),
 * its joints through hud_view instead of the world camera */
typedef struct {uint32_t proc;unsigned model;int target,drawn;uint16_t mult[4];int tinted,hud;} kept;

static FILE *bundle;
static model models[MAX_MODELS];
/* Jak's and Daxter's models are in every level's bundle: their geometry
 * blocks (127 and 64 KB of KOS heap) are kept across a level change and reused
 * when the next level's bundle loads them, so they never need a run the next
 * level's models have already split. Their textures are freed with the rest
 * (VRAM holds the next level's). */
#define SIDEKICK_MODEL "sidekick-lod0"
static const char *const kept_names[2]={"eichar-lod0",SIDEKICK_MODEL};
static void *kept_geometry[2];static uint32_t kept_bytes[2];
static int kept_slot(const char *name){return !strcmp(name,kept_names[0])?0:!strcmp(name,kept_names[1])?1:-1;}
static unsigned model_count;
static kept frame_kept[MAX_KEPT];
static unsigned kept_count;
/* Per vertex of the model being drawn: the screen position (x, y, 1/z) when the
 * vertex is in front of the near plane and within the guard band, else the
 * view position; and flags. One skin, one viewport test and one divide per
 * vertex serve every triangle that uses it (as instance_pass.c). */
enum {VERTEX_GUARD=0x80,VERTEX_DONE=0x40};  /* else the low five bits are the planes it is clearly outside */
static float (*scratch)[3];
static uint8_t *vertex_flags;
static uint32_t scratch_verts;
/* The kept model whose joints V and scratch now hold (NULL: none). A vertex
 * is skinned the first time a triangle of the list being drawn uses it
 * (VERTEX_DONE), so a model in two lists skins each list's own vertices. */
static const kept *skinned;
static uint32_t frame_triangles;
static int frame_jak,frame_actor,frame_daxter;
static pvr_poly_hdr_t colour[3] __attribute__((aligned(32)));
/* As XMTRX loads them, a column a row and the fourth of each always 0: a raw
 * vertex times V[n] is (320 z + 390 x, 260 z - 390 y, z) of its view position,
 * its screen position times z (AI-assisted). */
static float V[MAX_JOINTS+1][4][4] __attribute__((aligned(32)));
static int skinned_inside;  /* every vertex of the skinned model is inside the guard band */
static uint32_t have[8];

/* Free KOS heap: the malloc arena's free chunks and what sbrk can still give.
 * mm_sbrk stops THD_KERNEL_STACK_SIZE (64 KiB) below the top of RAM
 * (0x8d000000, or 0x8e000000 with 32 MiB), so that much is never the heap's. */
static uint32_t heap_free(void){
 struct mallinfo mi=mallinfo();uintptr_t top=(uintptr_t)sbrk(0),limit=_arch_mem_top-THD_KERNEL_STACK_SIZE;
 return (uint32_t)mi.fordblks+(top<limit?(uint32_t)(limit-top):0u);
}
/* The KOS heap over a run: its low water at each drawn frame's end, and at
 * each level's renderer setup its free bytes and the largest block a malloc
 * there can get (found by halving, at loads only).
 * --dump dc_level_heap_watch 608 */
enum {HEAP_LOADS=24};
volatile struct {
 uint32_t low_free,low_frame,samples,loads,now,pad[3];  /* now: the last sample */
 struct {uint32_t free,largest,frame;char directory[12];} load[HEAP_LOADS];
} dc_level_heap_watch={.low_free=0xffffffffu};
static uint32_t largest_block(uint32_t below){
 uint32_t lo=0,hi=below;
 while(hi-lo>1024u){uint32_t mid=lo+(hi-lo)/2u;void *p=memalign(32,mid);if(p){free(p);lo=mid;}else hi=mid;}
 return lo;
}
void dc_level_heap_sample(uint32_t frame){
 uint32_t f=heap_free();++dc_level_heap_watch.samples;dc_level_heap_watch.now=f;
 if(f<dc_level_heap_watch.low_free){dc_level_heap_watch.low_free=f;dc_level_heap_watch.low_frame=frame;}
}
void dc_level_heap_mark_load(const char *directory,uint32_t frame){
 uint32_t n=dc_level_heap_watch.loads++,f=heap_free();unsigned i;
 dc_level_heap_sample(frame);
 if(n>=HEAP_LOADS)return;
 dc_level_heap_watch.load[n].free=f;dc_level_heap_watch.load[n].largest=largest_block(f+1024u);
 dc_level_heap_watch.load[n].frame=frame;
 for(i=0;i<11u && directory[i];++i)dc_level_heap_watch.load[n].directory[i]=directory[i];
 dc_level_heap_watch.load[n].directory[i]=0;
}
static int list_index(int list){return list==PVR_LIST_OP_POLY?0:list==PVR_LIST_PT_POLY?1:list==PVR_LIST_TR_POLY?2:-1;}
static int read_exact(void *to,uint32_t bytes,uint32_t *crc){
 if(fread(to,1,bytes,bundle)!=bytes)return 0;
 *crc=crc32(*crc,to,bytes);return 1;
}

int dc_level_models_open(const char *path){
 unsigned char head[16];uint32_t count,i,version,name_bytes;
 static const int lists[3]={PVR_LIST_OP_POLY,PVR_LIST_PT_POLY,PVR_LIST_TR_POLY};
 dc_level_model_metrics.heap_free_before=heap_free();
 if(!(bundle=fopen(path,"rb")))return 0;
 if(fread(head,1,16,bundle)!=16 || memcmp(head,"DSKB",4))return 0;
 memcpy(&count,head+8,4);
 /* version 1: 32-byte names; version 2: 64 (make_skin_models.py) */
 memcpy(&version,head+4,4);if(!count || count>MAX_MODELS || (version!=1u && version!=2u))return 0;
 name_bytes=version==1u?32u:64u;
 for(i=0;i<count;++i){
  unsigned char e[80];
  if(fread(e,1,name_bytes+16u,bundle)!=name_bytes+16u)return 0;
  memset(&models[i],0,sizeof models[i]);
  memcpy(models[i].name,e,name_bytes);models[i].name[name_bytes-1u]=0;
  memcpy(&models[i].offset,e+name_bytes,4);memcpy(&models[i].bytes,e+name_bytes+4u,4);memcpy(&models[i].crc,e+name_bytes+8u,4);
  if(models[i].offset<16u+(name_bytes+16u)*count || models[i].bytes<48u)return 0;
 }
 model_count=count;
 for(i=0;i<3;++i){
  pvr_poly_cxt_t cxt;pvr_poly_cxt_col(&cxt,lists[i]);
  cxt.gen.culling=PVR_CULLING_NONE;cxt.gen.shading=PVR_SHADE_GOURAUD;cxt.depth.comparison=PVR_DEPTHCMP_GEQUAL;
  cxt.depth.write=lists[i]==PVR_LIST_TR_POLY?PVR_DEPTHWRITE_DISABLE:PVR_DEPTHWRITE_ENABLE;
  pvr_poly_compile(&colour[i],&cxt);
 }
 return 1;
}

/* A texture's staging buffer: a fixed 32 KB block for every texture up to
 * 128x128 (nearly all), the KOS heap only for larger ones. On Sentinel Beach the
 * KOS heap had 110 KB left in pieces too small for 32 KB; taking it from the
 * renderer slab instead starved Sandover's slab (998 KB of 1 MB) and the model
 * pass drew garbage. */
enum {STAGING_BYTES=128u*128u*2u};
static unsigned char staging[STAGING_BYTES] __attribute__((aligned(32)));
static void *staging_take(uint32_t bytes,int *fixed){
 if(bytes<=STAGING_BYTES){*fixed=1;return staging;}
 *fixed=0;return malloc(bytes);
}
static void staging_give(void *p,int fixed){if(!fixed)free(p);}
/* A model's geometry block back to where it came from. */
static void free_geometry(model *m){
 if(m->geo_vram)pvr_mem_free(m->geometry);else free(m->geometry);
 m->geometry=NULL;m->geo_vram=0;
}
static int pow2(uint32_t v){return v>=8u && v<=1024u && !(v&(v-1u));}
/* Reads and validates one model; textures go to VRAM one at a time. */
/* The line of the last model load that failed. */
volatile uint32_t dc_level_model_fail_line;
/* The name of the last model whose load failed. --dump dc_level_model_fail_name 64 */
/* 96 KiB of real heap: heap_free() once counted the 64 KiB kernel stack, and the
 * floor was 160 KiB of that figure. */
enum {MODEL_HEAP_FLOOR=96u*1024u};
volatile uint32_t dc_level_model_floor_refusals;  /* loads refused to keep the KOS heap floor */
volatile char dc_level_model_fail_name[64];
volatile uint32_t dc_level_model_bad_binds;  /* models refused for a bind pose far from the bundle's */
/* The model whose triangle the clipper refused (non-finite or out of range). --dump dc_level_model_invalid_name 64 */
volatile char dc_level_model_invalid_name[64];volatile uint32_t dc_level_model_invalid_at[3];
volatile uint32_t dc_level_model_fail_vram;  /* VRAM free when it failed */
volatile uint32_t dc_level_model_fail_heap;  /* KOS heap free (all runs) when it failed */
#define FAIL do{dc_level_model_fail_line=__LINE__;goto fail;}while(0)
static int load(model *m){
 uint32_t head[12],crc=0,geometry,rest,i,texture_count,texture_bytes;
 unsigned char *g=NULL,*pixels=NULL;int pixels_slab=0,ks=-1,vram=0;pvr_ptr_t slots[MAX_TEXTURES];uint32_t sizes[MAX_TEXTURES][4];
 if(fseek(bundle,(long)m->offset,SEEK_SET) || !read_exact(head,48,&crc) || memcmp(head,"DSK1",4) || head[1]!=1u)FAIL;
 m->joints=head[2];m->verts=head[3];m->indices=head[4];m->batch_count=head[5];texture_count=head[6];texture_bytes=head[7];
 memcpy(m->centre,&head[8],12);memcpy(&m->scale,&head[11],4);
 if(m->joints<3u || m->joints>MAX_JOINTS || !m->verts || m->verts>MAX_VERTICES || !m->indices || m->indices%3u ||
    m->indices>196608u || !m->batch_count || m->batch_count>MAX_BATCHES || texture_count>MAX_TEXTURES ||
    texture_bytes>MAX_TEXTURE_BYTES || !(m->scale>0) || !isfinite(m->scale))FAIL;
 for(i=0;i<3;++i)if(!isfinite(m->centre[i]))FAIL;
 geometry=m->joints*48u+m->verts*20u+((m->indices*2u+3u)&~3u)+m->batch_count*12u;
 if(48u+geometry>m->bytes)FAIL;
 /* Room for the rest of the system: models only load while the KOS heap keeps
  * MODEL_HEAP_FLOOR free (the disc, STR and sound threads allocate from it).
  * Loading every model Sandover shows emptied it and corrupted the run. */
 /* When the heap has no room, or no block that size (Citadel's cutscene shows
  * four sages of 90 to 112 KB beside Jak and Daxter), the geometry goes to
  * VRAM: the CPU reads it uncached when skinning, slower but drawn. */
 ks=kept_slot(m->name);
 if(ks>=0 && kept_geometry[ks] && kept_bytes[ks]>=geometry){g=kept_geometry[ks];kept_geometry[ks]=NULL;}
 else if(heap_free()<geometry+MODEL_HEAP_FLOOR || !(g=malloc(geometry))){
  if(!(g=pvr_mem_malloc(geometry))){dc_level_model_floor_refusals++;return 0;}  /* deferred, not failed: state stays 0 */
  vram=1;++dc_level_model_metrics.vram_geometry;
 }
 if(!vram){if(!read_exact(g,geometry,&crc))FAIL;}
 else{uint32_t at=0;  /* VRAM takes no byte stores: read through the staging buffer, store words */
  while(at<geometry){uint32_t n=geometry-at<STAGING_BYTES?geometry-at:STAGING_BYTES,k;
   if(!read_exact(staging,n,&crc))FAIL;
   for(k=0;k<n;k+=4u){uint32_t w;memcpy(&w,staging+k,4);*(volatile uint32_t *)(void *)(g+at+k)=w;}
   at+=n;}}
 m->geometry_bytes=geometry;
 m->ibm=(const float *)(void *)g;m->v=(const dsk_vertex *)(void *)(g+m->joints*48u);
 m->ix=(const uint16_t *)(void *)(g+m->joints*48u+m->verts*20u);
 m->batches=(const dsk_batch *)(void *)(g+m->joints*48u+m->verts*20u+((m->indices*2u+3u)&~3u));
 for(i=0;i<m->joints*12u;++i)if(!isfinite(m->ibm[i]))FAIL;
 for(i=0;i<m->verts;++i){const dsk_vertex *v=&m->v[i];unsigned k;
  if(v->weight[0]+v->weight[1]>255)FAIL;
  if(v->same){const dsk_vertex *p=v-1;  /* a follower matches its leader, or the bundle is refused */
   if(v->same>2u || !i || memcmp(p->joint,v->joint,5))FAIL;
   if(v->same==1u && (p->x!=v->x || p->y!=v->y || p->z!=v->z))FAIL;}
  for(k=0;k<3;++k){if(v->joint[k]>=m->joints)FAIL;m->used[v->joint[k]>>5]|=1u<<(v->joint[k]&31u);}
 }
 /* bit 15 (CONTINUES) only on a triangle's third index */
 for(i=0;i<m->indices;++i)if((i%3u==2u?m->ix[i]&0x7fffu:m->ix[i])>=m->verts)FAIL;
 for(i=0;i<m->batch_count;++i){const dsk_batch *b=&m->batches[i];
  if(b->first>m->indices || b->count>m->indices-b->first || b->count%3u || (b->flags&~3u) || (b->flags&3u)==3u ||
     (b->texture!=0xffffu && b->texture>=texture_count))FAIL;
  /* a marked triangle is followed in its batch by one starting with its last two indices */
  {uint32_t k;for(k=b->first;k<b->first+b->count;k+=3u)if(m->ix[k+2u]&0x8000u){
    if(k+3u>=b->first+b->count || m->ix[k+3u]!=m->ix[k+1u] || m->ix[k+4u]!=(m->ix[k+2u]&0x7fffu))FAIL;}}}
 /* textures */
 rest=m->bytes-48u-geometry;
 if(texture_count && (!(m->tex=malloc(texture_count*sizeof *m->tex)) || !(pixels=staging_take(128u*128u*2u,&pixels_slab))))FAIL;
 for(i=0;i<texture_count;++i){
  uint32_t rec[3];uint16_t wh[2];
  if(rest<12u || !read_exact(rec,12,&crc))FAIL;
  memcpy(wh,rec,4);rest-=12u;
  if(!pow2(wh[0]) || !pow2(wh[1]) || (rec[1]!=1u && rec[1]!=3u) || rec[2]!=(uint32_t)wh[0]*wh[1]*2u || rec[2]>rest)FAIL;
  if(rec[2]>128u*128u*2u){staging_give(pixels,pixels_slab);if(!(pixels=staging_take(rec[2],&pixels_slab)))FAIL;}
  if(!read_exact(pixels,rec[2],&crc))FAIL;
  rest-=rec[2];
  {uint32_t pad=(4u-(rec[2]&3u))&3u;unsigned char z[4];if(pad){if(rest<pad||!read_exact(z,pad,&crc))FAIL;rest-=pad;}}
  if(!(slots[i]=pvr_mem_malloc(rec[2])))FAIL;
  m->tex[m->tex_count++]=slots[i];
  pvr_txr_load(pixels,slots[i],rec[2]);
  sizes[i][0]=wh[0];sizes[i][1]=wh[1];sizes[i][2]=rec[1];
  /* every texel opaque: ARGB1555's top bit, ARGB4444's top nibble (AI-assisted) */
  {const uint16_t *t=(const uint16_t *)(void *)pixels;const uint16_t want=rec[1]==1u?0x8000u:0xf000u;uint32_t k,all=want;
   for(k=0;k<rec[2]/2u;++k){all&=t[k];}
   sizes[i][3]=all==want;}
  dc_level_model_metrics.texture_bytes+=rec[2];
 }
 staging_give(pixels,pixels_slab);pixels=NULL;
 if(rest || crc!=m->crc)FAIL;
 if(!(m->headers=memalign(32,m->batch_count*sizeof *m->headers)) || !(m->batch_list=malloc(m->batch_count*sizeof(int))))FAIL;
 int pt_batches=0;
 for(i=0;i<m->batch_count;++i)if((m->batches[i].flags&3u)==1u)pt_batches=1;
 for(i=0;i<m->batch_count;++i){
  const dsk_batch *b=&m->batches[i];
  int list=(b->flags&2u)?PVR_LIST_TR_POLY:(b->flags&1u)?PVR_LIST_PT_POLY:PVR_LIST_OP_POLY;
  /* A model with punch-through batches draws there too its opaque batches
   * whose texture has no texel below full alpha (MODULATE takes the texture's
   * alpha, so each passes the alpha test): one list pass skins it, not two
   * (AI-assisted). Untextured batches keep the vertex alpha and stay opaque. */
  if(list==PVR_LIST_OP_POLY && pt_batches && b->texture!=0xffffu && sizes[b->texture][3])list=PVR_LIST_PT_POLY;
  pvr_poly_cxt_t cxt;
  if(b->texture==0xffffu)pvr_poly_cxt_col(&cxt,list);
  else{const uint32_t *s=sizes[b->texture];
   pvr_poly_cxt_txr(&cxt,list,(s[2]==3u?PVR_TXRFMT_ARGB4444:PVR_TXRFMT_ARGB1555)|PVR_TXRFMT_TWIDDLED,
                    (int)s[0],(int)s[1],slots[b->texture],PVR_FILTER_BILINEAR);
   cxt.txr.env=list==PVR_LIST_TR_POLY?PVR_TXRENV_MODULATEALPHA:PVR_TXRENV_MODULATE;}
  cxt.gen.culling=PVR_CULLING_NONE;cxt.gen.shading=PVR_SHADE_GOURAUD;cxt.depth.comparison=PVR_DEPTHCMP_GEQUAL;
  cxt.depth.write=list==PVR_LIST_TR_POLY?PVR_DEPTHWRITE_DISABLE:PVR_DEPTHWRITE_ENABLE;
  pvr_poly_compile(&m->headers[i],&cxt);
  m->batch_list[i]=list;m->lists|=1u<<list_index(list);
 }
 if(m->verts>scratch_verts){
  free(scratch);free(vertex_flags);vertex_flags=NULL;
  if(!(scratch=memalign(32,m->verts*sizeof *scratch)) || !(vertex_flags=malloc(m->verts))){
   free(scratch);scratch=NULL;scratch_verts=0;FAIL;}
  scratch_verts=m->verts;
 }
 m->radius=sqrtf(3.f)*32767.f*m->scale+sqrtf(m->centre[0]*m->centre[0]+m->centre[1]*m->centre[1]+m->centre[2]*m->centre[2]);
 m->geometry=g;m->geo_vram=vram;m->state=1;
 ++dc_level_model_metrics.loaded;dc_level_model_metrics.geometry_bytes+=geometry;
 dc_level_model_metrics.heap_free_after=heap_free();
 return 1;
fail:
 {unsigned k;for(k=0;k<63u && m->name[k];++k)dc_level_model_fail_name[k]=m->name[k];dc_level_model_fail_name[k]=0;}
 dc_level_model_fail_vram=pvr_mem_available();
 dc_level_model_fail_heap=heap_free();
 /* Jak's or Daxter's block goes back to be kept, not to the heap */
 if(g && !vram && ks>=0 && !kept_geometry[ks]){kept_geometry[ks]=g;kept_bytes[ks]=geometry;g=NULL;}
 if(pixels)staging_give(pixels,pixels_slab);
 if(vram)pvr_mem_free(g);else free(g);
 m->geometry=NULL;m->state=-1;++dc_level_model_metrics.load_failures;
 free(m->headers);free(m->batch_list);m->headers=NULL;m->batch_list=NULL;
 while(m->tex_count)pvr_mem_free(m->tex[--m->tex_count]);
 free(m->tex);m->tex=NULL;
 return 0;
}
/* A loaded model's KOS heap and VRAM given back; it loads again when shown. */
static void unload_model(model *m){
 free_geometry(m);free(m->headers);free(m->batch_list);
 while(m->tex_count)pvr_mem_free(m->tex[--m->tex_count]);
 free(m->tex);
 m->headers=NULL;m->batch_list=NULL;m->tex=NULL;m->state=0;m->lists=0;
 m->bind_checked=0;memset(m->used,0,sizeof m->used);
}
/* Room for a model that did not fit: every other loaded model not within the
 * draw distance for EVICT_FRAMES is unloaded, and models that failed for want
 * of room may try again. Sandover shows far more models than the KOS heap
 * holds at once (47 in its bundle, villagers up to 260 KB each). */
enum {EVICT_FRAMES=30};
volatile uint32_t dc_level_model_evictions;
static int evict_idle(const model *keep){
 unsigned i;int freed=0;uint32_t now=dc_level_model_metrics.frames;
 /* Jak and Daxter must show: for them every model not drawn this frame goes */
 uint32_t idle=kept_slot(keep->name)>=0?0u:(uint32_t)EVICT_FRAMES;
 for(i=0;i<model_count;++i){
  model *m=&models[i];
  if(m==keep)continue;
  if(m->state==1 && m->last_used+idle<now){unload_model(m);++freed;++dc_level_model_evictions;}
  else if(m->state<0)m->state=0;
 }
 return freed;
}
/* Gives back every model's KOS heap and VRAM and closes the bundle: the level
 * they belong to is going. dc_level_models_open then takes the next bundle. */
void dc_level_models_close(void){
 unsigned i;
 for(i=0;i<model_count;++i){
  model *m=&models[i];
  {int ks=kept_slot(m->name);
   if(m->state==1 && !m->geo_vram && ks>=0 && !kept_geometry[ks]){kept_geometry[ks]=m->geometry;kept_bytes[ks]=m->geometry_bytes;m->geometry=NULL;}}
  free_geometry(m);free(m->headers);free(m->batch_list);
  while(m->tex_count)pvr_mem_free(m->tex[--m->tex_count]);
  free(m->tex);
  memset(m,0,sizeof *m);
 }
 model_count=0;kept_count=0;skinned=NULL;
 if(bundle)fclose(bundle);
 bundle=NULL;
}

/* GOAL memory reads: 0 for anything that does not resolve. */
static inline uint32_t rd(dc_goal_runtime *rt,uint32_t at){
 const void *p=dc_goal_resolve(rt,at,4);return p?dc_goal_load_word(p):0;
}
static inline float rdf_(dc_goal_runtime *rt,uint32_t at){uint32_t w=rd(rt,at);float f;memcpy(&f,&w,4);return f;}
static int ptr(dc_goal_runtime *rt,uint32_t v){return v>4u && v!=rt->s7 && !(v&3u);}
static uint32_t named(dc_goal_runtime *rt,const char *name){
 uint32_t s=dc_goal_find(rt,name);return s?dc_goal_symbol_value(rt,s):0;
}
static const float *mat(dc_goal_runtime *rt,uint32_t at){
 const uint32_t *w=dc_goal_resolve(rt,at,64);uint32_t bad=0;unsigned i;
 if(!w)return NULL;
 /* all sixteen finite: no word with every exponent bit set, as one pass of
  * ANDs and ORs instead of a test and branch a float (AI-assisted) */
 _Pragma("GCC unroll 16")for(i=0;i<16;++i)bad|=(~w[i]&0x7f800000u)==0u;
 return bad?NULL:(const float *)(const void *)w;
}
/* The model of an mgeo, remembered by the mgeo's address, its name pointer and
 * the name's first word (AI-assisted): each frame compared every drawable's
 * name with every bundled model's. A bundle reopened (model_count or models
 * changed) clears it; a miss is never remembered. A lower LOD the bundle lacks
 * ("yakow-lod1", chosen by the original's LOD distances, *pc-settings*
 * ps2-lod-dist?) is drawn with the model's first LOD ("yakow-lod0"): near
 * equal names, the last character alone differing (lod0). */
static struct {uint32_t mgeo,name,word;int index,lod0;} model_memo[64];
static unsigned model_memo_count;
static int lower_lod(const char *chars,uint32_t length){
 return length>5u && !strncmp(chars+length-5u,"-lod",4) && (chars[length-1u]=='1'||chars[length-1u]=='2');
}
static int same_name(const char *bundled,const char *chars,uint32_t length,int lod0){
 if(lod0)return !strncmp(bundled,chars,length-1u) && bundled[length-1u]=='0' && !bundled[length];
 return !strncmp(bundled,chars,length) && !bundled[length];
}
static int find_model(dc_goal_runtime *rt,uint32_t mgeo){
 uint32_t name=rd(rt,mgeo+4u),length,word;const char *chars;unsigned i,slot=((mgeo>>4)^(mgeo>>10))&63u;int lod0;
 if(!ptr(rt,name))return -1;
 length=rd(rt,name);
 if(!length || length>63u || !(chars=dc_goal_resolve(rt,name+4u,length)))return -1;
 word=rd(rt,name+4u);
 if(model_memo_count!=model_count){memset(model_memo,0,sizeof model_memo);model_memo_count=model_count;}
 if(model_memo[slot].mgeo==mgeo && model_memo[slot].name==name && model_memo[slot].word==word &&
    model_memo[slot].index<(int)model_count && same_name(models[model_memo[slot].index].name,chars,length,model_memo[slot].lod0))
  return model_memo[slot].index;
 for(lod0=0;lod0<2;++lod0){
  if(lod0 && !lower_lod(chars,length))break;
  for(i=0;i<model_count;++i)if(same_name(models[i].name,chars,length,lod0)){
   model_memo[slot].mgeo=mgeo;model_memo[slot].name=name;model_memo[slot].word=word;model_memo[slot].index=(int)i;
   model_memo[slot].lod0=lod0;return (int)i;}
 }
 ++dc_level_model_metrics.last_missing;
 if(!dc_level_model_metrics.missing_name[0]){unsigned k;for(k=0;k<length&&k<31u;++k)dc_level_model_metrics.missing_name[k]=chars[k];}
 return -2;
}

/* The last frame's shown process-drawables with a bundled model: what became of
 * each (1 kept, 3 beyond the draw distance, 4 outside the viewport, 5 not
 * loaded) and its draw origin in meters. */
volatile struct {uint32_t count;struct {uint32_t model,fate;float origin[3];} row[8];} dc_level_model_fates;
static void fate(unsigned n,int index,uint32_t what,const float *o){
 if(n>=8u)return;
 dc_level_model_fates.row[n].model=(uint32_t)index;dc_level_model_fates.row[n].fate=what;
 if(o){dc_level_model_fates.row[n].origin[0]=o[0]/4096.f;dc_level_model_fates.row[n].origin[1]=o[1]/4096.f;dc_level_model_fates.row[n].origin[2]=o[2]/4096.f;}
}
volatile uint32_t dc_level_models_was_drawn=1,dc_level_models_undrawn;
#define ACTOR_LOD_BIAS 3.f
/* Whether a type descends from process-drawable, remembered by the type's
 * address while no type is defined (dc_goal_type_generation) and the
 * ancestor is the same (AI-assisted): the walk asks for every node of the
 * process tree each frame. The node's own type tag is still read and checked
 * by dc_goal_type_of. */
static struct {uint32_t type,ancestor,generation,answer;} drawable_memo[32];
static int is_drawable_type(dc_goal_runtime *rt,uint32_t type,uint32_t ancestor){
 unsigned slot=(type>>4^type>>9)&31u;int answer;
 if(drawable_memo[slot].type==type && drawable_memo[slot].ancestor==ancestor &&
    drawable_memo[slot].generation==dc_goal_type_generation)return (int)drawable_memo[slot].answer;
 answer=dc_goal_is_subtype(rt,type,ancestor);
 if(rt->error==DC_GOAL_OK){drawable_memo[slot].type=type;drawable_memo[slot].ancestor=ancestor;
  drawable_memo[slot].generation=dc_goal_type_generation;drawable_memo[slot].answer=(uint32_t)answer;}
 return answer;
}
/* HUD icons (AI-assisted). dma-add-process-drawable-hud draws a model through
 * draw-bones-hud, whose bone calculation (bncfl01) uses the identity matrix as
 * the camera: the joints' own transforms are camera space, the root at the
 * icon's screen offset (hud.gc draw-icons: x - 256, y - screen-sy) and depth
 * (progress.gc: 0.5 m). Merc then projects with the math camera (merc.gc low
 * memory, merc2.vert): GS x = 2048 + X px pfog0 / w, y = 2048 + Y py pfog0 / w,
 * w = Z p2w + p3w. The rows here give that position through this file's own
 * projection (320 + 390 x / z, 260 - 390 y / z) with GS mapped to the screen
 * as level_sprites.c's HUD sprites (x 1.25, y 480/224 about 1936): depth s Z
 * view units, s = HUD_DEPTH, in front of all but the nearest scenery (the
 * near plane is 0.05). False when the math camera gives no usable values. */
#define HUD_DEPTH 0.25f
static float hud_view[10];
static int hud_view_make(dc_goal_runtime *rt){
 uint32_t mc=named(rt,"*math-camera*");const float *pr;float px,py,p2w,p3w,fog,kx,ky;
 if(!ptr(rt,mc) || !(pr=dc_goal_resolve(rt,mc+156u,64u)))return 0;  /* perspective at +160 */
 px=pr[0];py=pr[5];p2w=pr[11];p3w=pr[15];fog=rdf_(rt,mc+828u);  /* pfog0 at +832 */
 if(!dc_float_finite(px) || !dc_float_finite(py) || !dc_float_finite(p2w) || !dc_float_finite(fog) ||
    p2w==0.f || p3w!=0.f)return 0;
 kx=px*fog/p2w*1.25f;ky=py*fog/p2w*(480.f/224.f);
 memset(hud_view,0,sizeof hud_view);
 hud_view[0]=HUD_DEPTH*kx/390.f;
 hud_view[4]=-HUD_DEPTH*ky/390.f;hud_view[5]=HUD_DEPTH*20.f/390.f;
 hud_view[8]=HUD_DEPTH;
 return dc_float_finite(hud_view[0]) && dc_float_finite(hud_view[4]);
}
static uint32_t hud_func_symbol;
volatile uint32_t dc_level_model_hud_drawn,dc_level_model_hud_seen;
int dc_level_models_frame(dc_goal_runtime *rt,const dc_instance_camera *cam){
 enum dc_goal_error prior=rt->error;
 uint32_t stack[WALK_DEPTH],pd=named(rt,"process-drawable"),dc=named(rt,"draw-control"),root=named(rt,"*active-pool*");
 uint32_t target=named(rt,"*target*"),drawables=0,missing=0;unsigned depth=0,visits=0,rows=0,row;float b[10];
 ++dc_level_model_metrics.frames;kept_count=0;skinned=NULL;frame_triangles=0;frame_jak=frame_actor=frame_daxter=0;
 dc_level_model_metrics.last_missing=0;
 if(!pd || !dc || !ptr(rt,root) || !model_count){rt->error=prior;return 1;}
 dc_instance_view(cam,b);
 if(!hud_func_symbol)hud_func_symbol=dc_goal_find(rt,"dma-add-process-drawable-hud");
 const uint32_t hud_func=hud_func_symbol?dc_goal_symbol_value(rt,hud_func_symbol):0;
 const int hud_ok=hud_func && hud_view_make(rt);
 stack[depth++]=root;
 while(depth && visits<WALK_NODES){
  uint32_t node=stack[--depth],next,draw,mgeo;int index;
  ++visits;
  /* brother, then child */
  next=rd(rt,node+12u);if(ptr(rt,next) && (next=rd(rt,next)) && ptr(rt,next) && depth<WALK_DEPTH)stack[depth++]=next;
  next=rd(rt,node+16u);if(ptr(rt,next) && (next=rd(rt,next)) && ptr(rt,next) && depth<WALK_DEPTH)stack[depth++]=next;
  {const uint32_t type=dc_goal_type_of(rt,node);
   if(!type || !is_drawable_type(rt,type,pd)){rt->error=DC_GOAL_OK;continue;}}
  draw=rd(rt,node+116u);
  if(!ptr(rt,draw) || rd(rt,draw-4u)!=dc)continue;
  ++drawables;
  if(rd(rt,draw)&2u)continue; /* draw-status hidden */
  /* not drawn by the original this frame (draw-status was-drawn clear):
   * outside its view, or past its last LOD's distance (ps2-lod-dist?) */
  if(dc_level_models_was_drawn && !(rd(rt,draw)&8u)){++dc_level_models_undrawn;continue;}
  mgeo=rd(rt,draw+12u);
  if(!ptr(rt,mgeo))continue;
  index=find_model(rt,mgeo);
  if(index==-2){++missing;continue;}
  if(index<0)continue;
  if(hud_func && rd(rt,draw+16u)==hud_func){  /* dma-add-func at +20 */
   model *m=&models[index];unsigned k;
   ++dc_level_model_hud_seen;
   if(!hud_ok || kept_count>=MAX_KEPT)continue;
   m->last_used=dc_level_model_metrics.frames;
   if(!m->state && !load(m) && evict_idle(m)){m->state=0;load(m);}
   if(m->state<=0)continue;
   kept *kp=&frame_kept[kept_count++];
   *kp=(kept){node,(unsigned)index,0,0,{256,256,256,256},0,1};
   {const float *cm=dc_goal_resolve(rt,draw+140u,16);
    for(k=0;cm && k<4u;++k){float f=cm[k];if(!(f>=0)){f=0;}if(f>2.f){f=2.f;}
     kp->mult[k]=(uint16_t)(f*256.f+.5f);if(kp->mult[k]!=256u)kp->tinted=1;}}
   continue;
  }
  row=rows++;
  {const float *o=dc_goal_resolve(rt,draw+108u,12);float w[3],c[3],dx,dz;model *m=&models[index];
   if(!o || !dc_float_finite(o[0]) || !dc_float_finite(o[1]) || !dc_float_finite(o[2]))continue;
   w[0]=o[0]/4096.f;w[1]=o[1]/4096.f;w[2]=o[2]/4096.f;dx=w[0]-cam->tx;dz=w[2]-cam->tz;
   if(dx*dx+dz*dz>cam->draw_distance*cam->draw_distance){++dc_level_model_metrics.culled;fate(row,index,3,o);continue;}
   m->last_used=dc_level_model_metrics.frames;
   if(!m->state && !load(m) && evict_idle(m)){m->state=0;load(m);}
   if(m->state<=0){fate(row,index,5,o);continue;}
   dc_instance_to_view(b,cam,w,c);
   /* the origin is the skeleton's, not the bind-space centre: twice the radius */
   if(dc_instance_sphere_outside(c,2.f*m->radius*0.25f)){
    ++dc_level_model_metrics.culled;fate(row,index,4,o);continue;}
   /* A trade-off for speed (AI-assisted, asked for 2026-12-11): an actor
    * other than Jak takes its next LOD at 1/ACTOR_LOD_BIAS of the original's
    * LOD distances (lod-set at draw-control 28, max-lod 60, force-lod 61,
    * cur-lod 62: 4 below in a basic), measured from the eye to its origin;
    * a LOD the bundle lacks keeps the one chosen. */
   if(node!=target){const uint32_t w4=rd(rt,draw+56u);const int max=(int8_t)(w4&255u),force=(int8_t)(w4>>8),cur=(int8_t)(w4>>16);
    if(force<0 && cur>=0 && cur<max && max<4){const float d=4096.f*sqrtf(c[0]*c[0]+c[1]*c[1]+c[2]*c[2]);int lod=cur;
     while(lod<max && rdf_(rt,draw+28u+8u*(uint32_t)lod)*(1.f/ACTOR_LOD_BIAS)<d)++lod;
     if(lod>cur){const uint32_t g=rd(rt,draw+24u+8u*(uint32_t)lod);const int ni=ptr(rt,g)?find_model(rt,g):-1;
      if(ni>=0 && ni!=index){model *n=&models[ni];n->last_used=dc_level_model_metrics.frames;
       if(!n->state && !load(n) && evict_idle(n)){n->state=0;load(n);}
       if(n->state>0){index=ni;++dc_level_model_metrics.lod_swaps;}}}}}
   fate(row,index,1,o);
  }
  if(kept_count<MAX_KEPT){
   const float *cm=dc_goal_resolve(rt,draw+140u,16);kept *kp=&frame_kept[kept_count++];unsigned k;
   *kp=(kept){node,(unsigned)index,node==target,0,{256,256,256,256},0,0};
   for(k=0;cm && k<4u;++k){float f=cm[k];
    if(!(f>=0)){f=0;}
    if(f>2.f){f=2.f;}
    kp->mult[k]=(uint16_t)(f*256.f+.5f);if(kp->mult[k]!=256u)kp->tinted=1;}
  }
 }
 dc_level_model_metrics.drawables=drawables;dc_level_model_metrics.missing=missing;dc_level_model_fates.count=rows;
 dc_level_model_metrics.kept+=kept_count;dc_level_model_metrics.last_kept=kept_count;
 if(kept_count>dc_level_model_metrics.max_kept)dc_level_model_metrics.max_kept=kept_count;
 rt->error=prior;return 1;
}

/* Joint matrices of one process into V (view rows: 3 coefficients and a constant
 * per view axis), with have[] marking the joint numbers found. */
static int joints(dc_goal_runtime *rt,model *m,uint32_t proc,const float b[10],const dc_instance_camera *cam){
 uint32_t list=rd(rt,proc+112u),length,i;
 /* the camera's offset in view rows: V's constant is B (S3/4096 - cam) */
 const float camb[3]={b[0]*cam->tx+b[1]*cam->ty+b[2]*cam->tz,b[3]*cam->tx+b[4]*cam->ty+b[5]*cam->tz,
                      b[6]*cam->tx+b[7]*cam->ty+b[8]*cam->tz};
 memset(have,0,sizeof have);
 if(!ptr(rt,list))return 0;
 length=rd(rt,list);
 if(!length || length>MAX_CSPACES)return 0;
 for(i=0;i<length;++i){
  uint32_t cs=list+12u+32u*i,joint=rd(rt,cs+4u),bone=rd(rt,cs+16u),n;const float *bind,*bt;float S[4][3];unsigned r,c,k;
  if(!ptr(rt,joint) || !ptr(rt,bone))continue;
  n=rd(rt,joint+4u);
  if(n>=m->joints || !(bind=mat(rt,joint+12u)) || !(bt=mat(rt,bone)))continue;
  if(!m->bind_checked){
   float e=0;const float *f=&m->ibm[12u*n];
   for(r=0;r<3;++r)for(c=0;c<3;++c){float d=fabsf(bind[4*r+c]-f[3*r+c]);if(d>e)e=d;}
   for(c=0;c<3;++c){float d=fabsf(bind[12+c]/4096.f-f[9+c]);if(d>e)e=d;}
   if(e*1e6f>(float)dc_level_model_metrics.bind_error_ppm)dc_level_model_metrics.bind_error_ppm=e*1e6f>4e9f?4000000000u:(uint32_t)(e*1e6f);
   /* far off (Sandover's sagesail: 371 in bind units) the skin is garbage, and
    * its huge triangles swamped the PVR: the model is refused */
   if(!(e<1.f)){m->bad_bind=1;++dc_level_model_bad_binds;}
  }
  /* V = B S with S = bind-pose x bone transform (row vectors: rows 0-2 and
   * the translation), as B (bind bt) = bind (bt B'): T = bt B' is four rows of
   * three, each a fipr of a bone row with a view row, and every V entry is a
   * fipr of a bind-pose row with a column of T (AI-assisted). 24 inner
   * products for the 84 multiply-adds S and V took; the sums' order differs,
   * in the last bits. */
  _Pragma("GCC unroll 4")for(k=0;k<4;++k){const float *q=&bt[4*k];
   _Pragma("GCC unroll 3")for(r=0;r<3;++r)S[k][r]=__fipr(q[0],q[1],q[2],0.f,b[3*r],b[3*r+1],b[3*r+2],0.f);}
  float R[12];
  _Pragma("GCC unroll 3")for(r=0;r<3;++r){
   _Pragma("GCC unroll 4")for(c=0;c<4;++c)R[4*r+c]=__fipr(bind[4*c],bind[4*c+1],bind[4*c+2],bind[4*c+3],S[0][r],S[1][r],S[2][r],S[3][r]);
   R[4*r+3]=R[4*r+3]/4096.f-camb[r]+(r==2?b[9]:0.f);
   /* the model's centre and scale folded in (AI-assisted): a vertex's
    * position is centre + raw * scale, so V p = (V scale) raw + (V centre +
    * V3), and skin reads the raw int16 steps */
   R[4*r+3]=R[4*r+3]+R[4*r]*m->centre[0]+R[4*r+1]*m->centre[1]+R[4*r+2]*m->centre[2];
   R[4*r]*=m->scale;R[4*r+1]*=m->scale;R[4*r+2]*=m->scale;
  }
  _Pragma("GCC unroll 4")for(c=0;c<4;++c){const float z=R[8+c];
   V[n][c][0]=320.f*z+390.f*R[c];V[n][c][1]=260.f*z-390.f*R[4+c];V[n][c][2]=z;}
  have[n>>5]|=1u<<(n&31u);
 }
 if(!m->bind_checked){m->bind_checked=1;++dc_level_model_metrics.bind_checked;}
 if(m->bad_bind)return 0;
 for(i=0;i<8;++i)if(m->used[i]&~have[i])return 0;
 return 1;
}

/* A vertex's view position, for the clipper and the plane tests: the weighted
 * sum of its joints' transforms, the projection taken back out. */
static __attribute__((noinline)) void skin(const model *m,uint32_t i,float o[3]){
 const dsk_vertex *v=&m->v[i];unsigned k,r;float s[3]={0,0,0};
 /* signed weights: an unsigned int to float conversion goes through double
  * precision (two FPSCR writes) on the SH-4 (AI-assisted) */
 const int w[3]={v->weight[0],v->weight[1],255-v->weight[0]-v->weight[1]};
 const float x=v->x,y=v->y,z=v->z;  /* centre and scale are in V (joints) */
 for(k=0;k<3;++k){const float (*q)[4]=(const float (*)[4])V[v->joint[k]];const float f=w[k]*(1.f/255.f);
  if(!w[k])continue;
  for(r=0;r<3;++r)s[r]+=f*(x*q[0][r]+y*q[1][r]+z*q[2][r]+q[3][r]);}
 o[0]=(s[0]-320.f*s[2])*(1.f/390.f);o[1]=(260.f*s[2]-s[1])*(1.f/390.f);o[2]=s[2];
}
/* The planes a view position is clearly outside of, by dc_render_clip_viewport's
 * own single-precision test (instance_pass.c clearly_outside). */
/* One plane's test: a + b clearly below zero. */
static inline unsigned plane_out(float a,float b2,unsigned bit){
 return a+b2< -((__builtin_fabsf(a)+__builtin_fabsf(b2))*(4.f*1.1920928955078125e-7f))?bit:0u;
}
static unsigned outside_planes(float x,float y,float z){
 /* the four planes written out (AI-assisted): the loop's switch picked each
  * plane's terms at run time; 390x, 320z and 390y serve two planes each */
 const float ax=390.f*x,ay=390.f*y,z320=320.f*z;
 if(!dc_float_within(x,4000000.f)||!dc_float_within(y,4000000.f)||!dc_float_within(z,4000000.f))return 0;
 return (unsigned)(z<DC_SCENE_NEAR)|plane_out(ax,z320,2u)|plane_out(-ax,z320,4u)|plane_out(-ay,260.f*z,8u)|plane_out(ay,220.f*z,16u);
}
/* The matrix of one set of joints and weights to XMTRX (AI-assisted): one
 * joint's as it is, or two or three blended once for all the set's vertices
 * instead of transforming each vertex by each joint. */
#define BLEND_COLUMN(THIRD) \
 "fmov @%[a]+,fr4\n\tfmov @%[a]+,fr5\n\tfmov @%[a]+,fr6\n\tadd #4,%[a]\n\t" \
 "fmul %[w0],fr4\n\tfmul %[w0],fr5\n\tfmul %[w0],fr6\n\t" \
 "fmov @%[b]+,fr7\n\tfmov @%[b]+,fr8\n\tfmov @%[b]+,fr9\n\tadd #4,%[b]\n\t" \
 "fmac fr0,fr7,fr4\n\tfmac fr0,fr8,fr5\n\tfmac fr0,fr9,fr6\n\t" THIRD \
 "fmov fr6,@-%[d]\n\tfmov fr5,@-%[d]\n\tfmov fr4,@-%[d]\n\tadd #28,%[d]\n\t"
#define BLEND_THIRD \
 "fmov @%[c]+,fr7\n\tfmov @%[c]+,fr8\n\tfmov @%[c]+,fr9\n\tadd #4,%[c]\n\t" \
 "fmul %[w2],fr7\n\tfmul %[w2],fr8\n\tfmul %[w2],fr9\n\tfadd fr7,fr4\n\tfadd fr8,fr5\n\tfadd fr9,fr6\n\t"
static __attribute__((noinline)) void skin_matrix(const dsk_vertex *v){
 static matrix_t mx __attribute__((aligned(32)));  /* its fourth row stays 0, as V's */
 const int i0=v->weight[0],i1=v->weight[1],i2=255-i0-i1;
 if(i0==255){mat_load((const matrix_t *)(const void *)V[v->joint[0]]);return;}
 {const float *a=V[v->joint[0]][0],*b=V[v->joint[1]][0];float *d=&mx[0][3];
  const float w0=i0*(1.f/255.f);register float w1 __asm__("fr0")=i1*(1.f/255.f);
  if(!i2)__asm__ volatile(BLEND_COLUMN("") BLEND_COLUMN("") BLEND_COLUMN("") BLEND_COLUMN("")
    :[a]"+r"(a),[b]"+r"(b),[d]"+r"(d):[w0]"f"(w0),"f"(w1):"fr4","fr5","fr6","fr7","fr8","fr9","memory");
  else{const float *c=V[v->joint[2]][0];const float w2=i2*(1.f/255.f);
   __asm__ volatile(BLEND_COLUMN(BLEND_THIRD) BLEND_COLUMN(BLEND_THIRD) BLEND_COLUMN(BLEND_THIRD) BLEND_COLUMN(BLEND_THIRD)
    :[a]"+r"(a),[b]"+r"(b),[c]"+r"(c),[d]"+r"(d):[w0]"f"(w0),"f"(w1),[w2]"f"(w2):"fr4","fr5","fr6","fr7","fr8","fr9","memory");}}
 mat_load((const matrix_t *)&mx);
}
/* The planes of a vertex outside the guard band, from its view position. */
static __attribute__((noinline)) unsigned far_flags(const model *m,uint32_t i){
 float o[3];skin(m,i,o);return outside_planes(o[0],o[1],o[2])|VERTEX_DONE;
}
/* Every vertex of the model through XMTRX, tested and, inside the guard band,
 * projected (AI-assisted). A vertex marked 1 (same) stores the one before's
 * result, still in registers. (The store is volatile: GCC drops it as
 * dead otherwise.) The band, x -1024 to 1664 and y -1024 to 1504,
 * is tested as distances from its middle. True when all are inside it. */
static __attribute__((noinline)) int skin_all(const model *m){
 const dsk_vertex *v=m->v,*const end=v+m->verts;float *s=scratch[0];uint8_t *fl=vertex_flags;
 unsigned all=VERTEX_GUARD,f=0;float px=0.f,py=0.f,inv=0.f;
 for(;v!=end;++v){
  const unsigned same=v->same;
  if(same!=1u){
   if(!same)skin_matrix(v);
   {register float x __asm__("fr0")=v->x,y __asm__("fr1")=v->y,z __asm__("fr2")=v->z,w __asm__("fr3")=1.f;
    __asm__ volatile("ftrv xmtrx,fv0":"+f"(x),"+f"(y),"+f"(z),"+f"(w));
    px=x;py=y;inv=z;}
   if(inv>DC_SCENE_NEAR && 4e6f>inv){
    inv=1.f/inv;px*=inv;py*=inv;
    f=VERTEX_GUARD|VERTEX_DONE;
    if(__builtin_fabsf(px-320.f)>1344.f || __builtin_fabsf(py-240.f)>1264.f)f=far_flags(m,(uint32_t)(v-m->v));
   }else f=far_flags(m,(uint32_t)(v-m->v));
   all&=f;
  }
  s+=3;
  __asm__ volatile("fmov %3,@-%0\n\tfmov %2,@-%0\n\tfmov %1,@-%0\n\tadd #12,%0":"+r"(s):"f"(px),"f"(py),"f"(inv):"memory");
  *fl++=(uint8_t)f;
 }
 return all!=0u;
}
static uint32_t tint(uint32_t argb,const uint16_t m[4]){
 uint32_t a=((argb>>24)*m[3])>>8,r=(((argb>>16)&255u)*m[0])>>8,g=(((argb>>8)&255u)*m[1])>>8,b=((argb&255u)*m[2])>>8;
 return (a>255u?255u:a)<<24|(r>255u?255u:r)<<16|(g>255u?255u:g)<<8|(b>255u?255u:b);
}
static inline void header_out(pvr_dr_state_t *state,const void *header){
 uint32_t *out=(uint32_t *)(void *)pvr_dr_target(*state);const uint32_t *in=header;unsigned i;
 for(i=0;i<8;++i)out[i]=in[i];
 pvr_dr_commit(out);
}

/* One vertex to the store queue (AI-assisted): on the SH-4, eight
 * pre-decrement stores from the entry's end and its flush, where GCC built
 * each float field's address with a move and an add. */
static inline __attribute__((always_inline)) void sq_vertex(uint32_t sq,uint32_t flags,float x,float y,float z,float u,float v,uint32_t argb){
#if defined(__SH4__)||defined(__SH4_SINGLE__)||defined(__SH4_SINGLE_ONLY__)
 uint32_t *e=(uint32_t *)(sq+32u);
 __asm__ volatile("mov.l %1,@-%0\n\tmov.l %2,@-%0\n\tfmov.s %3,@-%0\n\tfmov.s %4,@-%0\n\tfmov.s %5,@-%0\n\tfmov.s %6,@-%0\n\tfmov.s %7,@-%0\n\tmov.l %8,@-%0\n\tpref @%0"
  :"+&r"(e):"r"(0u),"r"(argb),"f"(v),"f"(u),"f"(z),"f"(y),"f"(x),"r"(flags):"memory");
#else
 pvr_vertex_t *pv=(pvr_vertex_t *)sq;
 pv->flags=flags;pv->x=x;pv->y=y;pv->z=z;pv->u=u;pv->v=v;pv->argb=argb;pv->oargb=0;pvr_dr_commit(pv);
#endif
}
int dc_level_models_draw(dc_goal_runtime *rt,const dc_instance_camera *cam,int list){
 enum dc_goal_error prior=rt->error;int li=list_index(list);float b[10];unsigned e;uint32_t tris=0;
 pvr_dr_state_t dr;  /* a local: the store-queue toggle stays in a register */
 if(li<0)return 0;
 dc_instance_view(cam,b);
 pvr_dr_init(&dr);
 /* Jak's model is in the opaque and punch-through lists: drawn last in the
  * first and first in the second, its joints (V) serve both (AI-assisted) */
 unsigned first_kept=0;
 if(li<2)for(e=0;e<kept_count;++e)if(frame_kept[e].target){first_kept=li==0?e+1u:e;break;}
 for(unsigned n_=0;n_<kept_count;++n_){
  e=(first_kept+n_)%kept_count;
  kept *kp=&frame_kept[e];model *m=&models[kp->model];uint32_t i,start;const void *current=NULL;
  if(!(m->lists&(1u<<li)))continue;
  if(kp!=skinned){
   skinned=NULL;
   {static const dc_instance_camera origin={0};
    if(!(kp->hud?joints(rt,m,kp->proc,hud_view,&origin):joints(rt,m,kp->proc,b,cam))){++dc_level_model_metrics.joint_misses;continue;}}
   skinned=kp;
   /* its vertices' flags cleared only for a model just skinned: Jak, drawn
    * last in the opaque list and first in punch-through, keeps the positions
    * the first list projected (scratch is this model's until another's
    * joints load) instead of skinning them again (AI-assisted) */
   /* every vertex skinned and projected in one pass (AI-assisted): the
    * triangle loops then test no vertex for it */
   /* a vertex with its leader's skin (same) copies the leader's result
    * instead of skinning it again: the same inputs, the same floats (AI-assisted) */
   skinned_inside=skin_all(m);
   dc_level_model_metrics.skinned_verts+=m->verts;
  }
  start=(uint32_t)timer_us_gettime64();
  if(!kp->drawn && kp->hud)++dc_level_model_hud_drawn;
  if(!kp->drawn){kp->drawn=1;++dc_level_model_metrics.drawn;if(kp->target)frame_jak=1;else frame_actor=1;
   if(!strcmp(m->name,SIDEKICK_MODEL))frame_daxter=1;}
  for(i=0;i<m->batch_count;++i){
   const dsk_batch *bt=&m->batches[i];uint32_t k;int textured=bt->texture!=0xffffu;const void *header;
   /* the model's arrays in locals: the vertex stores cannot alias them */
   const dsk_vertex *const verts=m->v;const float (*const screen)[3]=scratch;uint8_t *const flags=vertex_flags;
   const uint16_t *const first=m->ix+bt->first;const float uv=textured?1.f/1024.f:0.f;const int tinted=kp->tinted;
   if(m->batch_list[i]!=list)continue;
   header=textured?(const void *)&m->headers[i]:(const void *)&colour[li];
   if(header!=current){header_out(&dr,header);current=header;}
   /* make_skin_models.py lays each batch out in strips: a triangle that starts
    * with the last two indices of the one before continues its strip. A run
    * of such triangles inside the guard band goes to the PVR as one strip, a
    * vertex a triangle after the first (the same triangles, culling off). */
   const uint32_t count=bt->count;
#define EMIT_PLAIN(ID) do{const unsigned id_=(ID);const float *s=screen[id_];const dsk_vertex *v=&verts[id_];sd^=32u;sq_vertex(MEM_AREA_SQ_BASE|sd,PVR_CMD_VERTEX,s[0],s[1],s[2],v->u*uv,v->v*uv,v->argb);}while(0)
#define EMIT(ID,EOL) do{const unsigned id_=(ID);const float *s=screen[id_];const dsk_vertex *v=&verts[id_];sd^=32u;sq_vertex(MEM_AREA_SQ_BASE|sd,(EOL)?PVR_CMD_VERTEX_EOL:PVR_CMD_VERTEX,s[0],s[1],s[2],v->u*uv,v->v*uv,tinted?tint(v->argb,kp->mult):v->argb);}while(0)
   /* A model wholly inside the guard band, untinted (AI-assisted): its strips
    * with no test but the continuation bit. */
   if(skinned_inside && !tinted){
    const uint16_t *q=first,*const qe=first+count;uint32_t sd=dr;
#define EMIT_INSIDE(ID,FLAGS) do{const uint32_t at_=(ID)*4u;const float *s_=(const float *)(const void *)((const char *)screen+at_+at_+at_); \
 const dsk_vertex *v_=(const dsk_vertex *)(const void *)((const char *)verts+at_+at_*4u);float x_,y_,z_; \
 __asm__("fmov @%0+,%1\n\tfmov @%0+,%2\n\tfmov @%0,%3":"+r"(s_),"=&f"(x_),"=&f"(y_),"=&f"(z_)::"memory"); \
 sd^=32u;sq_vertex(MEM_AREA_SQ_BASE|sd,(FLAGS),x_,y_,z_,v_->u*uv,v_->v*uv,v_->argb);}while(0)
    while(q!=qe){
     int c;
     EMIT_INSIDE((uint32_t)q[0],PVR_CMD_VERTEX);EMIT_INSIDE((uint32_t)q[1],PVR_CMD_VERTEX);
     c=(int16_t)q[2];q+=3;
     while(c<0){EMIT_INSIDE((uint32_t)c&0x7fffu,PVR_CMD_VERTEX);c=(int16_t)q[2];q+=3;}
     EMIT_INSIDE((uint32_t)c,PVR_CMD_VERTEX_EOL);
    }
#undef EMIT_INSIDE
    dr=sd;tris+=count/3u;continue;
   }
   for(k=0;k<count;k+=3){
    const uint16_t *ix=first+k;dc_clip_vertex input[3],poly[DC_RENDER_CLIP_CAP];
    float px[DC_RENDER_CLIP_CAP],py[DC_RENDER_CLIP_CAP],pz[DC_RENDER_CLIP_CAP];unsigned j;int n,fan;
    const unsigned i0=ix[0],i1=ix[1],i2=ix[2]&0x7fffu;
    if(flags[i0]&flags[i1]&flags[i2]&VERTEX_GUARD){  /* the PVR clips it to the screen */
     /* The strip from here (AI-assisted): the following triangles that start
      * with the last two indices of the one before, each adding one vertex,
      * found with one scan; their new vertices projected in one loop, the run
      * ending before the first outside the guard band; then sent in one loop.
      * The same vertices in the same order as one triangle a pass, with fewer
      * branches a triangle (Flycast's cost is its blocks). */
     /* One loop (AI-assisted): a vertex goes out once the next triangle is
      * known to continue the strip inside the guard band, the last with EOL. */
     /* a continuation is marked at build time (bit 15 of the third index,
      * checked at load): one bit tested instead of two indices compared */
     uint32_t sent=1;const uint16_t *q=ix;
     {uint32_t sd=dr;  /* the store-queue toggle in a register for the strip (AI-assisted) */
     EMIT(i0,0);EMIT(i1,0);
     if(tinted){while((q[2]&0x8000u) && (flags[q[5]&0x7fffu]&VERTEX_GUARD)){EMIT(q[2]&0x7fffu,0);q+=3;++sent;}}
     else while((q[2]&0x8000u) && (flags[q[5]&0x7fffu]&VERTEX_GUARD)){EMIT_PLAIN(q[2]&0x7fffu);q+=3;++sent;}
     EMIT(q[2]&0x7fffu,1);
     dr=sd;}
     tris+=sent;k+=3u*(sent-1u);
     continue;
    }
    {const unsigned f0=flags[i0],f1=flags[i1],f2=flags[i2];
    if(f0&f1&f2&31u)continue;}  /* wholly outside one plane: the clipper returns it empty */
    /* crosses the near plane or leaves the guard band: the clipper, from view positions */
    _Pragma("GCC unroll 4")for(j=0;j<3;++j){float s[3];const unsigned id=j==2?i2:ix[j];const dsk_vertex *v=&m->v[id];
     skin(m,id,s);
     input[j]=(dc_clip_vertex){s[0],s[1],s[2],textured?v->u*(1.f/1024.f):0.f,textured?v->v*(1.f/1024.f):0.f,kp->tinted?tint(v->argb,kp->mult):v->argb};}
    n=dc_render_clip_viewport(input,poly);
    if(n<0){++dc_level_model_metrics.invalid;
      {unsigned q;for(q=0;q<63u && m->name[q];++q)dc_level_model_invalid_name[q]=m->name[q];dc_level_model_invalid_name[q]=0;
       dc_level_model_invalid_at[0]=(uint32_t)(m-models);dc_level_model_invalid_at[1]=kp->proc;dc_level_model_invalid_at[2]=(uint32_t)kp->target;}
      continue;}  /* one model's bad joints skip its triangle, not the frame */
    if(n<3)continue;
    for(j=0;j<(unsigned)n;++j){float inv=1.f/poly[j].z;px[j]=320.f+390.f*poly[j].x*inv;py[j]=260.f-390.f*poly[j].y*inv;pz[j]=inv;}
    for(fan=1;fan<n-1;++fan){
     unsigned ids[3]={0,(unsigned)fan,(unsigned)fan+1};
     for(j=0;j<3;++j){unsigned q=ids[j];pvr_vertex_t *pv=pvr_dr_target(dr);
      pv->flags=j==2?PVR_CMD_VERTEX_EOL:PVR_CMD_VERTEX;pv->x=px[q];pv->y=py[q];pv->z=pz[q];
      pv->u=poly[q].u;pv->v=poly[q].v;pv->argb=poly[q].argb;pv->oargb=0;pvr_dr_commit(pv);}
     ++tris;
    }
   }
#undef EMIT
#undef EMIT_PLAIN
  }
  {uint32_t us=(uint32_t)timer_us_gettime64()-start;if(us>dc_level_model_metrics.skin_us_max)dc_level_model_metrics.skin_us_max=us;
   ++dc_level_model_metrics.skins;dc_level_model_metrics.skin_us+=us;}
 }
 frame_triangles+=tris;dc_level_model_metrics.triangles+=tris;
 if(frame_triangles>dc_level_model_metrics.max_triangles)dc_level_model_metrics.max_triangles=frame_triangles;
 rt->error=prior;return 1;
}

void *dc_level_heap_alloc(size_t bytes){void *p=memalign(32,bytes);if(!p)dc_level_model_metrics.heap_free_before=heap_free();return p;}
uint32_t dc_level_heap_free(void){return heap_free();}
void dc_level_heap_release(void *p){free(p);}
/* Called once per frame after the last list: per-frame counters. */
void dc_level_models_end_frame(void){
 if(frame_jak)++dc_level_model_metrics.jak_frames;
 if(frame_actor)++dc_level_model_metrics.actor_frames;
 if(frame_daxter)++dc_level_model_metrics.daxter_frames;
}
#endif
