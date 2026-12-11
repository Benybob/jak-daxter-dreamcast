/* res-lump lookup-tag-idx in C for the level ELF (AI-assisted), ISC.
 *
 * Every res lookup (res-lump-data, -struct, -value, entity-by-name's name of
 * each actor, ambient and camera) runs engine/entity/res.gc's lookup-tag-idx:
 * a binary search on the first eight characters of each tag's name as a
 * 64-bit integer, then a scan of the tags of that name for the key frame. The
 * SH-4 backend keeps GOAL integers as register pairs, so in GOAL the search is
 * pair arithmetic; it was about 14% of a level GOAL frame with its callers.
 * This is the same method, statement for statement, installed in res-lump's
 * method 19 (and descendants that still hold it). The first CHECKED calls
 * also run the original GOAL method and compare the 64-bit results.
 *
 * GOAL addresses are C addresses (mips2c_dc.h). res-lump fields from its
 * pointer: length +0, tag +24; a res-tag is 16 bytes: name +0, key-frame +4. */
#include <stdint.h>
#include <string.h>
#include "goal_runtime.h"
#include "goal_layout.h"
#include "goal_module.h"
#include "res_native.h"

enum {LOOKUP_METHOD=19,CHECKED=4096};
typedef uint64_t (*lookup_fn)(uint64_t,uint64_t,uint64_t,float);
static uint32_t s7,sym_base,sym_interp,sym_exact;
static lookup_fn original;
volatile dc_res_native_counts dc_res_native;

static inline uint64_t chars8(uint32_t symbol){
 uint32_t string;uint64_t v;
 memcpy(&string,(const void *)(uintptr_t)(symbol+DC_GOAL_SYM_TO_STRING_OFFSET),4);
 memcpy(&v,(const void *)(uintptr_t)(string+4u),8);
 return v;
}
static inline uint32_t tag_name(uint32_t tags,int32_t i){
 uint32_t v;memcpy(&v,(const void *)(uintptr_t)(tags+16u*(uint32_t)i),4);return v;
}
static inline float tag_time(uint32_t tags,int32_t i){
 float v;memcpy(&v,(const void *)(uintptr_t)(tags+16u*(uint32_t)i+4u),4);return v;
}
static uint64_t pair(int32_t lo,int32_t hi){return (uint64_t)(uint32_t)lo|(uint64_t)(uint32_t)hi<<32;}

static uint64_t lookup(uint32_t lump,uint32_t name,uint32_t mode,float time){
 int32_t length,tag_idx=-1,lo=-1,hi=-1,invalid=-1,max,min=0;uint32_t tags;uint64_t key;
 /* The original crash!es for id, aid, trans, rot, nav-mesh, process-type and
  * task; no caller asks for them (they would stop the game). */
 if(lump==s7 || lump==0)return UINT64_MAX;
 memcpy(&length,(const void *)(uintptr_t)lump,4);
 if(length<=0)return UINT64_MAX;
 memcpy(&tags,(const void *)(uintptr_t)(lump+24u),4);
 key=chars8(name);
 for(max=length-1;max>=min;){
  int32_t check=min+(max-min)/2;int64_t diff=(int64_t)(key-chars8(tag_name(tags,check)));
  if(diff==0){tag_idx=check;break;}
  if(diff<0)max=check-1;else min=check+1;
 }
 if(tag_idx<0)return (uint64_t)(int64_t)tag_idx;
 while(tag_idx>0 && key==chars8(tag_name(tags,tag_idx-1)))--tag_idx;
 if(mode==sym_base)return pair(tag_idx,tag_idx);
 for(int32_t i=tag_idx;!(i>=length || key<chars8(tag_name(tags,i)));++i){
  float frame;
  if(name!=tag_name(tags,i))continue;
  frame=tag_time(tags,i);
  if(frame==time){lo=hi=i;break;}
  if(time>=frame && mode!=sym_exact){lo=hi=i;if(frame==-1000000000.0f)invalid=i;}
  else if(time<frame){if(lo!=invalid && mode==sym_interp)hi=i;break;}
 }
 return pair(lo,hi);
}

static uint64_t lookup_native(uint64_t lump,uint64_t name,uint64_t mode,float time){
 uint64_t got=lookup((uint32_t)lump,(uint32_t)name,(uint32_t)mode,time);
 ++dc_res_native.calls;
 if(dc_res_native.checked<CHECKED){
  uint64_t want=original(lump,name,mode,time);
  ++dc_res_native.checked;
  if(got!=want){
   if(!dc_res_native.mismatches){dc_res_native.got=got;dc_res_native.want=want;dc_res_native.name=(uint32_t)name;}
   ++dc_res_native.mismatches;
   return want;
  }
 }
 return got;
}

int dc_res_native_install(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-lookup-tag-idx",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)lookup_native,type,old,native,symbol;
 enum dc_goal_error prior=rt->error;
 type=dc_goal_symbol_value(rt,dc_goal_find(rt,"res-lump"));
 sym_base=dc_goal_find(rt,"base");sym_interp=dc_goal_find(rt,"interp");sym_exact=dc_goal_find(rt,"exact");
 old=type?dc_goal_get_method(rt,type,LOOKUP_METHOD):0;
 if(rt->error!=DC_GOAL_OK || !type || !sym_base || !sym_interp || !sym_exact || !old ||
    !dc_goal_code_entry(rt,old,&info) || old==dc_goal_get_method(rt,type,LOOKUP_METHOD+1)){rt->error=prior;return 0;}
 s7=rt->s7;original=(lookup_fn)(uintptr_t)old;
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 symbol=dc_goal_find(rt,"dc-native-lookup-tag-idx");native=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(!native || !dc_goal_method_set(rt,type,LOOKUP_METHOD,native,1))return 0;
 return dc_goal_get_method(rt,type,LOOKUP_METHOD)==native;
}

/* entity-by-name (entity.gc) remembered. Its result depends only on the name
 * and on the levels it scans: *level*'s length, and each level's status and
 * bsp (whose actor, ambient and camera arrays and their res 'name tags are
 * fixed once the bsp is loaded). A miss runs the original GOAL function and
 * remembers the answer under that signature; any change to a level's status
 * or bsp clears the table. The first CHECKED_HITS hits also run the original.
 * The level's 370 calls each scanned about 475 entities, a 'name lookup each:
 * 175,755 of the run's 196,858 res lookups.
 * *level*: length +0, levels from +96, 2608 bytes apart; a level's status
 * +16 and bsp +44 (level_logic.c's offsets). Names up to 31 characters. */
enum {NAMES=64,NAME_CHARS=32,LEVELS=3,LEVEL0=96,LEVEL_STRIDE=2608,CHECKED_HITS=64};
typedef uint64_t (*one_fn)(uint64_t);
static one_fn original_by_name;
static uint32_t level_group_symbol,string_type,signature[1+2*LEVELS];
static struct {uint32_t length,result;char chars[NAME_CHARS];} names[NAMES];
static unsigned name_count;

static int same_levels(void){
 uint32_t group,now[1+2*LEVELS],i,n;
 memcpy(&group,(const void *)(uintptr_t)level_group_symbol,4);
 memcpy(&now[0],(const void *)(uintptr_t)group,4);
 n=now[0]<=LEVELS?now[0]:LEVELS;
 memset(now+1,0,sizeof now-4);
 for(i=0;i<n;++i){uint32_t level=group+LEVEL0+LEVEL_STRIDE*i;
  memcpy(&now[1+2*i],(const void *)(uintptr_t)(level+16u),4);memcpy(&now[2+2*i],(const void *)(uintptr_t)(level+44u),4);}
 if(!memcmp(now,signature,sizeof now))return 1;
 memcpy(signature,now,sizeof now);name_count=0;++dc_res_native.by_name_flushes;
 return 0;
}
static uint64_t by_name_native(uint64_t arg){
 uint32_t s=(uint32_t)arg,type,length,i;const char *chars;uint64_t want;
 ++dc_res_native.by_name_calls;
 if(!s || s==s7 || (s&3u))return original_by_name(arg);
 memcpy(&type,(const void *)(uintptr_t)(s-4u),4);
 memcpy(&length,(const void *)(uintptr_t)s,4);
 if(type!=string_type || length>=NAME_CHARS)return original_by_name(arg);
 chars=(const char *)(uintptr_t)(s+4u);
 if(same_levels())
  for(i=0;i<name_count;++i)
   if(names[i].length==length && !memcmp(names[i].chars,chars,length)){
    ++dc_res_native.by_name_hits;
    if(dc_res_native.by_name_checked<CHECKED_HITS){
     want=original_by_name(arg);++dc_res_native.by_name_checked;
     if((uint32_t)want!=names[i].result){++dc_res_native.by_name_mismatches;return want;}
    }
    return names[i].result;
   }
 want=original_by_name(arg);
 if(name_count<NAMES && same_levels()){
  names[name_count].length=length;memcpy(names[name_count].chars,chars,length);
  names[name_count].result=(uint32_t)want;++name_count;}
 return want;
}

int dc_res_native_install_by_name(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-entity-by-name",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)by_name_native,symbol,old,native;
 enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"entity-by-name");level_group_symbol=dc_goal_find(rt,"*level*");
 old=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(rt->error!=DC_GOAL_OK || !old || !level_group_symbol || !dc_goal_code_entry(rt,old,&info) || info.symbol!=symbol)
  {rt->error=prior;return 0;}
 s7=rt->s7;string_type=rt->string_type;original_by_name=(one_fn)(uintptr_t)old;
 memset(signature,0xff,sizeof signature);
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 native=dc_goal_symbol_value(rt,dc_goal_find(rt,"dc-native-entity-by-name"));
 return native && dc_goal_set_symbol(rt,symbol,native);
}

/* bones-mtx-calc-execute (bones.gc) without the matrices. It turns each drawn
 * process's joints and bones into the PS2 renderers' skinning matrices (merc,
 * generic, shadow) in the frame's DMA buffer, then empties
 * *bone-calculation-list*. The level's renderers are off and level_models.c
 * skins from the cspace bones themselves, so only the list reset is kept
 * (the original bone-list-init). About 4% of a level GOAL frame. */
typedef uint64_t (*none_fn)(void);
static none_fn bone_list_init;
static uint64_t bones_execute_native(void){++dc_res_native.bones_skipped;return bone_list_init();}
/* The draw method (10) of drawable-tree-instance-tie adds the tree to
 * *background-work*, and finish-background then runs the PS2 tie renderer
 * on it. The logic BSP keeps Geyser Rock's tie trees with their collision
 * and without the prototypes' geometry, so the tree is not added at all. */
enum {DRAW_METHOD=10};
volatile uint32_t dc_res_native_tie_draws;
static uint64_t tie_draw_native(void){++dc_res_native_tie_draws;return 0;}
int dc_res_native_install_tie_draw(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-tie-tree-draw",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)tie_draw_native,type,old,native,symbol;
 enum dc_goal_error prior=rt->error;
 type=dc_goal_symbol_value(rt,dc_goal_find(rt,"drawable-tree-instance-tie"));
 old=type?dc_goal_get_method(rt,type,DRAW_METHOD):0;
 if(rt->error!=DC_GOAL_OK || !type || !old || !dc_goal_code_entry(rt,old,&info)){rt->error=prior;return 0;}
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 symbol=dc_goal_find(rt,"dc-native-tie-tree-draw");native=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(!native || !dc_goal_method_set(rt,type,DRAW_METHOD,native,1))return 0;
 return dc_goal_get_method(rt,type,DRAW_METHOD)==native;
}
int dc_res_native_install_bones(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-bones-mtx-calc-execute",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)bones_execute_native,symbol,old,init,native;
 enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"bones-mtx-calc-execute");old=symbol?dc_goal_symbol_value(rt,symbol):0;
 init=dc_goal_symbol_value(rt,dc_goal_find(rt,"bone-list-init"));
 if(rt->error!=DC_GOAL_OK || !old || !init || !dc_goal_code_entry(rt,old,&info) || info.symbol!=symbol ||
    !dc_goal_code_entry(rt,init,&info)){rt->error=prior;return 0;}
 bone_list_init=(none_fn)(uintptr_t)init;
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 native=dc_goal_symbol_value(rt,dc_goal_find(rt,"dc-native-bones-mtx-calc-execute"));
 return native && dc_goal_set_symbol(rt,symbol,native);
}

/* draw-bones (bones.gc) only where it matters here (AI-assisted). For a merc
 * draw-control it queues the bone matrices (skipped above), sets the merc,
 * generic and shadow renderers' DMA and *merc-bucket-info*, and asks for
 * texture scrolls; none of that is read with the PS2 renderers off
 * (level_models.c draws from the cspace bones). Two things are game state and
 * still run the original: a ripple-control (ripple-find-height, the water
 * height actors stand on, reads its faded-scale and the waveform the request
 * converts) and a running death-timer (it counts down and sends 'death-end).
 * draw-control (C offsets, the retail ones less the type word): data-format
 * +2, ripple +60, death-timer +72. dc_draw_bones_native: calls, calls that
 * ran the original. */
volatile uint32_t dc_draw_bones_native[2];
typedef uint64_t (*draw_bones_fn)(uint64_t,uint64_t,float);
static draw_bones_fn draw_bones_goal;
static uint32_t draw_bones_s7;
static uint64_t draw_bones_native(uint64_t dc,uint64_t buf,float dist){
 const uint8_t *d=(const uint8_t *)(uintptr_t)(uint32_t)dc;
 ++dc_draw_bones_native[0];
 if(d[2]==1u && (*(const uint32_t *)(const void *)(d+60)!=draw_bones_s7 || d[72]!=0u)){
  ++dc_draw_bones_native[1];return draw_bones_goal(dc,buf,dist);}
 return 0;
}
int dc_res_native_install_draw_bones(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-draw-bones",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)draw_bones_native,symbol,old,native;
 enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"draw-bones");old=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(rt->error!=DC_GOAL_OK || !old || !dc_goal_code_entry(rt,old,&info) || info.symbol!=symbol){rt->error=prior;return 0;}
 draw_bones_goal=(draw_bones_fn)(uintptr_t)old;draw_bones_s7=rt->s7;
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 native=dc_goal_symbol_value(rt,dc_goal_find(rt,"dc-native-draw-bones"));
 return native && dc_goal_set_symbol(rt,symbol,native);
}

/* Quaternion math in C (AI-assisted). The joint animation of every actor runs
 * quaternion->matrix, quaternion*! and quaternion-normalize! (math/quaternion.gc)
 * many times a frame: about a fifth of the display process in Sandover. Each
 * is VU0 code that the SH-4 backend lowers lane by lane as the desktop's x86
 * macros (goalc Asm.cpp): every multiply, add, subtract, square root and
 * divide is one binary32 operation, never fused (this file is C99, so GCC
 * does not contract them), and the outer product's w lane is a.x*b.x. These
 * are the same operations in the same order. GOAL addresses are C addresses;
 * quaternions and matrices are 16-byte aligned. The first QUAT_CHECKED calls
 * of each also run the GOAL function and compare the bytes it stores. */
enum {QUAT_CHECKED=256};
volatile dc_quat_native_counts dc_quat_native;
typedef uint64_t (*goal_fn1)(uint64_t);
typedef uint64_t (*goal_fn2)(uint64_t,uint64_t);
typedef uint64_t (*goal_fn3)(uint64_t,uint64_t,uint64_t);
static goal_fn2 q2m_goal;
static goal_fn3 qmul_goal;
static goal_fn1 qnorm_goal;
#define QUAT_AT(a) ((float *)__builtin_assume_aligned((void *)(uintptr_t)(uint32_t)(a),16))

/* Straight-line scalars (AI-assisted): as 4-lane loops over stack arrays GCC
 * kept every lane in memory. The operations and their order are unchanged. */
static void q2m(float m[16],const float q[4]){
 const float x=q[0],y=q[1],z=q[2],w=q[3];
 const float v0=x+x,v1=y+y,v2=z+z,v3=w+w;
 /* vf2, vf3, vf4 before the outer products (vf0 is <0, 0, 0, 1>) */
 const float r00=0.f+w,r01=0.f+z,r02=0.f-y,r03=1.f-1.f;
 const float r10=0.f-z,r11=0.f+w,r12=0.f+x,r13=1.f-1.f;
 const float r20=0.f+y,r21=0.f-x,r22=0.f+w,r23=1.f-1.f;
 (void)v3;(void)r03;(void)r13;(void)r23;
#define Q2M_ROW(k,a,b,c) do{   const float acc0=v1*(c),acc1=v2*(a),acc2=v0*(b),acc3=v0*(a);   const float t0=(b)*v2,t1=(c)*v0,t2=(a)*v1,t3=(a)*v0;   m[4*(k)]=acc0-t0;m[4*(k)+1]=acc1-t1;m[4*(k)+2]=acc2-t2;m[4*(k)+3]=acc3-t3;}while(0)
 Q2M_ROW(0,r00,r01,r02);Q2M_ROW(1,r10,r11,r12);Q2M_ROW(2,r20,r21,r22);
#undef Q2M_ROW
 m[0]=m[0]+1.f;m[5]=m[5]+1.f;m[10]=m[10]+1.f;
 m[12]=0.f;m[13]=0.f;m[14]=0.f;m[15]=1.f;
}
static void qmul(float o[4],const float a[4],const float b[4]){
 const float a0=a[0],a1=a[1],a2=a[2],a3=a[3],b0=b[0],b1=b[1],b2=b[2],b3=b[3];
 const float v30=a0*b0,v31=a1*b1,v32=a2*b2,v33=a3*b3;
 const float v40=a1*b2-b1*a2,v41=a2*b0-b2*a0,v42=a0*b1-b0*a1,v43=a0*b0-b0*a0;
 float c0=a0*b3,c1=a1*b3,c2=a2*b3,c3=a3*b3;
 c0=c0+b0*a3;c1=c1+b1*a3;c2=c2+b2*a3;c3=c3+b3*a3;
 c3=c3-v33;c3=c3-v32;c3=c3-v31;c3=c3-v30;
 o[0]=c0+v40;o[1]=c1+v41;o[2]=c2+v42;o[3]=c3+v43;
}
static void qnorm(float o[4],const float q[4]){
 const float q0=q[0],q1=q[1],q2=q[2],q3=q[3];
 const float s0=q0*q0,s1=q1*q1,s2=q2*q2,s3=q3*q3;
 float s=s3+s2,r;s=s+s1;s=s+s0;
 r=1.f/__builtin_sqrtf(s);
 o[0]=q0*r;o[1]=q1*r;o[2]=q2*r;o[3]=q3*r;
}
static int same(const float *a,const float *b,unsigned n){return !__builtin_memcmp(a,b,4u*n);}

static uint64_t q2m_native(uint64_t dst,uint64_t quat){
 float *m=QUAT_AT(dst);const float *q=QUAT_AT(quat);
 ++dc_quat_native.calls[0];
 if(dc_quat_native.checked[0]<QUAT_CHECKED){
  float in[4],mine[16];unsigned i;
  _Pragma("GCC unroll 16")for(i=0;i<4;++i)in[i]=q[i];
  q2m(mine,in);q2m_goal(dst,quat);
  ++dc_quat_native.checked[0];if(!same(mine,m,16))++dc_quat_native.mismatches[0];
  return dst;
 }
 {float out[16];unsigned i;q2m(out,q);for(i=0;i<16;++i)m[i]=out[i];}
 return dst;
}
static uint64_t qmul_native(uint64_t dst,uint64_t qa,uint64_t qb){
 float *o=QUAT_AT(dst);const float *a=QUAT_AT(qa),*b=QUAT_AT(qb);float in_a[4],in_b[4],out[4];unsigned i;
 ++dc_quat_native.calls[1];
 _Pragma("GCC unroll 16")for(i=0;i<4;++i){in_a[i]=a[i];in_b[i]=b[i];}  /* dst may be either input */
 qmul(out,in_a,in_b);
 if(dc_quat_native.checked[1]<QUAT_CHECKED){
  qmul_goal(dst,qa,qb);
  ++dc_quat_native.checked[1];if(!same(out,o,4))++dc_quat_native.mismatches[1];
  return dst;
 }
 _Pragma("GCC unroll 16")for(i=0;i<4;++i)o[i]=out[i];
 return dst;
}
static uint64_t qnorm_native(uint64_t quat){
 float *q=QUAT_AT(quat),in[4],out[4];unsigned i;
 ++dc_quat_native.calls[2];
 _Pragma("GCC unroll 16")for(i=0;i<4;++i)in[i]=q[i];
 qnorm(out,in);
 if(dc_quat_native.checked[2]<QUAT_CHECKED){
  qnorm_goal(quat);
  ++dc_quat_native.checked[2];if(!same(out,q,4))++dc_quat_native.mismatches[2];
  return quat;
 }
 _Pragma("GCC unroll 16")for(i=0;i<4;++i)q[i]=out[i];
 return quat;
}
/* Binds the GOAL symbol `name` to a trampoline into target (as the bones
 * replacement above); the function it held is returned in *original. */
