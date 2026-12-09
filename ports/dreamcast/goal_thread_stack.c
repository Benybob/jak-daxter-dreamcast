/* Bounded CPU-thread stack image (AI-assisted), ISC.
 * Backup stores the exact bytes [sp, stack-top) at the thread payload.
 * Restore writes those bytes back and leaves the thread object untouched.
 * An invalidated view stays invalid until open; clear only zeroes the view.
 */
#include "goal_thread_stack.h"
#include <limits.h>
#include <string.h>
enum {
  THREAD_RAW_BYTES=128, THREAD_BACKUP_OFF=124, THREAD_METHODS=12,
  OFF_PROCESS=4, OFF_STACK_TOP=28, OFF_BACKUP_BYTES=32,
  OFF_TOP_THREAD=44, OFF_HEAP_BASE=76, OFF_HEAP_TOP=80, OFF_HEAP_CUR=84
};
typedef char dc_goal_thread_raw_check[(THREAD_BACKUP_OFF+4)==THREAD_RAW_BYTES?1:-1];
static int fail_view(dc_goal_thread_stack *view,enum dc_goal_error err) {
  dc_goal_runtime *rt=view?view->heap.runtime:NULL;
  if(view) memset(view,0,sizeof *view);
  if(rt) rt->error=err;
  return 0;
}
__attribute__((unused)) static int read_u32(dc_goal_runtime *rt,uint32_t addr,uint32_t *out) {
  unsigned char *p;
  if(addr>UINT32_MAX-3u) { rt->error=DC_GOAL_BAD_ARGUMENT; return 0; }
  p=dc_goal_resolve(rt,addr,4);
  if(!p) return 0;
  memcpy(out,p,4);
  return 1;
}
static int add_ok(uint32_t base,uint32_t off,uint32_t *sum) {
  if(off>UINT32_MAX-base) return 0;
  *sum=base+off;
  return 1;
}
static int ranges_overlap(uint32_t a,uint32_t an,uint32_t b,uint32_t bn) {
  uint32_t a_end,b_end;
  if(!an || !bn) return 0;
  if(!add_ok(a,an,&a_end) || !add_ok(b,bn,&b_end)) return 1;
  return a<b_end && b<a_end;
}
/* Re-check the process reservation, cpu-thread schema, owner links, backup
 * capacity, and the execution span. Reads only. *backup_out receives the
 * uint32 at basic+32, the pinned backup capacity (original stack-size). */
