/* Geyser Rock drawn from the game's own camera in the level ELF (AI-assisted), ISC.
 * The render libraries arena_live_render.c draws beach with (catalog, base bank,
 * block cache, draw window, instance package and cells), fed each frame by the
 * original *math-camera* (dc_live_read/dc_live_convert) instead of a recorded
 * path. Level files are read from the disc (/cd/GEYSER, make_level_render_assets.py);
 * every renderer allocation is in the slab (compiled with the slab redirect).
 * Skinned Jak and actors: level_models.c. --dump dc_level_draw_metrics 2400 */
#ifdef DC_LEVEL_DRAW
#include <kos.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>
#include <stdarg.h>
#include "goal_runtime.h"
#include "goal_module.h"
#include "goal_bridge.h"
#include "res_native.h"
#include "render_base.h"
#include "render_block_cache.h"
#include "instance_cells.h"
#include "arena_live_math.h"
#include "level_models.h"
#include "level_sfx.h"
#include "level_music.h"
#include "level_player.h"
#include "level_logic.h"
#include "level_str.h"
#include "level_sound.h"
#include "level_prefetch.h"
#include "level_ocean.h"
#include "level_sprites.h"
#include "level_hud.h"
/* Room above the staged caps. Caps measured on a ring of sixteen targets need a
 * wide allowance; caps swept over the whole staged rectangle (FLY_SWEPT, from
 * make_level_render_assets.py --area) are already the level's maxima on an 8 m
 * grid, and the slab has no room for both. */
#define FACE_SLACK (head.swept?512u:2048u)
#define CACHE_SLACK (head.swept?32768u:262144u)
#include <inttypes.h>
/* The level's render header, LEVEL.DRH beside its render data
 * (make_level_drh.py): what make_level_render_assets.py measured. Read when
 * the level's renderer opens, so one ELF draws any staged level. */
static struct {
 uint32_t package_bytes,package_crc,instance_records,material_slots;
 uint32_t window_faces,window_vertices,window_remap,cache_budget,swept;
 char source_sha[68];
} head;
typedef char level_head_bytes[sizeof head==104?1:-1];
enum {MATERIAL_SLOTS_MAX=512};
static uint16_t material_map[MATERIAL_SLOTS_MAX];
static uint32_t window_half=14u;
static int head_loaded;
/* Where the resident level's render data is on the disc. */
static char root[40]="/cd/GEYSER";
#define FLY_PACKAGE_BYTES head.package_bytes
#define FLY_PACKAGE_CRC head.package_crc
#define FLY_INSTANCE_RECORDS head.instance_records
#define FLY_MATERIAL_SLOTS head.material_slots
#define FLY_WINDOW_FACES head.window_faces
#define FLY_WINDOW_VERTICES head.window_vertices
#define FLY_WINDOW_REMAP head.window_remap
#define FLY_CACHE_BUDGET head.cache_budget
#define fly_source_sha head.source_sha
#define fly_material_map material_map
/* Scenery: 45 m instead of TIE's 60, and the LOD planes halved (LOD_BIAS), so
 * the lowest LOD, about a quarter of the triangles, starts at 30 m instead of
 * never (its plane was the draw distance). Draw 47.6 to 32.3 ms in Flycast. */
enum {TARGET_DISTANCE_M=12,DRAW_DISTANCE_M=45,WINDOW_MARGIN_M=4,WINDOW_AHEAD_M=10};
/* The terrain window's half width: the level's own (LEVEL.DRH version 2), 14 m before. */
#define WINDOW_HALF_M ((double)window_half)
#define LOD_BIAS 4.f
/* A trade-off for speed (AI-assisted, asked for 2026-12-11): scenery whose
 * bounding spheres all lie past 35 m is not drawn; the cells still load to 45. */
#define SIZED_DISTANCE_M 35.f
int dc_level_draw_check(uint64_t,uint64_t,const char *);
int dc_level_draw_release_boot(uint32_t *vram_available);
extern volatile uint32_t dc_arena_slab_live,dc_arena_slab_high_water,dc_arena_slab_failures;
volatile struct {
 uint32_t frames,cleared,drawn,slab_high_water,slab_failures,texture_bytes,vram_after_textures,pvr_errors;
 uint32_t max_faces,max_instances,max_triangles,max_vertex_bytes,last_window_faces,last_instances,last_triangles,camera_reads;
 uint32_t walk_frames,walk_travel_cm;
 float last_eye[3],last_yaw,last_pitch,pad;  /* the last converted game camera (meters, radians) */
 float eye[192][3];  /* the converted game camera eye, per draw frame */
} dc_level_draw_metrics;
/* Where a draw frame's time goes, microseconds: 0 samples, 1 cells, 2 terrain
 * window, 3 base frame, 4 terrain prepare, 5 models, 6 PVR ready before the
 * scene, 7 opaque list, 8 punch-through list, 9 translucent list, 10 TA
 * complete, 11 render done, 12 the GOAL frame between two draws, 13 the
 * skinned models' share of 7-9 (counted in both), 14 the kernel-dispatcher
 * call alone (dc_level_time_dispatch, part of 12). frame_us is
 * stages 0-11 of each of the first 96 draw frames, goal_us stage 12.
 * dc_level_time_from, when a script sets it, moves that window: the sums,
 * maxima and per-frame arrays start again at that draw frame, and pad holds
 * it (level_trip.py --time-from). --dump dc_level_frame_timing 1152 */
volatile uint32_t dc_level_time_from;
enum {TIME_STAGES=15,TIME_FRAMES=96};
volatile struct {
 uint32_t frames,pad;uint32_t sum_us[TIME_STAGES],max_us[TIME_STAGES];
 uint32_t frame_us[TIME_FRAMES],goal_us[TIME_FRAMES];
 uint32_t submitted[3],triangles[3];  /* instance triangles per list, summed */
 uint16_t code_walks[TIME_FRAMES];    /* code-registry walks in each GOAL frame (goal_module.c) */
 uint32_t lods[4];                    /* instances drawn at each LOD, summed */
 uint32_t instance_us[3],base_us[3];  /* the instances' and the terrain's share of each list, summed */
} dc_level_frame_timing;
static uint64_t time_at,time_frame_start,time_last_end;
/* A sampling profile of the timing window (level_trip.py --time-from): TMU1,
 * which KOS uses only for timer_spin_sleep, interrupts PROFILE_HZ times a
 * second and the handler counts the interrupted pc in 32-byte buckets. When
 * the window's 96 frames are in, sampling stops and the buckets in GOAL code
 * (the arena and the resident region) are summed by the code registry's
 * function names into dc_level_profile; the rest are native code, for the
 * script to name with nm. --dump dc_level_profile 6944 and
 * --dump dc_level_profile_pcs 16384 */
enum {PROFILE_HZ=4000,PROFILE_SLOTS=2048,PROFILE_FUNCS=192};
volatile struct {uint32_t key[PROFILE_SLOTS],count[PROFILE_SLOTS];} dc_level_profile_pcs;
volatile struct {
 uint32_t state,samples,lost,goal_samples,unnamed,functions;  /* state 1 sampling, 2 done */
 struct {uint32_t symbol,count;char name[28];} f[PROFILE_FUNCS];
 uint32_t pad[2];
} dc_level_profile;
static uintptr_t profile_mem[2][2];  /* memcpy (with memset after it) and memmove: charged to the caller */
/* More leaf functions charged to their caller, [start, end) each, written by
 * level_trip.py --caller-of before the window starts. */
