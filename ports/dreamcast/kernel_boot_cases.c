/* Native boot of the unchanged original jak1 kernel startup (AI-assisted), ISC.
 * Native counterpart of the desktop C++ kernel's setup, then the original
 * top-level startups of all eight KERNEL.CGO files in their original load order.
 * With DC_KERNEL_DGO the same modules load from /rd/KERNEL.CGO, a DGO of DCSH objects. */
#include <kos.h>
#include <arch/cache.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "goal_module.h"
#include "goal_bridge.h"
#ifdef DC_KERNEL_DGO
#include "mips2c_dc.h"
/* The level ELF links only the mips2c files its frames call (build_mips2c.py
 * LEVEL_FILES); the differential cases of every file run in the kernel and arena
 * ELFs, which link them all. */
#ifndef DC_LEVEL_LOGIC
#define DC_BOOT_M2C_CASES 1
#include "mips2c_cases.h"
#include "build/mips2c/mips2c_cases_expect.h"
#endif
#endif
#include "goal_kernel_types.h"
#include "goal_main_start.h"
#include "process_spans.h"
#include "pp_scope.h"
#include "runtime_cases.h"
#ifdef DC_LEVEL_LOGIC
#include "level_logic.h"
#include "res_native.h"
#include "level_dgo_rpc.h"
#include "level_str.h"
#include "level_sound.h"
#include "level_player.h"
#endif
#ifdef DC_ARENA_JAK
#include "arena_jak.h"
#endif
#ifdef DC_ARENA_JAK_PLAYER
#include "arena_jak_player.h"
#endif
#if defined(DC_ARENA_LIVE)
#include "arena_live.h"
#elif defined(DC_ARENA_CAMERA)
#include "arena_camera.h"
#endif
/* PVR work runs only after dispatch restores the KOS stack (AI-assisted), ISC. */
#ifdef DC_ARENA_COEXIST
int dc_arena_prepare(dc_goal_runtime *);
int dc_arena_extension(dc_goal_runtime *);
int dc_arena_dispatch(dc_goal_runtime *);
int dc_arena_finish(dc_goal_runtime *);
#ifdef DC_ARENA_GAME
void dc_arena_game_report(char *,size_t,uint32_t,uint32_t);
#elif defined(DC_ARENA_FLY)
void dc_arena_fly_report(char *,size_t,uint32_t,uint32_t);
#endif
#endif
#ifdef DC_KERNEL_DGO
#include "goal_dgo.h"
#include "goal_dgo_zst.h"
#include "build/game_cgo_order.h"
#include "build/vf_cases.h"
int dc_kernel_load_vf_fixture(dc_goal_runtime *,dc_goal_cache_sync,dc_goal_module_result *);
/* First BAD_ARGUMENT site while GAME.CGO loads (dc_goal_error_site encoding). */
volatile uint32_t dc_boot_game_error_site;
#ifdef DC_BOOT_M2C_CASES
/* The boot's environment for the mips2c differential cases: symbols a case
 * points into its region are restored after it. */
typedef struct {dc_goal_runtime *rt;unsigned count;uint32_t symbol[16],value[16];} dc_boot_m2c_saved;
static void boot_m2c_set_symbol(dc_m2c_env *e,const char *name,uint32_t value){
  dc_boot_m2c_saved *saved=e->context;uint32_t symbol=dc_goal_intern(saved->rt,name);unsigned i;
  for(i=0;i<saved->count && saved->symbol[i]!=symbol;++i){}
  if(i==saved->count && i<16){saved->symbol[i]=symbol;saved->value[i]=dc_goal_symbol_value(saved->rt,symbol);++saved->count;}
  dc_goal_set_symbol(saved->rt,symbol,value);
}
static uint64_t boot_m2c_call(dc_m2c_env *e,const char *name,const uint64_t *args){(void)e;return dc_mips2c_call(name,args);}
static uint64_t boot_m2c_call_jalr(dc_m2c_env *e,const char *name,const uint64_t *args){(void)e;return dc_mips2c_call_jalr(name,args);}
/* A case's GOAL stand-ins: jalr in translated code calls these thunks natively,
 * with the argument registers as eight u64 arguments (mips2c_private.h). */
static dc_m2c_goal_fn boot_m2c_goal[DC_M2C_GOAL_SLOTS];static dc_m2c_env *boot_m2c_goal_env;
#define BOOT_M2C_THUNK(i) static uint64_t boot_m2c_thunk##i(uint64_t a0,uint64_t a1,uint64_t a2,uint64_t a3,\
  uint64_t a4,uint64_t a5,uint64_t a6,uint64_t a7){const uint64_t a[8]={a0,a1,a2,a3,a4,a5,a6,a7};\
  return boot_m2c_goal[i]?boot_m2c_goal[i](boot_m2c_goal_env,a):0;}
BOOT_M2C_THUNK(0) BOOT_M2C_THUNK(1) BOOT_M2C_THUNK(2) BOOT_M2C_THUNK(3) BOOT_M2C_THUNK(4) BOOT_M2C_THUNK(5)
BOOT_M2C_THUNK(6) BOOT_M2C_THUNK(7) BOOT_M2C_THUNK(8) BOOT_M2C_THUNK(9) BOOT_M2C_THUNK(10) BOOT_M2C_THUNK(11)
static uint64_t (*const boot_m2c_thunks[DC_M2C_GOAL_SLOTS])(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t)={
  boot_m2c_thunk0,boot_m2c_thunk1,boot_m2c_thunk2,boot_m2c_thunk3,boot_m2c_thunk4,boot_m2c_thunk5,
  boot_m2c_thunk6,boot_m2c_thunk7,boot_m2c_thunk8,boot_m2c_thunk9,boot_m2c_thunk10,boot_m2c_thunk11};
static uint32_t boot_m2c_goal_function(dc_m2c_env *e,unsigned slot,dc_m2c_goal_fn fn){
  if(slot>=DC_M2C_GOAL_SLOTS)return 0;
  boot_m2c_goal[slot]=fn;boot_m2c_goal_env=e;return (uint32_t)(uintptr_t)boot_m2c_thunks[slot];
}
static uint32_t boot_m2c_mips2c_function(dc_m2c_env *e,const char *name){(void)e;return dc_mips2c_stub(name);}
static void *boot_m2c_memory(dc_m2c_env *e,uint32_t address){(void)e;return (void *)(uintptr_t)address;}
static uint32_t boot_m2c_symbol(dc_m2c_env *e,const char *name){return dc_goal_intern(((dc_boot_m2c_saved *)e->context)->rt,name);}
static void boot_m2c_restore(dc_boot_m2c_saved *saved){
  memset(boot_m2c_goal,0,sizeof boot_m2c_goal);
  while(saved->count){--saved->count;dc_goal_set_symbol(saved->rt,saved->symbol[saved->count],saved->value[saved->count]);}
}
#endif
/* Diagnostics (verify_backend.py --dump): display-loop frames completed, and the
 * error and first refusal site where they stopped. */
volatile uint32_t dc_boot_display_frames,dc_boot_display_error,dc_boot_display_site;
volatile uint32_t dc_boot_display_frame;  /* the frame now running, for a run that never ends: --dump dc_boot_display_frame 4 */
/* Read by verify_backend.py --dump: arena use around every GAME.CGO object. */
struct dc_boot_memory_trace {uint32_t magic,objects,completed,failed,capacity,before,failed_request,after[DC_GOAL_DGO_MAX_OBJECTS];};
struct dc_boot_memory_trace dc_boot_memory_trace;
/* The KERNEL.CGO and GAME.CGO loads' results (32 KiB each with their name and
 * arena tables), never both live: one buffer (AI-assisted), which leaves the
 * C heap the room for a 512-row process ledger. From the heap, and freed
 * before the level's reserves: as static data its 32 KiB were missing when
 * check 398's module link needed its symbol-table snapshot. */