static int rebind_any(dc_goal_runtime *rt,dc_goal_cache_sync sync,const char *name,const char *native_name,
                      uint32_t target,uint32_t *original,int goal_only);
static int rebind(dc_goal_runtime *rt,dc_goal_cache_sync sync,const char *name,const char *native_name,
                  uint32_t target,uint32_t *original){
 return rebind_any(rt,sync,name,native_name,target,original,1);
}
/* goal_only 0: the symbol may hold a mips2c entry (goal_bridge.c's stub), not
 * GOAL code (AI-assisted). */
static int rebind_any(dc_goal_runtime *rt,dc_goal_cache_sync sync,const char *name,const char *native_name,
                      uint32_t target,uint32_t *original,int goal_only){
 static unsigned char code[24][12];static unsigned used;
 static const unsigned char stub[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function;dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t symbol,old,native;enum dc_goal_error prior=rt->error;
 if(used>=24)return 0;
 symbol=dc_goal_find(rt,name);old=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(rt->error!=DC_GOAL_OK || !old || (goal_only && (!dc_goal_code_entry(rt,old,&info) || info.symbol!=symbol))){rt->error=prior;return 0;}
 memcpy(code[used],stub,12);memcpy(code[used]+8,&target,4);
 function=(dc_goal_code_export){native_name,code[used],12,NULL,0};++used;
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 native=dc_goal_symbol_value(rt,dc_goal_find(rt,native_name));
 if(!native || !dc_goal_set_symbol(rt,symbol,native))return 0;
 *original=old;
 return 1;
}
int dc_res_native_install_quaternion(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t a=0,b=0,c=0;
 if(!rebind(rt,sync,"quaternion->matrix","dc-native-quaternion->matrix",(uint32_t)(uintptr_t)q2m_native,&a))return 0;
 q2m_goal=(goal_fn2)(uintptr_t)a;
 if(!rebind(rt,sync,"quaternion*!","dc-native-quaternion*!",(uint32_t)(uintptr_t)qmul_native,&b))return 0;
 qmul_goal=(goal_fn3)(uintptr_t)b;
 if(!rebind(rt,sync,"quaternion-normalize!","dc-native-quaternion-normalize!",(uint32_t)(uintptr_t)qnorm_native,&c))return 0;
 qnorm_goal=(goal_fn1)(uintptr_t)c;
 return 1;
}

/* collide-cache-using-box-test in C (AI-assisted). Collision's box queries
 * (collide-with-box of draw-node, collide-fragment and instance-tie) call it
 * for every bounding sphere they visit: in Sandover about a tenth of the
 * frame's logic outside the processes' main code. It is VU0 code: vf3 is
 * <1, 1, 1, 1> (max with vf0's w broadcast), vf1 = (sphere -
 * collide-sphere-neg-r) squared lane by lane, and every lane of the result is
 * ((dx*dx + dy*dy) + dz*dz) - dw*dw, each step one binary32 operation (the
 * products with 1 are exact). The answer is the low doubleword of the result
 * compared <= 0 as an integer: its x and y lanes are the same float, so it is
 * that float's bits as a signed word <= 0. *collide-work* is a structure, so
 * its symbol's value is collide-sphere-neg-r's address. The first BOX_CHECKED
 * calls also run the GOAL function and compare the answers. */
enum {BOX_CHECKED=256};
volatile dc_box_native_counts dc_box_native;
static goal_fn1 box_goal;
static uint32_t box_work_slot,box_false,box_true;
static uint64_t box_test_native(uint64_t sphere){
 const float *a=QUAT_AT(sphere);
 const float *n=QUAT_AT(*(const volatile uint32_t *)(uintptr_t)box_work_slot);
 float d[4],r;unsigned i;uint32_t bits;uint64_t answer;
 _Pragma("GCC unroll 16")for(i=0;i<4;++i){d[i]=a[i]-n[i];d[i]=d[i]*d[i];}
 r=d[0]+d[1];r=r+d[2];r=r-d[3];
 __builtin_memcpy(&bits,&r,4);
 answer=(int32_t)bits<=0?box_true:box_false;
 ++dc_box_native.calls;
 if(dc_box_native.checked<BOX_CHECKED){
  ++dc_box_native.checked;if(box_goal(sphere)!=answer)++dc_box_native.mismatches;
 }
 return answer;
}
/* sphere-in-view-frustum? (drawable.gc) in C (AI-assisted). Every drawn
 * process-drawable (dma-add-process-drawable) and other draw code tests its
 * bounding sphere against *math-camera*'s four planes, stored by component
 * (plane 0 the x of each, at +860 of the basic). Lane by lane, as the VU code:
 * x p0 + y p1 + z p2 (acc), less p3 (vf0.w, exact), plus the radius, each
 * step one binary32 operation; inside when no lane has its sign bit set
 * (pcgtw against zero, ppach, zero?). The first FRUSTUM_CHECKED calls also
 * run the GOAL function and compare the answers. */
enum {FRUSTUM_CHECKED=256};
volatile uint32_t dc_frustum_native[3];  /* calls, checked, mismatches */
static goal_fn1 frustum_goal;
static uint32_t frustum_camera_slot,frustum_false,frustum_true;
__attribute__((optimize("fp-contract=off")))  /* no FMAC: each step rounds, as GOAL's */
static uint64_t frustum_native(uint64_t sphere){
 const float *a=QUAT_AT(sphere);
 const float *p=(const float *)(uintptr_t)(*(const volatile uint32_t *)(uintptr_t)frustum_camera_slot+860u);
 const float x=a[0],y=a[1],z=a[2],w=a[3];uint32_t sign=0;unsigned i;uint64_t answer;
 _Pragma("GCC unroll 4")for(i=0;i<4;++i){
  float acc=p[i]*x;
  {const float t=p[4+i]*y;acc=acc+t;}
  {const float t=p[8+i]*z;acc=acc+t;}
  {const float v=(acc-p[12+i])+w;uint32_t bits;__builtin_memcpy(&bits,&v,4);sign|=bits;}
 }
 answer=(sign&0x80000000u)?frustum_false:frustum_true;
 ++dc_frustum_native[0];
 if(dc_frustum_native[1]<FRUSTUM_CHECKED){
  ++dc_frustum_native[1];if(frustum_goal(sphere)!=answer)++dc_frustum_native[2];
 }
 return answer;
}
/* vu-lights<-light-group! (bones.gc) in C (AI-assisted): the light group's
 * three directions as columns (the "vector of ones" is the-as uint128 of its
 * address: the first direction's w is that address's word, learned from the
 * first GOAL call, the others 0),
 * each light's colour times its level's x with w 0 (min of vf0.x), and the
 * ambient colour times its level's x with w 1 (max of vf0.w), each product one
 * binary32 multiply. Every drawn process-drawable runs it. The first
 * LIGHTS_CHECKED calls also run the GOAL function and compare the 112 bytes. */
enum {LIGHTS_CHECKED=256};
volatile uint32_t dc_lights_native[3];  /* calls, checked, mismatches */
typedef uint64_t (*goal_fn2l)(uint64_t,uint64_t);
static goal_fn2l lights_goal;
static uint32_t lights_w0;
static uint64_t lights_native(uint64_t dst,uint64_t group){
 const float *g=QUAT_AT(group);float out[28];unsigned i;
 _Pragma("GCC unroll 4")for(i=0;i<3;++i){out[4*i]=g[i];out[4*i+1]=g[12+i];out[4*i+2]=g[24+i];out[4*i+3]=0.f;}
 memcpy(&out[3],&lights_w0,4);
 _Pragma("GCC unroll 4")for(i=0;i<4;++i){const float *l=g+12*i;const float k=l[8];
  out[12+4*i]=l[4]*k;out[13+4*i]=l[5]*k;out[14+4*i]=l[6]*k;out[15+4*i]=i<3?0.f:1.f;}
 ++dc_lights_native[0];
 if(dc_lights_native[1]<LIGHTS_CHECKED){
  lights_goal(dst,group);
  if(!dc_lights_native[1])memcpy(&lights_w0,QUAT_AT(dst)+3,4);
  memcpy(&out[3],&lights_w0,4);
  ++dc_lights_native[1];if(memcmp(out,QUAT_AT(dst),sizeof out))++dc_lights_native[2];
  return 0;
 }
 {float *d=QUAT_AT(dst);_Pragma("GCC unroll 28")for(i=0;i<28;++i)d[i]=out[i];}
 return 0;
}
static int install_frustum(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0,camera=dc_goal_find(rt,"*math-camera*");
 if(!camera || rt->error!=DC_GOAL_OK || !dc_goal_symbol_value(rt,camera))return 0;
 frustum_camera_slot=camera;frustum_false=rt->s7;frustum_true=rt->s7+DC_FIX_SYM_TRUE;
 if(!rebind(rt,sync,"sphere-in-view-frustum?","dc-native-sphere-in-view-frustum?",
            (uint32_t)(uintptr_t)frustum_native,&old))return 0;
 frustum_goal=(goal_fn1)(uintptr_t)old;
 if(rebind(rt,sync,"vu-lights<-light-group!","dc-native-vu-lights<-light-group!",
           (uint32_t)(uintptr_t)lights_native,&old))lights_goal=(goal_fn2l)(uintptr_t)old;
 return 1;
}
/* (method collide-with-box draw-node) in C (AI-assisted). Every box query
 * walks the level's draw-node trees: for each node of the run (32 bytes
 * apart) whose bounding sphere passes the box test, the child's own
 * collide-with-box with the child count. A draw-node child is walked here; any
 * other child type's method (collide fragments, instance ties: what fills the
 * collide-list) is called through its type as the GOAL code calls it. A basic's
 * fields are 4 bytes below their offsets: bsphere (16) at +12, child-count
 * (6) at +2, child (8) at +4; methods are at type + 16 + 4 x index, and
 * collide-with-box is method 11. The first NODE_CHECKED top-level calls also
 * run the GOAL method on the same list and compare the item count and the
 * items' bytes (dc_node_native: calls, checked, mismatches). */
enum {NODE_METHOD=11,NODE_CHECKED=256};
volatile uint32_t dc_node_native[3];
static uint32_t node_type,node_goal_value;
static goal_fn3 node_goal;
static void node_walk(uint32_t node,int32_t count,uint64_t list){
 for(;count>0;--count,node+=32u){
  uint32_t child,type;
  if(box_test_native(node+12u)==box_false)continue;
  child=*(const uint32_t *)(uintptr_t)(node+4u);
  type=*(const uint32_t *)(uintptr_t)(child-4u);
  if(type==node_type)node_walk(child,*(const uint8_t *)(uintptr_t)(node+2u),list);
  else ((goal_fn3)(uintptr_t)*(const uint32_t *)(uintptr_t)(type+16u+4u*NODE_METHOD))
        (child,*(const uint8_t *)(uintptr_t)(node+2u),list);
 }
}
/* The list's item words after num-items, as far as 256 items reach at any
 * item stride up to 16 bytes: the walk and the GOAL method write the same
 * slots, so equal counts and equal words are equal answers. */
static uint32_t list_hash(uint32_t list){
 uint32_t h=2166136261u,i;const uint32_t *w=(const uint32_t *)(uintptr_t)(list+4u);
 for(i=0;i<(16u+16u*256u-4u)/4u;++i)h=(h^w[i])*16777619u;
 return h;
}
static uint64_t node_native(uint64_t self,uint64_t count,uint64_t list){
 const uint32_t l=(uint32_t)list;int32_t before,mine,theirs;uint32_t hash;
 ++dc_node_native[0];
 if(dc_node_native[1]>=NODE_CHECKED){node_walk((uint32_t)self,(int32_t)count,list);return 0;}
 before=*(const int32_t *)(uintptr_t)l;
 node_walk((uint32_t)self,(int32_t)count,list);
 mine=*(const int32_t *)(uintptr_t)l;hash=list_hash(l);
 *(int32_t *)(uintptr_t)l=before;
 /* the GOAL method alone: its draw-node children dispatch through the
  * type, which holds this walk until the call returns */
 {uint32_t *slot=(uint32_t *)(uintptr_t)(node_type+16u+4u*NODE_METHOD);const uint32_t mine_method=*slot;
  *slot=node_goal_value;node_goal(self,count,list);*slot=mine_method;}
 theirs=*(const int32_t *)(uintptr_t)l;
 ++dc_node_native[1];
 if(theirs!=mine || list_hash(l)!=hash)++dc_node_native[2];
 return 0;
}
static int install_node(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-draw-node-collide-with-box",code,12,NULL,0};
 dc_goal_module_result result;uint32_t target=(uint32_t)(uintptr_t)node_native,type,old,native,symbol;
 enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"draw-node");type=symbol?dc_goal_symbol_value(rt,symbol):0;
 old=type?dc_goal_get_method(rt,type,NODE_METHOD):0;
 if(rt->error!=DC_GOAL_OK || !type || !old){rt->error=prior;return 0;}
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result)){rt->error=prior;return 0;}
 symbol=dc_goal_find(rt,"dc-native-draw-node-collide-with-box");native=symbol?dc_goal_symbol_value(rt,symbol):0;
 node_type=type;node_goal_value=old;node_goal=(goal_fn3)(uintptr_t)old;
 if(!native || !dc_goal_method_set(rt,type,NODE_METHOD,native,1)){rt->error=prior;return 0;}
 return dc_goal_get_method(rt,type,NODE_METHOD)==native;
}
/* instance-sphere-box-intersect? (main-collide.gc) in C (AI-assisted). The
 * instance-tie collide walk asks it of every collide fragment it reaches: is
 * the fragment's bounding sphere, carried into the world by the tie's
 * origin, inside *collide-work*'s box? The GOAL code as this port lowers it,
 * lane by lane (x, y, z: ppach and the 16-bit shift drop the w lane):
 * rows 0-2 of origin (a matrix4h, at +28 as a basic's fields sit 4 below
 * their offsets) are int16s, itof then * 2^-12 (vitof12); row 3 is int16 * 64
 * (pextlh with zero, pw.sra 10), itof, plus the tie's bsphere. With s the
 * fragment's bsphere (+12): c = ((r0 sx + r1 sy) + r2 sz) + (row3 * 1), each
 * step one binary32 operation, and the radius (max-scale, origin's
 * halfword 3, itof * 2^-12) * sw. ftoi truncates (NaN and out of range give
 * 0x80000000, as the lowering's threshold test does) and the box (min at 0,
 * max at 16, int32s) misses on any lane where ftoi(c - r) > max or
 * min > ftoi(c + r), signed. The first ISBI_CHECKED calls also run the GOAL
 * function and compare the answers (dc_isbi_native: calls, checked,
 * mismatches). */
enum {ISBI_CHECKED=256};
volatile uint32_t dc_isbi_native[3];
static goal_fn3 isbi_goal;
static uint32_t isbi_true,isbi_false;
static int32_t isbi_ftoi(float f){
 if(!(2147483648.f>f))return INT32_MIN;
 if(f< -2147483648.f)return INT32_MIN;  /* FTRC saturates below too */
 return (int32_t)f;
}
static uint64_t isbi_native(uint64_t frag,uint64_t tie,uint64_t box){
 const int16_t *const o=(const int16_t *)(uintptr_t)((uint32_t)tie+28u);
 const float *const tb=QUAT_AT((uint32_t)tie+12u),*const s=QUAT_AT((uint32_t)frag+12u);
 const int32_t *const mn=(const int32_t *)(uintptr_t)(uint32_t)box,*const mx=mn+4;
 const float k12=0.000244140625f;
 float r;unsigned i;uint64_t answer=isbi_true;
 {const float m=(float)(int32_t)*(const uint16_t *)(const void *)(o+3);r=m*k12;r=r*s[3];}
 for(i=0;i<3;++i){
  const float a=(float)(int32_t)o[i]*k12,b=(float)(int32_t)o[4+i]*k12,c=(float)(int32_t)o[8+i]*k12;
  float acc,t,hi,lo;
  t=(float)((int32_t)o[12+i]*64);t=t+tb[i];
  acc=a*s[0];
  {const float p=b*s[1];acc=acc+p;}
  {const float p=c*s[2];acc=acc+p;}
  {const float p=t*1.f;acc=acc+p;}
  hi=acc+r;lo=acc-r;
  if(isbi_ftoi(lo)>mx[i] || mn[i]>isbi_ftoi(hi)){answer=isbi_false;break;}
 }
 ++dc_isbi_native[0];
 if(dc_isbi_native[1]<ISBI_CHECKED){
  ++dc_isbi_native[1];if((uint32_t)isbi_goal(frag,tie,box)!=(uint32_t)answer)++dc_isbi_native[2];
 }
 return answer;
}
int dc_res_native_install_box_test(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0,work=dc_goal_find(rt,"*collide-work*");
 if(!work || rt->error!=DC_GOAL_OK || !dc_goal_symbol_value(rt,work))return 0;
 box_work_slot=work;box_false=rt->s7;box_true=rt->s7+DC_FIX_SYM_TRUE;
 if(!rebind(rt,sync,"collide-cache-using-box-test","dc-native-collide-cache-using-box-test",
            (uint32_t)(uintptr_t)box_test_native,&old))return 0;
 box_goal=(goal_fn1)(uintptr_t)old;
 (void)install_node(rt,sync);  /* the walk stays GOAL's where it cannot be bound */
 (void)install_frustum(rt,sync);
 {uint32_t i=0;isbi_false=rt->s7;isbi_true=rt->s7+DC_FIX_SYM_TRUE;
  if(rebind(rt,sync,"instance-sphere-box-intersect?","dc-native-instance-sphere-box-intersect?",(uint32_t)(uintptr_t)isbi_native,&i))
   isbi_goal=(goal_fn3)(uintptr_t)i;}
 return 1;
}

/* cspace<-parented-transformq-joint! in C (AI-assisted). Each joint of each
 * animated actor runs it every frame: the transformq's quaternion becomes a
 * rotation, scaled, optionally divided by the parent's scale, and multiplied
 * by the parent bone's matrix. These are the translation's operations
 * (game/mips2c/jak1_functions/joint.cpp) in its order, as ExecutionContext
 * performs them: every lane one binary32 multiply, add or subtract (the
 * library builds with -ffp-contract=off and this file is C99), vf0 as
 * <0, 0, 0, 1>, div.s as divs_accurate (a zero divisor gives +-FLT_MAX), and
 * the inverse-scale vector of the parent's flagged branch built as pextlw and
 * pcpyld build it: its w lane is the sign extension mfc1 gave 1/sz. The
 * caller writes out to the bone: the matrix's four rows, then the
 * transformq's scale. The first calls are compared in mips2c_dc.cpp. */
volatile dc_cspace_native_counts dc_cspace_native;
static float divs_accurate(float a,float b){
 if(b==0)return a<0?-__FLT_MAX__:__FLT_MAX__;
 return a/b;
}
/* One row of the bone: o[i] = ((p[i]*x + p[4+i]*y) + p[8+i]*z) + p[12+i]*w
 * for the four lanes, each a binary32 multiply or add in that order
 * (AI-assisted). On the SH-4 as sixteen post-increment loads and four
 * pre-decrement stores: GCC built each of the matrix's addresses with a
 * move and an add (fmov has no displacement form) and spilled the rest. */
