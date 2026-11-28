/* Bounded Jak 1 native runtime foundation (AI-assisted), ISC license.
 * This is not a full kernel, process runtime, allocator or object linker.
 * On SH-4 references use the native cached P0 alias of the arena, requiring
 * MMU-off operation. Host tests can use an explicit 32-bit base for the layout.
 */
#ifndef DC_GOAL_RUNTIME_H
#define DC_GOAL_RUNTIME_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "goal_layout.h"
/* A fixed 4-, 8- or 16-byte copy between word-aligned addresses, in line: the
 * copies that read and write GOAL words. For SH-4 GCC makes even
 * __builtin_memcpy of four bytes a call into the C library when it cannot see
 * the alignment, and in a level frame those calls were a tenth of the
 * game-logic time. Anything else is the library's memcpy. */
#if defined(__GNUC__) && !defined(__cplusplus)
typedef uint32_t __attribute__((may_alias)) dc_goal_word_alias;
static inline __attribute__((always_inline)) void *dc_goal_copy(void *d,const void *s,size_t n) {
  if (__builtin_constant_p(n) && (n==4 || n==8 || n==16) && !(((uintptr_t)d|(uintptr_t)s)&3u)) {
    dc_goal_word_alias *o=d;const dc_goal_word_alias *i=s;
    o[0]=i[0];
    if (n>=8) o[1]=i[1];
    if (n==16) { o[2]=i[2];o[3]=i[3]; }
    return d;
  }
  return memcpy(d,s,n);
}
#define memcpy(...) dc_goal_copy(__VA_ARGS__)
#endif

enum dc_goal_error {
  DC_GOAL_OK=0,DC_GOAL_BAD_ARGUMENT,DC_GOAL_OUT_OF_MEMORY,DC_GOAL_BOUNDS,
  DC_GOAL_BAD_OBJECT,DC_GOAL_SYMBOL_TABLE_FULL,DC_GOAL_BAD_HASH,
  DC_GOAL_BAD_TYPE,DC_GOAL_METHOD_CAPACITY,DC_GOAL_BAD_MODULE,
  DC_GOAL_DIVIDE_BY_ZERO,DC_GOAL_INTEGER_OVERFLOW,DC_GOAL_BAD_FUNCTION,
  /* Original control transfer with no verified native continuation yet. */
  DC_GOAL_UNSUPPORTED_TRANSFER
};
typedef struct {
  unsigned char *memory;
  uint32_t base,capacity,used,table,s7,symbol_count;
  uint32_t object_type,structure_type,basic_type,type_type,symbol_type;
  uint32_t string_type,function_type,pair_type,binteger_type;
  uint32_t number_type,integer_type;
  /* Private plain-arena records of exact loader-installed code entries. */
  uint32_t code_registry_head,code_registry_count;
  enum dc_goal_error error;
  /* One temporary top-of-arena allocation (AI-assisted): a DGO object's
   * top-level startup, like GOAL's top-level segment, which the original
   * linker places at the top of the heap and frees after it runs. Bytes taken
   * from the top, and the startup's exact code entry while it is resident. */
  uint32_t temporary,temporary_entry,temporary_bytes,temporary_symbol;
  /* An optional second region outside the arena (AI-assisted), bump-allocated
   * and never freed: idle VRAM in the DGO boot, for bulk write-mostly objects. */
  unsigned char *extension_memory;
  uint32_t extension_base,extension_capacity,extension_used;
  /* A second outside region in main RAM (AI-assisted), registered after boot
   * from KOS heap the loader freed, bump-allocated and never freed: complete
   * retail art objects that do not fit the arena. Cached main RAM, so ordinary
   * byte access and native code reads work. */
  unsigned char *resident_memory;
  uint32_t resident_base,resident_capacity,resident_used;
  /* While divert_end is nonzero, dc_goal_alloc_code takes [divert_at,
   * divert_end) instead of the arena's top (AI-assisted): a span of already
   * allocated arena memory, a level heap, so a level's code is linked inside
   * the heap of its level and goes when the heap is reused (level_dgo_rpc.c). */
  uint32_t divert_at,divert_end;
  /* The level heaps' span (AI-assisted). Registry records outside it are in
   * allocation order, newest first, and the chain walk checks that; a record
   * inside it (a level's code, loaded and forgotten as levels change) may sit
   * anywhere in the chain relative to the others and is exempt. */
  uint32_t code_span_first,code_span_end;
  /* While scratch_end is nonzero, the loader's temporary buffers (a module's
   * file image, decoded tables and symbol-table snapshot) are taken from
   * [scratch_at, scratch_end) of the arena instead of the C heap: a level
   * loader points it at the free top of the level heap (level_dgo_rpc.c). */
  uint32_t scratch_at,scratch_end;
} dc_goal_runtime;