static dc_goal_dgo_result *boot_cgo_result __attribute__((unused));
static dc_goal_dgo_result *boot_cgo_buffer(void) __attribute__((unused));
static dc_goal_dgo_result *boot_cgo_buffer(void){
  if(!boot_cgo_result)boot_cgo_result=malloc(sizeof *boot_cgo_result);
  return boot_cgo_result;
}
#else
#include "build/boot_gcommon.h"
#include "build/boot_gstring_h.h"
#include "build/boot_gkernel_h.h"
#include "build/boot_gkernel.h"
#include "build/boot_pskernel.h"
#include "build/boot_gstring.h"
#include "build/boot_dgo_h.h"
#include "build/boot_gstate.h"
int dc_kernel_boot_load_valid(dc_goal_runtime *,dc_goal_cache_sync,dc_goal_module_result *);
#endif
static void sync_code(uint32_t allocation,uint32_t bytes,void *context){
  (void)context;dcache_flush_range(allocation,bytes);icache_flush_range(allocation,bytes);
}
static uint32_t entry(dc_goal_runtime *rt,const char *name){return dc_goal_symbol_value(rt,dc_goal_find(rt,name));}
/* Desktop kscheme/kmachine raise *enable-method-set* while the kernel and GAME
 * DGOs load, so a method defined on a parent after its child types exist (gkernel's
 * stack-size-set! on thread, after gkernel-h made cpu-thread) reaches the children. */