volatile uint32_t dc_level_profile_callers[8][2];
static volatile uint32_t profile_drawing;  /* inside dc_level_draw_frame */
static volatile uint32_t profile_pacing;   /* inside dc_level_pace's wait: not sampled */
static void profile_tick(irq_t source,irq_context_t *context,void *data){
 uint32_t pc=context->pc,key,h;unsigned n;
 if(profile_pacing){timer_clear(TMU1);return;}
 if((pc>=profile_mem[0][0]&&pc<profile_mem[0][1])||(pc>=profile_mem[1][0]&&pc<profile_mem[1][1]))
  pc=context->pr|1u;  /* odd: "in a leaf called from" */
 else for(n=0;n<8u && dc_level_profile_callers[n][1];++n)
  if(pc>=dc_level_profile_callers[n][0]&&pc<dc_level_profile_callers[n][1]){pc=context->pr|1u;break;}
 key=pc>>5|(pc&1u)<<31;h=(key*2654435761u)>>21;
 (void)source;(void)data;
 timer_clear(TMU1);
 if(dc_goal_profile_focus[0]=='-' && !dc_goal_profile_focus[1]){  /* --focus -: outside processes and the draw */
  if(dc_goal_profile_in_process||profile_drawing)return;}
 else if(dc_goal_profile_focus[0]=='+' && !dc_goal_profile_focus[1]){  /* --focus +: the draw alone (AI-assisted) */
  if(!profile_drawing)return;}
 else if(dc_goal_profile_focus[0] && !dc_goal_profile_focus_now)return;  /* --focus: one process's samples */
 ++dc_level_profile.samples;
 for(n=0;n<32u;++n){uint32_t i=(h+n)&(PROFILE_SLOTS-1u);
  if(dc_level_profile_pcs.key[i]==key){++dc_level_profile_pcs.count[i];return;}
  if(!dc_level_profile_pcs.key[i]){dc_level_profile_pcs.key[i]=key;dc_level_profile_pcs.count[i]=1;return;}}
 ++dc_level_profile.lost;
}
static void profile_start(void){
 profile_mem[0][0]=(uintptr_t)&memcpy;profile_mem[0][1]=profile_mem[0][0]+0x200u;
 profile_mem[1][0]=(uintptr_t)&memmove;profile_mem[1][1]=profile_mem[1][0]+0x100u;
 irq_set_handler(EXC_TMU1_TUNI1,profile_tick,NULL);
 dc_level_profile.state=1;
 timer_prime(TMU1,PROFILE_HZ,1);timer_start(TMU1);
}
/* GOAL address of a native pc in the arena or the resident region, or 0. */
static uint32_t profile_goal(const dc_goal_runtime *rt,uint32_t pc){
 uintptr_t a=(uintptr_t)((pc&0xe0000000u)?pc:pc|0x80000000u);  /* GOAL code runs in the P0 mirror (0x0c...) */
 if(rt->memory && a>=(uintptr_t)rt->memory && a<(uintptr_t)rt->memory+rt->capacity)return rt->base+(uint32_t)(a-(uintptr_t)rt->memory);
 if(rt->resident_memory && a>=(uintptr_t)rt->resident_memory && a<(uintptr_t)rt->resident_memory+rt->resident_capacity)
  return rt->resident_base+(uint32_t)(a-(uintptr_t)rt->resident_memory);
 return 0;
}
static dc_goal_runtime *profile_rt;
static void profile_stop(dc_goal_runtime *rt){
 /* the sort's 12 KB from the heap at the run's end, not the ELF's: without
  * them GOAL samples stay unnamed */
 uint32_t *at_goal=malloc(PROFILE_SLOTS*6u);uint16_t *slot_of=at_goal?(uint16_t *)(void *)(at_goal+PROFILE_SLOTS):NULL;
 unsigned n=0,i,j;uint32_t record=at_goal?rt->code_registry_head:0,walked;enum dc_goal_error prior=rt->error;
 timer_stop(TMU1);timer_disable_ints(TMU1);
 /* the GOAL buckets, by address */
 for(i=0;at_goal && i<PROFILE_SLOTS;++i){uint32_t g;
  if(!dc_level_profile_pcs.key[i] || (dc_level_profile_pcs.key[i]>>31) || !(g=profile_goal(rt,dc_level_profile_pcs.key[i]<<5)))continue;
  for(j=n;j && at_goal[j-1]>g;--j){at_goal[j]=at_goal[j-1];slot_of[j]=slot_of[j-1];}
  at_goal[j]=g;slot_of[j]=(uint16_t)i;++n;
  dc_level_profile.goal_samples+=dc_level_profile_pcs.count[i];}
 /* each registered function's buckets (a bucket may start up to 31 bytes before it) */
 for(walked=0;record && walked<rt->code_registry_count;++walked){
  uint32_t r[4];const void *q=dc_goal_resolve(rt,record,16);unsigned lo=0,hi=n;
  if(!q)break;
  memcpy(r,q,16);
  while(lo<hi){unsigned mid=(lo+hi)/2u;if(at_goal[mid]+32u<=r[0])lo=mid+1u;else hi=mid;}
  for(i=lo;i<n && at_goal[i]<r[0]+r[1];++i){uint32_t c=dc_level_profile_pcs.count[slot_of[i]];unsigned k;
   if(!c)continue;
   for(k=0;k<dc_level_profile.functions && dc_level_profile.f[k].symbol!=r[2];++k){}
   if(k==dc_level_profile.functions){
    const char *name;unsigned m;
    if(k>=PROFILE_FUNCS)continue;
    dc_level_profile.f[k].symbol=r[2];dc_level_profile.f[k].count=0;
    name=r[2]?dc_goal_symbol_name(rt,r[2]):NULL;
    for(m=0;m<27u && name && name[m];++m)dc_level_profile.f[k].name[m]=name[m];
    dc_level_profile.f[k].name[m]=0;
    ++dc_level_profile.functions;}
   dc_level_profile.f[k].count+=c;
   dc_level_profile_pcs.count[slot_of[i]]=0;  /* named: not counted twice */
  }
  record=r[3];
 }
 for(i=0;i<n;++i)dc_level_profile.unnamed+=dc_level_profile_pcs.count[slot_of[i]];
 free(at_goal);
 /* what is left in the table is native code (and unnamed GOAL buckets, now 0) */
 rt->error=prior;
 dc_level_profile.state=2;
}
static void time_stage(unsigned stage){
 uint64_t now=timer_us_gettime64();uint32_t us=(uint32_t)(now-time_at);
 dc_level_frame_timing.sum_us[stage]+=us;
 if(us>dc_level_frame_timing.max_us[stage])dc_level_frame_timing.max_us[stage]=us;
 time_at=now;
}
void dc_level_time_dispatch(uint32_t us){
 dc_level_frame_timing.sum_us[14]+=us;
 if(us>dc_level_frame_timing.max_us[14])dc_level_frame_timing.max_us[14]=us;
}
static dc_render_catalog catalog;
static dc_render_gpu gpu;
static dc_render_base_bank bank;
static dc_render_block_cache cache;
static dc_render_draw_window window;
static dc_instance_package pkg;
static dc_instance_cells cells;
static dc_instance_material *materials;
static float (*view)[3],(*bounds)[4];
static int ready;
/* The package's KOS block, taken at boot while the heap is still one piece
 * (dc_level_draw_reserve); later, freed temporaries can leave no 652 KB run. */
