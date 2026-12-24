/* Validated synchronous alternate-stack call (AI-assisted), ISC. */
#include "goal_stack_call.h"
#ifdef __DREAMCAST__
#include "goal_register_snapshot.h"
#include "goal_kos_stack.h"
extern uint64_t dc_goal_stack_call_raw(uint32_t,uint32_t,uint32_t);
#endif
static unsigned stack_call_active;
static int bad(dc_goal_runtime *rt) {if(rt)rt->error=DC_GOAL_BAD_ARGUMENT;return 0;}
static int overlap(uintptr_t a,size_t an,uintptr_t b,size_t bn) {
 return a<=b?b-a<an:a-b<bn;
}
int dc_goal_call_on_stack(dc_goal_runtime *rt,uint32_t entry,uint32_t stack_base,
                          uint32_t stack_bytes,uint64_t *out) {
 dc_goal_code_entry_info code;
 void *memory;
 uintptr_t result_address,stack_address;
 if(!rt || !out || stack_call_active || stack_bytes<4096u ||
    (stack_base&15u) || (stack_bytes&15u) || stack_bytes>UINT32_MAX-stack_base) return bad(rt);
#if defined(DC_LEAN_RUNTIME) && defined(__DREAMCAST__)
 /* The play build (AI-assisted): a function that passed every check below on
  * this stack passes them again while no code is registered or rolled back.
  * About 90 post hooks a frame call through here, the same few each time. */
 {static struct {const dc_goal_runtime *rt;uint32_t head,count,base,bytes,entry[64];} seen;
  uint32_t *slot=&seen.entry[(entry>>4)&63u];dc_goal_kos_stack os_stack;uint64_t value;
  if(seen.rt!=rt || seen.head!=rt->code_registry_head || seen.count!=rt->code_registry_count ||
     seen.base!=stack_base || seen.bytes!=stack_bytes) {
   unsigned i;for(i=0;i<64u;++i)seen.entry[i]=0;
   seen.rt=rt;seen.head=rt->code_registry_head;seen.count=rt->code_registry_count;
   seen.base=stack_base;seen.bytes=stack_bytes;
  }
  if(entry && *slot==entry) {
   if(!dc_goal_kos_stack_enter(&os_stack,stack_base,stack_bytes))return bad(rt);
   stack_call_active=1;rt->error=DC_GOAL_OK;
   value=dc_goal_stack_call_raw(entry,stack_base+stack_bytes,os_stack.root_sr);
   stack_call_active=0;
   if(!dc_goal_kos_stack_leave(&os_stack))return bad(rt);
   if(rt->error!=DC_GOAL_OK) return 0;
   *out=value;return 1;
  }
  if(!dc_goal_code_entry(rt,entry,&code)) return 0;
  if(dc_goal_resolve(rt,stack_base,stack_bytes) && !overlap(stack_base,stack_bytes,code.entry,code.bytes))*slot=entry;
 }
#endif
 if(!dc_goal_code_entry(rt,entry,&code)) return 0;
 memory=dc_goal_resolve(rt,stack_base,stack_bytes);
 if(!memory) return 0;
 if(overlap(stack_base,stack_bytes,code.entry,code.bytes)) return bad(rt);
 result_address=(uintptr_t)out;stack_address=(uintptr_t)memory;
#ifdef __DREAMCAST__
 result_address&=0x1fffffffu;stack_address&=0x1fffffffu;
#endif
 if(overlap(result_address,sizeof *out,stack_address,stack_bytes)) return bad(rt);
#ifdef __DREAMCAST__
 {
  struct dc_goal_native_regs caller;
  dc_goal_kos_stack os_stack;
  kthread_t *owner;
  uintptr_t owner_base;
  uint64_t value;
  if((rt->base&0xe0000000u) || !dc_goal_native_regs_snapshot(&caller)) return bad(rt);
  owner=(kthread_t *)(uintptr_t)dc_goal_kos_stack_owner();
  if(!owner)return bad(rt);
  owner_base=(uintptr_t)owner->stack&0x1fffffffu;
  if(owner->stack_size>0x20000000u-owner_base ||
     overlap(owner_base,owner->stack_size,stack_address,stack_bytes))return bad(rt);
  stack_call_active=1;rt->error=DC_GOAL_OK;
  if(!dc_goal_kos_stack_enter(&os_stack,stack_base,stack_bytes)){stack_call_active=0;return bad(rt);}
  value=dc_goal_stack_call_raw(entry,stack_base+stack_bytes,os_stack.root_sr);
  stack_call_active=0;
  if(!dc_goal_kos_stack_leave(&os_stack))return bad(rt);
  if(rt->error!=DC_GOAL_OK) return 0;
  *out=value;return 1;
 }
#else
 /* Host validates provenance/bounds but never executes SH4 bytes. */
 return bad(rt);
#endif
}