static inline __attribute__((always_inline)) void cspace_row(float *o,const float *p,float x,float y,float z,float w){
#if defined(__SH4__)||defined(__SH4_SINGLE__)||defined(__SH4_SINGLE_ONLY__)
 float *e=o+4;
 __asm__ volatile(
  "fmov.s @%1+,fr0\n\tfmul %3,fr0\n\tfmov.s @%1+,fr1\n\tfmul %3,fr1\n\t"
  "fmov.s @%1+,fr2\n\tfmul %3,fr2\n\tfmov.s @%1+,fr3\n\tfmul %3,fr3\n\t"
  "fmov.s @%1+,fr4\n\tfmul %4,fr4\n\tfadd fr4,fr0\n\tfmov.s @%1+,fr4\n\tfmul %4,fr4\n\tfadd fr4,fr1\n\t"
  "fmov.s @%1+,fr4\n\tfmul %4,fr4\n\tfadd fr4,fr2\n\tfmov.s @%1+,fr4\n\tfmul %4,fr4\n\tfadd fr4,fr3\n\t"
  "fmov.s @%1+,fr4\n\tfmul %5,fr4\n\tfadd fr4,fr0\n\tfmov.s @%1+,fr4\n\tfmul %5,fr4\n\tfadd fr4,fr1\n\t"
  "fmov.s @%1+,fr4\n\tfmul %5,fr4\n\tfadd fr4,fr2\n\tfmov.s @%1+,fr4\n\tfmul %5,fr4\n\tfadd fr4,fr3\n\t"
  "fmov.s @%1+,fr4\n\tfmul %6,fr4\n\tfadd fr4,fr0\n\tfmov.s @%1+,fr4\n\tfmul %6,fr4\n\tfadd fr4,fr1\n\t"
  "fmov.s @%1+,fr4\n\tfmul %6,fr4\n\tfadd fr4,fr2\n\tfmov.s @%1,fr4\n\tfmul %6,fr4\n\tfadd fr4,fr3\n\t"
  "fmov.s fr3,@-%0\n\tfmov.s fr2,@-%0\n\tfmov.s fr1,@-%0\n\tfmov.s fr0,@-%0"
  :"+&r"(e),"+&r"(p),"=m"(*(float (*)[4])o)
  :"f"(x),"f"(y),"f"(z),"f"(w),"m"(*(const float (*)[16])p)
  :"fr0","fr1","fr2","fr3","fr4");
#else
 unsigned i;
 for(i=0;i<4;++i){float a=p[i]*x;{const float b=p[4+i]*y;a=a+b;}{const float b=p[8+i]*z;a=a+b;}{const float b=p[12+i]*w;o[i]=a+b;}}
#endif
}
/* The translation row: the same with w 1, where p[12+i]*1 is p[12+i]
 * exactly (GCC folded the multiply too). */
static inline __attribute__((always_inline)) void cspace_row_t(float *o,const float *p,float x,float y,float z){
#if defined(__SH4__)||defined(__SH4_SINGLE__)||defined(__SH4_SINGLE_ONLY__)
 float *e=o+4;
 __asm__ volatile(
  "fmov.s @%1+,fr0\n\tfmul %3,fr0\n\tfmov.s @%1+,fr1\n\tfmul %3,fr1\n\t"
  "fmov.s @%1+,fr2\n\tfmul %3,fr2\n\tfmov.s @%1+,fr3\n\tfmul %3,fr3\n\t"
  "fmov.s @%1+,fr4\n\tfmul %4,fr4\n\tfadd fr4,fr0\n\tfmov.s @%1+,fr4\n\tfmul %4,fr4\n\tfadd fr4,fr1\n\t"
  "fmov.s @%1+,fr4\n\tfmul %4,fr4\n\tfadd fr4,fr2\n\tfmov.s @%1+,fr4\n\tfmul %4,fr4\n\tfadd fr4,fr3\n\t"
  "fmov.s @%1+,fr4\n\tfmul %5,fr4\n\tfadd fr4,fr0\n\tfmov.s @%1+,fr4\n\tfmul %5,fr4\n\tfadd fr4,fr1\n\t"
  "fmov.s @%1+,fr4\n\tfmul %5,fr4\n\tfadd fr4,fr2\n\tfmov.s @%1+,fr4\n\tfmul %5,fr4\n\tfadd fr4,fr3\n\t"
  "fmov.s @%1+,fr4\n\tfadd fr4,fr0\n\tfmov.s @%1+,fr4\n\tfadd fr4,fr1\n\t"
  "fmov.s @%1+,fr4\n\tfadd fr4,fr2\n\tfmov.s @%1,fr4\n\tfadd fr4,fr3\n\t"
  "fmov.s fr3,@-%0\n\tfmov.s fr2,@-%0\n\tfmov.s fr1,@-%0\n\tfmov.s fr0,@-%0"
  :"+&r"(e),"+&r"(p),"=m"(*(float (*)[4])o)
  :"f"(x),"f"(y),"f"(z),"m"(*(const float (*)[16])p)
  :"fr0","fr1","fr2","fr3","fr4");
#else
 unsigned i;
 for(i=0;i<4;++i){float a=p[i]*x;{const float b=p[4+i]*y;a=a+b;}{const float b=p[8+i]*z;a=a+b;}o[i]=a+p[12+i]*1.f;}
#endif
}
void dc_native_cspace_ptq(uint32_t cspace,uint32_t transformq,float out[20]){
 const uint32_t parent=*(const uint32_t *)(uintptr_t)cspace;
 const float *pm=QUAT_AT(*(const uint32_t *)(uintptr_t)(parent+16u));  /* t0: the parent's bone */
 const float *tq=QUAT_AT(transformq);
 float q[4],sc[4],tr[4],six[4],r[3][4],inv[3];uint32_t flag;unsigned i,k;
 _Pragma("GCC unroll 16")
 _Pragma("GCC unroll 16")for(i=0;i<4;++i){tr[i]=tq[i];q[i]=tq[4+i];sc[i]=tq[8+i];}
 __builtin_memcpy(&flag,pm+19,4);
 _Pragma("GCC unroll 16")
 _Pragma("GCC unroll 16")for(i=0;i<4;++i)six[i]=q[i]+q[i];
 r[0][0]=0.f+q[3];r[0][1]=0.f+q[2];r[0][2]=0.f-q[1];r[0][3]=1.f-1.f;
 r[1][0]=0.f-q[2];r[1][1]=0.f+q[3];r[1][2]=0.f+q[0];r[1][3]=1.f-1.f;
 r[2][0]=0.f+q[1];r[2][1]=0.f-q[0];r[2][2]=0.f+q[3];r[2][3]=1.f-1.f;
 _Pragma("GCC unroll 16")
 _Pragma("GCC unroll 16")for(k=0;k<3;++k){  /* vopmula acc, vf6, v; vopmsub v, v, vf6 */
  const float v0=r[k][0],v1=r[k][1],v2=r[k][2];
  const float a0=six[1]*v2,a1=six[2]*v0,a2=six[0]*v1;
  const float t0=v1*six[2],t1=v2*six[0],t2=v0*six[1];
  r[k][0]=a0-t0;r[k][1]=a1-t1;r[k][2]=a2-t2;
 }
 r[0][0]=r[0][0]+1.f;r[1][1]=r[1][1]+1.f;r[2][2]=r[2][2]+1.f;
 _Pragma("GCC unroll 16")
 for(k=0;k<3;++k)_Pragma("GCC unroll 16")for(i=0;i<4;++i)r[k][i]=r[k][i]*sc[k];
 if(flag){uint32_t bits[4];float v16[4];
  /* the parent's scale reciprocals only when they are used (AI-assisted) */
  for(i=0;i<3;++i)inv[i]=divs_accurate(1.f,pm[16+i]);
  __builtin_memcpy(&bits[0],&inv[0],4);__builtin_memcpy(&bits[1],&inv[1],4);__builtin_memcpy(&bits[2],&inv[2],4);
  bits[3]=(bits[2]&0x80000000u)?0xffffffffu:0u;
  __builtin_memcpy(v16,bits,16);
  for(k=0;k<3;++k)_Pragma("GCC unroll 16")for(i=0;i<4;++i)r[k][i]=r[k][i]*v16[i];
 }
 /* The parent's matrix read in place, four lanes at a time (AI-assisted):
  * a copy of it in locals, with q, r and the rest, was more than the FPU's
  * sixteen registers and GCC spilled them. Each lane's products and sums
  * are the same and in the same order; out is the joint's own bone, never
  * the parent's. */
 for(k=0;k<3;++k)cspace_row(out+4*k,pm,r[k][0],r[k][1],r[k][2],r[k][3]);
 cspace_row_t(out+12,pm,tr[0],tr[1],tr[2]);
 _Pragma("GCC unroll 16")
 _Pragma("GCC unroll 16")for(i=0;i<4;++i)out[16+i]=sc[i];
}

/* cspace<-parented-transformq-joint! bound to C (AI-assisted): once
 * mips2c_dc.cpp's dc_run has compared CSPACE_CHECKED calls, the joint's 80
 * bytes go straight into its bone without dc_run's dispatch and the copy.
 * Before that the call goes to the translation's entry, which compares. */
static goal_fn2 cspace_goal;
static uint64_t cspace_native(uint64_t cs,uint64_t tq){
 if(dc_cspace_native.checked<256u)return cspace_goal(cs,tq);
 ++dc_cspace_native.calls;
 dc_native_cspace_ptq((uint32_t)cs,(uint32_t)tq,
                      (float *)__builtin_assume_aligned((void *)(uintptr_t)*(const uint32_t *)(uintptr_t)((uint32_t)cs+16u),16));
 return 0;
}
int dc_res_native_install_cspace(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t a=0;
 if(!rebind_any(rt,sync,"cspace<-parented-transformq-joint!","dc-native-cspace<-parented-transformq-joint!",
                (uint32_t)(uintptr_t)cspace_native,&a,0))return 0;
 cspace_goal=(goal_fn2)(uintptr_t)a;
 return 1;
}

/* sp-orbiter in C (AI-assisted). Orbiting particles (Sandover's fireflies and
 * sparkles, about 420 a frame) call it from sp-process-block-2d. These are the
 * GOAL function's operations (engine/gfx/sprite/sparticle/sparticle.gc) in its
 * order, each one binary32 operation: sin is trigonometry.gc's polynomial on
 * the angle's low 16 bits (converted as the SH-4 backend's float-to-int
 * helper converts), cos is sin of 16384 + the angle, and quaternion*!,
 * quaternion-normalize!, quaternion->matrix and vector-matrix*! are this
 * file's versions of them. Its constants are GOAL's: the reader's double,
 * rounded to binary32. The first calls are compared in sparticle.cpp. */
volatile dc_orbiter_native_counts dc_orbiter_native;
static float goal_sin(float angle){
 /* (the int angle) as dc-sh4-float-to-int converts: 0x80000000 unless the
  * angle is below 2^31 (a NaN too), where C's conversion (ftrc) would
  * saturate a large positive angle to 0x7fffffff */
 const int32_t whole=angle<2147483648.f?(int32_t)angle:INT32_MIN;
 const float f2_0=(float)0.000095873795*(float)(int16_t)whole;
 const float f1_4=(float)0.999998*f2_0,f0_3=f2_0*f2_0;
 float f2=f2_0*f0_3,f1=f1_4+(float)-0.16666014*f2;
 f2=f2*f0_3;f1=f1+(float)0.008326521*f2;
 f2=f2*f0_3;f1=f1+(float)-0.0001956241*f2;
 {const float f0_4=f2*f0_3;return f1+(float)0.0000023042373*f0_4;}
}
void dc_native_sp_orbiter(uint32_t cpuinfo,uint32_t sprite,float frame_y){
 float *info=(float *)(uintptr_t)cpuinfo,*out=(float *)(uintptr_t)sprite;
 float *rotvel=QUAT_AT(cpuinfo+80u);
 const float *user=(const float *)(uintptr_t)*(const uint32_t *)(uintptr_t)(cpuinfo+108u);
 const float omega=info[3]+info[4]*frame_y;
 const float radius=info[2]+info[6]*frame_y;
 float s,co,hs,hc,a[4],in[4],m[16],v[4],r[4];unsigned i;
 info[3]=omega;info[2]=radius;
 s=goal_sin(omega);co=goal_sin(16384.f+omega);
 {const float half=.5f*info[5];hs=goal_sin(half);hc=goal_sin(16384.f+half);}
 a[0]=hs*co;a[1]=0.f;a[2]=hs*s;a[3]=hc;
 _Pragma("GCC unroll 16")for(i=0;i<4;++i)in[i]=rotvel[i];
 qmul(r,a,in);
 qnorm(in,r);
 _Pragma("GCC unroll 16")for(i=0;i<4;++i)rotvel[i]=in[i];
 v[0]=s*radius;v[1]=0.f;v[2]=co*radius;v[3]=1.f;
 q2m(m,in);
 _Pragma("GCC unroll 16")for(i=0;i<4;++i){
  float acc=m[i]*v[0];
  {const float p=m[4+i]*v[1];acc=acc+p;}
  {const float p=m[8+i]*v[2];acc=acc+p;}
  {const float p=m[12+i]*v[3];r[i]=acc+p;}
 }
 out[0]=r[0]+user[0];out[1]=r[1]+user[1];out[2]=r[2]+user[2];
}

/* decomp-fixed and decomp-frame in C (AI-assisted). Every animated actor's
 * joint decompressor runs them each frame (decomp-fixed once and decomp-frame
 * once or twice a request): about 2% of a Sandover frame in GOAL, plus the
 * shift and modulus helpers their control words call. These are the GOAL
 * functions' operations (engine/anim/joint.gc) in their order, each one
 * binary32 operation: (* a b c) is (a*b)*c, (+ a b c d) is ((a+b)+c)+d,
 * fderef-s16 is an int16 converted, and add-scaled-matrix! adds scale*src to
 * each of the 16 floats. The data is read with GOAL's own loads (floats where
 * GOAL loads a float, int16 where it loads an int16), at the same addresses.
 * The callers' arguments arrive as GOAL passes them, which is GCC's
 * convention for these prototypes (MIXED_STACK_ABI.md). The first
 * DECOMP_CHECKED calls of each also run the GOAL function on the same frame
 * and compare the bytes. */
enum {DECOMP_CHECKED=256};
volatile dc_decomp_native_counts dc_decomp_native;
typedef uint64_t (*decomp_fixed_fn)(uint64_t,uint64_t,uint64_t,float);
typedef uint64_t (*decomp_frame_fn)(uint64_t,uint64_t,uint64_t,float,uint64_t);
static decomp_fixed_fn decomp_fixed_goal;
static decomp_frame_fn decomp_frame_goal;
typedef float __attribute__((may_alias)) decomp_f32;
typedef int16_t __attribute__((may_alias)) decomp_s16;
typedef uint32_t __attribute__((may_alias)) decomp_u32;
static void add_scaled(float *dst,const float *src,float scale){
 unsigned i;
 _Pragma("GCC unroll 16")
 for(i=0;i<16;++i){const float t=scale*src[i];dst[i]=dst[i]+t;}
}
/* want: 1 for decomp-frame (a set bit means the data is there), 0 for
 * decomp-fixed (a clear bit means it is) */
static void decomp(uint32_t out,uint32_t joints,const uint32_t *ctrl,uint32_t mbits,uint32_t data,
                   const uint32_t *offsets,float amount,unsigned want){
 uint32_t d64=data+offsets[0],d32=data+offsets[1],d16=data+offsets[2],i;
 float *frame=(float *)(uintptr_t)out;
 if(((mbits&1u)!=0)==want){add_scaled(frame,(const float *)(uintptr_t)d64,amount);d64+=64;}
 if(((mbits&2u)!=0)==want){add_scaled(frame+16,(const float *)(uintptr_t)d64,amount);d64+=64;}
 /* (AI-assisted) The control word walked a nibble a joint, and want folded
  * into the three data bits once (decomp-fixed's data is where they are
  * clear): GCC shifted by a variable amount and compared each bit with want. */
 const uint32_t flip=want?0u:7u;uint32_t word=0;
 for(i=0;i<joints;++i){
  if(!(i&7u))word=ctrl[i>>3];
  const uint32_t c=(word&15u)^flip;word>>=4;
  float *tq=frame+32+12*i;
  if(c&1u){
   if(c&8u){
    tq[0]=tq[0]+amount**(const decomp_f32 *)(uintptr_t)d64;d64+=4;
    tq[1]=tq[1]+amount**(const decomp_f32 *)(uintptr_t)d64;d64+=4;
    tq[2]=tq[2]+amount**(const decomp_f32 *)(uintptr_t)d32;d32+=4;
   }else{
    {const float t=amount*(float)*(const decomp_s16 *)(uintptr_t)d32;tq[0]=tq[0]+t*4.f;}d32+=2;
    {const float t=amount*(float)*(const decomp_s16 *)(uintptr_t)d32;tq[1]=tq[1]+t*4.f;}d32+=2;
    {const float t=amount*(float)*(const decomp_s16 *)(uintptr_t)d16;tq[2]=tq[2]+t*4.f;}d16+=2;
   }
  }
  if(c&2u){
   /* the four words and the current quaternion in registers (AI-assisted):
    * a loop through a stack array before */
   const decomp_s16 *const w=(const decomp_s16 *)(uintptr_t)d64;d64+=8;
   float t0=(float)w[0],t1=(float)w[1],t2=(float)w[2],t3=(float)w[3],dot;
   const float q0=tq[4],q1=tq[5],q2=tq[6],q3=tq[7];
   {const float p0=t0*q0,p1=t1*q1,p2=t2*q2,p3=t3*q3;dot=p0+p1;dot=dot+p2;dot=dot+p3;}
   if(dot<0.f){t0=t0*-1.f;t1=t1*-1.f;t2=t2*-1.f;t3=t3*-1.f;}
   {const float a=amount*t0;tq[4]=q0+a*0.000030517578125f;}
   {const float a=amount*t1;tq[5]=q1+a*0.000030517578125f;}
   {const float a=amount*t2;tq[6]=q2+a*0.000030517578125f;}
   {const float a=amount*t3;tq[7]=q3+a*0.000030517578125f;}
  }
  if(c&4u){
   {const float t=amount*(float)*(const decomp_s16 *)(uintptr_t)d32;tq[8]=tq[8]+t*0.000244140625f;}d32+=2;
   {const float t=amount*(float)*(const decomp_s16 *)(uintptr_t)d32;tq[9]=tq[9]+t*0.000244140625f;}d32+=2;
   {const float t=amount*(float)*(const decomp_s16 *)(uintptr_t)d16;tq[10]=tq[10]+t*0.000244140625f;}d16+=2;
  }
 }
}
/* One scratch buffer for the checks' copies (AI-assisted): the decompressors'
 * before and after frames here, and sparticle.cpp's sp-process-block-2d
 * before-image. Each holds it only inside one call that runs nothing else
 * that checks, and a check that finds it taken skips that call. Separate
 * buffers cost the KOS heap 11.5 KB, and Snow's largest model needs a block
 * of about 70 KB. */