static unsigned char *package_memory;
static uint32_t reserve_bytes;  /* package_memory's size: PACKAGE_RESERVE, or a larger package's */
/* One block, reserved at boot while the heap is one piece and kept for every
 * level: a level's instance package goes in it when it fits (Geyser Rock
 * 652,800 bytes, Sandover 722,064; after a level change the heap has no run
 * that long), and its cell pack after it when that fits too (Geyser Rock's
 * 170,344 bytes do, so its KOS heap use is what it was with a block of its own;
 * Sandover's 388,416 do not, and its cells are read from the disc). 1,152 KiB
 * here made the boot's own module links fail: each takes a 128 KB
 * symbol-table snapshot, and the heap left had no such run. Precursor Basin's
 * package is 887,288 bytes. */
enum {PACKAGE_RESERVE=1184u*1024u};  /* Citadel's package is 1,182,752 bytes; reserved at boot, while one block that large is still free */
/* The KOS heap blocks the open level holds: its instance package and cell pack. */
static unsigned char *package_data,*cells_pack;
static int boot_released,sprites_opened;
/* A test's way to look from somewhere: eye [1..3] (meters), yaw [4], pitch [5], then [0] nonzero. */
volatile float dc_level_draw_view[6];
volatile uint32_t dc_level_reserve_probe[4];  /* free KOS heap, largest block found, sbrk top, reserved */
static FILE *open_level(const char *name){
 char path[64];snprintf(path,sizeof path,"%s/%s",root,name);return fopen(path,"rb");
}
/* Read with KOS's own file calls: the boot reserves the package's block
 * before the slab (and its file tokens) exists. */
static int load_head(void){
 char path[64];file_t fd;unsigned char magic[4];int ok;
 if(head_loaded)return 1;
 snprintf(path,sizeof path,"%s/LEVEL.DRH",root);
 if((fd=fs_open(path,O_RDONLY))<0)return 0;
 ok=fs_read(fd,magic,4)==4 && (!memcmp(magic,"DRH1",4) || !memcmp(magic,"DRH2",4)) && fs_read(fd,&head,sizeof head)==(ssize_t)sizeof head &&
    head.material_slots && head.material_slots<=MATERIAL_SLOTS_MAX && !head.source_sha[64] &&
    fs_read(fd,material_map,head.material_slots*sizeof *material_map)==(ssize_t)(head.material_slots*sizeof *material_map);
 window_half=14u;
 /* version 2: the window half width (meters) after the material map, at a 4-byte boundary */
 if(ok && magic[3]=='2'){uint32_t pad=(head.material_slots&1u)*2u,h=0;unsigned char z[2];
   ok=(!pad || fs_read(fd,z,pad)==(ssize_t)pad) && fs_read(fd,&h,4)==4 && h>=4u && h<=32u;window_half=h;}
 fs_close(fd);
 return head_loaded=ok;
}
void dc_level_draw_reserve(void){
 if(package_memory || !load_head())return;
 reserve_bytes=FLY_PACKAGE_BYTES>PACKAGE_RESERVE?FLY_PACKAGE_BYTES:PACKAGE_RESERVE;
 package_memory=dc_level_heap_alloc(reserve_bytes);
 if(!package_memory)reserve_bytes=0;
 dc_level_reserve_probe[0]=dc_level_heap_free();dc_level_reserve_probe[3]=package_memory!=NULL;
 {extern void *sbrk(int);dc_level_reserve_probe[2]=(uint32_t)(uintptr_t)sbrk(0);}
 if(!package_memory){uint32_t size=FLY_PACKAGE_BYTES;void *p;
  while(size>4096u && !(p=malloc(size)))size-=size/16u;
  if(size>4096u){dc_level_reserve_probe[1]=size;free(p);}}
}
#define CHECK(a,b,name) do{if(!dc_level_draw_check((uint64_t)(a),(uint64_t)(b),name))return 0;}while(0)
static void pvr_fault(uint32_t code,void *context){(void)code;(void)context;++dc_level_draw_metrics.pvr_errors;}
static uint32_t named(dc_goal_runtime *rt,const char *name){
 enum dc_goal_error prior=rt->error;uint32_t s=dc_goal_find(rt,name),v=s?dc_goal_symbol_value(rt,s):0;
 rt->error=prior;return v;
}
volatile uint32_t dc_level_draw_metrics_cells_on_disc;  /* 1: the level's cells are read from the disc */
static int initialize(void){
 FILE *file;const char *error;unsigned char *data;uint32_t slot,needed=0;int mapped=1,read,textures=1;
 static const uint32_t events[]={ASIC_EVT_PVR_ISP_OUTOFMEM,ASIC_EVT_PVR_STRIP_HALT,
  ASIC_EVT_PVR_PARAM_OUTOFMEM,ASIC_EVT_PVR_OPB_OUTOFMEM,ASIC_EVT_PVR_TA_INPUT_ERR,ASIC_EVT_PVR_TA_INPUT_OVERFLOW};
 if(!boot_released && !dc_level_draw_release_boot(NULL))return 0;
 boot_released=1;
 for(slot=0;slot<sizeof events/sizeof events[0];++slot){
  asic_evt_set_handler(events[slot],pvr_fault,NULL);asic_evt_enable(events[slot],ASIC_IRQ_DEFAULT);
 }
 CHECK(load_head(),1,"level draw header LEVEL.DRH reads from the disc");
 file=open_level("MANIFEST.DRM");
 CHECK(file!=NULL,1,"level draw manifest opens from the disc");
 error=dc_render_catalog_load(file,&catalog);read=fclose(file);
 CHECK(error==NULL && read==0,1,error?error:"level draw manifest closes");
 for(slot=0;slot<catalog.texture_count;++slot){
  dc_render_texture t;
  if(!dc_render_texture_get(&catalog,slot,&t)){textures=0;break;}
  if(t.format!=2u)needed+=(t.bytes+35u)&~31u;  /* KOS PVR rounds each request+4 to 32 */
 }
 CHECK(textures,1,"level draw texture entries");
 CHECK(pvr_mem_available()>=needed+4096u,1,"level draw VRAM fits the DMA loan and Geyser Rock's textures");
 error=dc_render_gpu_make(&catalog,&gpu);CHECK(error==NULL,1,error);
 dc_level_draw_metrics.texture_bytes=gpu.bytes;dc_level_draw_metrics.vram_after_textures=pvr_mem_available();
 error=dc_render_base_bank_make(&catalog,&gpu,&bank);CHECK(error==NULL,1,error);
 error=dc_render_catalog_drop_pixels(&catalog);CHECK(error==NULL,1,error);
 error=dc_render_block_cache_make_draw(&catalog,root,fly_source_sha,FLY_CACHE_BUDGET+CACHE_SLACK,&cache);
 CHECK(error==NULL,1,error);
 error=dc_render_draw_window_make(&window,FLY_WINDOW_FACES+FACE_SLACK,FLY_WINDOW_VERTICES+FACE_SLACK,FLY_WINDOW_REMAP+2u*FACE_SLACK);
 CHECK(error==NULL,1,error);
 /* The package is read once and kept: the KOS heap holds it, leaving the slab
  * to the block cache, which reads terrain as the camera moves. */
 /* A package past the reserve (Citadel: 1,182,752 bytes) trades the reserve for
  * a block its size: freed, the reserve's block joins the free space beside it,
  * where the larger one may fit when no fresh block that large is left. */
 if(package_memory && FLY_PACKAGE_BYTES>reserve_bytes){unsigned char *grown;
  dc_level_heap_release(package_memory);
  if((grown=dc_level_heap_alloc(FLY_PACKAGE_BYTES))){package_memory=grown;reserve_bytes=FLY_PACKAGE_BYTES;}
  else if(!(package_memory=dc_level_heap_alloc(reserve_bytes)))reserve_bytes=0;}
 data=package_memory && FLY_PACKAGE_BYTES<=reserve_bytes?package_memory:dc_level_heap_alloc(FLY_PACKAGE_BYTES);
 CHECK(data!=NULL,1,"level draw package KOS heap allocation");package_data=data;
 file=open_level("PACKAGE.DCI");CHECK(file!=NULL,1,"level draw package opens from the disc");
 read=fread(data,1,FLY_PACKAGE_BYTES,file)==FLY_PACKAGE_BYTES&&fgetc(file)==EOF&&!ferror(file);
 read=fclose(file)==0&&read;CHECK(read,1,"level draw package size");
 CHECK(crc32(0,data,FLY_PACKAGE_BYTES),FLY_PACKAGE_CRC,"level draw package CRC");
 error=dc_instance_package_open(data,FLY_PACKAGE_BYTES,&pkg);CHECK(error==NULL,1,error);
 error=dc_instance_cells_make(&cells,root,16.0,FLY_INSTANCE_RECORDS+128u);CHECK(error==NULL,1,error);
 /* Every instance cell, read once and kept on the KOS heap (cells.pak, 170 KB):
  * walking opened a cell file or two most frames, 17-51 ms each. */
 /* The pack goes in the package's reserved block when the package leaves room
  * for it, else the KOS heap; with neither (Sandover: 722 KB of package and
  * 388 KB of cells) cells are read from the disc as the camera reaches them. */
 {long bytes=0;unsigned char *pack=NULL;uint32_t used=(FLY_PACKAGE_BYTES+31u)&~31u;
  file=open_level("CELLS.PAK");CHECK(file!=NULL,1,"level draw cell pack opens from the disc");
  read=!fseek(file,0,SEEK_END)&&(bytes=ftell(file))>8&&bytes<1048576&&!fseek(file,0,SEEK_SET);
  if(read && data==package_memory && used+(uint32_t)bytes<=reserve_bytes)pack=package_memory+used;
  else if(read){pack=dc_level_heap_alloc((size_t)bytes);cells_pack=pack;}
  read=pack&&fread(pack,1,(size_t)bytes,file)==(size_t)bytes;
  fclose(file);
  dc_level_draw_metrics_cells_on_disc=!read;
  if(read){error=dc_instance_cells_use_pack(&cells,pack,(size_t)bytes);CHECK(error==NULL,1,error);}
  else {dc_level_heap_release(cells_pack);cells_pack=NULL;}}
 view=memalign(32,(size_t)pkg.max_proto_verts*sizeof *view);CHECK(view!=NULL,1,"level draw view slab allocation");
 bounds=memalign(32,(size_t)pkg.proto_count*sizeof *bounds);CHECK(bounds!=NULL,1,"level draw bounds slab allocation");
 dc_instance_bounds(&pkg,bounds);pkg.bounds=(const float (*)[4])bounds;
 materials=calloc(FLY_MATERIAL_SLOTS,sizeof *materials);CHECK(materials!=NULL,1,"level draw material slab allocation");
 for(slot=0;slot<FLY_MATERIAL_SLOTS;++slot){
  uint16_t c=fly_material_map[slot];if(c==0xffffu)continue;
  if(c>=bank.count){mapped=0;break;}
  materials[slot]=(dc_instance_material){&bank.headers[c],bank.materials[c].list,!(bank.materials[c].flags&64u)};
 }
 CHECK(mapped,1,"level draw material map inside catalog");
 {char path[64];
  snprintf(path,sizeof path,"%s/MODELS.DSK",root);
  CHECK(dc_level_models_open(path),1,"level draw model bundle opens from the disc");
  /* particle textures are the game's, not a level's: opened once */
  if(!sprites_opened){snprintf(path,sizeof path,"%s/SPRITES.DSK",root);dc_level_sprites_open(path);
   dc_level_hud_open("/cd/FONTS.DSK");sprites_opened=1;}}  /* the font is the game's: at the disc's root */  /* particles; a disc without it draws none */
 dc_level_heap_mark_load(root+4,dc_level_draw_metrics.frames);  /* past "/cd/" */
 ready=1;return 1;
}
/* The resident level is going (level_dgo_rpc.c names the next one): its
 * models, textures, instance package and cell pack are given back, and the
 * slab, which holds everything else of the renderer, starts empty. The next
 * frame opens the level `directory` names (a folder of /cd). */