static int inspect(dc_goal_runtime *rt,uint32_t process,uint32_t reservation,
                   uint32_t thread,uint32_t stack_base,uint32_t stack_bytes,
                   uint32_t *backup_out) {
  dc_goal_process_heap fresh;
  dc_goal_type_fields schema;
  unsigned char *schema_bytes;
  uint32_t installed,thread_type,symbol,tag,owner,top_thread,stack_top,backup,base,cur,top;
  uint32_t raw,extent,need,at,res;
  if(!rt) return 0;
  if(!dc_goal_process_heap_open(&fresh,rt,process,reservation)) return 0;
  if(rt->s7>UINT32_MAX-(uint32_t)DC_FIX_SYM_THREAD_TYPE) {
    rt->error=DC_GOAL_BAD_ARGUMENT; return 0;
  }
  thread_type=dc_goal_symbol_value(rt,rt->s7+(uint32_t)DC_FIX_SYM_THREAD_TYPE);
  symbol=dc_goal_find_literal(rt,"cpu-thread");
  installed=symbol?dc_goal_symbol_value(rt,symbol):0;
  /* The two type checks, remembered (AI-assisted): a pair that has passed
   * passes again while no type is defined (dc_goal_type_generation). The
   * schema and the thread's own type are still checked on every call. */
  {static struct {const dc_goal_runtime *rt;uint32_t generation,thread_type,installed;} memo;
   if(!(thread_type && installed && memo.rt==rt && memo.generation==dc_goal_type_generation &&
        memo.thread_type==thread_type && memo.installed==installed)) {
    if(!thread_type || dc_goal_type_of(rt,thread_type)!=rt->type_type ||
       !installed || dc_goal_type_of(rt,installed)!=rt->type_type) {
      rt->error=DC_GOAL_BAD_TYPE; return 0;
    }
    memo.rt=rt;memo.generation=dc_goal_type_generation;memo.thread_type=thread_type;memo.installed=installed;
   }}
  schema_bytes=dc_goal_resolve(rt,installed,sizeof schema);
  if(!schema_bytes) return 0;
  memcpy(&schema,schema_bytes,sizeof schema);
  if(schema.allocated_size!=THREAD_RAW_BYTES || schema.num_methods!=THREAD_METHODS ||
     schema.parent!=thread_type) {
    rt->error=DC_GOAL_BAD_TYPE; return 0;
  }
  if(thread<4u || !add_ok(thread-4u,THREAD_RAW_BYTES,&need)) {
    rt->error=DC_GOAL_BAD_ARGUMENT; return 0;
  }
  raw=thread-4u;
  /* The thread's raw object and the process's fields up to the heap's bump
   * pointer, each resolved once and read in place (AI-assisted): seven
   * resolved word reads were about a tenth of a small process's step. The
   * raw object is the span the check below already requires. */
  {const unsigned char *t,*p;
   if(process>UINT32_MAX-(OFF_HEAP_CUR+4u)) { rt->error=DC_GOAL_BAD_ARGUMENT; return 0; }
   if(!(t=dc_goal_resolve(rt,raw,THREAD_RAW_BYTES)) || !(p=dc_goal_resolve(rt,process,OFF_HEAP_CUR+4u))) {
     if(rt->error==DC_GOAL_OK) rt->error=DC_GOAL_BAD_ARGUMENT;
     return 0;
   }
   memcpy(&tag,t,4);
   if(tag!=installed || dc_goal_type_of(rt,thread)!=installed) {
     rt->error=DC_GOAL_BAD_TYPE; return 0;
   }
   memcpy(&owner,t+4u+OFF_PROCESS,4); memcpy(&stack_top,t+4u+OFF_STACK_TOP,4); memcpy(&backup,t+4u+OFF_BACKUP_BYTES,4);
   memcpy(&top_thread,p+OFF_TOP_THREAD,4); memcpy(&base,p+OFF_HEAP_BASE,4);
   memcpy(&top,p+OFF_HEAP_TOP,4); memcpy(&cur,p+OFF_HEAP_CUR,4);}
  if(owner!=process || top_thread!=thread) {
    rt->error=DC_GOAL_BAD_ARGUMENT; return 0;
  }
  if(!stack_bytes || !add_ok(stack_base,stack_bytes,&at) || stack_top!=at) {
    rt->error=DC_GOAL_BAD_ARGUMENT; return 0;
  }
  if(!add_ok(THREAD_RAW_BYTES,backup,&extent) || !add_ok(raw,extent,&need)) {
    rt->error=DC_GOAL_BAD_ARGUMENT; return 0;
  }
  if(raw<base || cur>top || need>cur) { rt->error=DC_GOAL_BAD_ARGUMENT; return 0; }
  if(process<4u || !add_ok(process-4u,reservation,&res)) {
    rt->error=DC_GOAL_BAD_ARGUMENT; return 0;
  }
  if(ranges_overlap(stack_base,stack_bytes,process-4u,reservation)) {
    rt->error=DC_GOAL_BAD_ARGUMENT; return 0;
  }
  if(stack_bytes && !dc_goal_resolve(rt,stack_base,stack_bytes)) return 0;
  if(!dc_goal_resolve(rt,raw,THREAD_RAW_BYTES)) return 0;
  *backup_out=backup;
  return 1;
}
#if defined(__SH4__) || defined(__SH4_SINGLE__) || defined(__SH4_SINGLE_ONLY__)
/* 64 bytes a pass as eight pair moves (AI-assisted): with FPSCR.SZ set
 * (fschg) fmov.d moves 8 bytes, where newlib's aligned loop moves 4 in four
 * instructions, a dynarec block a word. KOS's sq_fast_cpy does the same for
 * the store queues. Both addresses 8-byte aligned; SZ restored before return
 * (KOS saves FPSCR across interrupts and thread switches). */