unsigned char dc_check_scratch[DC_CHECK_SCRATCH_BYTES] __attribute__((aligned(16)));
volatile uint32_t dc_check_scratch_taken;
#define decomp_saved (dc_check_scratch)
#define decomp_mine (dc_check_scratch+128+48*128)
static uint64_t decomp_fixed_native(uint64_t out,uint64_t joints,uint64_t anim,float amount){
 const uint32_t a=(uint32_t)anim;const uint32_t *hdr=(const uint32_t *)(uintptr_t)a;
 const uint32_t n=(uint32_t)joints,bytes=128u+48u*n;
 ++dc_decomp_native.calls[0];
 if(dc_decomp_native.checked[0]<DECOMP_CHECKED && n<=128u && !dc_check_scratch_taken){dc_check_scratch_taken=1;
  void *frame=(void *)(uintptr_t)(uint32_t)out;
  memcpy(decomp_saved,frame,bytes);
  decomp((uint32_t)out,n,hdr,hdr[15],a+80u,hdr+16,amount,0);
  memcpy(decomp_mine,frame,bytes);memcpy(frame,decomp_saved,bytes);
  decomp_fixed_goal(out,joints,anim,amount);
  ++dc_decomp_native.checked[0];if(memcmp(decomp_mine,frame,bytes))++dc_decomp_native.mismatches[0];
  dc_check_scratch_taken=0;return 0;
 }
 decomp((uint32_t)out,n,hdr,hdr[15],a+80u,hdr+16,amount,0);
 return 0;
}
static uint64_t decomp_frame_native(uint64_t out,uint64_t joints,uint64_t anim,float amount,uint64_t hdr_address){
 const uint32_t a=(uint32_t)anim;const uint32_t *hdr=(const uint32_t *)(uintptr_t)(uint32_t)hdr_address;
 const uint32_t n=(uint32_t)joints,bytes=128u+48u*n;
 ++dc_decomp_native.calls[1];
 if(dc_decomp_native.checked[1]<DECOMP_CHECKED && n<=128u && !dc_check_scratch_taken){dc_check_scratch_taken=1;
  void *frame=(void *)(uintptr_t)(uint32_t)out;
  memcpy(decomp_saved,frame,bytes);
  decomp((uint32_t)out,n,hdr,hdr[15],a+16u,(const uint32_t *)(uintptr_t)a,amount,1);
  memcpy(decomp_mine,frame,bytes);memcpy(frame,decomp_saved,bytes);
  decomp_frame_goal(out,joints,anim,amount,hdr_address);
  ++dc_decomp_native.checked[1];if(memcmp(decomp_mine,frame,bytes))++dc_decomp_native.mismatches[1];
  dc_check_scratch_taken=0;return 0;
 }
 decomp((uint32_t)out,n,hdr,hdr[15],a+16u,(const uint32_t *)(uintptr_t)a,amount,1);
 return 0;
}

/* sp-get-particle in C (AI-assisted). Every particle launch asks it for a free
 * slot: in GOAL its scan tests the 64-bit allocation words a bit at a time
 * with (ash 1 bit), each a call to the 64-bit shift helper. The same scan:
 * the group's blocks from the first, the lowest set bit of the first nonzero
 * word, cleared; the group's num-alloc counted; the slot's cpuinfo marked
 * valid (#t) and returned, or #f when every word is zero. The first
 * GETP_CHECKED calls predict the slot, run the GOAL function instead and
 * compare its answer and the cleared bit. */
enum {GETP_CHECKED=256};
volatile dc_getp_native_counts dc_getp_native;
typedef uint64_t (*getp_fn)(uint64_t,uint64_t,uint64_t);
static getp_fn getp_goal;
static uint32_t getp_true,getp_false;
typedef uint64_t __attribute__((may_alias)) getp_u64;
typedef int32_t __attribute__((may_alias)) getp_s32;
typedef uint32_t __attribute__((may_alias)) getp_u32;
/* the slot's block and bit, or -1 */
static int32_t getp_find(uint32_t sys,int group,uint32_t *word_at,uint32_t *bit_out){
 const getp_s32 *blocks=(const getp_s32 *)(uintptr_t)sys;
 const int32_t first=group==1?blocks[0]:0,count=group==1?blocks[1]:blocks[0];
 const uint32_t table=*(const getp_u32 *)(uintptr_t)(sys+32u);
 int32_t b;
 for(b=0;b<count;++b){
  const uint32_t at=table+8u*(uint32_t)(first+b);
  const uint64_t w=*(const getp_u64 *)(uintptr_t)at;
  if(w){*word_at=at;*bit_out=(uint32_t)__builtin_ctzll(w);return first+b;}
 }
 return -1;
}
static uint64_t getp_native(uint64_t system,uint64_t group,uint64_t state){
 const uint32_t sys=(uint32_t)system;uint32_t at=0,bit=0;
 const int g=(int64_t)group==1?1:0;
 const int32_t block=getp_find(sys,(int64_t)group==1?1:0,&at,&bit);
 uint32_t cpu;
 ++dc_getp_native.calls;
 cpu=block<0?getp_false:*(const getp_u32 *)(uintptr_t)(sys+36u)+144u*(bit+64u*(uint32_t)block);
 if(dc_getp_native.checked<GETP_CHECKED){
  const uint64_t r=getp_goal(system,group,state);
  ++dc_getp_native.checked;
  if((uint32_t)r!=cpu || (block>=0 && ((*(const getp_u64 *)(uintptr_t)at>>bit)&1u)))++dc_getp_native.mismatches;
  return r;
 }
 if(block<0)return getp_false;
 *(getp_u64 *)(uintptr_t)at^=(uint64_t)1u<<bit;
 ((getp_s32 *)(uintptr_t)(sys+16u))[g]+=1;
 *(getp_u32 *)(uintptr_t)(cpu+128u)=getp_true;
 return cpu;
}
/* A float-returning GOAL function leaves its result in FR0 for native callers
 * and its bits in R0:R1, sign extended, where mips2c's jalr reads v0
 * (lower_sh4_ir.py's float return). A C function returns FR0 only, so its
 * stub calls it and then copies FR0 the same way (AI-assisted):
 *   sts.l pr,@-r15; mov.l @(target),r0; jsr @r0; nop; flds fr0,fpul;
 *   sts fpul,r0; mov r0,r1; shll r1; subc r1,r1; lds.l @r15+,pr; rts; nop */
static int rebind_float(dc_goal_runtime *rt,dc_goal_cache_sync sync,const char *name,const char *native_name,
                        uint32_t target,uint32_t *original){
 static unsigned char code[8][28] __attribute__((aligned(4)));static unsigned used;
 static const uint16_t words[12]={0x4f22,0xd005,0x400b,0x0009,0xf01d,0x005a,0x6103,0x4100,0x311a,0x4f26,0x000b,0x0009};
 dc_goal_code_export function;dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t symbol,old,native;enum dc_goal_error prior=rt->error;
 if(used>=8)return 0;
 symbol=dc_goal_find(rt,name);old=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(rt->error!=DC_GOAL_OK || !old || !dc_goal_code_entry(rt,old,&info) || info.symbol!=symbol){rt->error=prior;return 0;}
 memcpy(code[used],words,24);memcpy(code[used]+24,&target,4);
 function=(dc_goal_code_export){native_name,code[used],28,NULL,0};++used;
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 native=dc_goal_symbol_value(rt,dc_goal_find(rt,native_name));
 if(!native || !dc_goal_set_symbol(rt,symbol,native))return 0;
 *original=old;
 return 1;
}
/* vector-vector-distance and vector-length (vector.gc) in C (AI-assisted):
 * VU0 code the SH-4 backend lowers lane by lane, each lane one binary32
 * operation. The squared lanes' w-sum is ((1*x2 + 1*y2) + 1*z2) (mula.x,
 * madda.y, madd.z with vf0.w), Q its square root, and the result (0+1)*Q (vf1.x
 * is vf0.x + vf0.w). vf0.w is a value, so 1*x is not folded. The distance is
 * of arg1 - arg0. The first VLEN_CHECKED calls of each also run the GOAL
 * function and compare the bits. */
enum {VLEN_CHECKED=256};
volatile dc_vlen_native_counts dc_vlen_native;
typedef float (*vdist_fn)(uint64_t,uint64_t);
typedef float (*vlen_fn)(uint64_t);
static vdist_fn vdist_goal;
static vlen_fn vlen_goal;
static volatile float vlen_one=1.f,vlen_zero=0.f;
static float vlen_of(float x,float y,float z){
 const float one=vlen_one,zero=vlen_zero;
 const float x2=x*x,y2=y*y,z2=z*z;
 float acc=one*x2;
 {const float t=one*y2;acc=acc+t;}
 {const float t=one*z2;acc=acc+t;}
 {const float q=__builtin_sqrtf(acc),lane=zero+one;return lane*q;}
}
static int same_float(float a,float b){uint32_t x,y;memcpy(&x,&a,4);memcpy(&y,&b,4);return x==y;}
static float vdist_native(uint64_t a0,uint64_t a1){
 const float *a=QUAT_AT(a0),*b=QUAT_AT(a1);
 const float r=vlen_of(b[0]-a[0],b[1]-a[1],b[2]-a[2]);
 ++dc_vlen_native.calls[0];
 if(dc_vlen_native.checked[0]<VLEN_CHECKED){
  const float g=vdist_goal(a0,a1);
  ++dc_vlen_native.checked[0];if(!same_float(r,g))++dc_vlen_native.mismatches[0];
  return g;
 }
 return r;
}
static float vlen_native(uint64_t a0){
 const float *a=QUAT_AT(a0);
 const float r=vlen_of(a[0],a[1],a[2]);
 ++dc_vlen_native.calls[1];
 if(dc_vlen_native.checked[1]<VLEN_CHECKED){
  const float g=vlen_goal(a0);
  ++dc_vlen_native.checked[1];if(!same_float(r,g))++dc_vlen_native.mismatches[1];
  return g;
 }
 return r;
}
/* atan0 and atan (trigonometry.gc) in C (AI-assisted): sunken's fish, the
 * cameras and vector-x-angle/vector-y-angle call them every frame. atan0 is
 * the EE's series written out step by step in GOAL, each step one binary32
 * operation in the source's order (the madda chain is a multiply, then an
 * add to acc); atan picks the quadrant as the GOAL code does. Results are
 * in rotation units. The first ATAN_CHECKED calls of each also run the GOAL
 * function and compare the bits. */
enum {ATAN_CHECKED=256};
typedef float (*atan_fn)(float,float);
volatile uint32_t dc_atan_native[6];  /* calls, checked, mismatches: atan0, atan (--dump dc_atan_native 24) */
static atan_fn atan0_goal,atan_goal;
static float atan_k(uint32_t bits){float f;memcpy(&f,&bits,4);return f;}
static float atan0_of(float y,float x){
 float f1=y-x;
 {const float d=y+x;f1=f1/d;}
 {const float f2=f1*f1,f3=f1*f2;
  const float a=f1*atan_k(0x4622f97cu);
  const float f4=f2*f2,f5=f3*f2,f6=f4*f3,f7=f5*f4,f8=f6*f4,f9=f7*f4,f10=f8*f4;
  float acc=a+atan_k(0x46000000u);
  {const float t=f3*atan_k(0xc55946e1u);acc=acc+t;}
  {const float t=f5*atan_k(0x450207fdu);acc=acc+t;}
  {const float t=f6*atan_k(0xc4b556ceu);acc=acc+t;}
  {const float t=f7*atan_k(0x447b6ca4u);acc=acc+t;}
  {const float t=f8*atan_k(0xc411ca52u);acc=acc+t;}
  {const float t=f9*atan_k(0x43640558u);acc=acc+t;}
  {const float t=f10*atan_k(0xc2292434u);return acc+t;}}
}
static float atan_of(float y,float x){
 if(x==0.f && y==0.f)return 0.f;
 if(x<0.f && y<0.f)return -32768.f+atan0_of(-y,-x);
 if(y<0.f)return -atan0_of(-y,x);
 if(x<0.f)return 32768.f-atan0_of(y,-x);
 return atan0_of(y,x);
}
static float atan0_native(float y,float x){
 const float r=atan0_of(y,x);
 ++dc_atan_native[0];
 if(dc_atan_native[1]<ATAN_CHECKED){
  const float g=atan0_goal(y,x);
  ++dc_atan_native[1];if(!same_float(r,g))++dc_atan_native[2];
  return g;
 }
 return r;
}
static float atan_native(float y,float x){
 const float r=atan_of(y,x);
 ++dc_atan_native[3];
 if(dc_atan_native[4]<ATAN_CHECKED){
  const float g=atan_goal(y,x);
  ++dc_atan_native[4];if(!same_float(r,g))++dc_atan_native[5];
  return g;
 }
 return r;
}
/* pc-port-raw-ray-sphere-implementation (collide-func.gc) in C (AI-assisted).
 * Collision's ray and moving-sphere tests call it for every sphere they try: a
 * sphere of radius rad at the origin, a ray from o (vf1) along d (vf2). The VU
 * code, lane by lane as the backend lowers it, each step one binary32
 * operation: dd = (dx dx + dy dy) + dz dz, b = (dy oy + dx ox) + dz oz,
 * c = (oy oy + ox ox) + (oz oz - rad rad). A register moved out of a vector is
 * its low 64 bits, so its sign is the y lane's: c's sign set is inside (0);
 * dd 0, b's sign clear, or disc = b b - c dd with its sign set is a miss
 * (-1e8); so is b + dd and disc - (b + dd)^2 both with their sign set (too
 * far). Otherwise 0 - (b + sqrt disc) (1 / dd). The first RAY_CHECKED calls
 * also run the GOAL function and compare the bits. */
enum {RAY_CHECKED=256};
volatile uint32_t dc_ray_native[3];  /* calls, checked, mismatches */
typedef float (*ray_fn)(float,uint64_t,uint64_t);
static ray_fn ray_goal;
static volatile float ray_one=1.f,ray_zero=0.f;
static inline uint32_t ray_bits(float f){uint32_t b;__builtin_memcpy(&b,&f,4);return b;}
__attribute__((optimize("fp-contract=off")))
static float ray_of(float rad,const float *o,const float *d){
 const float one=ray_one,zero=ray_zero,miss=-100000000.f;
 float dd,b,c,inv,disc,s,e,f;
 dd=d[0]*d[0];{const float t=d[1]*d[1];dd=dd+t;}{const float t=d[2]*d[2];dd=dd+t;}
 {const float y=o[1]*o[1],x=o[0]*o[0],z=o[2]*o[2],r=rad*rad;c=y+x;{const float zr=z-r;c=c+zr;}}
 {const float y=d[1]*o[1],x=d[0]*o[0],z=d[2]*o[2];b=y+x;b=b+z;}
 if(ray_bits(c)&0x80000000u)return 0.f;
 if(dd==0.f)return miss;
 inv=one/dd;inv=one*inv;
 {const float bb=b*b,cd=c*dd;disc=bb-cd;}
 if(!(ray_bits(b)&0x80000000u))return miss;
 if(ray_bits(disc)&0x80000000u)return miss;
 s=one*__builtin_sqrtf(disc);
 e=b+dd;{const float e2=e*e;f=disc-e2;}
 if(ray_bits(e)&ray_bits(f)&0x80000000u)return miss;
 {const float t=(b+s)*inv;return zero-t;}
}
static float ray_native(float rad,uint64_t origin,uint64_t dir){
 const float r=ray_of(rad,QUAT_AT(origin),QUAT_AT(dir));
 ++dc_ray_native[0];
 if(dc_ray_native[1]<RAY_CHECKED){
  const float g=ray_goal(rad,origin,dir);
  ++dc_ray_native[1];if(ray_bits(r)!=ray_bits(g))++dc_ray_native[2];
  return g;
 }
 return r;
}
/* vector-cross! (vector.gc) in C (AI-assisted), from its IR as the backend
 * lowers it lane by lane, each lane one binary32 operation: (a.y b.z, a.z b.x,
 * a.x b.y, a.x b.x) less (b.y a.z, b.z a.x, b.x a.y, b.x a.x), all four lanes
 * stored (about 255 calls a frame). The first 256 calls also run GOAL's and
 * compare the 16 bytes it stores. (vector-float*! is not rebound: its symbol
 * does not hold a code entry registered under that name.) */
volatile dc_vops_native_counts dc_vops_native;
typedef uint64_t (*vcross_fn)(uint64_t,uint64_t,uint64_t);
static vcross_fn vcross_goal;
static uint64_t vcross_native(uint64_t dst,uint64_t a0,uint64_t b0){
 const float *a=QUAT_AT(a0),*b=QUAT_AT(b0);float r[4],*d=QUAT_AT(dst);
 const float ax=a[0],ay=a[1],az=a[2],bx=b[0],by=b[1],bz=b[2];
 {const float p0=ay*bz,p1=az*bx,p2=ax*by,p3=ax*bx,q0=by*az,q1=bz*ax,q2=bx*ay,q3=bx*ax;
  r[0]=p0-q0;r[1]=p1-q1;r[2]=p2-q2;r[3]=p3-q3;}
 ++dc_vops_native.calls[0];
 if(dc_vops_native.checked[0]<256u){
  vcross_goal(dst,a0,b0);
  ++dc_vops_native.checked[0];if(memcmp(r,d,16))++dc_vops_native.mismatches[0];
  return dst;
 }
 d[0]=r[0];d[1]=r[1];d[2]=r[2];d[3]=r[3];
 return dst;
}
/* art-group's lookup-art (method 10, joint.gc) in C (AI-assisted): the scan of
 * the group's elements for one of the type asked for whose name is the name
 * asked for, by name= or, past the group's own name and a separator, by
 * string-charp=; with no type, by name= alone. The same reads in the same
 * order as the GOAL method, so an element the GOAL method would fault on is
 * one this faults on. Ambient actors and the loader's spooled animations look
 * art up by name every frame; with name=, string= and string-charp= it was
 * about 5% of a Sandover frame. The first ART_CHECKED calls also run the GOAL
 * method and compare. GOAL addresses are C addresses, 4 past a basic's start
 * (deftype offsets count from the start): art name +4, length +8, an
 * art-group's elements from +28; a string's characters from +4; a basic's
 * type at -4. */
enum {ART_LOOKUP_METHOD=10,ART_CHECKED=256};
typedef uint64_t (*art_fn)(uint64_t,uint64_t,uint64_t);
static art_fn art_goal;
static uint32_t art_s7,art_string_type,art_symbol_type;
volatile dc_art_native_counts dc_art_native;
static inline uint32_t art_word(uint32_t a){uint32_t v;memcpy(&v,(const void *)(uintptr_t)a,4);return v;}
static inline uint8_t art_byte(uint32_t a){return *(const uint8_t *)(uintptr_t)a;}
/* string-charp=: the characters from a and from b */
static int art_chars_equal(uint32_t a,uint32_t b){
 for(;art_byte(a) && art_byte(b);++a,++b)if(art_byte(a)!=art_byte(b))return 0;
 return !art_byte(a) && !art_byte(b);
}
/* string= */
static int art_string_equal(uint32_t a,uint32_t b){
 if(!a || !b)return 0;
 return art_chars_equal(a+4u,b+4u);
}
/* name=: the result is truthy (not #f) */
static int art_name_equal(uint32_t a,uint32_t b){
 uint32_t ta,tb;
 if(a==b)return 1;
 ta=art_word(a-4u);
 if(ta==art_string_type){
  tb=art_word(b-4u);
  if(tb==art_string_type)return art_string_equal(a,b);
  if(tb==art_symbol_type)return art_string_equal(a,art_word(b+DC_GOAL_SYM_TO_STRING_OFFSET));
 }
 tb=art_word(b-4u);
 if(tb==art_string_type && art_word(a-4u)==art_symbol_type)return art_string_equal(b,art_word(a+DC_GOAL_SYM_TO_STRING_OFFSET));
 return 0;
}
static uint32_t art_lookup(uint32_t group,uint32_t name,uint32_t type){
 const int32_t length=(int32_t)art_word(group+8u);int32_t i;
 if(type!=art_s7){
  uint32_t skip=0,own=art_word(group+4u)+4u;
  while(art_byte(own+skip))++skip;
  ++skip;
  for(i=0;i<length;++i){
   const uint32_t e=art_word(group+28u+4u*(uint32_t)i);uint32_t en;
   if(e==art_s7 || art_word(e-4u)!=type)continue;
   en=art_word(e+4u);
   if(art_name_equal(name,en) || art_chars_equal(name+4u,en+4u+skip))return e;
  }
  return art_s7;
 }
 for(i=0;i<length;++i){
  const uint32_t e=art_word(group+28u+4u*(uint32_t)i);
  if(e!=art_s7 && art_name_equal(name,art_word(e+4u)))return e;
 }
 return art_s7;
}
static uint64_t art_native(uint64_t group,uint64_t name,uint64_t type){
 const uint32_t got=art_lookup((uint32_t)group,(uint32_t)name,(uint32_t)type);
 ++dc_art_native.calls;
 if(dc_art_native.checked<ART_CHECKED){
  const uint64_t want=art_goal(group,name,type);
  ++dc_art_native.checked;
  if((uint32_t)want!=got){if(!dc_art_native.mismatches){dc_art_native.first[0]=(uint32_t)group;dc_art_native.first[1]=(uint32_t)name;dc_art_native.first[2]=(uint32_t)type;dc_art_native.first[3]=got;dc_art_native.first[4]=(uint32_t)want;dc_art_native.first[5]=(uint32_t)(want>>32);}
   ++dc_art_native.mismatches;return want;}
 }
 return got;
}
/* vector-matrix*! (matrix.gc) in C (AI-assisted): dst = vec * mat as the
 * vector unit does it, acc = row0 * x, + row1 * y, + row2 * z, then the result
 * acc + row3 * w, each multiply and add a binary32 operation. dst may be vec.
 * dc_vops_native's second counters; the first 256 calls also run GOAL's. */