void dc_arena_slab_init(void *,uint32_t);
void dc_level_draw_slab_reset(void);
volatile struct {uint32_t opens,closes,vram_before,vram_after,heap_before,heap_after;char directory[24];} dc_level_draw_switch;
void dc_level_draw_open(const char *directory){
 char next[40];
 snprintf(next,sizeof next,"/cd/%s",directory);
 if(!strcmp(next,root))return;  /* already the open (or pending) level: a reload keeps its renderer */
 dc_level_draw_switch.vram_before=pvr_mem_available();dc_level_draw_switch.heap_before=dc_level_heap_free();
 if(ready || head_loaded){
  dc_level_models_close();
  dc_render_gpu_free(&gpu);
  if(package_data!=package_memory)dc_level_heap_release(package_data);  /* the reserved block stays */
  dc_level_heap_release(cells_pack);
  package_data=cells_pack=NULL;
  if(boot_released)dc_level_draw_slab_reset();
  memset(&catalog,0,sizeof catalog);memset(&bank,0,sizeof bank);memset(&cache,0,sizeof cache);
  memset(&window,0,sizeof window);memset(&pkg,0,sizeof pkg);memset(&cells,0,sizeof cells);
  view=NULL;bounds=NULL;materials=NULL;ready=0;head_loaded=0;
  ++dc_level_draw_switch.closes;
 }
 memcpy(root,next,sizeof root);
 snprintf((char *)dc_level_draw_switch.directory,sizeof dc_level_draw_switch.directory,"%s",directory);
 ++dc_level_draw_switch.opens;
 dc_level_draw_switch.vram_after=pvr_mem_available();dc_level_draw_switch.heap_after=dc_level_heap_free();
}
/* A clear scene while the game camera is not yet valid (boot, early frames). */
static int clear(void){
 CHECK(pvr_wait_ready(),0,"level draw PVR ready for a clear");
 pvr_scene_begin();pvr_set_bg_color(.05f,.1f,.2f);
 CHECK(pvr_scene_finish(),0,"level draw clear submitted");
 ++dc_level_draw_metrics.cleared;return 1;
}
/* The camera master's slave cameras (+116, +120: ppointers): the distinct states
 * the first one passes through and the frame each first appears.
 * --dump dc_level_slave_probe 224 */