volatile uint32_t dc_stack_copy_fast[2];  /* bytes by pair moves, bytes by memcpy (--dump dc_stack_copy_fast 8) */
static void copy64(void *dst,const void *src,uint32_t blocks) {
  void *d=dst;
  __asm__ __volatile__(
    "fschg\n"
    "1:\n\t"
    "fmov.d @%1+,dr0\n\tfmov.d @%1+,dr2\n\tfmov.d @%1+,dr4\n\tfmov.d @%1+,dr6\n\t"
    "fmov.d @%1+,dr8\n\tfmov.d @%1+,dr10\n\tfmov.d @%1+,dr12\n\tfmov.d @%1+,dr14\n\t"
    "add #64,%0\n\t"
    "fmov.d dr14,@-%0\n\tfmov.d dr12,@-%0\n\tfmov.d dr10,@-%0\n\tfmov.d dr8,@-%0\n\t"
    "fmov.d dr6,@-%0\n\tfmov.d dr4,@-%0\n\tfmov.d dr2,@-%0\n\tfmov.d dr0,@-%0\n\t"
    "dt %2\n\t"
    "bf.s 1b\n\t"
    "add #64,%0\n\t"  /* the delay slot: the next block's start */
    "fschg\n"
    : "+r"(d),"+r"(src),"+r"(blocks)
    :
    : "fr0","fr1","fr2","fr3","fr4","fr5","fr6","fr7","fr8","fr9","fr10","fr11","fr12","fr13","fr14","fr15","t","memory");
}
#endif
static int copy_exact(dc_goal_runtime *rt,uint32_t dst,uint32_t src,uint32_t n) {
  unsigned char *from,*to;
  uint32_t end;
  if(!add_ok(dst,n,&end) || !add_ok(src,n,&end)) {
    rt->error=DC_GOAL_BAD_ARGUMENT; return 0;
  }
  from=dc_goal_resolve(rt,src,n);
  if(!from) return 0;
  to=dc_goal_resolve(rt,dst,n);
  if(!to) return 0;
#if defined(__SH4__) || defined(__SH4_SINGLE__) || defined(__SH4_SINGLE_ONLY__)
  if(n>=68u && !(((uintptr_t)to|(uintptr_t)from)&3u) &&
     ((uintptr_t)to+n<=(uintptr_t)from || (uintptr_t)from+n<=(uintptr_t)to)) {
    if(!(((uintptr_t)to^(uintptr_t)from)&7u)) {
      /* the same offset in 8: one word brings both to 8 */
      if((uintptr_t)to&4u){*(uint32_t *)(void *)to=*(const uint32_t *)(const void *)from;to+=4;from+=4;n-=4;}
      {const uint32_t whole=n&~63u;
       copy64(to,from,whole>>6);
       to+=whole;from+=whole;n-=whole;dc_stack_copy_fast[0]+=whole;}
    } else {
      /* words, eight a pass: newlib's loop is one word a pass */
      uint32_t *d=(uint32_t *)(void *)to;const uint32_t *f=(const uint32_t *)(const void *)from;
      const uint32_t whole=n&~31u;uint32_t k;
      for(k=0;k<whole;k+=32u,d+=8,f+=8){
        const uint32_t a=f[0],b=f[1],c=f[2],e=f[3],g=f[4],h=f[5],i=f[6],j=f[7];
        d[0]=a;d[1]=b;d[2]=c;d[3]=e;d[4]=g;d[5]=h;d[6]=i;d[7]=j;}
      to+=whole;from+=whole;n-=whole;dc_stack_copy_fast[0]+=whole;
    }
  }
  dc_stack_copy_fast[1]+=n;
#endif
  if(n) memcpy(to,from,n);
  return 1;
}
int dc_goal_thread_stack_open(dc_goal_thread_stack *view,dc_goal_runtime *rt,
                              uint32_t process,uint32_t reservation_bytes,
                              uint32_t thread,uint32_t stack_base,
                              uint32_t stack_bytes) {
  uint32_t backup=0;
  if(!view) { if(rt) rt->error=DC_GOAL_BAD_ARGUMENT; return 0; }
  memset(view,0,sizeof *view);
  if(!dc_goal_process_heap_open(&view->heap,rt,process,reservation_bytes)) return 0;
  if(!inspect(rt,process,reservation_bytes,thread,stack_base,stack_bytes,&backup))
    return fail_view(view,rt->error);
  view->thread=thread;
  view->stack_base=stack_base;
  view->stack_bytes=stack_bytes;
  view->backup_bytes=backup;
  view->image_sp=0;
  view->image_bytes=0;
  view->valid=1;
  view->saved=0;
  rt->error=DC_GOAL_OK;
  return 1;
}
int dc_goal_thread_stack_backup(dc_goal_thread_stack *view,uint32_t sp) {
  dc_goal_runtime *rt;
  uint32_t backup=0,top,used,payload;
  if(!view) return 0;
  rt=view->heap.runtime;
  if(view->valid!=1 || view->saved!=0 || !rt)
    return fail_view(view,DC_GOAL_BAD_ARGUMENT);
#ifdef DC_LEAN_RUNTIME
  /* The play build trusts the view it opened (AI-assisted): the process,
   * thread and schema checks ran at open, and the game, as on PS2, does not
   * move a thread under a suspended process. The image bounds stay checked. */
  backup=view->backup_bytes;
#else
  if(!inspect(rt,view->heap.process,view->heap.allocation_bytes,view->thread,
              view->stack_base,view->stack_bytes,&backup))
    return fail_view(view,rt->error);
#endif
  if(backup!=view->backup_bytes) return fail_view(view,DC_GOAL_BAD_ARGUMENT);
  if(!add_ok(view->stack_base,view->stack_bytes,&top) || sp<view->stack_base || sp>top)
    return fail_view(view,DC_GOAL_BAD_ARGUMENT);
  used=top-sp;
  if(used>view->backup_bytes) return fail_view(view,DC_GOAL_OUT_OF_MEMORY);
  if(!add_ok(view->thread,THREAD_BACKUP_OFF,&payload))
    return fail_view(view,DC_GOAL_BAD_ARGUMENT);
  if(!copy_exact(rt,payload,sp,used)) return fail_view(view,rt->error);
  view->image_sp=sp;
  view->image_bytes=used;
  view->saved=1;
  rt->error=DC_GOAL_OK;
  return 1;
}
int dc_goal_thread_stack_restore(dc_goal_thread_stack *view) {
  dc_goal_runtime *rt;
  uint32_t backup=0,top,payload;
  if(!view) return 0;
  rt=view->heap.runtime;
  if(view->valid!=1 || view->saved!=1 || !rt)
    return fail_view(view,DC_GOAL_BAD_ARGUMENT);
#ifdef DC_LEAN_RUNTIME
  backup=view->backup_bytes;  /* as in backup above */
#else
  if(!inspect(rt,view->heap.process,view->heap.allocation_bytes,view->thread,
              view->stack_base,view->stack_bytes,&backup))
    return fail_view(view,rt->error);
#endif
  if(backup!=view->backup_bytes) return fail_view(view,DC_GOAL_BAD_ARGUMENT);
  if(!add_ok(view->stack_base,view->stack_bytes,&top) ||
     view->image_sp<view->stack_base || view->image_sp>top ||
     top-view->image_sp!=view->image_bytes ||
     view->image_bytes>view->backup_bytes)
    return fail_view(view,DC_GOAL_BAD_ARGUMENT);
  if(!add_ok(view->thread,THREAD_BACKUP_OFF,&payload))
    return fail_view(view,DC_GOAL_BAD_ARGUMENT);
  if(!copy_exact(rt,view->image_sp,payload,view->image_bytes))
    return fail_view(view,rt->error);
  view->saved=0;
  rt->error=DC_GOAL_OK;
  return 1;
}
void dc_goal_thread_stack_clear(dc_goal_thread_stack *view) {
  if(view) memset(view,0,sizeof *view);
}