typedef uint64_t (*vmat_fn)(uint64_t,uint64_t,uint64_t);
static vmat_fn vmat_goal;
/* GCC would fuse a multiply and add into FMAC (one rounding) */
__attribute__((optimize("fp-contract=off")))
static uint64_t vmat_native(uint64_t dst,uint64_t vec,uint64_t mat){
 const float *v=QUAT_AT(vec),*m=QUAT_AT(mat);float r[4],*d=QUAT_AT(dst);unsigned i;
 const float x=v[0],y=v[1],z=v[2],w=v[3];
 _Pragma("GCC unroll 4")for(i=0;i<4;++i){
  float acc=m[i]*x;
  acc=acc+m[4+i]*y;
  acc=acc+m[8+i]*z;
  r[i]=acc+m[12+i]*w;
 }
 ++dc_vops_native.calls[1];
 if(dc_vops_native.checked[1]<256u){
  vmat_goal(dst,vec,mat);
  ++dc_vops_native.checked[1];if(memcmp(r,d,16))++dc_vops_native.mismatches[1];
  return dst;
 }
 d[0]=r[0];d[1]=r[1];d[2]=r[2];d[3]=r[3];
 return dst;
}
/* matrix*! (matrix.gc) in C (AI-assisted): dst = src1 * src2, each row of
 * src1 through src2 as vector-matrix*! above (acc = row0 x, + row1 y, + row2
 * z, then + row3 w, each a binary32 operation). Any arguments may be the same
 * matrix: all 32 inputs are read first. The first 256 calls also run GOAL's
 * and compare the 64 bytes. */
volatile uint32_t dc_mmul_native[3];  /* calls, checked, mismatches */
static vmat_fn mmul_goal;
__attribute__((optimize("fp-contract=off")))
static uint64_t mmul_native(uint64_t dst,uint64_t src1,uint64_t src2){
 const float *a=QUAT_AT(src1),*b=QUAT_AT(src2);float in[16],m[16],r[16],*d=QUAT_AT(dst);unsigned i,j;
 _Pragma("GCC unroll 16")for(i=0;i<16;++i){in[i]=a[i];m[i]=b[i];}
 _Pragma("GCC unroll 4")for(j=0;j<4;++j){
  const float x=in[4*j],y=in[4*j+1],z=in[4*j+2],w=in[4*j+3];
  _Pragma("GCC unroll 4")for(i=0;i<4;++i){
   float acc=m[i]*x;
   acc=acc+m[4+i]*y;
   acc=acc+m[8+i]*z;
   r[4*j+i]=acc+m[12+i]*w;
  }
 }
 ++dc_mmul_native[0];
 if(dc_mmul_native[1]<256u){
  mmul_goal(dst,src1,src2);
  ++dc_mmul_native[1];if(memcmp(r,d,64))++dc_mmul_native[2];
  return dst;
 }
 _Pragma("GCC unroll 16")for(i=0;i<16;++i)d[i]=r[i];
 return dst;
}
/* mem-copy! (gcommon.gc) in C (AI-assisted): an ascending byte copy of size
 * bytes (none when size is not positive), returning dst. Where the ascending
 * copy cannot read a byte it wrote (dst not inside (src, src+size)), it is a
 * memmove; otherwise the byte loop. The first 256 non-overlapping calls of up
 * to 4096 bytes also run GOAL's and compare dst with src's bytes before. */
typedef uint64_t (*mcopy_fn)(uint64_t,uint64_t,uint64_t);
static mcopy_fn mcopy_goal;
volatile dc_mcopy_native_counts dc_mcopy_native;
static uint64_t mcopy_native(uint64_t dst,uint64_t src,uint64_t size){
 const int64_t n=(int64_t)size;
 unsigned char *d=(unsigned char *)(uintptr_t)(uint32_t)dst;const unsigned char *s=(const unsigned char *)(uintptr_t)(uint32_t)src;
 ++dc_mcopy_native.calls;
 if(n<=0)return dst;
 if(d>s && d<s+n){int64_t i;for(i=0;i<n;++i)d[i]=s[i];return dst;}
 if(dc_mcopy_native.checked<256u && n<=4096){
  static unsigned char before[4096];
  memcpy(before,s,(size_t)n);
  mcopy_goal(dst,src,size);
  ++dc_mcopy_native.checked;if(memcmp(d,before,(size_t)n))++dc_mcopy_native.mismatches;
  return dst;
 }
 memmove(d,s,(size_t)n);
 return dst;
}
/* sp-process-block (sparticle.gc) without the scratchpad (AI-assisted). The
 * original copies a block's cpuinfo (144 bytes a particle), vector (48) and
 * adgif (80) records to the scratchpad, has sp-process-block-2d or -3d update
 * them there, and copies the cpuinfo and vector records back: 464 bytes a
 * particle twice a frame, 18% of the display process in Sandover. Here the
 * block function updates the records where they are. The adgif copy is never
 * read (each cpuinfo points at its adgif in the table). What differs is only
 * what a callback sees mid-block: an effect on a particle of the current block
 * through the tables (a kill by key, a particle launched into a free slot of
 * the block) now lasts, where the copy back would have undone it.
 * dc_particles_in_place = 0 runs the original. --dump dc_spblock_native 8:
 * blocks updated in place, and installed. */
typedef uint64_t (*spblock_fn)(uint64_t,uint64_t,uint64_t,uint64_t);
typedef uint64_t (*spblock_kind_fn)(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
typedef uint64_t (*spblock_paused_fn)(void);
static spblock_fn spblock_goal;
static uint32_t spblock_2d,spblock_3d,spblock_paused,spblock_s7;
volatile uint32_t dc_particles_in_place=1;
volatile uint32_t dc_spblock_native[2];
static uint64_t spblock_native(uint64_t system,uint64_t first,uint64_t array,uint64_t count){
 const uint32_t sys=(uint32_t)system,is3d=art_word(sys+24u);(void)array;
 uint32_t cpu,vec;uint64_t paused;
 if(!dc_particles_in_place)return spblock_goal(system,first,array,count);
 cpu=art_word(sys+36u)+144u*(uint32_t)first;vec=art_word(sys+40u)+48u*(uint32_t)first;
 paused=((spblock_paused_fn)(uintptr_t)art_word(spblock_paused))();
 ++dc_spblock_native[0];
 ((spblock_kind_fn)(uintptr_t)art_word(is3d!=spblock_s7?spblock_3d:spblock_2d))(system,cpu,vec,first,count,paused);
 return 0;
}
static int install_spblock(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0;
 spblock_2d=dc_goal_find(rt,"sp-process-block-2d");spblock_3d=dc_goal_find(rt,"sp-process-block-3d");
 spblock_paused=dc_goal_find(rt,"paused?");spblock_s7=rt->s7;
 if(!spblock_2d || !spblock_3d || !spblock_paused)return 0;
 if(!rebind(rt,sync,"sp-process-block","dc-native-sp-process-block",(uint32_t)(uintptr_t)spblock_native,&old))return 0;
 spblock_goal=(spblock_fn)(uintptr_t)old;
 return 1;
}
/* *pc-settings*'s ps2-parts? on (AI-assisted). The PC port's default (#f)
 * spawns every launcher's particles at full density at any distance and makes
 * launchers visible within a sphere 8 times their own (sparticle-launcher.gc);
 * #t is the original's behaviour: density falling off with distance and the
 * launcher's own visibility sphere. The level ELF has no settings menu, so it
 * is set each frame where the field still reads #f. Offset 276: the field's
 * load in the compiled inspect method of pc-settings. dc_ps2_particles = 0
 * leaves the PC default. --dump dc_ps2_particles_set 4: frames it was set. */
volatile uint32_t dc_ps2_particles=1,dc_ps2_particles_set,dc_ps2_lod=1,dc_ps2_lod_set;
void dc_res_native_ps2_particles(dc_goal_runtime *rt){
 static uint32_t symbol,type;uint32_t value;enum dc_goal_error prior=rt->error;
 if(!dc_ps2_particles)return;
 if(!symbol || !type){
  symbol=dc_goal_find(rt,"*pc-settings*");
  type=dc_goal_symbol_value(rt,dc_goal_find(rt,"pc-settings-jak1"));
  rt->error=prior;
  if(!symbol || !type){symbol=type=0;return;}
 }
 value=dc_goal_symbol_value(rt,symbol);rt->error=prior;
 if(!value || value==rt->s7 || (value&7u)!=4u || art_word(value-4u)!=type)return;
 /* ps2-lod-dist? (AI-assisted): the original's actor LOD distances
  * (dma-add-process-drawable, drawable.gc). The PC default draws every actor
  * at its first LOD at any distance, its bones made each frame; #t picks the
  * LOD by distance and leaves an actor past its last LOD's distance undrawn,
  * as the PS2 did. Offset 296: five symbols after ps2-parts?, checked by the
  * two floats after it holding reset-ps2's 1.0 (shrub-dist-mod at 304,
  * lod-dist-mod at 308). dc_ps2_lod = 0 leaves the PC default. */
 if(dc_ps2_lod && art_word(value+296u)==rt->s7 && art_word(value+304u)==0x3f800000u && art_word(value+308u)==0x3f800000u){
  const uint32_t t=rt->s7+DC_FIX_SYM_TRUE;memcpy((void *)(uintptr_t)(value+296u),&t,4);++dc_ps2_lod_set;}
 if(art_word(value+276u)!=rt->s7)return;
 {const uint32_t t=rt->s7+DC_FIX_SYM_TRUE;memcpy((void *)(uintptr_t)(value+276u),&t,4);}
 ++dc_ps2_particles_set;
}
static int install_art_lookup(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-art-group-lookup-art",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)art_native,type,old,native,symbol,parent;
 enum dc_goal_error prior=rt->error;
 type=dc_goal_symbol_value(rt,dc_goal_find(rt,"art-group"));
 art_string_type=dc_goal_symbol_value(rt,dc_goal_find(rt,"string"));
 art_symbol_type=dc_goal_symbol_value(rt,dc_goal_find(rt,"symbol"));
 parent=dc_goal_symbol_value(rt,dc_goal_find(rt,"art"));
 old=type?dc_goal_get_method(rt,type,ART_LOOKUP_METHOD):0;
 /* art-group's own method, not the one art leaves */
 if(rt->error!=DC_GOAL_OK || !type || !parent || !art_string_type || !art_symbol_type || !old ||
    !dc_goal_code_entry(rt,old,&info) || old==dc_goal_get_method(rt,parent,ART_LOOKUP_METHOD)){rt->error=prior;return 0;}
 art_s7=rt->s7;art_goal=(art_fn)(uintptr_t)old;
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 symbol=dc_goal_find(rt,"dc-native-art-group-lookup-art");native=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(!native || !dc_goal_method_set(rt,type,ART_LOOKUP_METHOD,native,1))return 0;
 return dc_goal_get_method(rt,type,ART_LOOKUP_METHOD)==native;
}
/* dead-pool-heap's find-gap-by-size (method 24, gkernel.gc) in C (AI-assisted):
 * from first-gap, each alive record's gap-size until one holds size bytes.
 * get-process calls it for every process spawned into *nk-dead-pool*; with
 * the pool full (Robot Cave's actors failing to start, 2026-12-02) the GOAL
 * walk was about 5 ms of a frame. Basic fields are 4 bytes below their
 * offsets: the pool's first-gap +48 and its kheap's base +60 and top +64; a
 * process's allocated-length +68, its type's size (112) from the process
 * type; a record's process +0 and next +8. The first GAP_CHECKED calls also
 * run the GOAL method and compare. --dump dc_gap_native 20: calls, records
 * walked, calls answering #f (no gap: the spawn fails), compared, mismatches. */
enum {GAP_METHOD=24,GAP_CHECKED=256};
volatile uint32_t dc_gap_native[5];
static uint32_t gap_false,gap_process_size,gap_viewer,gap_ready;
static goal_fn2 gap_goal;
static inline uint32_t gap_word(uint32_t a){uint32_t v;memcpy(&v,(const void *)(uintptr_t)a,4);return v;}
static int32_t gap_size_of(uint32_t pool,uint32_t rec){
 const uint32_t proc=gap_word(rec),next=gap_word(rec+8u);
 if(proc!=gap_false){
  const uint32_t end=proc+gap_process_size+gap_word(proc+68u);
  return next!=gap_false?(int32_t)(gap_word(next)-end):(int32_t)(gap_word(pool+64u)-(end+4u));
 }
 return next!=gap_false?(int32_t)(gap_word(next)-(gap_word(pool+60u)+4u)):(int32_t)(gap_word(pool+64u)-gap_word(pool+60u));
}
static uint64_t gap_native(uint64_t pool,uint64_t size){
 const uint32_t p=(uint32_t)pool;uint32_t rec=gap_word(p+48u),walked=0;
 while(rec!=gap_false && (int64_t)gap_size_of(p,rec)<(int64_t)size){rec=gap_word(rec+8u);++walked;}
 ++dc_gap_native[0];dc_gap_native[1]+=walked;
 if(rec==gap_false)++dc_gap_native[2];
 if(dc_gap_native[3]<GAP_CHECKED){
  const uint64_t want=gap_goal(pool,size);
  ++dc_gap_native[3];
  if((uint32_t)want!=rec){++dc_gap_native[4];return want;}
 }
 return rec;
}
/* init-entity (entity.gc) around the GOAL function (AI-assisted), for the
 * level checks: an actor still 'ready after it never ran its init (the
 * runtime refused it: the process ledger was full), and a viewer is the
 * stand-in birth! makes for an actor whose type's code is not loaded (a
 * neighbour's DGO object stage_level.py's BORROWED lacks). --dump
 * dc_actor_births 336: inits, left 'ready, viewers, then the first 16 names
 * of each (20 characters). */
volatile dc_actor_births_counts dc_actor_births;
static goal_fn2 init_entity_goal;
static void gap_name(volatile char *d,uint32_t proc){
 const uint32_t s=gap_word(proc);uint32_t n,i;
 if(!s || (s&3u) || s==gap_false)return;
 n=gap_word(s);if(n>19u)n=19u;
 for(i=0;i<n;++i)d[i]=*(const char *)(uintptr_t)(s+4u+i);
}
static uint64_t init_entity_native(uint64_t proc,uint64_t ent){
 const uint64_t r=init_entity_goal(proc,ent);const uint32_t p=(uint32_t)proc;
 ++dc_actor_births.inits;
 if(gap_word(p-4u)==gap_viewer){if(dc_actor_births.viewers<8u)gap_name(dc_actor_births.viewer_name[dc_actor_births.viewers],p);++dc_actor_births.viewers;}
 if(gap_word(p+32u)==gap_ready){if(dc_actor_births.ready<8u)gap_name(dc_actor_births.ready_name[dc_actor_births.ready],p);++dc_actor_births.ready;}
 return r;
}
static int install_gap(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-find-gap-by-size",code,12,NULL,0};
 dc_goal_module_result result;uint32_t target=(uint32_t)(uintptr_t)gap_native,type,old,native,symbol,ptype;
 enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"dead-pool-heap");type=symbol?dc_goal_symbol_value(rt,symbol):0;
 symbol=dc_goal_find(rt,"process");ptype=symbol?dc_goal_symbol_value(rt,symbol):0;
 old=type?dc_goal_get_method(rt,type,GAP_METHOD):0;
 if(rt->error!=DC_GOAL_OK || !type || !old || !ptype){rt->error=prior;return 0;}
 gap_process_size=*(const uint16_t *)(uintptr_t)(ptype+8u);
 if(gap_process_size!=112u)return 0;
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result)){rt->error=prior;return 0;}
 symbol=dc_goal_find(rt,"dc-native-find-gap-by-size");native=symbol?dc_goal_symbol_value(rt,symbol):0;
 gap_false=rt->s7;gap_goal=(goal_fn2)(uintptr_t)old;
 if(!native || !dc_goal_method_set(rt,type,GAP_METHOD,native,1)){rt->error=prior;return 0;}
 return dc_goal_get_method(rt,type,GAP_METHOD)==native;
}
static int install_births(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0,v=dc_goal_find(rt,"viewer");
 gap_viewer=v?dc_goal_symbol_value(rt,v):0;gap_ready=dc_goal_find(rt,"ready");gap_false=rt->s7;
 if(!gap_ready || !rebind(rt,sync,"init-entity","dc-native-init-entity",(uint32_t)(uintptr_t)init_entity_native,&old))return 0;
 init_entity_goal=(goal_fn2)(uintptr_t)old;
 return 1;
}
/* collide-cache's fill-from-foreground-using-box and -using-y-probe (methods
 * 22 and 24, collide-cache.gc) in C (AI-assisted): the walk of the four
 * collide lists. Each list's alive connections (engine +28 the first, +44
 * the end node), a connection's collide-shape (+20), its root prim (+156) and
 * process (+136); a prim whose collide-as (+28, 64 bits) meets the cache's
 * collide-with (+92) and whose world sphere (+12) as an integer box (centre
 * minus and plus the radius, truncated) overlaps the cache's box4w (+60, +76)
 * in x, y and z, and whose process is not the cache's proc (+12), is added
 * by its own add-fg-prim method (12 box, 14 y-probe) from its type's table.
 * The lists are the player list (collide-with bit 4), then, with any of bits
 * 1 to 3, hit-by-player (1), usually-hit-by-player (2) and hit-by-others (3).
 * Robot Cave's 366 live processes made the GOAL walk, with its 128-bit
 * compares and a 64-bit shift call per prim, 2 ms of Jak's frame. The first
 * FFG_CHECKED calls also run the GOAL method on the same cache and compare
 * the prims and triangles added. --dump dc_ffg_native 24: calls, prims added,
 * compared, mismatches, the last mismatch's method, compared calls
 * that added prims (24 bytes). */