volatile struct { uint32_t count,pad;struct {char state[24];uint32_t frame,pad;} row[7]; } dc_level_slave_probe;
static void slave_sample(dc_goal_runtime *rt){
 enum dc_goal_error prior=rt->error;uint32_t master=named(rt,"*camera*"),pp=0,slave=0,state=0;const unsigned char *q;const char *name;unsigned i,k;
 if(master && master!=rt->s7 && (q=dc_goal_resolve(rt,master+116u,4)))memcpy(&pp,q,4);
 if(pp && pp!=rt->s7 && (q=dc_goal_resolve(rt,pp,4)))memcpy(&slave,q,4);
 if(slave && slave!=rt->s7 && (q=dc_goal_resolve(rt,slave+52u,4)))memcpy(&state,q,4);
 name=state>4u && state!=rt->s7?dc_goal_symbol_name(rt,*(const uint32_t *)dc_goal_resolve(rt,state,4)):NULL;
 rt->error=prior;
 if(!name)return;
 for(i=0;i<dc_level_slave_probe.count;++i)if(!strncmp((const char *)dc_level_slave_probe.row[i].state,name,23))return;
 if(i>=7)return;
 for(k=0;k<23 && name[k];++k)dc_level_slave_probe.row[i].state[k]=name[k];
 dc_level_slave_probe.row[i].frame=dc_level_draw_metrics.frames;dc_level_slave_probe.count=i+1;
}
static int draw_frame(dc_goal_runtime *rt){
 static const int lists[]={PVR_LIST_OP_POLY,PVR_LIST_PT_POLY,PVR_LIST_TR_POLY};
 uint32_t camera=named(rt,"*math-camera*"),type=named(rt,"math-camera"),i;int ok=1;
 dc_live_pose pose;dc_game_camera c;const char *error;dc_render_query query;
 dc_render_base_frame frame={0};dc_render_base_stats base={0};dc_instance_stats inst={0};pvr_stats_t stats;
 dc_render_camera rc;dc_instance_camera ic;
 ++dc_level_draw_metrics.frames;
 time_frame_start=time_at=timer_us_gettime64();
 dc_res_native_ps2_particles(rt);
 dc_level_player_sample(rt);
 dc_level_actors_sample(rt);
 dc_level_str_sample(rt);
 dc_level_sound_frame(rt);
 slave_sample(rt);
 time_stage(0);
 if(!camera || !type || !dc_live_read(rt,camera,type,&pose) || !dc_live_convert(&pose,TARGET_DISTANCE_M,&c))
  {rt->error=DC_GOAL_OK;return clear();}
 ++dc_level_draw_metrics.camera_reads;
 if(dc_level_draw_view[0]!=0){  /* a test's own view */
  float cp=cosf(dc_level_draw_view[5]),f[3]={-cp*sinf(dc_level_draw_view[4]),sinf(dc_level_draw_view[5]),cp*cosf(dc_level_draw_view[4])};unsigned k;
  c.yaw=dc_level_draw_view[4];c.pitch=dc_level_draw_view[5];
  for(k=0;k<3;++k){c.eye[k]=dc_level_draw_view[k+1u];c.target[k]=c.eye[k]+c.distance*f[k];}
 }
 dc_level_draw_metrics.last_eye[0]=c.eye[0];dc_level_draw_metrics.last_eye[1]=c.eye[1];dc_level_draw_metrics.last_eye[2]=c.eye[2];
 dc_level_draw_metrics.last_yaw=c.yaw;dc_level_draw_metrics.last_pitch=c.pitch;
 if(dc_level_draw_metrics.frames<=192u){unsigned k;for(k=0;k<3;++k)dc_level_draw_metrics.eye[dc_level_draw_metrics.frames-1u][k]=c.eye[k];}
 if(!ready && !initialize())return 0;
 rc=(dc_render_camera){{c.target[0],c.target[1],c.target[2]},c.yaw,c.pitch,c.distance};
 ic=(dc_instance_camera){c.target[0],c.target[1],c.target[2],c.yaw,c.pitch,c.distance,DRAW_DISTANCE_M,LOD_BIAS,SIZED_DISTANCE_M};
 query=(dc_render_query){(double)c.target[0]-WINDOW_HALF_M,(double)c.target[2]-WINDOW_HALF_M,
                         (double)c.target[0]+WINDOW_HALF_M,(double)c.target[2]+WINDOW_HALF_M};
 time_at=timer_us_gettime64();
 error=dc_instance_cells_update(&cells,&pkg,ic.tx,ic.tz,ic.draw_distance);CHECK(error==NULL,1,error);
 time_stage(1);
 /* The window is built WINDOW_MARGIN_M wider than the 14 m asked for and kept
  * while it still covers that: an exact window was merged again on every
  * frame the target moved (about 18 ms), now once every few meters. */
 if(!(window.valid&&window.coverage.x0<=query.x0&&window.coverage.x1>=query.x1&&
      window.coverage.z0<=query.z0&&window.coverage.z1>=query.z1)){
  dc_render_query wide={query.x0-WINDOW_MARGIN_M,query.z0-WINDOW_MARGIN_M,query.x1+WINDOW_MARGIN_M,query.z1+WINDOW_MARGIN_M};
  error=dc_render_block_cache_window(&cache,&catalog,&wide,&window);
 }else error=NULL;
 CHECK(error==NULL,1,error?error:"level draw terrain window");
 /* Read ahead: the sector files of a window WINDOW_AHEAD_M wider still that
  * the cache does not hold go to the read-ahead thread, each time the target
  * has moved a meter, so the next rebuild finds them in memory. */
 {static float ahead_x=1e30f,ahead_z=1e30f;
  float mx=c.target[0]-ahead_x,mz=c.target[2]-ahead_z;
  dc_level_prefetch_frame();
  if(mx*mx+mz*mz>=1.f){
   const double reach=WINDOW_MARGIN_M+WINDOW_AHEAD_M;uint32_t n=0,k;
   dc_render_query far={query.x0-reach,query.z0-reach,query.x1+reach,query.z1+reach};
   ahead_x=c.target[0];ahead_z=c.target[2];
   /* the catalog's sectors themselves: dc_render_window_entries caps a
    * window at 11 cells an axis, and this one is wider */
   for(k=0;k<catalog.sector_count;++k){dc_render_entry e;double cell=(double)catalog.cell_size,x0,z0;char path[64];
    if(!dc_render_entry_get(&catalog,k,&e))break;
    x0=(double)e.ix*cell;z0=(double)e.iz*cell;
    if(x0>far.x1||x0+cell<far.x0||z0>far.z1||z0+cell<far.z0||dc_render_block_cache_holds(&cache,&e))continue;
    snprintf(path,sizeof path,"%s/sectors/%" PRId32 "_%" PRId32 ".drx",root,e.ix,e.iz);
    dc_level_prefetch_request(path);++n;}
  }}
 time_stage(2);
 error=dc_render_base_frame_make_draw(&window,&bank,&frame);CHECK(error==NULL,1,error);
 time_stage(3);
 CHECK(window.count==0 || dc_render_draw_window_prepare(&window,&rc),1,"level draw terrain prepare");
 time_stage(4);
 dc_level_models_frame(rt,&ic);
 time_stage(5);
 CHECK(pvr_wait_ready(),0,"level draw PVR ready between GOAL frames");
 time_stage(6);
 pvr_scene_begin();pvr_set_bg_color(.45f,.62f,.80f);
 for(i=0;i<sizeof lists/sizeof lists[0];++i){
  ok&=pvr_list_begin(lists[i])==0;
  if(lists[i]==PVR_LIST_OP_POLY)ok&=dc_level_ocean_draw(rt,&ic,c.eye);
  {uint64_t t0=timer_us_gettime64();
   if(window.count)ok&=dc_render_base_draw_fast(&bank,&frame,lists[i],&base);
   dc_level_frame_timing.base_us[i]+=(uint32_t)(timer_us_gettime64()-t0);}
  {uint32_t s0=inst.submitted,t0=inst.triangles;uint64_t i0=timer_us_gettime64();
   if(lists[i]!=PVR_LIST_TR_POLY)ok&=dc_instance_draw_list(&pkg,&ic,view,&inst,lists[i],materials,FLY_MATERIAL_SLOTS);
   dc_level_frame_timing.instance_us[i]+=(uint32_t)(timer_us_gettime64()-i0);
   dc_level_frame_timing.submitted[i]+=inst.submitted-s0;
   if(lists[i]==PVR_LIST_OP_POLY){unsigned k;for(k=0;k<4;++k)dc_level_frame_timing.lods[k]+=inst.lod_instances[k];}dc_level_frame_timing.triangles[i]+=inst.triangles-t0;}
  {uint64_t m0=timer_us_gettime64();uint32_t us;
   ok&=dc_level_models_draw(rt,&ic,lists[i]);
   if(lists[i]==PVR_LIST_TR_POLY)ok&=dc_level_sprites_draw(rt,&ic)&dc_level_hud_draw(rt)&dc_level_fade_draw(rt);
   us=(uint32_t)(timer_us_gettime64()-m0);dc_level_frame_timing.sum_us[13]+=us;
   if(us>dc_level_frame_timing.max_us[13])dc_level_frame_timing.max_us[13]=us;}
  ok&=pvr_list_finish()==0;
  time_stage(7u+i);
 }
 ok&=pvr_scene_finish()==0;
 dc_level_models_end_frame();
 CHECK(ok&&base.invalid==0&&inst.invalid==0,1,"level draw frame submitted without invalid geometry");
 /* No wait for the TA or the render here: they finish while the next GOAL
  * frame runs, and the next draw waits for the PVR before its scene (stage
  * 6). Waiting here cost about 13 ms of every frame. */
 time_stage(10);
 time_stage(11);
 {uint32_t n=dc_level_frame_timing.frames++,goal=time_last_end?(uint32_t)(time_frame_start-time_last_end):0;
  if(time_last_end){dc_level_frame_timing.sum_us[12]+=goal;if(goal>dc_level_frame_timing.max_us[12])dc_level_frame_timing.max_us[12]=goal;}
  {uint32_t from=dc_level_time_from,k=n-(from&&n>=from?from:0);static uint32_t walks;
   profile_rt=rt;
   if(from&&n>=from&&k==TIME_FRAMES-1u&&dc_level_profile.state==1)profile_stop(rt);
   if((!from||n>=from)&&k<TIME_FRAMES){
    dc_level_frame_timing.frame_us[k]=(uint32_t)(time_at-time_frame_start);dc_level_frame_timing.goal_us[k]=goal;
    dc_level_frame_timing.code_walks[k]=(uint16_t)(dc_goal_code_walks-walks);}
   walks=dc_goal_code_walks;
   if(from&&n+1u==from){unsigned j;  /* the window starts with the next frame */
    for(j=0;j<TIME_STAGES;++j)dc_level_frame_timing.sum_us[j]=dc_level_frame_timing.max_us[j]=0;
    for(j=0;j<3;++j)dc_level_frame_timing.submitted[j]=dc_level_frame_timing.triangles[j]=0;
    for(j=0;j<4;++j)dc_level_frame_timing.lods[j]=0;
    for(j=0;j<3;++j)dc_level_frame_timing.instance_us[j]=dc_level_frame_timing.base_us[j]=0;
    dc_level_frame_timing.pad=from;
    profile_start();
    {volatile uint32_t *w=(volatile uint32_t *)&dc_goal_process_time;for(j=0;j<sizeof dc_goal_process_time/4u;++j)w[j]=0;}
    dc_goal_process_time.on=1;}}
  time_last_end=time_at;}
 CHECK(pvr_get_stats(&stats),0,"level draw PVR stats");
 if((uint32_t)stats.vtx_buffer_used_max>dc_level_draw_metrics.max_vertex_bytes)
  dc_level_draw_metrics.max_vertex_bytes=(uint32_t)stats.vtx_buffer_used_max;
 CHECK(dc_level_draw_metrics.pvr_errors,0,"level draw frame PVR errors");
 CHECK(dc_arena_slab_failures,0,"level draw frame slab has no failed requests");
 dc_level_draw_metrics.last_window_faces=window.count;
 dc_level_draw_metrics.last_instances=inst.drawn_instances;dc_level_draw_metrics.last_triangles=inst.triangles;
 if(window.count>dc_level_draw_metrics.max_faces)dc_level_draw_metrics.max_faces=window.count;
 if(inst.drawn_instances>dc_level_draw_metrics.max_instances)dc_level_draw_metrics.max_instances=inst.drawn_instances;
 if(inst.triangles>dc_level_draw_metrics.max_triangles)dc_level_draw_metrics.max_triangles=inst.triangles;
 dc_level_draw_metrics.slab_high_water=dc_arena_slab_high_water;
 dc_level_heap_sample(dc_level_draw_metrics.frames);
 ++dc_level_draw_metrics.drawn;return 1;
}
int dc_level_draw_frame(dc_goal_runtime *rt){
 int r;profile_drawing=1;r=draw_frame(rt);profile_drawing=0;return r;
}
/* Frame pacing for the play ELF (AI-assisted). After each draw the frame is
 * held to a whole number of vertical blanks, its target: 2 (30 a second), 3
 * (20) or 4 (15), so motion is even. The target rises after two frames in a
 * row whose work alone took more blanks than it, and falls after 64 frames
 * whose work all fit in one blank fewer. The game's own clock (__read-ee-
 * timer, dc_goal_clock_pace) then steps once a frame by the blanks the frame
 * took, 16.5 ms each: display-frame-start's whole frames, floor(count /
 * *ticks-per-frame*) + 1, come out as exactly that many, where the real
 * clock gave one more whenever a frame was a little over a whole number (a
 * 35 ms frame counted as 3, 50 ms of game time). The wait is not part of the
 * timing's GOAL frame (stage 12) nor sampled by the profile. Metrics:
 * --dump dc_level_pace_metrics 48 */