int dc_goal_init(dc_goal_runtime *rt,void *memory,uint32_t capacity,uint32_t virtual_base);
#ifdef __DREAMCAST__
int dc_goal_init_native(dc_goal_runtime *rt,void *memory,uint32_t capacity);
#endif
/* The checked address of [address, address+size) in the arena, its temporary
 * region, the extension or the resident region; NULL and DC_GOAL_BOUNDS
 * otherwise. The arena's allocated part is tested in line: a level frame
 * resolves about 70,000 addresses, nearly all of them there. */
void *dc_goal_resolve_other(dc_goal_runtime *rt,uint32_t address,uint32_t size);
/* Counts type definitions (dc_goal_define_type, dc_goal_new_type): a result
 * derived from the type tree is valid while it is unchanged (AI-assisted). */
extern uint32_t dc_goal_type_generation;
/* dc_goal_find and dc_goal_intern for a name that is a string literal: its text
 * cannot change, so a remembered slot is checked only by the slot's name
 * string object, without comparing the text (AI-assisted). */
uint32_t dc_goal_find_literal(dc_goal_runtime *rt,const char *literal);
uint32_t dc_goal_intern_literal(dc_goal_runtime *rt,const char *literal);
/* A 32-bit word at p, as memcpy(&v,p,4) reads it: one load when p is
 * word-aligned (GOAL's words nearly always are), a byte copy otherwise. KOS
 * builds with -fno-builtin, where memcpy is a library call (AI-assisted). */
typedef uint32_t __attribute__((may_alias)) dc_goal_word_view;
static inline uint32_t dc_goal_load_word(const void *p) {
  uint32_t v;
  if (!((uintptr_t)p&3u)) return *(const dc_goal_word_view *)p;
  __builtin_memcpy(&v,p,4); return v;
}
static inline void dc_goal_store_word(void *p,uint32_t v) {
  if (!((uintptr_t)p&3u)) { *(dc_goal_word_view *)p=v; return; }
  __builtin_memcpy(p,&v,4);
}
static inline void *dc_goal_resolve(dc_goal_runtime *rt,uint32_t address,uint32_t size) {
  if (rt && rt->memory && rt->temporary<=rt->capacity && rt->used<=rt->capacity-rt->temporary &&
      address>=rt->base) {
    uint32_t offset=address-rt->base;
    if (offset<=rt->used && size<=rt->used-offset) return rt->memory+offset;
  }
  return dc_goal_resolve_other(rt,address,size);
}
uint32_t dc_goal_alloc(dc_goal_runtime *rt,uint32_t bytes);
uint32_t dc_goal_alloc_code(dc_goal_runtime *rt,uint32_t bytes);
/* A temporary buffer: from the scratch region when one is set, else malloc. */
void *dc_goal_scratch(dc_goal_runtime *rt,uint32_t bytes,int zero);
void dc_goal_scratch_free(dc_goal_runtime *rt,void *p);
/* Zeroed 16-byte-aligned memory below the arena's top, released all at once by
 * dc_goal_release_temporary. Ordinary allocations stop below it. */
uint32_t dc_goal_alloc_temporary(dc_goal_runtime *rt,uint32_t bytes);
/* Frees the temporary region; a resident startup's symbol becomes #f. */
void dc_goal_release_temporary(dc_goal_runtime *rt);
/* Registers the extension region once: 16-byte aligned memory addressed from
 * base, outside the arena. Its allocations are zeroed with 32-bit stores only
 * (VRAM ignores 8-bit writes) and dc_goal_resolve accepts them. */