enum {FFG_BOX=22,FFG_YPROBE=24,FFG_CHECKED=256};
volatile uint32_t dc_ffg_native[6];
static uint32_t ffg_list_sym[4];
static goal_fn1 ffg_goal[2];
static inline uint64_t ffg_dword(uint32_t a){uint64_t v;memcpy(&v,(const void *)(uintptr_t)a,8);return v;}
static void ffg_walk(uint32_t cc,uint32_t sym,uint64_t with,uint32_t method){
 const uint32_t engine=gap_word(sym),proc=gap_word(cc+12u),end=engine+44u;
 int32_t lo[3],hi[3];uint32_t v,next;
 memcpy(lo,(const void *)(uintptr_t)(cc+60u),12);memcpy(hi,(const void *)(uintptr_t)(cc+76u),12);
 v=gap_word(engine+28u);next=gap_word(v);
 while(v!=end){
  const uint32_t shape=gap_word(v+20u),prim=gap_word(shape+156u);
  if(ffg_dword(prim+28u)&with){
   float s[4];int k,out=0;
   memcpy(s,(const void *)(uintptr_t)(prim+12u),16);
   for(k=0;k<3;++k){const int32_t mn=(int32_t)(s[k]-s[3]),mx=(int32_t)(s[k]+s[3]);if(mn>hi[k] || lo[k]>mx)out=1;}
   if(!out && gap_word(shape+136u)!=proc){
    const uint32_t type=gap_word(prim-4u);
    ((goal_fn2)(uintptr_t)gap_word(type+16u+4u*method))(prim,cc);
    ++dc_ffg_native[1];
   }
  }
  v=next;next=gap_word(next);
 }
}
static void ffg_run(uint32_t cc,uint32_t method){
 const uint64_t with=ffg_dword(cc+92u);
 if(with&16u)ffg_walk(cc,ffg_list_sym[0],with,method);
 if(with&14u){
  if(with&2u)ffg_walk(cc,ffg_list_sym[1],with,method);
  if(with&4u)ffg_walk(cc,ffg_list_sym[2],with,method);
  if(with&8u)ffg_walk(cc,ffg_list_sym[3],with,method);
 }
}
static uint32_t ffg_hash(uint32_t cc,uint32_t p0,uint32_t t0){
 const uint32_t p1=gap_word(cc+4u),t1=gap_word(cc);uint32_t h=2166136261u^p1^(t1<<16),i;
 const unsigned char *b;
 if(p1>=p0 && p1<=100u)for(b=(const unsigned char *)(uintptr_t)(cc+108u+48u*p0),i=0;i<48u*(p1-p0);++i)h=(h^b[i])*16777619u;
 if(t1>=t0 && t1<=461u)for(b=(const unsigned char *)(uintptr_t)(cc+4908u+64u*t0),i=0;i<64u*(t1-t0);++i)h=(h^b[i])*16777619u;
 return h;
}
static uint64_t ffg_checked(uint32_t cc,uint32_t method,unsigned which){
 const uint32_t p0=gap_word(cc+4u),t0=gap_word(cc);uint32_t mine,want;
 ffg_run(cc,method);mine=ffg_hash(cc,p0,t0);
 memcpy((void *)(uintptr_t)(cc+4u),&p0,4);memcpy((void *)(uintptr_t)cc,&t0,4);
 ffg_goal[which](cc);want=ffg_hash(cc,p0,t0);
 ++dc_ffg_native[2];
 if(gap_word(cc+4u)!=p0 || gap_word(cc)!=t0)++dc_ffg_native[5];
 if(mine!=want){++dc_ffg_native[3];dc_ffg_native[4]=method;}
 return 0;
}
static uint64_t ffg_box_native(uint64_t cc){
 ++dc_ffg_native[0];
 if(dc_ffg_native[2]<FFG_CHECKED)return ffg_checked((uint32_t)cc,12u,0);
 ffg_run((uint32_t)cc,12u);return 0;
}
static uint64_t ffg_yprobe_native(uint64_t cc){
 ++dc_ffg_native[0];
 if(dc_ffg_native[2]<FFG_CHECKED)return ffg_checked((uint32_t)cc,14u,1);
 ffg_run((uint32_t)cc,14u);return 0;
}
static int install_ffg(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[2][12]={{1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0},{1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0}};
 static const char *const lists[4]={"*collide-player-list*","*collide-hit-by-player-list*",
   "*collide-usually-hit-by-player-list*","*collide-hit-by-others-list*"};
 dc_goal_code_export function[2]={{"dc-native-fill-from-foreground-using-box",code[0],12,NULL,0},
   {"dc-native-fill-from-foreground-using-y-probe",code[1],12,NULL,0}};
 dc_goal_module_result result;uint32_t box=(uint32_t)(uintptr_t)ffg_box_native,yp=(uint32_t)(uintptr_t)ffg_yprobe_native;
 uint32_t type,symbol,nbox,nyp,old0,old1;unsigned i;enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"collide-cache");type=symbol?dc_goal_symbol_value(rt,symbol):0;
 old0=type?dc_goal_get_method(rt,type,FFG_BOX):0;old1=type?dc_goal_get_method(rt,type,FFG_YPROBE):0;
 for(i=0;i<4;++i)if(!(ffg_list_sym[i]=dc_goal_find(rt,lists[i])) || !dc_goal_symbol_value(rt,ffg_list_sym[i]))old0=0;
 if(rt->error!=DC_GOAL_OK || !type || !old0 || !old1){rt->error=prior;return 0;}
 memcpy(code[0]+8,&box,4);memcpy(code[1]+8,&yp,4);
 if(!dc_goal_load_module(rt,function,2,sync,NULL,&result)){rt->error=prior;return 0;}
 symbol=dc_goal_find(rt,function[0].name);nbox=symbol?dc_goal_symbol_value(rt,symbol):0;
 symbol=dc_goal_find(rt,function[1].name);nyp=symbol?dc_goal_symbol_value(rt,symbol):0;
 ffg_goal[0]=(goal_fn1)(uintptr_t)old0;ffg_goal[1]=(goal_fn1)(uintptr_t)old1;
 if(!nbox || !nyp || !dc_goal_method_set(rt,type,FFG_BOX,nbox,1) || !dc_goal_method_set(rt,type,FFG_YPROBE,nyp,1)){rt->error=prior;return 0;}
 return dc_goal_get_method(rt,type,FFG_BOX)==nbox && dc_goal_get_method(rt,type,FFG_YPROBE)==nyp;
}
/* Distant actors' joints at half rate (AI-assisted). process-drawable's
 * do-joint-math! (method 17, process-drawable.gc) turns an actor's animation
 * into its bone matrices, about a third of the display process in Robot
 * Cave. When the play ELF turns this on (dc_anim_lod_on, level_draw.c's
 * pacing), an actor whose draw origin is more than ANIM_LOD_M from
 * *math-camera*'s position, that was drawn last frame and whose joints were
 * worked out last frame, keeps last frame's bones for one frame: its joints
 * are worked out every other frame. It never skips twice in a row, and an
 * actor seen for the first time (or after a slot clash in the table) always
 * runs. Its logic, root and collision run every frame as before; only bone
 * matrices and the draw origin are a frame old on the frames skipped. Basic
 * fields are 4 bytes below their offsets: the process's draw +116; the
 * draw-control's status byte +0 and origin +108; *math-camera*'s trans +844.
 * --dump dc_anim_lod 12: calls, skipped, installed. */
enum {JMATH_METHOD=17,ANIM_LOD_M=40};
volatile uint32_t dc_anim_lod[3];
volatile uint32_t dc_anim_lod_on,dc_anim_frame;
static goal_fn1 jmath_goal;
static uint32_t jmath_camera_symbol,jmath_false;
static struct {uint32_t proc,frame;} jmath_seen[256];
static uint64_t jmath_native(uint64_t obj){
 const uint32_t p=(uint32_t)obj,h=((p>>4)^(p>>12))&255u,frame=dc_anim_frame;
 uint64_t r;
 ++dc_anim_lod[0];
 if(dc_anim_lod_on && jmath_seen[h].proc==p && jmath_seen[h].frame+1u==frame){
  const uint32_t draw=gap_word(p+116u),camera=gap_word(jmath_camera_symbol);
  if(draw && draw!=jmath_false && !(draw&3u) && camera && camera!=jmath_false && !(camera&3u) &&
     (*(const uint8_t *)(uintptr_t)draw&0x08u)){  /* was-drawn */
   float o[3],c[3],d2=0.f;int k;
   memcpy(o,(const void *)(uintptr_t)(draw+108u),12);memcpy(c,(const void *)(uintptr_t)(camera+844u),12);
   for(k=0;k<3;++k){const float d=o[k]-c[k];d2+=d*d;}
   if(d2>(float)ANIM_LOD_M*4096.f*(float)ANIM_LOD_M*4096.f){
    ++dc_anim_lod[1];jmath_seen[h].proc=0;return 0;}
  }
 }
 r=jmath_goal(obj);
 jmath_seen[h].proc=p;jmath_seen[h].frame=frame;
 return r;
}
static int install_jmath(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-do-joint-math!",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)jmath_native,type,old,native,symbol;
 enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"process-drawable");type=symbol?dc_goal_symbol_value(rt,symbol):0;
 jmath_camera_symbol=dc_goal_find(rt,"*math-camera*");
 old=type?dc_goal_get_method(rt,type,JMATH_METHOD):0;
 if(rt->error!=DC_GOAL_OK || !type || !jmath_camera_symbol || !old || !dc_goal_code_entry(rt,old,&info)){rt->error=prior;return 0;}
 jmath_false=rt->s7;jmath_goal=(goal_fn1)(uintptr_t)old;
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 symbol=dc_goal_find(rt,"dc-native-do-joint-math!");native=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(!native || !dc_goal_method_set(rt,type,JMATH_METHOD,native,1))return 0;
 return dc_goal_get_method(rt,type,JMATH_METHOD)==native;
}
/* ropebridge do-integration (ropebridge.gc) in C (AI-assisted). The port's
 * fix for lagging bridges runs it once per 60 Hz tick, so three times a frame
 * at 20 fps, for every bridge awake. The GOAL code as this port lowers it,
 * one binary32 operation per step, no fused multiply-add: vf9 is
 * (0, 0+gravity, 0), vf12 (friction, 0+f, 0+f), vf14 (1/mass, 0+i, 0+i).
 * For each inner point (a do-while over num-spring-points - 2) the force
 * starts as extra-force + vf9, lane by lane; each neighbour's offset d (the
 * neighbour minus this point) has s = (dx*dx + dy*dy) + dz*dz, and when
 * 0 < s - desired-spring-len the force gains d * (1/s) * ((s - len) * k).
 * vel = (vel + force * vf14) * vf12. Then each inner point's pos += vel * dt,
 * dt being (seconds-per-frame, 0+dt, 0+dt). The w lanes are never stored.
 * A basic's fields sit 4 below their offsets: tuning at +228, spring-point
 * at +380 (48 bytes each: local-pos, vel, extra-force), *display*'s
 * seconds-per-frame at +904. The first ROPE_CHECKED calls also run the GOAL
 * method on the same points and compare every byte (dc_rope_native: calls,
 * checked, mismatches). */
enum {ROPE_METHOD=27,ROPE_CHECKED=64,ROPE_POINTS=36};
volatile uint32_t dc_rope_native[3];
static goal_fn1 rope_goal;
static uint32_t rope_display_symbol;
/* The checks' copies share dc_check_scratch (AI-assisted). */
#define rope_before ((float *)(void *)dc_check_scratch)
#define rope_theirs ((float *)(void *)(dc_check_scratch+ROPE_POINTS*48))
typedef char rope_scratch_fits[(2*ROPE_POINTS*48<=DC_CHECK_SCRATCH_BYTES)?1:-1];
static void rope_integrate(uint32_t self){
 const float *const tf=(const float *)(uintptr_t)gap_word(self+228u);
 float *const sp=QUAT_AT(self+380u);
 const int32_t n=((const int32_t *)tf)[1];
 const float len=tf[5],k=tf[7];
 const float gy=0.f+tf[6],fx=tf[9],fyz=0.f+tf[9];
 const float ix=1.f/tf[8],iyz=0.f+ix;
 float px=sp[0],py=sp[1],pz=sp[2],*a=sp+12;
 int32_t c=n-2;
 do{
  const float cx=a[0],cy=a[1],cz=a[2];
  float ex=a[8]+0.f,ey=a[9]+gy,ez=a[10]+0.f;
  {float dx=px-cx,dy=py-cy,dz=pz-cz;
   const float xx=dx*dx,yy=dy*dy,zz=dz*dz;float s=xx+yy;s=s+zz;
   {const float f=s-len;
    if(0.f<f){const float q=1.f/s,m=f*k;dx=dx*q;dy=dy*q;dz=dz*q;
     {const float tx=dx*m,ty=dy*m,tz=dz*m;ex=ex+tx;ey=ey+ty;ez=ez+tz;}}}}
  {float dx=a[12]-cx,dy=a[13]-cy,dz=a[14]-cz;
   const float xx=dx*dx,yy=dy*dy,zz=dz*dz;float s=xx+yy;s=s+zz;
   {const float f=s-len;
    if(0.f<f){const float q=1.f/s,m=f*k;dx=dx*q;dy=dy*q;dz=dz*q;
     {const float tx=dx*m,ty=dy*m,tz=dz*m;ex=ex+tx;ey=ey+ty;ez=ez+tz;}}}}
  {const float tx=ex*ix,ty=ey*iyz,tz=ez*iyz;
   float vx=a[4]+tx,vy=a[5]+ty,vz=a[6]+tz;
   a[4]=vx*fx;a[5]=vy*fyz;a[6]=vz*fyz;}
  px=cx;py=cy;pz=cz;a+=12;
 }while(--c>0);
 {const float dt=*(const float *)(uintptr_t)(gap_word(rope_display_symbol)+904u),dyz=0.f+dt;
  a=sp+12;c=n-2;
  do{
   const float tx=a[4]*dt,ty=a[5]*dyz,tz=a[6]*dyz;
   a[0]=a[0]+tx;a[1]=a[1]+ty;a[2]=a[2]+tz;a+=12;
  }while(--c>0);}
}
static uint64_t rope_native(uint64_t self64){
 const uint32_t self=(uint32_t)self64;
 ++dc_rope_native[0];
 if(dc_rope_native[1]<ROPE_CHECKED && !dc_check_scratch_taken){
  float *const sp=QUAT_AT(self+380u);
  dc_check_scratch_taken=1;++dc_rope_native[1];
  memcpy(rope_before,sp,ROPE_POINTS*48);
  (void)rope_goal(self64);
  memcpy(rope_theirs,sp,ROPE_POINTS*48);
  memcpy(sp,rope_before,ROPE_POINTS*48);
  rope_integrate(self);
  if(memcmp(rope_theirs,sp,ROPE_POINTS*48))++dc_rope_native[2];
  dc_check_scratch_taken=0;return 0;
 }
 rope_integrate(self);
 return 0;
}
static int install_rope(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-ropebridge-do-integration",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)rope_native,type,old,native,symbol;
 enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"ropebridge");type=symbol?dc_goal_symbol_value(rt,symbol):0;
 rope_display_symbol=dc_goal_find(rt,"*display*");
 old=type?dc_goal_get_method(rt,type,ROPE_METHOD):0;
 if(rt->error!=DC_GOAL_OK || !type || !rope_display_symbol || !old || !dc_goal_code_entry(rt,old,&info)){rt->error=prior;return 0;}
 rope_goal=(goal_fn1)(uintptr_t)old;
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 symbol=dc_goal_find(rt,"dc-native-ropebridge-do-integration");native=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(!native || !dc_goal_method_set(rt,type,ROPE_METHOD,native,1))return 0;
 return dc_goal_get_method(rt,type,ROPE_METHOD)==native;
}
/* collide-mesh populate-cache! (collide-mesh.gc) in C (AI-assisted). Every
 * collide-shape-prim-mesh near a mover fills its triangle cache with it. The
 * GOAL code as this port lowers it, lane by lane, one binary32 operation per
 * step: each vertex goes to *fake-scratchpad-data* as ((m3 + m0 x) + m1 y)
 * + m2 z on all four lanes (the GOAL loop also transforms up to three
 * vertices past the end, which nothing reads). For each triangle (vertex
 * indexes in bytes 0-2 of its 8-byte record, pat at 4): the three scratchpad
 * vertices are copied, e1 = v1 - v0 and e2 = v2 - v0, the outer product
 * (a then b) gives n = (e1y e2z - e2y e1z, e1z e2x - e2z e1x, e1x e2y -
 * e2x e1y), s = (nx nx + ny ny) + nz nz, Q = 1 / sqrt(s) and the normal is
 * n * Q with pat as its w. The bbox4w is ftoi of min(min(v0, v1), v2) and
 * max(max(v0, v1), v2), where min(a, b) is a if a < b else b (max likewise,
 * as the lowering's compare and select) and ftoi truncates with NaN and out
 * of range giving 0x80000000. A basic's fields sit 4 below their offsets:
 * num-tris +4, num-verts +8, vertex-data +12, tris +28. The first
 * PCACHE_CHECKED calls whose output fits the check buffer also run the GOAL
 * method and compare every output byte (dc_pcache_native: calls, checked,
 * mismatches). */
enum {PCACHE_METHOD=13,PCACHE_CHECKED=256};
volatile uint32_t dc_pcache_native[5];
static goal_fn3 pcache_goal;
static uint32_t pcache_spad_symbol;
static void pcache_fill(uint32_t mesh,uint32_t out,uint32_t mat){
 const uint32_t nv=gap_word(mesh+8u),nt=gap_word(mesh+4u);
 const float *const m=QUAT_AT(mat);
 float *const sp=QUAT_AT(gap_word(pcache_spad_symbol));
 uint32_t i;
 {const float *v=QUAT_AT(gap_word(mesh+12u));float *o=sp;
  for(i=0;i<nv;++i,v+=4,o+=4){
   const float x=v[0],y=v[1],z=v[2];unsigned l;
   for(l=0;l<4;++l){
    float acc=m[12+l];
    {const float t=m[l]*x;acc=acc+t;}
    {const float t=m[4+l]*y;acc=acc+t;}
    {const float t=m[8+l]*z;acc=acc+t;}
    o[l]=acc;}}}
 {const uint8_t *t=(const uint8_t *)(uintptr_t)(mesh+28u);float *c=QUAT_AT(out);
  for(i=0;i<nt;++i,t+=8,c+=24){
   const float *const a=sp+4u*t[0],*const b=sp+4u*t[1],*const d=sp+4u*t[2];
   int32_t *const box=(int32_t *)(void *)(c+16);
   float e1x,e1y,e1z,e2x,e2y,e2z;unsigned l;
   for(l=0;l<4;++l){
    const float va=a[l],vb=b[l],vd=d[l];
    float lo=va<vb?va:vb,hi=va>vb?va:vb;
    lo=lo<vd?lo:vd;hi=hi>vd?hi:vd;
    c[l]=va;c[4+l]=vb;c[8+l]=vd;
    box[l]=isbi_ftoi(lo);box[4+l]=isbi_ftoi(hi);}
   e1x=b[0]-a[0];e1y=b[1]-a[1];e1z=b[2]-a[2];
   e2x=d[0]-a[0];e2y=d[1]-a[1];e2z=d[2]-a[2];
   {const float ax=e1y*e2z,ay=e1z*e2x,az=e1x*e2y;
    const float bx=e2y*e1z,by=e2z*e1x,bz=e2x*e1y;
    const float nx=ax-bx,ny=ay-by,nz=az-bz;
    const float xx=nx*nx,yy=ny*ny,zz=nz*nz;
    float s=xx+yy;s=s+zz;
    {const float q=1.f/__builtin_sqrtf(s);
     c[12]=nx*q;c[13]=ny*q;c[14]=nz*q;}
    memcpy(c+15,t+4,4);}}}
}
static uint64_t pcache_native(uint64_t mesh,uint64_t out,uint64_t mat){
 const uint32_t bytes=96u*gap_word((uint32_t)mesh+4u);
 ++dc_pcache_native[0];
 if(dc_pcache_native[1]<PCACHE_CHECKED){
  /* Both write every byte of every triangle, so hashing each result needs
   * no copy (AI-assisted). */
  const uint32_t *const o=(const uint32_t *)(uintptr_t)(uint32_t)out;
  uint32_t i,h1=2166136261u,h2=2166136261u;
  ++dc_pcache_native[1];
  pcache_fill((uint32_t)mesh,(uint32_t)out,(uint32_t)mat);
  for(i=0;i<bytes/4u;++i)h1=(h1^o[i])*16777619u;
  (void)pcache_goal(mesh,out,mat);
  for(i=0;i<bytes/4u;++i)h2=(h2^o[i])*16777619u;
  if(h1!=h2){++dc_pcache_native[2];dc_pcache_native[3]=gap_word((uint32_t)mesh+4u);dc_pcache_native[4]=gap_word((uint32_t)mesh+8u);}
  return 0;
 }
 pcache_fill((uint32_t)mesh,(uint32_t)out,(uint32_t)mat);
 return 0;
}
static int install_pcache(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
 dc_goal_code_export function={"dc-native-collide-mesh-populate-cache!",code,12,NULL,0};
 dc_goal_module_result result;dc_goal_code_entry_info info;
 uint32_t target=(uint32_t)(uintptr_t)pcache_native,type,old,native,symbol;
 enum dc_goal_error prior=rt->error;
 symbol=dc_goal_find(rt,"collide-mesh");type=symbol?dc_goal_symbol_value(rt,symbol):0;
 pcache_spad_symbol=dc_goal_find(rt,"*fake-scratchpad-data*");
 old=type?dc_goal_get_method(rt,type,PCACHE_METHOD):0;
 if(rt->error!=DC_GOAL_OK || !type || !pcache_spad_symbol || !old || !dc_goal_code_entry(rt,old,&info)){rt->error=prior;return 0;}
 pcache_goal=(goal_fn3)(uintptr_t)old;
 memcpy(code+8,&target,4);
 if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
 symbol=dc_goal_find(rt,"dc-native-collide-mesh-populate-cache!");native=symbol?dc_goal_symbol_value(rt,symbol):0;
 if(!native || !dc_goal_method_set(rt,type,PCACHE_METHOD,native,1))return 0;
 return dc_goal_get_method(rt,type,PCACHE_METHOD)==native;
}
int dc_res_native_install_decomp(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t a=0,b=0,g=0;
 if(!rebind(rt,sync,"decomp-fixed","dc-native-decomp-fixed",(uint32_t)(uintptr_t)decomp_fixed_native,&a))return 0;
 decomp_fixed_goal=(decomp_fixed_fn)(uintptr_t)a;
 if(!rebind(rt,sync,"decomp-frame","dc-native-decomp-frame",(uint32_t)(uintptr_t)decomp_frame_native,&b))return 0;
 decomp_frame_goal=(decomp_frame_fn)(uintptr_t)b;
 getp_true=rt->s7+DC_FIX_SYM_TRUE;getp_false=rt->s7;
 if(!rebind(rt,sync,"sp-get-particle","dc-native-sp-get-particle",(uint32_t)(uintptr_t)getp_native,&g))return 0;
 getp_goal=(getp_fn)(uintptr_t)g;
 {uint32_t d=0,l=0;
  if(!rebind_float(rt,sync,"vector-vector-distance","dc-native-vector-vector-distance",(uint32_t)(uintptr_t)vdist_native,&d))return 0;
  vdist_goal=(vdist_fn)(uintptr_t)d;
  if(!rebind_float(rt,sync,"vector-length","dc-native-vector-length",(uint32_t)(uintptr_t)vlen_native,&l))return 0;
  {uint32_t r=0;
   if(rebind_float(rt,sync,"pc-port-raw-ray-sphere-implementation","dc-native-raw-ray-sphere",(uint32_t)(uintptr_t)ray_native,&r))
    ray_goal=(ray_fn)(uintptr_t)r;}
  {uint32_t t=0;  /* atan0 first: atan's GOAL code calls it by symbol (AI-assisted) */
   if(rebind_float(rt,sync,"atan0","dc-native-atan0",(uint32_t)(uintptr_t)atan0_native,&t)){
    atan0_goal=(atan_fn)(uintptr_t)t;
    if(rebind_float(rt,sync,"atan","dc-native-atan",(uint32_t)(uintptr_t)atan_native,&t))atan_goal=(atan_fn)(uintptr_t)t;}}
  vlen_goal=(vlen_fn)(uintptr_t)l;}
 {uint32_t x=0;
  if(!rebind(rt,sync,"vector-cross!","dc-native-vector-cross!",(uint32_t)(uintptr_t)vcross_native,&x))return 0;
  vcross_goal=(vcross_fn)(uintptr_t)x;}
 dc_art_native.installed=(uint32_t)install_art_lookup(rt,sync);
 (void)install_gap(rt,sync);
 (void)install_births(rt,sync);
 dc_ffg_native[4]=install_ffg(rt,sync)?0u:0xffffffffu;
 dc_spblock_native[1]=(uint32_t)install_spblock(rt,sync);
 dc_anim_lod[2]=(uint32_t)install_jmath(rt,sync);
 (void)install_rope(rt,sync);
 (void)install_pcache(rt,sync);
 {uint32_t m=0,c=0;
  if(rebind(rt,sync,"vector-matrix*!","dc-native-vector-matrix*!",(uint32_t)(uintptr_t)vmat_native,&m))vmat_goal=(vmat_fn)(uintptr_t)m;
  if(rebind(rt,sync,"matrix*!","dc-native-matrix*!",(uint32_t)(uintptr_t)mmul_native,&m))mmul_goal=(vmat_fn)(uintptr_t)m;
  if(rebind(rt,sync,"mem-copy!","dc-native-mem-copy!",(uint32_t)(uintptr_t)mcopy_native,&c)){mcopy_goal=(mcopy_fn)(uintptr_t)c;dc_mcopy_native.installed=1;}}
 return 1;
}

