/* Original bounded process bump allocation (AI-assisted), ISC. */
#include "goal_process_heap.h"
#include "goal_module.h"
#include <limits.h>
#include <string.h>
enum { PROCESS_BYTES=112, DYNAMIC_OFFSET=108, LENGTH_OFFSET=68,
       BASE_OFFSET=76, TOP_OFFSET=80, CUR_OFFSET=84 };
static uint32_t fail(dc_goal_runtime *rt,enum dc_goal_error error) {
  if(rt) rt->error=error;
  return 0;
}
static uint32_t read_word(const unsigned char *p,unsigned offset) {
  return dc_goal_load_word(p+offset);
}
/* A heap that passed every check below, remembered (AI-assisted). validate
 * runs about 430 times a Sandover frame (each fiber step's two stack checks,
 * each process bind, the bridge's current-process checks) and was about 3%
 * of the frame with its lookups. While the lookup caches are on
 * (dc_goal_code_cache_enabled) a hit needs the same process and reservation,
 * no type defined since, and the words the full check derived its answer from
 * unchanged: the process type's value, the process's type tag and its length
 * and heap-base fields. The bump pointer and top, which allocation moves, are
 * checked on every call as below; a hit skips the type walk, the schemas and
 * the span lookups, which only those words decide. */
typedef struct {
  const dc_goal_runtime *rt;uint32_t generation,process,bytes,process_type,tag,length,base,end;
  const unsigned char *tag_at,*type_cell;unsigned char *fields;
} heap_memo_row;
static heap_memo_row heap_memo[128];  /* a frame visits about 100 processes */
static unsigned char *validate_full(const dc_goal_process_heap *heap,uint32_t *cur,uint32_t *top);
static unsigned char *validate(const dc_goal_process_heap *heap,uint32_t *cur,uint32_t *top) {
  dc_goal_runtime *rt;unsigned char *fields;heap_memo_row *m;
  if(!heap || !(rt=heap->runtime)) return NULL;
  m=&heap_memo[((heap->process>>4)^(heap->process>>11))&127u];
  if(dc_goal_code_cache_enabled && m->rt==rt && m->process==heap->process &&
     m->bytes==heap->allocation_bytes && m->generation==dc_goal_type_generation &&
     dc_goal_load_word(m->type_cell)==m->process_type && dc_goal_load_word(m->tag_at)==m->tag) {
    fields=m->fields;
    *cur=read_word(fields,CUR_OFFSET); *top=read_word(fields,TOP_OFFSET);
    if(read_word(fields,LENGTH_OFFSET)==m->length && read_word(fields,BASE_OFFSET)==m->base &&
       *cur>=m->base && *cur<=*top && *top<=m->end && !(*cur&15u)) return fields;
  }
  fields=validate_full(heap,cur,top);
  m->rt=NULL;
  if(fields && dc_goal_code_cache_enabled) {
    enum dc_goal_error prior=rt->error;
    const unsigned char *cell=dc_goal_resolve(rt,rt->s7+DC_FIX_SYM_PROCESS_TYPE,4),*tag_at=dc_goal_resolve(rt,heap->process-4u,4);
    rt->error=prior;
    if(cell && tag_at) {
      m->generation=dc_goal_type_generation;m->process=heap->process;m->bytes=heap->allocation_bytes;
      m->process_type=dc_goal_load_word(cell);m->tag=dc_goal_load_word(tag_at);
      m->length=read_word(fields,LENGTH_OFFSET);m->base=read_word(fields,BASE_OFFSET);
      m->end=heap->process-4u+heap->allocation_bytes;
      m->tag_at=tag_at;m->type_cell=cell;m->fields=fields;m->rt=rt;
    }
  }
  return fields;
}
static unsigned char *validate_full(const dc_goal_process_heap *heap,uint32_t *cur,uint32_t *top) {
  dc_goal_runtime *rt;
  unsigned char *fields;
  uint32_t process_type,type,base,end;
  dc_goal_type_fields *schema,*own;
  if(!heap || !(rt=heap->runtime)) return NULL;
  if(heap->process<4 || heap->allocation_bytes<PROCESS_BYTES ||
     heap->allocation_bytes>UINT32_MAX-(heap->process-4)) {
    (DC_GOAL_NOTE_SITE(3),fail(rt,DC_GOAL_BAD_ARGUMENT)); return NULL;
  }
  process_type=dc_goal_symbol_value(rt,rt->s7+DC_FIX_SYM_PROCESS_TYPE);
  /* The type checks below, remembered (AI-assisted): a process's tag that has
   * passed them against this process type passes them again while no type is
   * defined. They were about 2% of a Sandover frame (validate runs for each
   * heap open and allocation, about 260 a frame). */
  {static struct {const dc_goal_runtime *rt;uint32_t generation,process_type,tag;} memo[16];
   const unsigned char *tag_at=(heap->process&7u)==4u?dc_goal_resolve(rt,heap->process-4u,4):NULL;
   const uint32_t tag=tag_at?dc_goal_load_word(tag_at):0;
   const unsigned slot=(tag>>4)&15u;
   if(process_type && tag && memo[slot].rt==rt && memo[slot].generation==dc_goal_type_generation &&
      memo[slot].process_type==process_type && memo[slot].tag==tag) type=tag;
   else {
    if(!process_type || dc_goal_type_of(rt,process_type)!=rt->type_type ||
       !dc_goal_is_subtype(rt,type=dc_goal_type_of(rt,heap->process),process_type)) {
      fail(rt,DC_GOAL_BAD_TYPE); return NULL;
    }
    if(tag==type){memo[slot].rt=rt;memo[slot].generation=dc_goal_type_generation;
     memo[slot].process_type=process_type;memo[slot].tag=tag;}
   }}
  schema=dc_goal_resolve(rt,process_type,sizeof(*schema));
  if(!schema || schema->allocated_size!=PROCESS_BYTES) {
    fail(rt,DC_GOAL_BAD_TYPE); return NULL;
  }
  /* Original actors are process subtypes. activate starts their heap after
   * their own fields, at (-> stack) plus the type's heap-base. */
  own=type==process_type?schema:dc_goal_resolve(rt,type,sizeof(*own));
  if(!own || own->heap_base>heap->allocation_bytes-PROCESS_BYTES) {
    (DC_GOAL_NOTE_SITE(3),fail(rt,DC_GOAL_BAD_ARGUMENT)); return NULL;
  }
  if(!dc_goal_resolve(rt,heap->process-4,heap->allocation_bytes)) return NULL;
  fields=dc_goal_resolve(rt,heap->process,PROCESS_BYTES-4);
  if(!fields) return NULL;
  base=heap->process+DYNAMIC_OFFSET+own->heap_base; end=heap->process-4+heap->allocation_bytes;
  *cur=read_word(fields,CUR_OFFSET); *top=read_word(fields,TOP_OFFSET);
  if(read_word(fields,LENGTH_OFFSET)!=heap->allocation_bytes-PROCESS_BYTES ||
     read_word(fields,BASE_OFFSET)!=base || (base&15u) ||
     *cur<base || *cur>*top || *top>end || (*cur&15u)) {
    (DC_GOAL_NOTE_SITE(3),fail(rt,DC_GOAL_BAD_ARGUMENT)); return NULL;
  }
  return fields;
}
int dc_goal_process_heap_open(dc_goal_process_heap *heap,dc_goal_runtime *rt,
                               uint32_t process,uint32_t allocation_bytes) {
  dc_goal_process_heap candidate; uint32_t cur,top;
  if(!heap) { (DC_GOAL_NOTE_SITE(3),fail(rt,DC_GOAL_BAD_ARGUMENT)); return 0; }
  memset(heap,0,sizeof(*heap));
  if(!rt || !rt->memory) { (DC_GOAL_NOTE_SITE(3),fail(rt,DC_GOAL_BAD_ARGUMENT)); return 0; }
  candidate.runtime=rt; candidate.process=process; candidate.allocation_bytes=allocation_bytes;
  if(!validate(&candidate,&cur,&top)) return 0;
  *heap=candidate; rt->error=DC_GOAL_OK; return 1;
}
uint32_t dc_goal_process_alloc(dc_goal_process_heap *heap,uint32_t bytes) {
  uint32_t cur,top,aligned,next;
  unsigned char *fields,*destination;
  dc_goal_runtime *rt=heap?heap->runtime:NULL;
  if(!rt || !bytes || bytes>(uint32_t)INT32_MAX-15u) return (DC_GOAL_NOTE_SITE(3),fail(rt,DC_GOAL_BAD_ARGUMENT));
  fields=validate(heap,&cur,&top);
  if(!fields) return 0;
  aligned=(bytes+15u)&~15u;
  /* Preserve original strict comparison, including exact-fit rejection. */
  if(aligned>=top-cur) return fail(rt,DC_GOAL_OUT_OF_MEMORY);
  destination=dc_goal_resolve(rt,cur,aligned);
  if(!destination) return 0;
  next=cur+aligned;
  memset(destination,0,aligned);
  memcpy(fields+CUR_OFFSET,&next,4);
  rt->error=DC_GOAL_OK; return cur;
}
uint32_t dc_goal_process_new_basic(dc_goal_process_heap *heap,uint32_t type,uint32_t bytes) {
  dc_goal_runtime *rt=heap?heap->runtime:NULL;
  dc_goal_type_fields *fields;
  uint32_t allocation;
  if(!rt) return 0;
  if(!dc_goal_is_subtype(rt,type,rt->basic_type)) return (DC_GOAL_NOTE_SITE(3),fail(rt,DC_GOAL_BAD_ARGUMENT));
  fields=dc_goal_resolve(rt,type,sizeof(*fields));
  if(!fields) return 0;
  if(bytes<4 || bytes<fields->allocated_size) return (DC_GOAL_NOTE_SITE(3),fail(rt,DC_GOAL_BAD_ARGUMENT));
  allocation=dc_goal_process_alloc(heap,bytes);
  if(!allocation) return 0;
  memcpy(dc_goal_resolve(rt,allocation,4),&type,4);
  return allocation+4;
}