static void method_set_depth(dc_goal_runtime *rt,int32_t delta){
  enum dc_goal_error prior=rt->error;uint32_t symbol=dc_goal_intern(rt,"*enable-method-set*");
  dc_goal_set_symbol(rt,symbol,dc_goal_symbol_value(rt,symbol)+(uint32_t)delta);
  rt->error=prior;  /* intern resets the error; the load's result stays */
}
enum {ACTOR_HEAP_EXTRA=64u*1024u};
static uint32_t word(dc_goal_runtime *rt,uint32_t p,unsigned off){uint32_t v=0;const void *q=dc_goal_resolve(rt,p+off,4);if(q)memcpy(&v,q,4);return v;}
static uint32_t typed(dc_goal_runtime *rt,const char *global,const char *type_name){
  uint32_t value=entry(rt,global),type=entry(rt,type_name);
  return value && type && dc_goal_type_of(rt,value)==type;
}
uint32_t dc_kernel_boot_cases(void *memory,uint32_t capacity,dc_runtime_check check,void *context,
                              char *description,size_t description_bytes){
  dc_goal_runtime rt;dc_goal_module_result r;dc_kernel_types_result types;uint64_t value;
  uint32_t code_bytes=0,before;unsigned id=0;const char *text;uint32_t length;
#ifdef DC_ARENA_COEXIST
#define CHECK(a,b,label) do{uint64_t a_=(uint64_t)(a),b_=(uint64_t)(b);check(a_,b_,++id,label,context);if(a_!=b_)goto done;}while(0)
#else
#define CHECK(a,b,label) check((uint64_t)(a),(uint64_t)(b),++id,label,context)
#endif
#define STEP(call,label) do{int ok_=(call);CHECK(ok_?1:100+rt.error,1,label);if(!ok_)goto done;code_bytes+=r.code_bytes;memset(&r,0,sizeof r);}while(0)
  memset(&r,0,sizeof r);
  CHECK(dc_goal_init_native(&rt,memory,capacity),1,"native runtime for the original kernel boot");
#ifdef DC_ARENA_COEXIST
  if(!dc_arena_prepare(&rt))goto done;
#endif
  /* Native counterpart of the C++ kernel's scheme setup. */
  STEP(dc_goal_install_core_bridges(&rt,sync_code,&r),"core pair/type/call-error bridges");
  STEP(dc_goal_install_kernel_types(&rt,&types),"original fixed kernel types (process, thread, cpu-thread, ...)");
  STEP(dc_goal_install_type_bridges(&rt,sync_code,&r),"type-new, method-set! and basic-new bridges");
  STEP(dc_goal_install_integer_bridge(&rt,sync_code,&r),"integer fault bridge");
  STEP(dc_goal_install_object_bridge(&rt,sync_code,&r),"object allocation bridge");
  STEP(dc_goal_install_process_bridge(&rt,sync_code,&r),"authenticated current-process bridge");
  STEP(dc_goal_install_scope_bridge(&rt,sync_code,&r),"lexical process scope bridges");
  STEP(dc_goal_install_transfer_bridge(&rt,sync_code,&r),"native thread transfer primitives");
  STEP(dc_goal_install_main_start_guard(&rt,sync_code,&r),"set-to-run-bootstrap guard");
  STEP(dc_goal_install_catch_bridge(&rt,sync_code,&r),"native catch-frame and throw-dispatch");
  STEP(dc_goal_install_kernel_services(&rt,sync_code,&r),"_format, malloc and nothing services");
  STEP(dc_goal_install_pc_services(&rt,sync_code,&r),"PC-port services with desktop's no-display answers");
  CHECK(dc_goal_set_symbol(&rt,dc_goal_intern(&rt,"*debug-segment*"),rt.s7),1,"no debug segment, as a non-debug kernel");
  dc_goal_format_capture_clear();before=rt.used;
  /* The actor heap, 64 KiB over the original 984 KiB (MEMORY_BUDGET.md): in
   * Robot Cave the pause menu's sixth icon found 13 KB free and no 16.5 KB
   * gap, and its #f handle took adjust-icons' -256.0 into the symbol type. */
#ifdef DC_LEVEL_PLAY  /* only the play ELF has the room and the pause menu */
  CHECK(dc_goal_grow_next_global(&rt,"dead-pool-heap",ACTOR_HEAP_EXTRA),1,"the actor heap's allocation is asked 64 KiB more");
#endif
  method_set_depth(&rt,1);
#ifdef DC_KERNEL_DGO
  /* Native counterpart of the C++ kernel's load_and_link_dgo("KERNEL.CGO"). */
  {
    dc_goal_dgo_result *const dgo=boot_cgo_buffer();  /* KERNEL.CGO, then GAME.CGO: one at a time */
    static const char *const order[]={"gcommon","dc-scalar-valid","gstring-h","gkernel-h","gkernel",
                                      "pskernel","gstring","dgo-h","gstate"};
    FILE *file=fopen("/rd/KERNEL.CGO","rb");int loaded;unsigned i;
    CHECK(file!=NULL,1,"KERNEL.CGO opens from the romdisk");if(!file)goto done;
    if(!dgo){fclose(file);goto done;}
    loaded=dc_goal_load_dgo(&rt,file,sync_code,NULL,dgo);fclose(file);
    CHECK(loaded?1:100+rt.error,1,"every KERNEL.CGO object links and runs its original startup in order");
    CHECK(dgo->failed_object,UINT32_MAX,"no KERNEL.CGO object fails");
    CHECK(strcmp(dgo->name,"KERNEL.CGO"),0,"DGO header names KERNEL.CGO");
    CHECK(dgo->objects,9,"eight original objects plus the scalar valid? override");
    CHECK(dgo->completed,9,"all nine objects complete");
    CHECK(dgo->initializers,8,"each original object runs its top-level startup");
    for(i=0;i<9;++i)CHECK(strcmp(dgo->object_names[i],order[i]),0,"objects load in original KERNEL.CGO order");
    if(!loaded)goto done;
    code_bytes+=dgo->code_bytes;(void)value;
  }
#else
  /* The unchanged original kernel files, in their original KERNEL.CGO load order. */
#define BOOT(M,m,label) \
  STEP(dc_goal_load_module_data(&rt,goal_boot_##m##_exports,GOAL_BOOT_##M##_EXPORT_COUNT, \
       GOAL_BOOT_##M##_DATA,GOAL_BOOT_##M##_DATA_COUNT,sync_code,NULL,&r),"original " label " links"); \
  STEP(dc_goal_run_initializer(&rt,GOAL_BOOT_##M##_INITIALIZER,&value),"original " label " startup runs")
  BOOT(GCOMMON,gcommon,"gcommon");
  STEP(dc_kernel_boot_load_valid(&rt,sync_code,&r),"scalar-configured original valid? replaces desktop bounds");
  BOOT(GSTRING_H,gstring_h,"gstring-h");
  BOOT(GKERNEL_H,gkernel_h,"gkernel-h");
  BOOT(GKERNEL,gkernel,"gkernel (native primitives bound)");
  BOOT(PSKERNEL,pskernel,"pskernel");
  BOOT(GSTRING,gstring,"gstring");
  BOOT(DGO_H,dgo_h,"dgo-h");
  BOOT(GSTATE,gstate,"gstate");
#undef BOOT
#endif
  method_set_depth(&rt,-1);
  CHECK(rt.error,DC_GOAL_OK,"complete original kernel startup leaves no fault");
  STEP(dc_goal_install_backup_floor(&rt,sync_code,&r),"original stack-size-set! keeps the 512-byte native backup floor");
  /* What the original startup built. */
  CHECK(typed(&rt,"*kernel-context*","kernel-context"),1,"original kernel context");
  CHECK(word(&rt,entry(&rt,"*kernel-context*"),20),rt.s7,"no current process after boot");
  CHECK(entry(&rt,"*dram-stack*")!=0,1,"original DRAM execution stack");
  CHECK(typed(&rt,"*listener-process*","process"),1,"original listener process");
  CHECK(word(&rt,entry(&rt,"*listener-process*"),36),1,"listener process has PID 1");
  CHECK(typed(&rt,"*null-process*","process"),1,"original null process");
  CHECK(typed(&rt,"*16k-dead-pool*","dead-pool"),1,"16k fixed process pool");
  CHECK(typed(&rt,"*8k-dead-pool*","dead-pool"),1,"8k fixed process pool");
  CHECK(typed(&rt,"*4k-dead-pool*","dead-pool"),1,"4k fixed process pool");
  CHECK(typed(&rt,"*target-dead-pool*","dead-pool"),1,"target process pool");
  CHECK(typed(&rt,"*camera-dead-pool*","dead-pool"),1,"camera process pool");
  CHECK(typed(&rt,"*camera-master-dead-pool*","dead-pool"),1,"camera-master process pool");
  CHECK(typed(&rt,"*nk-dead-pool*","dead-pool-heap"),1,"shared actor process heap");
  CHECK(entry(&rt,"*default-dead-pool*"),entry(&rt,"*nk-dead-pool*"),"default pool is the actor heap");
  /* dead-pool-heap: kheap (base, top, current, top-base: the first top) at +60,
   * alive-list next at +84 */
#ifdef DC_LEVEL_PLAY
  {uint32_t pool=entry(&rt,"*nk-dead-pool*"),extra=0,top;unsigned char *heap;
   CHECK(dc_goal_grown_global(&extra)==pool && extra==ACTOR_HEAP_EXTRA,1,"the actor heap's allocation took the extra room");
   top=word(&rt,pool,64);
   CHECK(top-word(&rt,pool,60),984u*1024u,"the original 984 KiB actor heap");
   CHECK(word(&rt,pool,72),top,"its top is its first top");
   CHECK(word(&rt,pool,84),rt.s7,"it is still empty");
   heap=dc_goal_resolve(&rt,pool+60,16);top+=extra;
   if(heap){memcpy(heap+4,&top,4);memcpy(heap+12,&top,4);}
   CHECK(word(&rt,pool,64)-word(&rt,pool,60),984u*1024u+ACTOR_HEAP_EXTRA,"its top is raised over the extra room");}
#endif
  CHECK(entry(&rt,"*debug-dead-pool*")==0 || entry(&rt,"*debug-dead-pool*")==rt.s7,1,"no debug pool without a debug segment");
  CHECK(dc_goal_type_of(&rt,entry(&rt,"*dead-pool-list*")),rt.pair_type,"original dead-pool list");
  CHECK(typed(&rt,"*active-pool*","process-tree"),1,"original active process tree");
  length=dc_goal_format_capture(&text);
  CHECK(length>0 && strstr(text,"] vec4s")!=NULL,1,"original startup (inspect *test-vec4s*) prints its type symbol through native _format");
  CHECK(strstr(text,"x: 0.0000")!=NULL,1,"vec4s float field formatted from its variadic bit pattern");
#ifdef DC_KERNEL_DGO
  /* The compiled prefix of the original GAME.CGO loads on top of the kernel. */
#ifdef DC_LEVEL_LOGIC
  /* The IOP sound player and loader (level_sound.c) answer before gsound's
   * check-irx-version runs, so it gets version 2.0 and *sound-iop-info*'s address. */
  dc_level_sound_install(&rt);
#endif
  {
    dc_goal_dgo_result *const game=boot_cgo_buffer();
    static dc_goal_process_spans game_spans;static dc_goal_process_span game_rows[64];
    static dc_goal_pp_scope_stack game_scopes;
    FILE *file=dc_goal_open_zst("/rd/GAME.CGO.zst");int loaded;unsigned i;
    CHECK(file!=NULL,1,"zstd GAME.CGO prefix opens from the romdisk");
    /* Startups spawn processes (time-of-day): their scopes are authenticated. */
    CHECK(dc_goal_register_process_spans(&rt,&game_spans,game_rows,64),1,"ownership ledger registered for GAME.CGO startups");
    CHECK(dc_goal_register_pp_scope(&rt,&game_scopes),1,"lexical scope metadata registered for GAME.CGO startups");
    /* The PC port's mips2c functions built for SH-4 (build_mips2c.py): every
     * registration links, and GAME.CGO's lookups of them get native functions. */
#ifdef DC_LEVEL_LOGIC
    CHECK(dc_mips2c_install(&rt),40,"the 40 functions of the level's 12 mips2c files link natively");
#else
    CHECK(dc_mips2c_install(&rt),94,"the 94 functions of the 24 built mips2c files link natively");
#endif
#ifdef DC_ARENA_COEXIST
    CHECK(dc_arena_extension(&rt),1,"PVR loan registered as the GOAL extension region");
#else
    /* Idle VRAM from 1 to 6 MiB (romdisk_stage.c) holds the PS2 DMA buffers. */
    CHECK(dc_goal_register_extension(&rt,(void *)0xa5100000u,0xa5100000u,5u*1024u*1024u),1,
          "idle VRAM registered as the GOAL extension region");
#endif
    CHECK(dc_goal_place_in_extension(&rt,"dma-buffer",256u*1024u),1,"large dma-buffers placed in VRAM");
    if(file && !game){fclose(file);goto done;}
    if(file){
      method_set_depth(&rt,1);
      loaded=dc_goal_load_dgo(&rt,file,sync_code,NULL,game);fclose(file);
      method_set_depth(&rt,-1);
      dc_boot_game_error_site=dc_goal_error_site;  /* read by verify_backend.py --dump */
      dc_boot_memory_trace.objects=game->objects;dc_boot_memory_trace.completed=game->completed;
      dc_boot_memory_trace.failed=game->failed_object;dc_boot_memory_trace.capacity=capacity;
      dc_boot_memory_trace.before=game->arena_before;dc_boot_memory_trace.failed_request=dc_goal_last_failed_alloc;
      memcpy(dc_boot_memory_trace.after,game->arena_after,sizeof game->arena_after);
      dc_boot_memory_trace.magic=0x4d454d54u;  /* "TMEM" */
      CHECK(game->failed_object==UINT32_MAX?0u:1000u*game->failed_object+rt.error,0,
            "no GAME.CGO object fails (observed = 1000 * object index + error)");
      CHECK(loaded?1:100+rt.error,1,"GAME.CGO prefix links and runs each original startup in order");
      CHECK(game->objects,DC_GAME_PREFIX,"GAME.CGO holds the compiled prefix of original engine files");
      CHECK(game->initializers,DC_GAME_PREFIX,"each engine file runs its top-level startup");
      /* As the C kernel does (klisten.cpp InitListener, kmachine.cpp after
       * GAME.CGO): the packages now resident, so original load-package (from
       * alloc-levels!) does not ask dgo-load for ART or COMMON again. */
      {uint32_t packages=dc_goal_find(&rt,"*kernel-packages*");unsigned k;
       static const char *const names[]={"kernel","engine","art","common"};
       for(k=0;packages && k<4u;++k){
         uint32_t text=dc_goal_string(&rt,names[k]);
         uint32_t cell=text?dc_goal_new_pair(&rt,text,dc_goal_symbol_value(&rt,packages)):0;
         if(cell)dc_goal_set_symbol(&rt,packages,cell);
       }
       rt.error=DC_GOAL_OK;}
#ifdef DC_LEVEL_LOGIC
      /* the rest get the stub that fails explicitly if a frame ever calls one */
      CHECK(dc_goal_mips2c_native(),40,"GAME.CGO's lookups of the level's mips2c functions return native code");
#else
      CHECK(dc_goal_mips2c_native(),76,"all 76 of GAME.CGO's mips2c lookups return native code");
#endif
      /* gkernel.gc aligns it to 64 KiB, and translated code relies on that:
       * setup-blerc-chains-for-one-fragment ends each chain with its address as a
       * DMA tag, an empty refe only when the low 16 bits are 0. */
      {uint32_t spad=dc_goal_symbol_value(&rt,dc_goal_find(&rt,"*fake-scratchpad-data*"));
       CHECK(spad!=0 && spad!=rt.s7 && (spad&0xffffu)==0,1,"*fake-scratchpad-data* is 64 KiB aligned");}
#ifdef DC_BOOT_M2C_CASES
      /* The differential cases (mips2c_cases.h) through the native SH-4 build,
       * compared with the host oracle: the same C++ as desktop runs it. */
      {dc_m2c_env env;dc_boot_m2c_saved saved;uint32_t region=dc_goal_alloc_temporary(&rt,2u*DC_M2C_REGION);unsigned k;
       /* 64 KiB aligned like the port's fake scratchpad (gkernel.gc): translated
        * code forms scratchpad addresses with ori (render-ocean-quad: ori t4,
        * spad, 12288), and setup-blerc-chains-for-one-fragment ends a chain with
        * the scratchpad's address as a DMA tag, an empty refe only when its low
        * 16 bits are 0. */
       if(region)region=(region+0xffffu)&~0xffffu;
       CHECK(region!=0 && DC_M2C_EXPECT_COUNT==DC_M2C_CASE_COUNT,1,"mips2c case region and oracle results");
       if(region && DC_M2C_EXPECT_COUNT==DC_M2C_CASE_COUNT){
         memset(&saved,0,sizeof saved);saved.rt=&rt;
         env.region=dc_goal_resolve(&rt,region,DC_M2C_REGION);env.base=region;env.s7=rt.s7;
         env.set_symbol=boot_m2c_set_symbol;env.call=boot_m2c_call;env.call_jalr=boot_m2c_call_jalr;env.goal_function=boot_m2c_goal_function;
         env.mips2c_function=boot_m2c_mips2c_function;env.memory=boot_m2c_memory;env.symbol=boot_m2c_symbol;env.context=&saved;
         for(k=0;k<DC_M2C_CASE_COUNT;++k){
           uint32_t result,crc=dc_m2c_run_case(&env,k,&result);
           boot_m2c_restore(&saved);
           CHECK(crc,dc_m2c_expect[k].crc,dc_m2c_expect[k].name);
           CHECK(result,dc_m2c_expect[k].result,"mips2c case result matches the host oracle");
         }
         CHECK(dc_mips2c_jalr_calls()>=3,1,"jalr onto a mips2c stub goes through the generic entry (GPR bits, as desktop)");
         CHECK(rt.error,DC_GOAL_OK,"native mips2c calls leave no runtime fault");
       }
       dc_goal_release_temporary(&rt);rt.error=DC_GOAL_OK;}
#endif
      {uint32_t placed_bytes,placed=dc_goal_extension_placed(&placed_bytes);
       CHECK(placed,2,"display's two global DMA buffers live in VRAM");
       CHECK(placed_bytes>=2u*384u*1024u && rt.extension_used>=placed_bytes,1,"they take their 384 KiB each there (dreamcast_memory_budget.gc)");}
      for(i=0;i<DC_GAME_PREFIX;++i)CHECK(strcmp(game->object_names[i],dc_game_order[i]),0,"engine objects in original GAME.CGO order");
      CHECK(entry(&rt,"rand-vu-init")!=0 && entry(&rt,"truncate")!=0,1,"original math functions are installed");
      code_bytes+=game->code_bytes;rt.error=DC_GOAL_OK;
    }
    CHECK(dc_goal_pp_scope_depth(&rt),0,"every startup scope was left");
    /* time-of-day's startup spawned *time-of-day-proc* through the original
     * run-function-in-process: init ran to its (go), so it waits to run. */
    {uint32_t tod=word(&rt,entry(&rt,"*time-of-day-proc*"),0),waiting=dc_goal_find(&rt,"waiting-to-run");
     CHECK(word(&rt,tod,32),waiting,"spawned time-of-day process waits to run after its init");rt.error=DC_GOAL_OK;}
    CHECK(dc_goal_pp_scope_detach(&game_scopes,&rt),1,"quiescent GAME.CGO scope metadata detaches");
    CHECK(dc_goal_process_spans_detach(&rt),1,"GAME.CGO ownership ledger detaches");
    free(boot_cgo_result);boot_cgo_result=NULL;
#ifdef DC_LEVEL_LOGIC
    /* The level's large KOS blocks, once GAME.CGO's load buffers are freed and
     * before the level stage's temporaries can split the heap. */
    {extern void dc_level_draw_reserve(void);dc_level_draw_reserve();dc_level_str_reserve();}
#endif
  }
  /* VU0 vf lowering: the fixture forms and original vector-h functions, every
   * lane compared bit for bit with independently computed expectations. */
  {
    typedef uint64_t (*vf4_fn)(uint64_t,uint64_t,uint64_t,uint64_t);
    typedef uint64_t (*vf3_fn)(uint64_t,uint64_t,uint64_t);
    typedef uint64_t (*vf1_fn)(uint64_t);
    typedef float (*dot_fn)(uint64_t,uint64_t);
    typedef float (*lane_fn)(uint64_t);
    uint32_t vectors=dc_goal_alloc(&rt,64),i,passed=0;
    CHECK(vectors!=0 && !(vectors&15u),1,"aligned vector scratch for the vf checks");
    STEP(dc_kernel_load_vf_fixture(&rt,sync_code,&r),"vf fixture forms link");
    for(i=0;i<DC_VF_CASES;++i){
      uint32_t dst=vectors,a=vectors+16,b=vectors+32,c=vectors+48,fn=entry(&rt,dc_vf_cases[i].name),got[4]={0,0,0,0};
      float value;
      memcpy(dc_goal_resolve(&rt,a,48),dc_vf_inputs[dc_vf_cases[i].set],48);
      memset(dc_goal_resolve(&rt,dst,16),0xa5,16);
      if(!fn){CHECK(0,1,dc_vf_cases[i].name);continue;}
      switch(dc_vf_cases[i].kind){
        case 0: ((vf4_fn)(uintptr_t)fn)(dst,a,b,c);memcpy(got,dc_goal_resolve(&rt,dst,16),16);break;
        case 1: value=((dot_fn)(uintptr_t)fn)(a,b);memcpy(got,&value,4);break;
        case 2: ((vf3_fn)(uintptr_t)fn)(dst,a,b);memcpy(got,dc_goal_resolve(&rt,dst,16),16);break;
        case 3: ((vf1_fn)(uintptr_t)fn)(dst);memcpy(got,dc_goal_resolve(&rt,dst,16),16);break;
        default: value=((lane_fn)(uintptr_t)fn)(a);memcpy(got,&value,4);break;
      }
      {int same=!memcmp(got,dc_vf_cases[i].expect,16);passed+=same;
       if(!same){static char why[120];snprintf(why,sizeof why,"%s set %u: %08lx %08lx %08lx %08lx",dc_vf_cases[i].name,
                 (unsigned)dc_vf_cases[i].set,(unsigned long)got[0],(unsigned long)got[1],(unsigned long)got[2],(unsigned long)got[3]);
                 CHECK(0,1,why);}}
    }
    CHECK(passed,DC_VF_CASES,"every vf case matches its independent expectation bit for bit");
    CHECK(rt.error,DC_GOAL_OK,"vf checks leave no runtime fault");
  }
#endif  /* A process started the original way (process-spawn-function: get-process,
   * activate, run-next-time-in-process) runs under the original kernel-dispatcher. */
  {
    typedef uint64_t (*zero_fn)(void);typedef uint64_t (*one_fn)(uint64_t);
    typedef uint64_t (*three_fn)(uint64_t,uint64_t,uint64_t);typedef uint64_t (*four_fn)(uint64_t,uint64_t,uint64_t,uint64_t);
    typedef uint64_t (*eight_fn)(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
    enum {STATUS=32,PID=36,MAIN=40,TOP=44,HEAP_TOP=80,RESUME_HOOK=16,NEXT_PID=12,SELF=24,CHILD=16,GET_PROCESS=14,ACTIVATE=9,DEACTIVATE=10,
          STACK_BYTES=16384,FRAMES=3};
    static dc_goal_process_spans table;static dc_goal_process_span rows[512];static dc_goal_pp_scope_stack scopes;  /* a row per live process: Robot Cave holds 366; at 256 its last actors never ran their inits */
    static dc_goal_fiber fiber;
    uint32_t pool=entry(&rt,"*8k-dead-pool*"),parent=entry(&rt,"*default-pool*"),process_type=entry(&rt,"process");
    uint32_t name=dc_goal_intern(&rt,"dc-boot-spawn"),suspended=dc_goal_intern(&rt,"suspended");
    uint32_t proc,thread,stack,bytes,pid,i;
    zero_fn dispatch=(zero_fn)(uintptr_t)entry(&rt,"kernel-dispatcher");
    CHECK(dispatch!=NULL && entry(&rt,"looping-code")!=0,1,"original kernel-dispatcher and looping-code booted");
    CHECK(dc_goal_register_process_spans(&rt,&table,rows,512),1,"ownership ledger registered after boot");
    CHECK(dc_goal_register_pp_scope(&rt,&scopes),1,"lexical scope metadata registered after boot");
    /* Original post hooks run on *kernel-dram-stack*: the 32 KiB *dram-stack*
     * array's data, which starts 12 bytes after its tagged pointer. */
    {uint32_t dram=entry(&rt,"*dram-stack*"),base=(dram+12u+15u)&~15u,top=(dram+0x8000u)&~15u;
     CHECK(dc_goal_register_kernel_stack(&rt,base,top-base),1,"original *dram-stack* data registered for post hooks");}
    proc=(uint32_t)((three_fn)(uintptr_t)dc_goal_get_method(&rt,dc_goal_type_of(&rt,pool),GET_PROCESS))(pool,process_type,1024);
    CHECK(proc!=0 && proc!=rt.s7 && dc_goal_type_of(&rt,proc)==process_type,1,"original get-process takes a member of the 8k pool");
    if(!proc || proc==rt.s7)goto spawn_done;
    bytes=word(&rt,proc,HEAP_TOP)-(proc-4u);  /* raw allocation start to heap-top */
    CHECK(dc_goal_note_process_span(&rt,proc,bytes,NULL),1,"trusted C notes the original pool member's exact extent");
    stack=dc_goal_alloc(&rt,STACK_BYTES);CHECK(stack!=0 && !(stack&15u),1,"owned aligned execution stack");if(!stack)goto spawn_done;
    pid=word(&rt,entry(&rt,"*kernel-context*"),NEXT_PID);
    ((four_fn)(uintptr_t)dc_goal_get_method(&rt,process_type,ACTIVATE))(proc,parent,name,stack+STACK_BYTES);
    CHECK(rt.error,DC_GOAL_OK,"original activate completes");
    thread=word(&rt,proc,MAIN);
    CHECK(thread!=0 && thread!=rt.s7 && thread>proc && thread<proc+bytes,1,"original activate builds the main thread in the process heap");
    CHECK(word(&rt,proc,PID),pid,"original activate assigns the next kernel PID");
    CHECK(word(&rt,proc,8)!=rt.s7,1,"original change-parent moves the process under *default-pool*");
    ((eight_fn)(uintptr_t)entry(&rt,"set-to-run"))(thread,entry(&rt,"looping-code"),0,0,0,0,0,0);
    CHECK(word(&rt,proc,STATUS),dc_goal_find(&rt,"waiting-to-run"),"original run-next-time-in-process arms the main thread");
    {int imported=dc_goal_fiber_init_main(&fiber,&rt,proc,bytes,thread,stack,STACK_BYTES);
     CHECK(imported?1:100+rt.error,1,"armed original image imports into a native fiber");
     if(!imported){rt.error=DC_GOAL_OK;goto spawn_done;}}
    CHECK(word(&rt,thread,RESUME_HOOK),entry(&rt,"dc-c-thread-resume"),"original constructor installed the native thread-resume hook");
    CHECK(word(&rt,thread,32),512,"original activate reserves the Dreamcast main-thread backup");
    CHECK(dc_goal_register_thread_fiber(&rt,&fiber),1,"fiber registered for the original resume-hook");
#ifdef DC_ARENA_LIVE
    if(!dc_arena_live_begin(&rt,sync_code))goto done;
#elif defined(DC_ARENA_CAMERA)
    if(!dc_arena_camera_begin(&rt,sync_code))goto done;
#endif
    for(i=0;i<FRAMES;++i){
      dispatch();
#ifdef DC_ARENA_COEXIST
      if(!dc_arena_dispatch(&rt))goto done;
#endif
      CHECK(rt.error,DC_GOAL_OK,"original kernel-dispatcher frame completes without error");
      CHECK(word(&rt,proc,STATUS),suspended,"the spawned process runs and suspends each frame");
      CHECK(fiber.phase,DC_FIBER_SUSPENDED,"its native fiber is suspended between frames");
      CHECK(word(&rt,entry(&rt,"*kernel-context*"),20),rt.s7,"dispatcher clears current-process after the frame");
    }
#ifdef DC_ARENA_LIVE
    if(!dc_arena_live_initialize(&rt))goto done;
#endif
#ifdef DC_KERNEL_DGO
    /* The process time-of-day's startup spawned ran too: the dispatcher gave it a
     * native fiber on its first resume, and its state code suspends each frame. */
    {uint32_t tod=word(&rt,entry(&rt,"*time-of-day-proc*"),0);
     CHECK(word(&rt,tod,32),suspended,"spawned time-of-day process runs and suspends under the dispatcher");}
    /* The original main loop, headless: display-loop started as main.gc's `on`
     * does (process-spawn-function display-loop :name 'display :from
     * *4k-dead-pool* :to *display-pool*, on the default fake-scratchpad stack),
     * with *run* set. No level is loaded and nothing draws; each dispatcher frame
     * runs one iteration of the loop and suspends. */
    {
#if defined(DC_ARENA_LIVE)
     enum {DISPLAY_FRAMES=DC_LIVE_UPDATES,REAL_INTEGRAL_FRAMES=804};
#elif defined(DC_ARENA_CAMERA)
     /* Original display-loop suspends once before entering its update loop.
      * Allow that initialization dispatch as well as 60 loop dispatches;
      * the post-deactivation dispatch supplies the required 61st update.
      * Keep the original update-count check intact (AI-assisted), ISC. */
     enum {DISPLAY_FRAMES=61,REAL_INTEGRAL_FRAMES=804};
#elif defined(DC_LEVEL_LOGIC)
     /* Room for the level load, target-continue and the camera to settle. */
     enum {DISPLAY_FRAMES=180,REAL_INTEGRAL_FRAMES=804};
#else
     enum {DISPLAY_FRAMES=60,REAL_INTEGRAL_FRAMES=804};
#endif
     /* display field at 808, less the basic tag */
     uint32_t dpool=entry(&rt,"*4k-dead-pool*"),dparent=entry(&rt,"*display-pool*");
     uint32_t scratch=entry(&rt,"*fake-scratchpad-stack*"),dname=dc_goal_intern(&rt,"display"),dproc,dthread;
     unsigned frame,completed=0;uint32_t before;
     CHECK(dpool && dparent && scratch && entry(&rt,"display-loop"),1,"display-loop and its pools booted");
     dproc=(uint32_t)((three_fn)(uintptr_t)dc_goal_get_method(&rt,dc_goal_type_of(&rt,dpool),GET_PROCESS))(dpool,process_type,0x4000);
     CHECK(dproc!=0 && dproc!=rt.s7,1,"original get-process takes a *4k-dead-pool* member for display");
     if(dproc && dproc!=rt.s7){
       ((four_fn)(uintptr_t)dc_goal_get_method(&rt,process_type,ACTIVATE))(dproc,dparent,dname,scratch+32u*1024u);
       dthread=word(&rt,dproc,MAIN);
       ((eight_fn)(uintptr_t)entry(&rt,"set-to-run"))(dthread,entry(&rt,"display-loop"),0,0,0,0,0,0);
       CHECK(rt.error,DC_GOAL_OK,"display process activates and arms display-loop");
       dc_goal_set_symbol(&rt,dc_goal_find(&rt,"*run*"),dc_goal_find(&rt,"#t"));
       dc_goal_set_symbol(&rt,dc_goal_find(&rt,"*dproc*"),dproc);
#ifdef DC_LEVEL_LOGIC
  /* Geyser Rock's code is in its level DGO, ahead of its data as on PS2
   * (make_level_dgo.py: villagep-obs, training-obs, training-part); the DGO
   * server links it in the level heap and runs each startup (level_dgo_rpc.c). */
       /* Then the original load-state wants Geyser Rock displayed; display-loop's
        * level-update loads it through RPC-DGO (level_dgo_rpc.c), logs it in,
        * births it and makes it active. */
       dc_level_dgo_install(&rt);
       /* Spooled animation chunks: the STR server and the C kernel's link (level_str.c). */
       dc_level_str_install(&rt);
       dc_level_sound_install(&rt);  /* again, in front of the DGO server's handler */
       CHECK(dc_level_want(&rt),1,"original load-state wants Geyser Rock loaded and displayed");
       /* Jak: eichar, then original start 'play at the original continue point;
        * his armed main thread runs in the display frames (level_player.c). */
       CHECK(dc_level_player(&rt),1,"original start spawns Jak at the original continue point");
       /* The PS2 renderers build VU1 and GS display lists that this port does
        * not draw: the level draw (level_draw.c) draws the terrain, instances
        * and skinned models from its own packages and the joints' bones. The
        * original debug menu's enables turn them off; real-main-draw-hook
        * copies them to *vu1-enable-user* and *texture-enable-user* each
        * frame. Joint math and the bones it writes do not depend on them. */
       {uint32_t vu1=dc_goal_find(&rt,"*vu1-enable-user-menu*"),tex=dc_goal_find(&rt,"*texture-enable-user-menu*");
        CHECK(vu1 && tex,1,"original renderer enables found");
        if(vu1 && tex){dc_goal_set_symbol(&rt,vu1,0);dc_goal_set_symbol(&rt,tex,0);}
        /* draw-ocean builds the ocean's vertices before it tests the enable. */
        CHECK(dc_mips2c_skip("ocean-generate-verts",1),1,"ocean vertex generation found and turned off");
        /* its wave heights only while a level has an ocean map */
        CHECK(dc_mips2c_skip_unless("ocean-interp-wave",dc_goal_find(&rt,"*ocean-map*")),1,"ocean wave heights only with an ocean map");}
       /* res-lump lookup-tag-idx in C (res_native.c); its first calls are
        * compared with the original method's. */
       CHECK(dc_res_native_install(&rt,sync_code),1,"res-lump lookup-tag-idx runs natively");
       CHECK(dc_res_native_install_by_name(&rt,sync_code),1,"entity-by-name answers are remembered");
       CHECK(dc_res_native_install_bones(&rt,sync_code),1,"the PS2 renderers' bone matrices are not computed");
       CHECK(dc_res_native_install_draw_bones(&rt,sync_code),1,"draw-bones runs only for ripples and death timers");
       CHECK(dc_res_native_install_dapd(&rt,sync_code),1,"dma-add-process-drawable runs in C");
       CHECK(dc_res_native_install_rcyl(&rt,sync_code),1,"ray-cylinder-intersect runs in C");
       CHECK(dc_res_native_install_curve(&rt,sync_code),1,"curve-evaluate! runs in C");
       CHECK(dc_res_native_install_maxis(&rt,sync_code),1,"matrix-axis-sin-cos! runs in C");
       CHECK(dc_res_native_install_qzxy(&rt,sync_code),1,"quaternion-zxy! runs in C");
       CHECK(dc_res_native_install_cspace(&rt,sync_code),1,"cspace<-parented-transformq-joint! is bound to C");
       CHECK(dc_res_native_install_vorient(&rt,sync_code),1,"vector-orient-by-quat! runs in C");
       CHECK(dc_res_native_install_tie_draw(&rt,sync_code),1,"tie trees are kept for collision and not drawn");
       CHECK(dc_res_native_install_quaternion(&rt,sync_code),1,"the joints' quaternion math runs in C");
       CHECK(dc_res_native_install_box_test(&rt,sync_code),1,"collision's bounding-sphere box test runs in C");
       CHECK(dc_res_native_install_decomp(&rt,sync_code),1,"the joint decompressor's decomp-fixed and decomp-frame run in C");
#ifdef DC_LEVEL_PLAY  /* the memory-card calls save to the VMU (vmu_save.c, AI-assisted) */
       {extern int dc_vmu_install(dc_goal_runtime *,dc_goal_cache_sync);
        CHECK(dc_vmu_install(&rt,sync_code),1,"memory-card calls save to the VMU");}
       /* The C kernel's boot message (kboot.cpp, kmachine.cpp InitMachine): 'play
        * for retail. Unset, the game took its demo-disc branches: the demo
        * pause menu without save and load, "demo-start" on a reset, and more. */
       CHECK(dc_goal_set_symbol(&rt,dc_goal_intern(&rt,"*kernel-boot-message*"),dc_goal_intern(&rt,"play"))!=0,1,"*kernel-boot-message* is 'play, as retail");
#endif
       /* Particles update through the original's process-particles under
        * the debug menu's *particles-flag*; level_sprites.c draws them and
        * lets launch groups spawn only within 40 m of the camera, which keeps
        * the update to a few ms of a frame. */
       {uint32_t particles=dc_goal_find(&rt,"*particles-flag*");
        CHECK(particles && dc_goal_symbol_value(&rt,particles)!=rt.s7,1,"original particle enable found, on");}
       {extern int dc_level_sprites_install(dc_goal_runtime *,dc_goal_cache_sync);
        CHECK(dc_level_sprites_install(&rt,sync_code),1,"particle textures are recorded for the sprite pass");}
       /* HUD and menu text: the original draw-string's packets, drawn by level_hud.c */
       {extern int dc_level_hud_install(dc_goal_runtime *,dc_goal_cache_sync);
        CHECK(dc_level_hud_install(&rt,sync_code),1,"draw-string's text is recorded for the HUD pass");}
#endif
       before=word(&rt,entry(&rt,"*display*"),REAL_INTEGRAL_FRAMES);
#ifdef DC_LEVEL_LOGIC  /* the level ELF */
       dc_goal_code_cache_enabled=1;  /* the display frames look entries up hundreds of times each */
       /* GOAL's console output (format #t) goes to the serial port a byte at a
        * time; in the frames it was about 4% of the GOAL time. */
       dbgio_disable();
#endif
#ifdef DC_LEVEL_PLAY  /* jak-dc-level-play.elf: frames until the pad's reset chord, on the real clock */
       {extern volatile int dc_level_play_quit;extern int dc_level_str_async;
       dc_level_str_async=1;  /* level_str.c: spooled chunks read on a thread */
       for(frame=0;!dc_level_play_quit && rt.error==DC_GOAL_OK;++frame){
#else
       {for(frame=0;frame<DISPLAY_FRAMES && rt.error==DC_GOAL_OK;++frame){
#endif
         dc_goal_error_site=0;dc_boot_display_frame=frame+1u;
#ifdef DC_LEVEL_LOGIC  /* the level ELF */
         /* A fixed clock, one step a frame, so the frames this runner checks
          * and times are the same frames however long each one takes on the
          * target or in an emulator. The step is 200 ms, about what a frame
          * took in Flycast when these checks were written: display-frame-start
          * reads it as its largest time ratio, 4, and the dialogue line the
          * checks wait for ends within the run. (At 33 ms a frame, the ratio
          * of 30 frames a second, the line does not end in 184 frames.) */
#ifndef DC_LEVEL_PLAY
         dc_goal_clock_fix(UINT64_C(3600000000000)+(uint64_t)(frame+1u)*200000000u);  /* from an hour, past any boot */
#endif
         {void dc_level_time_dispatch(uint32_t);uint64_t t0=timer_us_gettime64();
          dispatch();
          dc_level_time_dispatch((uint32_t)(timer_us_gettime64()-t0));}
#else
         dispatch();
#endif
#ifdef DC_ARENA_COEXIST
         if(!dc_arena_dispatch(&rt))goto done;
#endif
#ifdef DC_LEVEL_PLAY  /* each frame held to its target blanks (level_draw.c, AI-assisted) */
         {void dc_level_pace(void);dc_level_pace();}
         {void dc_vmu_frame(dc_goal_runtime *);dc_vmu_frame(&rt);}
#endif
         if(rt.error==DC_GOAL_OK && word(&rt,dproc,STATUS)==suspended)++completed;
         else {dc_boot_display_error=rt.error|((uint32_t)dc_goal_sticky_error<<8);dc_boot_display_site=dc_goal_error_site;}
       }
       }
       dc_boot_display_frames=completed;
       dc_goal_code_cache_enabled=0;
#ifdef DC_LEVEL_PLAY
       CHECK(rt.error,DC_GOAL_OK,"play frames leave no runtime fault");
       snprintf(description,description_bytes,"PLAY: %lu frames, ended by the pad",(unsigned long)completed);
       goto done;
#endif
#ifdef DC_LEVEL_LOGIC
       dc_goal_clock_free();
       dbgio_enable();
#endif
       CHECK(completed,DISPLAY_FRAMES,"original display-loop runs and suspends each frame, headless");
       CHECK(rt.error,DC_GOAL_OK,"display-loop frames leave no runtime fault");
#ifdef DC_LEVEL_LOGIC
       CHECK(dc_level_check(&rt),1,"original level loading makes Geyser Rock active with its bsp attached");
       {extern volatile struct {uint32_t objects,bytes,initializers,forgotten,failed,error,site,last_current;} dc_level_code_evidence;
        CHECK(dc_level_code_evidence.failed,0,"no level code object fails to link or start");
        CHECK(dc_level_code_evidence.objects,3,"the level DGO's code objects are linked in the level heap");
        CHECK(dc_level_code_evidence.initializers,3,"every level code file runs its top-level startup");}
       CHECK(dc_res_native.checked>=1000u,1,"native res lookups were compared with the GOAL method");
       CHECK(dc_res_native.mismatches,0,"native res lookups match the GOAL method");
       CHECK(dc_res_native.by_name_checked>=32u,1,"remembered entity-by-name answers were compared with GOAL");
       CHECK(dc_res_native.by_name_mismatches,0,"remembered entity-by-name answers match GOAL");
       CHECK(dc_res_native.bones_skipped>=DISPLAY_FRAMES/2u,1,"the bone-matrix pass was skipped in the display frames");
       CHECK(dc_draw_bones_native[0]>dc_draw_bones_native[1],1,"draw-bones was skipped for merc models in the display frames");
       CHECK(dc_dapd_native[2]>0u && dc_dapd_native[3]==0u,1,"dma-add-process-drawable in C matched the original on its checked calls");
       {extern volatile uint32_t dc_m27_checked,dc_m27_mismatches;  /* collide_cache.cpp, SH-4 */
        CHECK(dc_m27_checked>=32u,1,"collide-cache method 27's C strip walk was compared with the translation");
        CHECK(dc_m27_mismatches,0,"collide-cache method 27's C strip walk matches the translation");}
       {extern volatile uint32_t dc_m26_checked,dc_m26_mismatches,dc_m29_checked,dc_m29_mismatches;
        CHECK(dc_m26_checked>=16u,1,"collide-cache method 26's C strip walk was compared with the translation");
        CHECK(dc_m26_mismatches,0,"collide-cache method 26's C strip walk matches the translation");
        CHECK(dc_m29_checked>=32u,1,"collide-cache method 29's C transform was compared with the translation");
        CHECK(dc_m29_mismatches,0,"collide-cache method 29's C transform matches the translation");}
       CHECK(dc_quat_native.checked[0]>=64u && dc_quat_native.checked[1]>=64u && dc_quat_native.checked[2]>=64u,1,
             "the C quaternion functions were compared with GOAL's");
       CHECK(dc_quat_native.mismatches[0]+dc_quat_native.mismatches[1]+dc_quat_native.mismatches[2],0,
             "the C quaternion functions match GOAL's");
       CHECK(dc_box_native.checked>=64u,1,"the C box test was compared with GOAL's");
       CHECK(dc_box_native.mismatches,0,"the C box test matches GOAL's");
       CHECK(dc_cspace_native.checked>=64u,1,"the C joint transform was compared with the translation");
       CHECK(dc_cspace_native.mismatches,0,"the C joint transform matches the translation");
       CHECK(dc_vorient_native[2],0,"the C vector-orient-by-quat! matches GOAL's");
       CHECK(!dc_orbiter_native.calls||dc_orbiter_native.checked>=64u,1,"the C sp-orbiter, once called, was compared with GOAL's (the suite's scene may have no orbiters)");
       CHECK(dc_orbiter_native.mismatches,0,"the C sp-orbiter matches GOAL's");
       CHECK(!dc_decomp_native.calls[0]||dc_decomp_native.checked[0]>=64u,1,"the C decomp-fixed, once called, was compared with GOAL's");
       CHECK(!dc_decomp_native.calls[1]||dc_decomp_native.checked[1]>=64u,1,"the C decomp-frame, once called, was compared with GOAL's");
       CHECK(dc_decomp_native.mismatches[0]+dc_decomp_native.mismatches[1],0,"the C decomp-fixed and decomp-frame match GOAL's");
       CHECK(dc_getp_native.mismatches,0,"the C sp-get-particle matches GOAL's");
       CHECK(dc_vlen_native.mismatches[0]+dc_vlen_native.mismatches[1],0,"the C vector-vector-distance and vector-length match GOAL's");
       CHECK(dc_vops_native.mismatches[0]+dc_vops_native.mismatches[1],0,"the C vector-cross! matches GOAL's");
       {extern volatile uint32_t dc_probe_node_native[3];  /* collide_probe.cpp, SH-4 */
        CHECK(dc_probe_node_native[2],0,"the C collide-probe-node matches the translation");}
       CHECK(dc_art_native.installed,1,"art-group's lookup-art runs in C");
       CHECK(dc_art_native.mismatches,0,"the C lookup-art matches GOAL's");
       CHECK(dc_mcopy_native.installed,1,"mem-copy! runs in C");
       CHECK(dc_mcopy_native.mismatches,0,"the C mem-copy! matches GOAL's");
       {extern volatile uint32_t dc_spblock_native[2];  /* res_native.c */
        CHECK(dc_spblock_native[1],1,"sp-process-block updates particles in place");}
       {extern volatile uint32_t dc_m32_native[3];  /* collide_cache.cpp, SH-4 */
        CHECK(!dc_m32_native[0]||dc_m32_native[1]>=64u,1,"the C collide-cache method 32, once called, was compared with the translation");
        CHECK(dc_m32_native[2],0,"the C collide-cache method 32 matches the translation");
       {extern volatile uint32_t dc_m32_fused[3];  /* collide_cache.cpp: the upload and unpack in one pass */
        CHECK(dc_m32_fused[2],0,"the fused fragment upload and unpack matches the two steps");}
       {extern volatile uint32_t dc_m27_fuse[3];  /* collide_cache.cpp: method 27's unpack and transform in one pass */
        CHECK(dc_m27_fuse[2],0,"method 27's fused unpack and transform matches the two steps");}
       {extern volatile uint32_t dc_m9_native[3];  /* collide_cache.cpp: collide-cache-prim method 9 */
        CHECK(dc_m9_native[2],0,"the C collide-cache-prim method 9 matches the translation");}
       {extern volatile uint32_t dc_m9_reject[3];  /* collide_cache.cpp: method 9's triangle box test */
        CHECK(dc_m9_reject[2],0,"method 9 rejects only triangles moving-sphere-triangle-intersect misses");}
       {extern volatile uint32_t dc_msti_native[3];  /* collide_func.cpp: moving-sphere-triangle-intersect */
        CHECK(dc_msti_native[2],0,"the C moving-sphere-triangle-intersect matches the translation");}
       {extern volatile uint32_t dc_m12_native[3];  /* collide_cache.cpp: collide-shape-prim-mesh method 12 */
        CHECK(dc_m12_native[2],0,"the C collide-shape-prim-mesh method 12 matches the translation");}
       {extern volatile uint32_t dc_cdp_native[3];  /* collide_func.cpp: collide-do-primitives */
        CHECK(dc_cdp_native[2],0,"the C collide-do-primitives matches the translation");}
       {extern volatile uint32_t dc_instance_whole[3];  /* instance_pass.c: geometries wholly inside the guard band */
        CHECK(dc_instance_whole[2],0,"every vertex of a wholly-inside instance geometry passes the guard-band test");}}
       {extern volatile uint32_t dc_sp2d_checked,dc_sp2d_mismatches;  /* sparticle.cpp, SH-4 */
        CHECK(dc_sp2d_checked>=16u,1,"the C particle block loop was compared with the translation");
        CHECK(dc_sp2d_mismatches,0,"the C particle block loop matches the translation");}
#endif
       /* Every swap-display's display-frame-start counts at least one frame. */
       CHECK(word(&rt,entry(&rt,"*display*"),REAL_INTEGRAL_FRAMES)-before>=DISPLAY_FRAMES,1,
             "*display* real-integral-frame-counter advances every frame");
       rt.error=DC_GOAL_OK;
     }}
#endif
    CHECK(dc_goal_unregister_thread_fiber(&rt,&fiber),1,"fiber unregistered");
    {uint32_t listener=entry(&rt,"*listener-process*"),lbytes=word(&rt,listener,HEAP_TOP)-(listener-4u);
     CHECK(dc_goal_note_process_span(&rt,listener,lbytes,NULL),1,"trusted C notes the original listener's exact extent");
     CHECK(dc_goal_bind_process_context(&rt,listener,lbytes),1,"original listener bound as the caller that kills it");}
    ((one_fn)(uintptr_t)dc_goal_get_method(&rt,process_type,DEACTIVATE))(proc);
    CHECK(rt.error,DC_GOAL_OK,"original deactivate completes");dc_goal_clear_process_context(&rt);
    CHECK(word(&rt,proc,STATUS),dc_goal_find(&rt,"dead"),"original deactivate kills the spawned process");
    CHECK(word(&rt,pool,CHILD),proc+SELF,"original deactivate returns the process to the 8k pool");
    dispatch();
#ifdef DC_ARENA_COEXIST
    if(!dc_arena_dispatch(&rt))goto done;
#endif
    CHECK(rt.error,DC_GOAL_OK,"dispatcher frame after the process died succeeds");
    CHECK(dc_goal_fiber_clear(&fiber),1,"dead process's fiber clears");
#ifdef DC_ARENA_JAK_PLAYER
    /* Keep the live ledgers and scope metadata through original target spawn.
     * Its original DRAM-stack main is explicitly imported by the Jak runner. */
    if(!dc_arena_finish(&rt) || !dc_arena_jak_finish(&rt))goto done;
#endif
    CHECK(dc_goal_pp_scope_detach(&scopes,&rt),1,"quiescent scope metadata detaches");
spawn_done:
    rt.error=DC_GOAL_OK;dc_goal_clear_process_context(&rt);
    CHECK(dc_goal_process_spans_detach(&rt),1,"ownership ledger detaches");
  }
#if defined(DC_KERNEL_DGO) && !defined(DC_ARENA_COEXIST)
  /* Damaged containers refuse before linking anything. */
  {
    /* The image buffer lives only for these tests (malloc, not 400 KB of bss). */
    enum {IMAGE_BYTES=400000};
    static dc_goal_dgo_result bad;unsigned char *image=malloc(IMAGE_BYTES);
    FILE *file=image?fopen("/rd/KERNEL.CGO","rb"):NULL;size_t n=file?fread(image,1,IMAGE_BYTES,file):0;uint32_t symbols=rt.symbol_count,used=rt.used;
    if(file){fclose(file);}
    CHECK(n>64+64+64 && n<IMAGE_BYTES,1,"KERNEL.CGO read back for damage tests");
    if(image){
    memcpy(image+0,"oZlB",4);file=fopen("/ram/bad.cgo","wb");if(file){fwrite(image,1,n,file);fclose(file);}
    file=fopen("/ram/bad.cgo","rb");
    CHECK(file && !dc_goal_load_dgo(&rt,file,sync_code,NULL,&bad) && bad.failed_object==UINT32_MAX,1,"compressed DGO header refuses");
    if(file){fclose(file);}rt.error=DC_GOAL_OK;
    image[0]=9;image[1]=image[2]=image[3]=0;image[64+64+100]^=0x5a;  /* inside the first DCSH object */
    file=fopen("/ram/bad.cgo","wb");if(file){fwrite(image,1,n,file);fclose(file);}
    file=fopen("/ram/bad.cgo","rb");
    CHECK(file && !dc_goal_load_dgo(&rt,file,sync_code,NULL,&bad) && bad.failed_object==0 && bad.completed==0,1,
          "corrupted first object refuses through its CRC");
    if(file){fclose(file);}rt.error=DC_GOAL_OK;unlink("/ram/bad.cgo");}
    free(image);
    CHECK(rt.symbol_count==symbols && rt.used==used,1,"refused DGOs link nothing");
  }
#endif
#if defined(DC_ARENA_COEXIST) && !defined(DC_ARENA_JAK_PLAYER)
  if(!dc_arena_finish(&rt))goto done;
#endif
#if defined(DC_ARENA_JAK) && !defined(DC_ARENA_JAK_PLAYER)
  /* Retain the completed digital-camera evidence before probing dependencies.
   * A missing original player dependency is terminal FAIL, never a free-camera
   * success relabeled as Jak. No existing ELF compiles this branch. */
  if(!dc_arena_jak_finish(&rt))goto done;
#endif
  snprintf(description,description_bytes,"BOOT GOAL=%lu arena=%lu/%lu startup=%lu symbols=%lu",
           (unsigned long)code_bytes,(unsigned long)rt.used,(unsigned long)capacity,
           (unsigned long)(rt.used-before),(unsigned long)rt.symbol_count);
#ifdef DC_ARENA_JAK_PLAYER
  dc_arena_jak_player_report(description,description_bytes);
#elif defined(DC_ARENA_LIVE)
  dc_arena_live_report(description,description_bytes,rt.used,capacity);
#elif defined(DC_ARENA_CAMERA)
  dc_arena_camera_report(description,description_bytes,rt.used,capacity);
#elif defined(DC_ARENA_GAME)
  dc_arena_game_report(description,description_bytes,rt.used,capacity);
#elif defined(DC_ARENA_FLY)
  dc_arena_fly_report(description,description_bytes,rt.used,capacity);
#endif
done:
  dc_goal_code_cache_enabled=0;  /* also on an early exit from the display frames */
#undef CHECK
#undef STEP
  return code_bytes;
}