int dc_goal_register_extension(dc_goal_runtime *rt,void *memory,uint32_t base,uint32_t capacity);
uint32_t dc_goal_alloc_extension(dc_goal_runtime *rt,uint32_t bytes);
/* Registers the resident main-RAM region once, outside the arena and the
 * extension; dc_goal_resolve accepts its allocations, which are zeroed. */
int dc_goal_register_resident(dc_goal_runtime *rt,void *memory,uint32_t base,uint32_t capacity);
uint32_t dc_goal_alloc_resident(dc_goal_runtime *rt,uint32_t bytes);
/* Size of the most recent arena request that did not fit (diagnostics only). */
extern uint32_t dc_goal_last_failed_alloc;
/* First failure of a GOAL-called type bridge (type new, method-set!) since the
 * loader last cleared it. Every runtime call resets rt->error, so without this a
 * failed deftype inside a startup would be hidden by the next call. */
extern enum dc_goal_error dc_goal_sticky_error;
/* Diagnostics only (AI-assisted): (file code << 16) | line of the first
 * BAD_ARGUMENT refusal since the DGO loader cleared it, so a Flycast dump names
 * the refusing check. File codes: 1 bridge, 2 runtime, 3 process heap,
 * 4 thread resize, 5 process spans. */
extern uint32_t dc_goal_error_site;
#define DC_GOAL_NOTE_SITE(code) (dc_goal_error_site?0u:(dc_goal_error_site=((uint32_t)(code)<<16)|(uint32_t)__LINE__))
uint32_t dc_goal_hash(const char *name);
uint32_t dc_goal_find(dc_goal_runtime *rt,const char *name);
uint32_t dc_goal_intern(dc_goal_runtime *rt,const char *name);
int dc_goal_bind_fixed(dc_goal_runtime *rt,uint32_t offset,const char *name,uint32_t value);
uint32_t dc_goal_symbol_value(dc_goal_runtime *rt,uint32_t symbol);
int dc_goal_set_symbol(dc_goal_runtime *rt,uint32_t symbol,uint32_t value);
const char *dc_goal_symbol_name(dc_goal_runtime *rt,uint32_t symbol);
uint32_t dc_goal_string(dc_goal_runtime *rt,const char *text);
uint32_t dc_goal_new_basic(dc_goal_runtime *rt,uint32_t type,uint32_t bytes);
uint32_t dc_goal_new_pair(dc_goal_runtime *rt,uint32_t car,uint32_t cdr);
uint32_t dc_goal_type_of(dc_goal_runtime *rt,uint32_t value);
uint32_t dc_goal_define_type(dc_goal_runtime *rt,const char *name,uint32_t parent,
                             uint16_t bytes,uint16_t heap_base,uint16_t methods);
int dc_goal_set_method(dc_goal_runtime *rt,uint32_t type,uint16_t index,uint32_t function);
uint32_t dc_goal_get_method(dc_goal_runtime *rt,uint32_t type,uint16_t index);
int dc_goal_is_subtype(dc_goal_runtime *rt,uint32_t type,uint32_t ancestor);
/* Original deftype flags: size/heap-base/method-count in successive 16-bit fields.
 * Existing method capacity may not grow; parent reads stay within its table. */
uint32_t dc_goal_new_type(dc_goal_runtime *rt,uint32_t symbol,uint32_t parent,uint64_t flags);
/* Original forward type interning: 0 defaults to 12 slots, 1 to 44. Existing
 * types retain identity/capacity. New forward types have no invented parent. */
uint32_t dc_goal_intern_type(dc_goal_runtime *rt,const char *name,uint16_t methods);
/* Original method-set! sentinels 0=no-op, 1=clear, 2=inherit. Optional child
 * propagation updates descendants still containing the old method value. */
uint32_t dc_goal_method_set(dc_goal_runtime *rt,uint32_t type,uint32_t index,
                            uint32_t method,int propagate);
#endif