/* dma-add-process-drawable (drawable.gc) in C (AI-assisted). Every drawn
 * process-drawable runs it each frame: the was-drawn and needs-clip bits, the
 * view test, the LOD by camera distance, the level's closest object and
 * texture mask, draw-bones and lod-set!. Its lighting (the time-of-day light
 * group, faded by the secondary interpolation, into the scratchpad's
 * vu-lights) is read only by draw-bones' merc setup, which the PS2 renderers
 * being off leaves unread (dc-native-draw-bones), so only the interpolation's
 * own state (current-secondary-interp) is kept. The title effect, the debug
 * lights and the PC's LOD settings (ps2-lod-dist? #f) run the GOAL function.
 * The VU steps are one binary32 operation each, in the macros' order; the
 * camera distance's last square is times one (.max.w.vf vf29 vf0 vf0
 * broadcasts w into every lane). Offsets are the C ones (retail less
 * the type word): draw-control status +0, global-effect +3, mgeo +12, lod-set
 * +24 (8 a LOD: geo, dist), max-lod +56, force-lod +57, cur-lod +58,
 * desired-lod +59, light-index +68, sink-group +80, origin +108, bounds +124,
 * secondary-interp +172, current-secondary-interp +176,
 * shadow-mask +180, level-index +181; *math-camera* d +0, camera-rot +364,
 * plane +860, guard-plane +924; *time-of-day-context* light-masks-0 +2092,
 * -1 +2094, light-interp +2096; sink-group merc-sink +0, level +12; the
 * sink's foreground-texture-page +4; level closest-object +288, texture-mask
 * +2508; merc-ctrl masks +96; *matrix-engine* length +0, allocated-length +4,
 * data +12; process ppointer +20, pid +36; *pc-settings* ps2-lod-dist? +296.
 * The first DAPD_CHECKED calls work on a copy (no draw-bones, nothing else
 * written), run the GOAL function, and compare status, mgeo, cur-lod,
 * desired-lod, current-secondary-interp, the matrix-engine entry and the
 * level's closest object and texture mask.
 * --dump dc_dapd_native 16: calls, run in GOAL (title, debug, PC LODs),
 * checked, mismatches. */
enum {DAPD_CHECKED=512};
volatile uint32_t dc_dapd_native[4];
volatile uint32_t dc_dapd_bad[9];
typedef uint64_t (*dapd_fn)(uint64_t,uint64_t,uint64_t,uint64_t);
typedef uint64_t (*paused_fn)(void);
static dapd_fn dapd_goal;
static uint32_t dapd_s7,dapd_camera,dapd_tod,dapd_teleport,dapd_lights,dapd_paused,dapd_engine,dapd_settings,dapd_bones;
#define DAPD_W(p,o) (*(uint32_t *)(void *)((uint8_t *)(p)+(o)))
#define DAPD_F(p,o) (*(float *)(void *)((uint8_t *)(p)+(o)))
#define DAPD_SYM(s) (*(const volatile uint32_t *)(uintptr_t)(s))
typedef struct {int pushed;uint64_t handle;int level_set;uint32_t level,page;float closest;uint32_t mask;} dapd_effects;
/* The function's work on draw-control d (the real one, or a copy when dry).
 * Returns 0 done, 1 the GOAL function must run instead. */
__attribute__((optimize("fp-contract=off")))
static int dapd_core(uint8_t *d,uint32_t pd,uint64_t buf,int dry,dapd_effects *fx){
 uint8_t status=(uint8_t)(d[0]&~8u);
 const float *cam=(const float *)(uintptr_t)DAPD_SYM(dapd_camera);
 float s[4] __attribute__((aligned(16)));float dist,vx,vy,vz;int lod=0;
 const int max_lod=(int8_t)d[56],force=(int8_t)d[57];
 memset(fx,0,sizeof *fx);
 /* the cases the GOAL function keeps, before anything is written: the title
  * effect, the debug lights, the PC's LOD settings (ps2-lod-dist? #f) */
 if(d[3]==3u || DAPD_SYM(dapd_lights)!=dapd_s7)return 1;
 {const uint32_t settings=DAPD_SYM(dapd_settings);
  if(!settings || settings==dapd_s7 || DAPD_W((uintptr_t)settings,296)==dapd_s7)return 1;}
 d[0]=status;
 if(status&(2u|4u|16u))return 0;
 s[0]=DAPD_F(d,108)+DAPD_F(d,124);s[1]=DAPD_F(d,112)+DAPD_F(d,128);s[2]=DAPD_F(d,116)+DAPD_F(d,132);
 {const float w0=DAPD_F(d,120)*0.f;s[3]=w0+DAPD_F(d,136);}
 {const float *p=cam+860/4;uint32_t sign=0;unsigned i;
  _Pragma("GCC unroll 4")for(i=0;i<4;++i){
   float acc=p[i]*s[0];
   {const float t=p[4+i]*s[1];acc=acc+t;}
   {const float t=p[8+i]*s[2];acc=acc+t;}
   {const float v=(acc-p[12+i])+s[3];uint32_t bits;__builtin_memcpy(&bits,&v,4);sign|=bits;}}
  if(sign&0x80000000u)return 0;}
 {/* the secondary interpolation (the light group itself is not needed) */
  float interp=DAPD_F(d,172),cur=DAPD_F(d,176);const uint32_t lev=d[181],msk=d[180];
  if(!(lev==2u || !msk)){
   const uint8_t *tod=(const uint8_t *)(uintptr_t)DAPD_SYM(dapd_tod);
   const uint32_t a=tod[2092+lev]&msk,b=tod[2094+lev]&msk;const float li=DAPD_F(tod,2096+4*lev);
   if(a || b)interp=(a && b)?1.f:!a?li:1.f-li;
  }
  if(DAPD_SYM(dapd_teleport)!=dapd_s7)cur=interp;
  if(!(interp==cur)){
   const paused_fn paused=(paused_fn)(uintptr_t)DAPD_SYM(dapd_paused);
   if((uint32_t)paused()==dapd_s7){
    const float f=cur-interp;
    cur=__builtin_fabsf(f)<0.2f?interp:f<0.f?0.2f+cur:-0.2f+cur;
    DAPD_F(d,176)=cur;}
  }
 }
 {const float *r=cam+364/4;
  float acc[3],q[3],w;unsigned k;
  _Pragma("GCC unroll 3")for(k=0;k<3;++k){
   float a=r[12+k]*1.f;
   {const float t=r[k]*s[0];a=a+t;}
   {const float t=r[4+k]*s[1];a=a+t;}
   {const float t=r[8+k]*s[2];acc[k]=a+t;}}
  vx=acc[0];vy=acc[1];vz=acc[2];
  q[0]=vx*vx;q[1]=vy*vy;q[2]=vz*vz;
  {const float sum=q[0]+q[1];const float t=1.f*q[2];w=sum+t;}
  dist=(1.f-s[3])+__builtin_sqrtf(w);
  (void)vy;
 }
 if(!(0.f<vz+DAPD_F(d,136)))return 0;
 if(max_lod){
  if(force>=0){lod=force;if(DAPD_F(d,28+8*max_lod)<dist)return 0;}
  else while(lod<max_lod && DAPD_F(d,28+8*lod)<dist)++lod;
 }
 if(DAPD_F(d,28+8*lod)<dist && force<0)return 0;
 {const uint8_t *sink=(const uint8_t *)(uintptr_t)DAPD_W(d,80);
  const uint32_t level=DAPD_W(sink,12),page=(uint32_t)((int8_t)((const uint8_t *)(uintptr_t)DAPD_W(sink,0))[4]+6);
  if(!(status&64u)){
   float closest=DAPD_F((uintptr_t)level,288+4*page);uint32_t mask=0;int masked=0;
   if(dist<closest)closest=dist;
   if(page!=6u && d[181]!=2u){
    const uint8_t *mgeo=(const uint8_t *)(uintptr_t)DAPD_W(d,12);
    mask=DAPD_W(mgeo,102400.f<dist?96:81920.f<dist?100:104);masked=1;}
   fx->level_set=1;fx->level=level;fx->page=page;fx->closest=closest;
   fx->mask=DAPD_W((uintptr_t)level,2508+4*page)|(masked?mask:0u);
   if(!dry){DAPD_F((uintptr_t)level,288+4*page)=closest;DAPD_W((uintptr_t)level,2508+4*page)=fx->mask;}
  }
 }
 {int clip=0;const float *p=cam+924/4;uint32_t sign=0;unsigned i;
  _Pragma("GCC unroll 4")for(i=0;i<4;++i){
   float acc=p[i]*s[0];
   {const float t=p[4+i]*s[1];acc=acc+t;}
   {const float t=p[8+i]*s[2];acc=acc+t;}
   {const float v=(acc-p[12+i])-s[3];uint32_t bits;__builtin_memcpy(&bits,&v,4);sign|=bits;}}
  clip=(sign&0x80000000u)!=0 || dist<1.2f*cam[0];
  status=clip?(uint8_t)(status|1u):(uint8_t)(status&~1u);
 }
 status|=8u;d[0]=status;
 if(status&32u)return 0;  /* skip-bones: no lod-set! either */
 if(!dry){
  typedef uint64_t (*bones_fn)(uint64_t,uint64_t,float);
  ((bones_fn)(uintptr_t)DAPD_SYM(dapd_bones))((uint64_t)(uint32_t)(uintptr_t)d,buf,dist);
 }
 if(lod<(int8_t)d[58] && (d[0]&128u)){
  uint8_t *engine=(uint8_t *)(uintptr_t)DAPD_SYM(dapd_engine);
  const int32_t length=(int32_t)DAPD_W(engine,0);
  if(length<(int32_t)DAPD_W(engine,4)){
   const uint32_t pp=DAPD_W((uintptr_t)pd,20);
   const uint32_t pid=DAPD_W((uintptr_t)*(const uint32_t *)(uintptr_t)pp,36);
   fx->pushed=1;fx->handle=(uint64_t)pp|(uint64_t)pid<<32;
   if(!dry){memcpy(engine+12+8*length,&fx->handle,8);DAPD_W(engine,0)=(uint32_t)(length+1);}
  }
 }
 {int v=lod<max_lod?lod:max_lod;if(v<0)v=0;
  d[59]=(uint8_t)v;
  if((int8_t)d[58]!=v){DAPD_W(d,12)=DAPD_W(d,24+8*v);d[58]=(uint8_t)v;}}
 return 0;
}
static uint64_t dapd_native(uint64_t pd,uint64_t dc,uint64_t sym,uint64_t buf){
 uint8_t *d=(uint8_t *)(uintptr_t)(uint32_t)dc;dapd_effects fx;
 ++dc_dapd_native[0];
 if(dc_dapd_native[2]<DAPD_CHECKED){
  uint8_t copy[192] __attribute__((aligned(16)));
  memcpy(copy,d,188);
  if(dapd_core(copy,(uint32_t)pd,buf,1,&fx)){++dc_dapd_native[1];return dapd_goal(pd,dc,sym,buf);}
  {uint8_t *engine=(uint8_t *)(uintptr_t)DAPD_SYM(dapd_engine);const int32_t before=(int32_t)DAPD_W(engine,0);
   int bad=0;dapd_goal(pd,dc,sym,buf);++dc_dapd_native[2];
   if(copy[0]!=d[0]){bad=1;++dc_dapd_bad[0];if(!dc_dapd_bad[8])dc_dapd_bad[8]=copy[0]|d[0]<<8|0x10000u;}
   if(DAPD_W(copy,12)!=DAPD_W(d,12)){bad=1;++dc_dapd_bad[1];}
   if(copy[58]!=d[58]){bad=1;++dc_dapd_bad[2];}
   if(copy[59]!=d[59]){bad=1;++dc_dapd_bad[3];}
   if(DAPD_W(copy,176)!=DAPD_W(d,176)){bad=1;++dc_dapd_bad[4];}
   if(((int32_t)DAPD_W(engine,0)!=before+fx.pushed) ||
      (fx.pushed && memcmp(engine+12+8*before,&fx.handle,8))){bad=1;++dc_dapd_bad[5];}
   if(fx.level_set){uint32_t c;memcpy(&c,&fx.closest,4);
    if(DAPD_W((uintptr_t)fx.level,288+4*fx.page)!=c){bad=1;++dc_dapd_bad[6];}
    if(DAPD_W((uintptr_t)fx.level,2508+4*fx.page)!=fx.mask){bad=1;++dc_dapd_bad[7];}}
   if(bad)++dc_dapd_native[3];}
  return 0;
 }
 if(dapd_core(d,(uint32_t)pd,buf,0,&fx)){++dc_dapd_native[1];return dapd_goal(pd,dc,sym,buf);}
 return 0;
}
static int install_dapd(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0;enum dc_goal_error prior=rt->error;
 dapd_camera=dc_goal_find(rt,"*math-camera*");dapd_tod=dc_goal_find(rt,"*time-of-day-context*");
 dapd_teleport=dc_goal_find(rt,"*teleport*");dapd_lights=dc_goal_find(rt,"*display-lights*");
 dapd_paused=dc_goal_find(rt,"paused?");dapd_engine=dc_goal_find(rt,"*matrix-engine*");
 dapd_settings=dc_goal_find(rt,"*pc-settings*");dapd_bones=dc_goal_find(rt,"draw-bones");
 if(rt->error!=DC_GOAL_OK || !dapd_camera || !dapd_tod || !dapd_teleport || !dapd_lights || !dapd_paused ||
    !dapd_engine || !dapd_settings || !dapd_bones){rt->error=prior;return 0;}
 dapd_s7=rt->s7;
 if(!rebind(rt,sync,"dma-add-process-drawable","dc-native-dma-add-process-drawable",(uint32_t)(uintptr_t)dapd_native,&old))return 0;
 dapd_goal=(dapd_fn)(uintptr_t)old;
 return 1;
}
int dc_res_native_install_dapd(dc_goal_runtime *rt,dc_goal_cache_sync sync){return install_dapd(rt,sync);}

/* ray-cylinder-intersect (collide-func.gc) in C (AI-assisted). Cylinder probes
 * (cylinder.gc) call it for each cylinder they try. The VU code, lane by lane
 * as the backend lowers it, each step one binary32 operation: p = ro - co;
 * t0 = (py ay + px ax) + pz az; dd = (dy ay + dx ax) + dz az. A register moved
 * out of a vector is its low 64 bits, so each sign test is the y lane's: t0
 * and t0 + dd both negative, or t0 - len and (t0 + dd) - len both not
 * negative, is a miss (-1e8). Otherwise the ray-sphere function on p - a t0
 * and d - a dd; a negative result is a miss; else t = t0 + dd u, and the
 * point co + a t (w kept) is stored to pt-out unless t < 0 (the MIPS delay
 * slot stores it before the last test, t - len not negative, is a miss).
 * The first RCYL_CHECKED calls also run the GOAL function and compare the
 * result's bits and pt-out. */