volatile struct {
 uint32_t frames,target,raised,lowered,overruns;  /* overruns: frames whose work passed the target */
 uint32_t at_target[5];                           /* frames that ended at 1, 2, 3, 4, more blanks */
 uint32_t wait_us,pad;
} dc_level_pace_metrics;
static volatile uint32_t pace_blanks;
extern volatile uint32_t dc_anim_lod_on,dc_anim_frame;  /* res_native.c */
static volatile uint32_t pace_frame_blank;
/* A game frame that has not ended after 600 blanks (10 s) while the profile
 * samples: the profile is closed from here, so its GOAL buckets get their
 * functions' names and a stall shows where it spins (AI-assisted). */
static void pace_blank(uint32_t code,void *data){
 (void)code;(void)data;++pace_blanks;
 if(dc_level_profile.state==1 && profile_rt && pace_frame_blank && pace_blanks-pace_frame_blank>600u)profile_stop(profile_rt);
}
void dc_level_pace(void){
 static int ready;static uint32_t last,target=2,over,fits;static uint64_t game_ns;
 uint32_t work,took;uint64_t t0;
 if(!ready){
  if(vblank_handler_add(pace_blank,NULL)<0)return;
  ready=1;last=pace_blanks;game_ns=dc_goal_clock_ns();dc_goal_clock_pace(game_ns);dc_level_pace_metrics.target=target;
  dc_anim_lod_on=1;return;  /* res_native.c: distant actors' joints at half rate */
 }
 /* work: blanks that passed during the frame's work, so it took between work
  * and work + 1 of them. work >= target: it missed its blank; work + 2 <=
  * target: it would have made the blank before. */
 work=pace_blanks-last;
 if(work>=target){
  ++dc_level_pace_metrics.overruns;fits=0;
  if(++over>=2u && target<4u){target=work+1u<4u?work+1u:4u;++dc_level_pace_metrics.raised;over=0;}
 }else{
  over=0;
  if(target>2u && work+2u<=target){if(++fits>=64u){--target;++dc_level_pace_metrics.lowered;fits=0;}}
  else fits=0;
 }
 t0=timer_us_gettime64();profile_pacing=1;
 /* on the interrupt's count alone: vid_waitvbl polls the register and can
  * return before the handler counts that blank, and a second call then waits
  * a whole frame more */
 while(pace_blanks-last<target)thd_pass();
 profile_pacing=0;
 dc_level_pace_metrics.wait_us+=(uint32_t)(timer_us_gettime64()-t0);
 took=pace_blanks-last;last+=took;
 ++dc_level_pace_metrics.frames;++dc_anim_frame;dc_level_pace_metrics.target=target;++dc_level_pace_metrics.at_target[took<5u?took-1u:4u];
 game_ns+=(uint64_t)(took<8u?took:8u)*16500000u;
 dc_goal_clock_pace(game_ns);
 time_last_end=timer_us_gettime64();  /* the next GOAL frame starts after the wait */
 pace_frame_blank=pace_blanks;
}
int dc_level_draw_finish(void){
 dc_level_draw_metrics.slab_high_water=dc_arena_slab_high_water;dc_level_draw_metrics.slab_failures=dc_arena_slab_failures;
 CHECK(dc_level_draw_metrics.drawn>0,1,"level draw drew Geyser Rock from the game camera");
 CHECK(dc_level_draw_metrics.max_faces+dc_level_draw_metrics.max_triangles>0,1,"level draw frames contain geometry");
 CHECK(dc_arena_slab_failures,0,"level draw all renderer allocations stayed in the slab");
 CHECK(dc_level_draw_metrics.pvr_errors,0,"level draw no PVR overflow");
 CHECK(dc_level_model_metrics.load_failures,0,"level models load and validate from the bundle");
 CHECK(dc_level_model_metrics.bind_checked>0,1,"level models compared bundle and game bind-poses");
 CHECK(dc_level_model_metrics.bind_error_ppm<1000u,1,"level models bundle joints are the game's joints");
 CHECK(dc_level_model_metrics.jak_frames>0,1,"level models drew Jak from the game's joints");
 CHECK(dc_level_model_metrics.actor_frames>0,1,"level models drew actors from the game's joints");
 CHECK(dc_level_model_metrics.daxter_frames>0,1,"level models drew Daxter on Jak's shoulder");
 CHECK(dc_level_model_metrics.invalid,0,"level models no invalid clip");
 /* Jak walks on Geyser Rock's original collision: the scripted stick takes him
  * from target-stance to target-walk (a go from a trans hook) along the hilltop,
  * he covers ground, stays within 1.5 m of his start height (the hill rises
  * about 0.7 m that way), is on a surface for most of the walk, and the
  * collision reports ground under him (onground: a floor contact under the
  * foot sphere) for most frames. */
 {dc_level_walk w;dc_level_player_walk(&w);
  dc_level_draw_metrics.walk_frames=w.walk_frames;dc_level_draw_metrics.walk_travel_cm=(uint32_t)(w.travel*100.f);
  CHECK(w.walk_frames>=15u,1,"level Jak walked from the stick (target-walk)");
  CHECK(w.travel>=2.f,1,"level Jak travelled at least 2 m");
  CHECK(w.below<=1.5f && w.above<=1.5f,1,"level Jak stayed on the hilltop (within 1.5 m of his start height)");
  CHECK(w.walk_onsurf*3u>=w.walk_frames*2u,1,"level Jak on a surface for two thirds of his walk");
  CHECK(w.onground_frames*2u>=w.frames,1,"level Jak on the ground (onground) for most frames");}
 /* Streaming: the STR server reads the game text from the disc and the C
  * kernel's link makes it an object; any spooled animation chunk the game asks
  * for (Jak's idle, after 30 game seconds with no hint talking) is read and
  * linked, and a buffer it fills becomes 'active. */
 {dc_level_str_counts s;dc_level_str_summary(&s);
  CHECK(s.files>=1u && s.linked>=1u,1,"level STR server read and linked the game text");
  CHECK(s.link_errors,0,"level every streamed object linked");
  CHECK(s.chunk_served<=s.chunk_requests && s.chunk_served+1u>=s.chunk_requests,1,"level every spooled chunk asked for after the spool heaps moved was served (one may be in flight)");
  CHECK(s.chunk_requests==0u || s.active_frames>0u,1,"level a served spooled animation became active");}
 /* Dialogue: the sound loader answers version 2.0, a hint's spool- line is
  * found in VAGDIR and played from VAGWAD on the AICA, *sound-iop-info* follows
  * it, and it ends after its length. */
 {dc_level_sound_counts d;dc_level_sound_summary(&d);
  CHECK(d.irx_calls,1,"level sound loader answered the IRX version (2.0)");
  CHECK(d.streams>=1u && d.ended>=1u,1,"level a dialogue line streamed and ended");
  CHECK(d.missing,0,"level every dialogue line asked for is on the disc");
  CHECK(d.errors==0u && d.pcm_bytes>0u,1,"level the dialogue played on the AICA stream");}
 {dc_level_sfx_counts e;dc_level_sfx_summary(&e);
  CHECK(e.banks_loaded>=2u && e.load_errors==0u && e.missing==0u,1,"level effect banks (common and the level's) load into sound RAM");
  CHECK(e.channels>0u,1,"level effect channels reserved beside the dialogue stream");
  CHECK(e.tones>0u,1,"level effects the game played keyed AICA channels");}
 /* Music: the level's bank loads, the sequencer starts it, and its notes key
  * AICA channels with no sequencer error (level_music.c). */
 CHECK(dc_level_music.loads>=1u && dc_level_music.load_errors==0u && dc_level_music.missing==0u,1,"level the music bank loads into sound RAM");
 CHECK(dc_level_music.starts>=1u && dc_level_music.tones>0u,1,"level the music started and keyed AICA channels");
 CHECK(dc_level_music.seq_errors,0,"level the music sequencer ran without an error");
 return 1;
}
#undef CHECK

/* Results on the TV for real hardware (AI-assisted): when the run ends, on an
 * unhandled exception, or after 90 s without a check or a frame, the level ELF
 * shows what it measured in the BIOS font, for a photo. t is runtime_main.c's
 * dc_backend: words 2-5 state, total, passed, failed case; 8-11 observed and
 * expected; the description from byte 48. A on a controller turns the page. */
static const volatile uint32_t *results_t;
static kthread_t *results_main;
static volatile int results_shown;
static uint64_t results_start_ms;
static int results_row;
static uint32_t median_of(const volatile uint32_t *v,unsigned from,unsigned to){
 uint32_t a[TIME_FRAMES];unsigned n=0,i,j;
 for(i=from;i<to&&i<TIME_FRAMES&&i<dc_level_frame_timing.frames-dc_level_frame_timing.pad;++i)a[n++]=v[i];
 if(!n)return 0;
 for(i=1;i<n;++i){uint32_t x=a[i];for(j=i;j&&a[j-1]>x;--j)a[j]=a[j-1];a[j]=x;}
 return n&1?a[n/2]:(a[n/2-1]+a[n/2])/2u;
}
static void line(uint16_t colour,const char *format,...) __attribute__((format(printf,2,3)));
static void line(uint16_t colour,const char *format,...){
 char text[56];va_list args;
 if(results_row>=19)return;
 va_start(args,format);vsnprintf(text,sizeof text,format,args);va_end(args);
 bfont_set_foreground_color(colour);
 bfont_draw_str(vram_s+(6+24*results_row)*640+8,640,1,text);++results_row;
}
static void screen(uint16_t background){
 unsigned i;
 vid_set_mode(DM_640x480,PM_RGB565);
 for(i=0;i<640u*480u;++i)vram_s[i]=background;
 bfont_set_background_color(background);results_row=0;
}
#define MS(us) (unsigned)((us)/1000u),(unsigned)((us)%1000u/100u)
static void page_summary(const char *why,uint16_t background){
 const volatile uint32_t *t=results_t;unsigned frames=dc_level_frame_timing.frames-dc_level_frame_timing.pad,f=frames?frames:1,k;
 uint32_t goal=median_of(dc_level_frame_timing.goal_us,40,96),draw=median_of(dc_level_frame_timing.frame_us,40,96);
 uint32_t total=goal+draw;
 screen(background);
 line(0xffff,"JAK DC LEVEL TEST %s %s",__DATE__,__TIME__);
 line(0xffe0,"%s: %lu of %lu checks",why,(unsigned long)t[4],(unsigned long)t[3]);
 if(t[5]){line(0xffff,"failed #%lu: %.38s",(unsigned long)t[5],(const char *)(t+12));
  line(0xffff," got %08lx%08lx want %08lx%08lx",(unsigned long)t[9],(unsigned long)t[8],(unsigned long)t[11],(unsigned long)t[10]);}
 else line(0xffff,"%.52s",(const char *)(t+12));
 line(0xffff,"run %lu s  frames %u  camera %lu  PVR errors %lu",
  (unsigned long)((timer_ms_gettime64()-results_start_ms)/1000u),frames,
  (unsigned long)dc_level_draw_metrics.camera_reads,(unsigned long)dc_level_draw_metrics.pvr_errors);
 line(0x07e0,"STEADY FRAMES 40-95, MEDIAN MS");
 line(0xffff," logic %u.%u  draw %u.%u  frame %u.%u  fps %u.%u",MS(goal),MS(draw),MS(total),
  (unsigned)(total?10000000u/total/10u:0),(unsigned)(total?10000000u/total%10u:0));
 line(0xffff," all frames: logic %u.%u  draw %u.%u",
  MS(median_of(dc_level_frame_timing.goal_us,1,96)),MS(median_of(dc_level_frame_timing.frame_us,0,96)));
 line(0x07e0,"DRAW STAGES, AVERAGE MS OVER %u FRAMES",frames);
 {static const char *names[]={"samp","cell","wind","base","prep","modl","rdy","OP","PT","TR","TA","rend","logc","mdrw","disp"};
  char text[3][60];unsigned n[3]={0,0,0};
  for(k=0;k<TIME_STAGES;++k){unsigned r=k/5,us=dc_level_frame_timing.sum_us[k]/f;
   if(n[r]<sizeof text[r])n[r]+=(unsigned)snprintf(text[r]+n[r],sizeof text[r]-n[r]," %s %u.%u",names[k],MS(us));}
  for(k=0;k<3;++k)line(0xffff,"%s",text[k]);}
 line(0xffff," max: modl %u.%u  PT %u.%u  logc %u.%u",MS(dc_level_frame_timing.max_us[5]),
  MS(dc_level_frame_timing.max_us[8]),MS(dc_level_frame_timing.max_us[12]));
 line(0x07e0,"SCENERY PER FRAME");
 line(0xffff," tris visited %lu/%lu  sent %lu/%lu (OP/PT)",
  (unsigned long)(dc_level_frame_timing.triangles[0]/f),(unsigned long)(dc_level_frame_timing.triangles[1]/f),
  (unsigned long)(dc_level_frame_timing.submitted[0]/f),(unsigned long)(dc_level_frame_timing.submitted[1]/f));
 line(0xffff," LOD 0-3: %lu %lu %lu %lu  terrain faces %lu",
  (unsigned long)(dc_level_frame_timing.lods[0]/f),(unsigned long)(dc_level_frame_timing.lods[1]/f),
  (unsigned long)(dc_level_frame_timing.lods[2]/f),(unsigned long)(dc_level_frame_timing.lods[3]/f),
  (unsigned long)dc_level_draw_metrics.last_window_faces);
 line(0xffff," models drawn %lu  skin max %lu us  slab peak %lu K",(unsigned long)dc_level_model_metrics.drawn,
  (unsigned long)dc_level_model_metrics.skin_us_max,(unsigned long)(dc_level_draw_metrics.slab_high_water/1024u));
 line(0x8410,"A: per-frame milliseconds");
}
static void page_frames(void){
 unsigned i,n=dc_level_frame_timing.frames<TIME_FRAMES?dc_level_frame_timing.frames:TIME_FRAMES;
 screen(0x0010);
 line(0xffe0,"PER FRAME MS, LOGIC/DRAW, FRAMES 24-95");
 for(i=24;i<n&&results_row<18;i+=6){char text[60];unsigned j,m=0;
  m+=(unsigned)snprintf(text,sizeof text,"%2u",i);
  for(j=i;j<i+6&&j<n&&m<sizeof text;++j)m+=(unsigned)snprintf(text+m,sizeof text-m," %3u/%2u",
   (unsigned)(dc_level_frame_timing.goal_us[j]/1000u),(unsigned)(dc_level_frame_timing.frame_us[j]/1000u));
  line(0xffff,"%s",text);}
 line(0x8410,"A: summary");
}
/* Pages until power off; A toggles them. Never returns. */
static void results_pages(const char *why,uint16_t background,int threads){
 int page=0,held=0;
 page_summary(why,background);
 for(;;){
  maple_device_t *pad=threads?maple_enum_type(0,MAPLE_FUNC_CONTROLLER):NULL;
  cont_state_t *st=pad?(cont_state_t *)maple_dev_status(pad):NULL;
  int a=st&&(st->buttons&CONT_A);
  if(a&&!held){page^=1;if(page)page_frames();else page_summary(why,background);}
  held=a;
  if(threads)thd_sleep(50);
 }
}
static void results_fault(irq_t code,irq_context_t *c,void *data){
 char why[44];(void)data;
 results_shown=1;
 snprintf(why,sizeof why,"CRASH %03lx pc %08lx pr %08lx",(unsigned long)code,(unsigned long)c->pc,(unsigned long)c->pr);
 results_pages(why,0x8000,0);
}
static void *results_watch(void *unused){
 uint32_t last=0,quiet=0;(void)unused;
 for(;;){
  uint32_t now=results_t[3]+dc_level_draw_metrics.frames;
  thd_sleep(1000);
  if(results_shown)return NULL;
  if(now!=last){last=now;quiet=0;continue;}
  if(++quiet<90)continue;
  results_shown=1;
  {char why[44];snprintf(why,sizeof why,"HANG pc %08lx pr %08lx",
    (unsigned long)(results_main?results_main->context.pc:0),(unsigned long)(results_main?results_main->context.pr:0));
   results_pages(why,0x8200,1);}
 }
}
void dc_results_install(const volatile void *telemetry){
 results_t=telemetry;results_main=thd_get_current();results_start_ms=timer_ms_gettime64();
 irq_set_handler(EXC_UNHANDLED_EXC,results_fault,NULL);
 thd_create(1,results_watch,NULL);
}
void dc_results_show(const volatile void *telemetry){
 results_t=telemetry;
 if(results_shown){for(;;)thd_sleep(1000);}
 results_shown=1;
 pvr_shutdown();
 results_pages(results_t[2]==2u?"PASS":"FAIL",results_t[2]==2u?0x0200:0x8000,1);
}
#endif