enum {RCYL_CHECKED=256};
volatile uint32_t dc_rcyl_native[3];  /* calls, checked, mismatches */
typedef float (*rcyl_fn)(uint64_t,uint64_t,uint64_t,uint64_t,float,float,uint64_t);
static rcyl_fn rcyl_goal;
static uint32_t rcyl_sphere;  /* pc-port-raw-ray-sphere-implementation's symbol */
static inline uint32_t rcyl_sign(float f){uint32_t b;memcpy(&b,&f,4);return b>>31;}
__attribute__((optimize("fp-contract=off")))
static float rcyl_core(const float *ro,const float *rd,const float *co,const float *ax,float rad,float len,float *out,int *wrote){
 float p[4],v1[4] __attribute__((aligned(16))),v2[4] __attribute__((aligned(16)));
 float t0,dd,u,t;unsigned k;
 *wrote=0;
 for(k=0;k<4;++k)p[k]=ro[k]-co[k];
 {const float a=p[1]*ax[1],b=p[0]*ax[0],c=p[2]*ax[2];t0=a+b;t0=t0+c;}
 {const float a=rd[1]*ax[1],b=rd[0]*ax[0],c=rd[2]*ax[2];dd=a+b;dd=dd+c;}
 {const float s=dd+t0;
  if(rcyl_sign(t0)&rcyl_sign(s))return -100000000.0f;
  {const float e=t0-len,f=s-len;if(!(rcyl_sign(e)|rcyl_sign(f)))return -100000000.0f;}}
 for(k=0;k<4;++k){const float m=ax[k]*t0;v1[k]=p[k]-m;}
 for(k=0;k<4;++k){const float m=ax[k]*dd;v2[k]=rd[k]-m;}
 u=((ray_fn)(uintptr_t)*(const volatile uint32_t *)(uintptr_t)rcyl_sphere)(rad,(uint64_t)(uintptr_t)v1,(uint64_t)(uintptr_t)v2);
 if(rcyl_sign(u))return -100000000.0f;
 {const float m=dd*u;t=t0+m;}
 if(rcyl_sign(t))return -100000000.0f;
 for(k=0;k<3;++k){const float m=ax[k]*t;out[k]=co[k]+m;}
 out[3]=co[3];*wrote=1;
 {const float e=t-len;if(!rcyl_sign(e))return -100000000.0f;}
 return u;
}
static float rcyl_native(uint64_t ro,uint64_t rd,uint64_t co,uint64_t ax,float rad,float len,uint64_t pt){
 float *out=(float *)(uintptr_t)(uint32_t)pt;float mine[4],r;int wrote;
 ++dc_rcyl_native[0];
#define RCYL_P(x) ((const float *)(uintptr_t)(uint32_t)(x))
 if(dc_rcyl_native[1]<RCYL_CHECKED){
  float before[4],g;uint32_t a,b;int bad=0;
  memcpy(before,out,16);
  r=rcyl_core(RCYL_P(ro),RCYL_P(rd),RCYL_P(co),RCYL_P(ax),rad,len,mine,&wrote);
  g=rcyl_goal(ro,rd,co,ax,rad,len,pt);++dc_rcyl_native[1];
  memcpy(&a,&r,4);memcpy(&b,&g,4);
  if(a!=b || memcmp(out,wrote?mine:before,16))bad=1;
  if(bad)++dc_rcyl_native[2];
  return g;
 }
 r=rcyl_core(RCYL_P(ro),RCYL_P(rd),RCYL_P(co),RCYL_P(ax),rad,len,mine,&wrote);
 if(wrote)memcpy(out,mine,16);
#undef RCYL_P
 return r;
}
int dc_res_native_install_rcyl(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0;enum dc_goal_error prior=rt->error;
 rcyl_sphere=dc_goal_find(rt,"pc-port-raw-ray-sphere-implementation");
 if(rt->error!=DC_GOAL_OK || !rcyl_sphere){rt->error=prior;return 0;}
 if(!rebind_float(rt,sync,"ray-cylinder-intersect","dc-native-ray-cylinder-intersect",(uint32_t)(uintptr_t)rcyl_native,&old))return 0;
 rcyl_goal=(rcyl_fn)(uintptr_t)old;
 return 1;
}

/* curve-evaluate! (geometry.gc) in C (AI-assisted): a point on a cubic
 * B-spline. Paths (eval-path-curve!), sunken's fish and the cameras' splines
 * call it; in Sunken the fish alone make 29 calls a frame. u times the last
 * knot is clamped to the knots (fmin, then fmax); the knot span s is
 * num-knots - 5 when that equals knot num-knots - 4, else the span of
 * (int)u + 3 when it holds, else the binary search between 3 and
 * num-knots - 4, as the GOAL loop. calculate-basis-functions-vector!'s four
 * weights are its steps, each one binary32 operation in its order. The point
 * is the VU sum of control vertices s-3..s: acc = cv0 * b.x (all lanes), then
 * + cv1 * b.y, + cv2 * b.z (xyz), and xyz of acc + cv3 * b.w; w is 0 + 1.
 * The first CURVE_CHECKED calls also run the GOAL function and compare the
 * 16 bytes. --dump dc_curve_native 12: calls, checked, mismatches. */
enum {CURVE_CHECKED=256};
volatile uint32_t dc_curve_native[3];
typedef uint64_t (*curve_fn)(uint64_t,float,uint64_t,uint64_t,uint64_t,uint64_t);
static curve_fn curve_goal;
__attribute__((optimize("fp-contract=off")))
static void curve_basis(float o[4],const float *k,float u){
 const float one=1.0f;
 const float f0_3=u-k[0],f4_0=k[1]-u;
 const float f10_0=one/(f4_0+f0_3);
 const float f2_3=u-k[-1];
 const float f9_1=one/(f4_0+f2_3);
 const float f5_1=one*f10_0;
 const float f11_0=f4_0*f5_1,f10_1=f0_3*f5_1;
 const float f5_2=k[2]-u;
 const float f8_1=f11_0*f9_1;
 const float f11_1=one/(f5_2+f0_3);
 const float f9_3=f4_0*f8_1,f8_2=f2_3*f8_1;
 const float f11_2=f10_1*f11_1;
 const float f10_3=f5_2*f11_2+f8_2;
 const float f8_3=f0_3*f11_2;
 const float f6_1=u-k[-2],f3_1=k[3]-u;
 const float f7_3=f9_3*(one/(f4_0+f6_1));
 const float f4_1=f4_0*f7_3,f6_2=f6_1*f7_3;
 const float f7_6=f10_3*(one/(f5_2+f2_3));
 const float f5_4=f5_2*f7_6+f6_2;
 const float f2_4=f2_3*f7_6;
 const float f1_2=f8_3*(one/(f3_1+f0_3));
 const float f2_5=f3_1*f1_2+f2_4;
 const float f0_4=f0_3*f1_2;
 o[0]=f4_1;o[1]=f5_4;o[2]=f2_5;o[3]=f0_4;
}
__attribute__((optimize("fp-contract=off")))
static void curve_core(float r[4],float u,const float *cv,const float *knots,int32_t nk){
 const float first=knots[0],last=knots[nk-1];
 float a=u*last,b[4];int32_t s;unsigned i;
 a=a<last?a:last;a=a>first?a:first;
 s=nk-5;
 if(a!=knots[nk-4]){
  const int32_t t=(int32_t)a,t1=t+3;
  s=t1;
  if(knots[t1]>a || a>=knots[t1+1]){
   int32_t lo=3,hi=nk-4;
   for(;;){const int32_t mid=(lo+hi)/2;
    if(a>=knots[mid]){if(a<knots[mid+1]){s=mid;break;}lo=mid;}
    else hi=mid;}
  }
 }
 curve_basis(b,knots+s,a);
 {const float *c=cv+4*(s-3);float acc[4];
  for(i=0;i<4;++i)acc[i]=c[i]*b[0];
  for(i=0;i<3;++i){const float m=c[4+i]*b[1];acc[i]=acc[i]+m;}
  for(i=0;i<3;++i){const float m=c[8+i]*b[2];acc[i]=acc[i]+m;}
  for(i=0;i<3;++i){const float m=c[12+i]*b[3];r[i]=acc[i]+m;}
  r[3]=0.0f+1.0f;}
}
static uint64_t curve_native(uint64_t dst,float u,uint64_t cverts,uint64_t ncv,uint64_t knots,uint64_t nk){
 float r[4],*d=QUAT_AT(dst);
 (void)ncv;
 curve_core(r,u,QUAT_AT(cverts),(const float *)(uintptr_t)(uint32_t)knots,(int32_t)(uint32_t)nk);
 ++dc_curve_native[0];
 if(dc_curve_native[1]<CURVE_CHECKED){
  curve_goal(dst,u,cverts,ncv,knots,nk);
  ++dc_curve_native[1];if(memcmp(r,d,16))++dc_curve_native[2];
  return dst;
 }
 d[0]=r[0];d[1]=r[1];d[2]=r[2];d[3]=r[3];
 return dst;
}
int dc_res_native_install_curve(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0;
 if(!rebind(rt,sync,"curve-evaluate!","dc-native-curve-evaluate!",(uint32_t)(uintptr_t)curve_native,&old))return 0;
 curve_goal=(curve_fn)(uintptr_t)old;
 return 1;
}

/* matrix-axis-sin-cos! (matrix.gc) in C (AI-assisted): the rotation about
 * axis by the angle whose sine and cosine are given. Cameras and
 * matrix-from-two-vectors-max-angle-partial! (sunken's fish turning) call it.
 * The VU steps, each one binary32 operation: w = 1 - c (vf0.w - c), as = axis
 * * s, aw = axis * w; row i = aw * axis[i] + (c on the diagonal; 0 - as[k] or
 * 0 + as[k] off it, by the VU code's signs), row w 0; row 3 is vf0 (0 0 0 1).
 * An axis whose x, y and z words are all zero bits (pceqw: -0.0 is not zero)
 * gives the identity. The first MAXIS_CHECKED calls also run the GOAL function
 * and compare the 64 bytes. --dump dc_maxis_native 12: calls, checked,
 * mismatches. */
enum {MAXIS_CHECKED=256};
volatile uint32_t dc_maxis_native[3];
typedef uint64_t (*maxis_fn)(uint64_t,uint64_t,float,float);
static maxis_fn maxis_goal;
static volatile float maxis_zero=0.0f,maxis_one=1.0f;
__attribute__((optimize("fp-contract=off")))
static void maxis_core(float m[16],const float *axis,float s,float c){
 uint32_t bits[3];unsigned i;
 memcpy(bits,axis,12);
 for(i=0;i<16;++i)m[i]=0.0f;
 m[15]=1.0f;
 if(!(bits[0]|bits[1]|bits[2])){m[0]=m[5]=m[10]=1.0f;return;}
 {const float zero=maxis_zero,one=maxis_one;
  const float ax=axis[0],ay=axis[1],az=axis[2],w=one-c,cc=zero+c;
  const float sx=ax*s,sy=ay*s,sz=az*s;
  const float wx=ax*w,wy=ay*w,wz=az*w;
  const float e7y=zero-sz,e7z=zero+sy,e8x=zero+sz,e8z=zero-sx,e9x=zero-sy,e9y=zero+sx;
  {const float p0=wx*ax,p1=wy*ax,p2=wz*ax;m[0]=p0+cc;m[1]=p1+e7y;m[2]=p2+e7z;}
  {const float p0=wx*ay,p1=wy*ay,p2=wz*ay;m[4]=p0+e8x;m[5]=p1+cc;m[6]=p2+e8z;}
  {const float p0=wx*az,p1=wy*az,p2=wz*az;m[8]=p0+e9x;m[9]=p1+e9y;m[10]=p2+cc;}}
}
static uint64_t maxis_native(uint64_t dst,uint64_t axis,float s,float c){
 float r[16],*d=QUAT_AT(dst);unsigned i;
 maxis_core(r,QUAT_AT(axis),s,c);
 ++dc_maxis_native[0];
 if(dc_maxis_native[1]<MAXIS_CHECKED){
  maxis_goal(dst,axis,s,c);
  ++dc_maxis_native[1];if(memcmp(r,d,64))++dc_maxis_native[2];
  return dst;
 }
 _Pragma("GCC unroll 16")for(i=0;i<16;++i)d[i]=r[i];
 return dst;
}
int dc_res_native_install_maxis(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0;
 if(!rebind(rt,sync,"matrix-axis-sin-cos!","dc-native-matrix-axis-sin-cos!",(uint32_t)(uintptr_t)maxis_native,&old))return 0;
 maxis_goal=(maxis_fn)(uintptr_t)old;
 return 1;
}

/* quaternion-zxy! (quaternion.gc) in C (AI-assisted): the quaternion of z, x,
 * y rotations by the angles in vec (rotation units). Sunken's fish turn with
 * it every frame. vector-rad<-vector-deg/2!: each angle * 0.5, ftoi (toward
 * zero; NaN or out of range 0x80000000), its low 16 bits sign extended, itof,
 * * ROT_TO_RAD. vector-sincos-rad!: sin = x * 0x3f7fffde + x3 sp.x + x5 sp.y
 * + x7 sp.z + x9 sp.w and cos = 1 + x2 cp.x + x4 cp.y + x6 cp.z + x8 cp.w (the
 * accumulator from the left, each product and sum one binary32 operation;
 * x2 = x x, x3 = x2 x, x4 = x2 x2, x5 = x3 x2, x6 = x3 x3, x7 = x4 x3,
 * x8 = x4 x4, x9 = x5 x4). Then the VU code: o = <sy sz, sz sx, sx sy, sy sz>
 * (the outer products, less 0 * 0), k likewise of the cosines, a = <0 + cx,
 * 0 - (0 + cy), 0 - (0 + cz), sx>, b = <0 + sx, 0 + sy, 0 + sz, cx>, and the
 * result o * a + k * b lane by lane. The first QZXY_CHECKED calls also run
 * the GOAL function and compare the 16 bytes. --dump dc_qzxy_native 12:
 * calls, checked, mismatches. */
enum {QZXY_CHECKED=256};
volatile uint32_t dc_qzxy_native[3];
static goal_fn2 qzxy_goal;
static volatile float qzxy_zero=0.0f,qzxy_one=1.0f;
static float qzxy_bits(uint32_t b){float f;memcpy(&f,&b,4);return f;}
__attribute__((optimize("fp-contract=off")))
static void qzxy_core(float q[4],const float *v){
 const float zero=qzxy_zero,one=qzxy_one,half=0.5f,rot=qzxy_bits(0x38c90fdau),k1=qzxy_bits(0x3f7fffdeu);
 const float sp0=qzxy_bits(0xbe2aa8f5u),sp1=qzxy_bits(0x3c086bf6u),sp2=qzxy_bits(0xb94d2072u),sp3=qzxy_bits(0x361aa27fu);
 const float cp0=qzxy_bits(0xbefffd62u),cp1=qzxy_bits(0x3d2a7a28u),cp2=qzxy_bits(0xbab2bc31u),cp3=qzxy_bits(0x37a933ebu);
 float s[3],c[3];unsigned i;
 for(i=0;i<3;++i){
  const float h=v[i]*half;int32_t n;float x;
  if(h!=h || !(h>=-2147483648.0f && h<2147483648.0f))n=(int32_t)0x80000000u;else n=(int32_t)h;
  x=(float)(int16_t)(uint16_t)(uint32_t)n;
  x=x*rot;
  {const float x2=x*x,x3=x2*x,x4=x2*x2,x5=x3*x2,x6=x3*x3,x7=x4*x3,x8=x4*x4,x9=x5*x4;
   float acc=x*k1,m;
   m=x3*sp0;acc=acc+m;m=x5*sp1;acc=acc+m;m=x7*sp2;acc=acc+m;m=x9*sp3;s[i]=acc+m;
   acc=zero+one;
   m=x2*cp0;acc=acc+m;m=x4*cp1;acc=acc+m;m=x6*cp2;acc=acc+m;m=x8*cp3;c[i]=acc+m;}
 }
 {const float o0=s[1]*s[2],o1=s[2]*s[0],o2=s[0]*s[1];
  const float k0=c[1]*c[2],k1_=c[2]*c[0],k2=c[0]*c[1];
  const float zz=zero*zero;
  const float O0=o0-zz,O1=o1-zz,O2=o2-zz,O3=one*O0;
  const float K0=k0-zz,K1=k1_-zz,K2=k2-zz,K3=one*K0;
  const float a0=zero+c[0],a1=zero-(zero+c[1]),a2=zero-(zero+c[2]),a3=one*s[0];
  const float b0=zero+s[0],b1=zero+s[1],b2=zero+s[2],b3=one*c[0];
  float m,n;
  m=O0*a0;n=K0*b0;q[0]=m+n;
  m=O1*a1;n=K1*b1;q[1]=m+n;
  m=O2*a2;n=K2*b2;q[2]=m+n;
  m=O3*a3;n=K3*b3;q[3]=m+n;}
}
static uint64_t qzxy_native(uint64_t dst,uint64_t vec){
 float r[4],*d=QUAT_AT(dst);
 qzxy_core(r,QUAT_AT(vec));
 ++dc_qzxy_native[0];
 if(dc_qzxy_native[1]<QZXY_CHECKED){
  qzxy_goal(dst,vec);
  ++dc_qzxy_native[1];if(memcmp(r,d,16))++dc_qzxy_native[2];
  return dst;
 }
 d[0]=r[0];d[1]=r[1];d[2]=r[2];d[3]=r[3];
 return dst;
}
int dc_res_native_install_qzxy(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t old=0;
 if(!rebind(rt,sync,"quaternion-zxy!","dc-native-quaternion-zxy!",(uint32_t)(uintptr_t)qzxy_native,&old))return 0;
 qzxy_goal=(goal_fn2)(uintptr_t)old;
 return 1;
}

/* vector-orient-by-quat! (geometry.gc) in C (AI-assisted): the rotation
 * matrix's rows as cspace<-parented-transformq-joint!'s (the same VU steps:
 * 0 +- q lanes, w 1 - 1, the outer products with q + q, 1 added on the
 * diagonal), then the vector through them: acc = <0, 0, 0, 1> * v.w, + row0 * v.x,
 * acc + row1 * v.y, + row2 * v.z, every lane, each a binary32 product then a
 * sum. The first VORIENT_CHECKED calls also run GOAL's function and compare
 * the 16 bytes. Platforms and Citadel's arms call it every frame. */
enum {VORIENT_CHECKED=256};
volatile uint32_t dc_vorient_native[3];
static goal_fn3 vorient_goal;
static uint64_t vorient_native(uint64_t dst,uint64_t src,uint64_t quat){
 const float *v0=QUAT_AT(src),*q0=QUAT_AT(quat);float *d=QUAT_AT(dst);
 float q[4],v[4],six[4],r[3][4],o[4];unsigned i,k;
 for(i=0;i<4;++i){q[i]=q0[i];v[i]=v0[i];six[i]=q[i]+q[i];}
 r[0][0]=0.f+q[3];r[0][1]=0.f+q[2];r[0][2]=0.f-q[1];r[0][3]=1.f-1.f;
 r[1][0]=0.f-q[2];r[1][1]=0.f+q[3];r[1][2]=0.f+q[0];r[1][3]=1.f-1.f;
 r[2][0]=0.f+q[1];r[2][1]=0.f-q[0];r[2][2]=0.f+q[3];r[2][3]=1.f-1.f;
 for(k=0;k<3;++k){
  const float x=r[k][0],y=r[k][1],z=r[k][2];
  const float a0=six[1]*z,a1=six[2]*x,a2=six[0]*y;
  const float t0=y*six[2],t1=z*six[0],t2=x*six[1];
  r[k][0]=a0-t0;r[k][1]=a1-t1;r[k][2]=a2-t2;
 }
 r[0][0]=r[0][0]+1.f;r[1][1]=r[1][1]+1.f;r[2][2]=r[2][2]+1.f;
 for(i=0;i<4;++i){
  float acc=(i<3u?0.f:1.f)*v[3];  /* .mul.w.vf acc vf0 vf6: vf0 times v's w */
  {const float p=r[0][i]*v[0];acc=acc+p;}
  {const float p=r[1][i]*v[1];acc=acc+p;}
  {const float p=r[2][i]*v[2];o[i]=acc+p;}
 }
 ++dc_vorient_native[0];
 if(dc_vorient_native[1]<VORIENT_CHECKED){
  vorient_goal(dst,src,quat);
  ++dc_vorient_native[1];if(memcmp(o,d,16))++dc_vorient_native[2];
  return dst;
 }
 d[0]=o[0];d[1]=o[1];d[2]=o[2];d[3]=o[3];
 return dst;
}
int dc_res_native_install_vorient(dc_goal_runtime *rt,dc_goal_cache_sync sync){
 uint32_t a=0;
 if(!rebind(rt,sync,"vector-orient-by-quat!","dc-native-vector-orient-by-quat!",(uint32_t)(uintptr_t)vorient_native,&a))return 0;
 vorient_goal=(goal_fn3)(uintptr_t)a;
 return 1;
}
