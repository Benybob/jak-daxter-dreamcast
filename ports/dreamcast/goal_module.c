/* Box native code as GOAL function objects and bind runtime cells (AI-assisted).
 * Snapshot rollback costs 256 KiB temporarily; resident code lives in the arena.
 * Native scalar initializers run explicitly after linking code/private data.
 * Retail V4 data uses goal_object_load.c; MIPS code/process linking remains open.
 */
#include "goal_module.h"
#include <stdlib.h>
#include <string.h>

enum import_kind { IMPORT_CELL,IMPORT_POINTER,IMPORT_FUNCTION,IMPORT_TYPE,IMPORT_DATA,IMPORT_DEFTYPE };
typedef struct { uint32_t entry,bytes,symbol,next; } code_record;
typedef char code_record_size[sizeof(code_record)==16?1:-1];
static int code_error(dc_goal_runtime *rt,enum dc_goal_error error) {
  if(rt) rt->error=error;
  return 0;
}
/* Lookups without a diagnostic remember where a chain walk found an entry,
 * keyed by the registry's head and count (a registration or a rollback changes
 * one of them). A hit re-reads and re-checks that one record, the function's
 * type and its symbol's value instead of walking every record: the level ELF
 * looks up hundreds of entries a frame in a chain of thousands. Off unless a
 * runner turns it on (dc_goal_code_cache_enabled): the registry tests expect
 * any corrupt record anywhere in the chain to fail every lookup closed. */
/* dc_goal_code_cache_enabled is defined in goal_runtime.c (its find cache) */
/* 256 sets of two ways, the most recent first. A miss walks the whole chain
 * (15 ms in the level ELF), and which entries share a set depends on where the
 * arena lies, which moves with the ELF's size: with one way a set, two fiber
 * entries that alternate could evict each other every frame in one build and
 * not in the next. */
enum {CODE_SETS=256};
typedef struct {const dc_goal_runtime *rt;uint32_t head,count,at;code_record record;} code_cache_entry;
static code_cache_entry code_cache[CODE_SETS][2];
/* function entries are 16-byte aligned: a multiplicative hash of bit 4 up */
static unsigned code_cache_set(uint32_t entry){return ((entry>>4)*2654435761u)>>24;}
static int code_cache_hit(dc_goal_runtime *rt,uint32_t entry,dc_goal_code_entry_info *out) {
  code_cache_entry *set=code_cache[code_cache_set(entry)],*e=NULL;const code_record *c;const void *p;unsigned way;
  for(way=0;way<2;++way){e=&set[way];
    if(e->rt==rt && e->head==rt->code_registry_head && e->count==rt->code_registry_count && e->record.entry==entry)break;}
  if(way==2)return 0;
  c=&e->record;
  if(!(p=dc_goal_resolve(rt,e->at,sizeof *c)) || memcmp(p,c,sizeof *c) ||
     !dc_goal_resolve(rt,c->entry-4u,c->bytes+4u) || dc_goal_type_of(rt,c->symbol)!=rt->symbol_type ||
     dc_goal_type_of(rt,entry)!=rt->function_type || dc_goal_symbol_value(rt,c->symbol)!=entry){
    e->rt=NULL;rt->error=DC_GOAL_OK;return 0;}
  out->entry=c->entry;out->bytes=c->bytes;out->symbol=c->symbol;
  if(way){code_cache_entry t=set[0];set[0]=set[1];set[1]=t;}
  rt->error=DC_GOAL_OK;return 1;
}
static void code_cache_store(dc_goal_runtime *rt,uint32_t entry,uint32_t at,const code_record *record) {
  code_cache_entry *set=code_cache[code_cache_set(entry)];
  if(set[0].rt!=rt || set[0].record.entry!=entry)set[1]=set[0];
  set[0].rt=rt;set[0].head=rt->code_registry_head;set[0].count=rt->code_registry_count;
  set[0].at=at;set[0].record=*record;
}
/* An index of the whole chain, built by the first walk made while the caches
 * are on: the address of every record, hashed by its entry. A lookup then
 * probes it, re-reads the one record it finds and makes the checks a walk makes
 * of that record, so an entry seen for the first time (each new process's code)
 * costs a probe, not a 15 ms walk. A registration or rollback changes the head
 * or the count and the next walk rebuilds it. Without memory for it (four bytes
 * a slot, at most two thirds full) lookups use the two-way cache above. */
static struct {const dc_goal_runtime *rt;uint32_t head,count,slots,*at;int complete;} code_index;
static uint32_t index_slot(uint32_t entry){return (((entry>>4)*2654435761u)>>8)&(code_index.slots-1u);}
static int index_current(const dc_goal_runtime *rt) {
  return code_index.complete && code_index.rt==rt && code_index.head==rt->code_registry_head &&
         code_index.count==rt->code_registry_count;
}
static int index_begin(const dc_goal_runtime *rt) {
  uint32_t need=1024u;
  code_index.complete=0;
  if(rt->code_registry_count>(1u<<20))return 0;
  while(need<rt->code_registry_count+rt->code_registry_count/2u)need<<=1;
  if(need!=code_index.slots || !code_index.at) {
    free(code_index.at);code_index.at=malloc((size_t)need*sizeof *code_index.at);
    code_index.slots=code_index.at?need:0;
  }
  if(!code_index.at)return 0;
  memset(code_index.at,0,(size_t)need*sizeof *code_index.at);
  return 1;
}
static void index_add(uint32_t entry,uint32_t at) {
  uint32_t i=index_slot(entry);
  while(code_index.at[i])i=(i+1u)&(code_index.slots-1u);
  code_index.at[i]=at;
}
static int index_hit(dc_goal_runtime *rt,uint32_t entry,dc_goal_code_entry_info *out) {
  uint32_t i,n;code_record record;const void *p;
  if(!index_current(rt))return 0;
  for(i=index_slot(entry),n=0;;i=(i+1u)&(code_index.slots-1u),++n) {
    uint32_t at=code_index.at[i];
    if(!at || n>=code_index.slots){rt->error=DC_GOAL_OK;return 0;}
    if(!(p=dc_goal_resolve(rt,at,sizeof record))){code_index.complete=0;rt->error=DC_GOAL_OK;return 0;}
    memcpy(&record,p,sizeof record);
    if(record.entry==entry)break;
  }
  if(record.bytes<2u || (record.bytes&1u) || record.bytes>UINT32_MAX-4u ||
     !dc_goal_resolve(rt,record.entry-4u,record.bytes+4u) || dc_goal_type_of(rt,record.symbol)!=rt->symbol_type ||
     dc_goal_type_of(rt,entry)!=rt->function_type || dc_goal_symbol_value(rt,record.symbol)!=entry){
    rt->error=DC_GOAL_OK;return 0;}  /* the walk decides and reports */
  out->entry=record.entry;out->bytes=record.bytes;out->symbol=record.symbol;
  rt->error=DC_GOAL_OK;return 1;
}
volatile uint32_t dc_goal_code_walks;  /* whole-chain walks, for a runner's timing report */
int dc_goal_code_entry_diagnose(dc_goal_runtime *rt,uint32_t entry,dc_goal_code_entry_info *out,
                                dc_goal_code_diagnostic *diagnostic) {
  uint32_t at,i,previous_entry=UINT32_MAX,found_at=0;
  code_record found={0,0,0,0};
  int indexing=0;
  /* The walk overwrites this; a match must be restored after the chain tail. */
  dc_goal_code_diagnostic matched={0};
  int matched_saved=0;
#define REFUSE(error,why) do {if(diagnostic)diagnostic->reason=(why);return code_error(rt,(error));}while(0)
  if(diagnostic) {
    memset(diagnostic,0,sizeof *diagnostic);
    if(rt){diagnostic->head=rt->code_registry_head;diagnostic->count=rt->code_registry_count;}
  }
  if(out) memset(out,0,sizeof *out);
  if(!rt || !rt->memory || !out) REFUSE(DC_GOAL_BAD_ARGUMENT,DC_CODE_ARGUMENT);
  if(!entry || entry==rt->s7 || (entry&3u)) REFUSE(DC_GOAL_BAD_FUNCTION,DC_CODE_ADDRESS);
  if(rt->used>rt->capacity || rt->code_registry_count>rt->used/sizeof(code_record))
    REFUSE(DC_GOAL_BAD_MODULE,DC_CODE_RUNTIME);
  at=rt->code_registry_head;
  ++dc_goal_code_walks;
  if(dc_goal_code_cache_enabled && !index_current(rt))indexing=index_begin(rt);
  for(i=0;i<rt->code_registry_count;++i) {
    code_record record;
    const void *p;
    if(diagnostic){diagnostic->index=i;diagnostic->at=at;diagnostic->previous_entry=previous_entry;}
    if(!at || (at&15u) || !(p=dc_goal_resolve(rt,at,sizeof record)))
      REFUSE(DC_GOAL_BAD_MODULE,DC_CODE_RECORD_ADDRESS);
    memcpy(&record,p,sizeof record);
    if(diagnostic){diagnostic->entry=record.entry;diagnostic->bytes=record.bytes;
      diagnostic->symbol=record.symbol;diagnostic->next=record.next;}
    {int spanned=at>=rt->code_span_first && at<rt->code_span_end;
     int next_spanned=record.next>=rt->code_span_first && record.next<rt->code_span_end;
     if(record.entry<4u || (record.entry&3u) || record.bytes<2u ||
        (record.bytes&1u) || record.bytes>UINT32_MAX-4u || (!spanned && record.entry>=previous_entry) || record.entry>at ||
        record.bytes>at-record.entry || (record.next && !spanned && !next_spanned && record.next>=at))
       REFUSE(DC_GOAL_BAD_MODULE,DC_CODE_RECORD_FIELDS);
     if(spanned){
       if(!dc_goal_resolve(rt,record.entry-4u,record.bytes+4u))REFUSE(DC_GOAL_BAD_MODULE,DC_CODE_RECORD_SPAN);
       if(dc_goal_type_of(rt,record.symbol)!=rt->symbol_type)REFUSE(DC_GOAL_BAD_MODULE,DC_CODE_RECORD_SYMBOL);
       if(record.entry==entry){found=record;found_at=at;if(diagnostic){matched=*diagnostic;matched_saved=1;}}
       if(indexing)index_add(record.entry,at);
       at=record.next;continue;  /* outside records keep their own order */
     }}
    if(!dc_goal_resolve(rt,record.entry-4u,record.bytes+4u))
      REFUSE(DC_GOAL_BAD_MODULE,DC_CODE_RECORD_SPAN);
    if(dc_goal_type_of(rt,record.symbol)!=rt->symbol_type)
      REFUSE(DC_GOAL_BAD_MODULE,DC_CODE_RECORD_SYMBOL);
    if(record.entry==entry) {
      found=record;found_at=at;
      if(diagnostic) { matched=*diagnostic; matched_saved=1; }
    }
    if(indexing)index_add(record.entry,at);
    previous_entry=record.entry;
    at=record.next;
  }
  if(at) REFUSE(DC_GOAL_BAD_MODULE,DC_CODE_CHAIN_TAIL);
  if(indexing){code_index.rt=rt;code_index.head=rt->code_registry_head;code_index.count=rt->code_registry_count;
    code_index.complete=1;}
  /* A resident temporary startup is an exact entry outside the chain. */
  if(!found.entry && entry==rt->temporary_entry && rt->temporary_symbol &&
     dc_goal_resolve(rt,entry-4u,rt->temporary_bytes+4u) &&
     dc_goal_type_of(rt,rt->temporary_symbol)==rt->symbol_type) {
    found.entry=entry;found.bytes=rt->temporary_bytes;found.symbol=rt->temporary_symbol;
    if(diagnostic) {
      matched=*diagnostic;
      matched.entry=found.entry;matched.bytes=found.bytes;matched.symbol=found.symbol;
      matched.at=0;matched.next=0;matched.index=rt->code_registry_count;
      matched_saved=1;
    }
  }
  if(diagnostic && matched_saved) *diagnostic=matched;
  if(!found.entry || dc_goal_type_of(rt,entry)!=rt->function_type ||
     dc_goal_symbol_value(rt,found.symbol)!=entry)
    REFUSE(DC_GOAL_BAD_FUNCTION,DC_CODE_FUNCTION);
  out->entry=found.entry;out->bytes=found.bytes;out->symbol=found.symbol;
  if(found_at && dc_goal_code_cache_enabled)code_cache_store(rt,entry,found_at,&found);
  rt->error=DC_GOAL_OK;return 1;
#undef REFUSE
}
int dc_goal_code_entry(dc_goal_runtime *rt,uint32_t entry,dc_goal_code_entry_info *out) {
  if(dc_goal_code_cache_enabled && rt && rt->memory && out && entry && !(entry&3u) &&
     (index_hit(rt,entry,out) || code_cache_hit(rt,entry,out)))return 1;
  return dc_goal_code_entry_diagnose(rt,entry,out,NULL);
}
static const char *import_name(const char *symbol,enum import_kind *kind) {
  static const char *prefixes[]={"cell:","pointer:","function:","type:","data:","deftype:"};
  unsigned i;
  if (!symbol) return NULL;
  for (i=0;i<6;++i) {
    size_t length=strlen(prefixes[i]);
    if (!strncmp(symbol,prefixes[i],length) && symbol[length]) {
      *kind=(enum import_kind)i; return symbol+length;
    }
  }
  return NULL;
}
static int valid_relocations(const dc_goal_code_relocation *relocations,uint32_t count,uint32_t bytes) {
  uint32_t j,k;
  if (count>bytes/4u || (count && !relocations)) return 0;
  for (j=0;j<count;++j) {
    const dc_goal_code_relocation *r=&relocations[j];
    enum import_kind kind;
    if ((r->offset&3u) || r->offset>bytes-4u || !import_name(r->symbol,&kind)) return 0;
    for (k=0;k<j;++k) if (relocations[k].offset==r->offset) return 0;
  }
  return 1;
}
static int valid_exports(const dc_goal_code_export *functions,uint32_t count) {
  uint32_t i,j;
  if (!functions || !count || count>DC_GOAL_MAX_SYMBOLS) return 0;
  for (i=0;i<count;++i) {
    const dc_goal_code_export *f=&functions[i];
    if (!f->name || !*f->name || !f->code || f->bytes<2 || (f->bytes&1u) ||
        f->bytes>UINT32_MAX-4u || !valid_relocations(f->relocations,f->relocation_count,f->bytes)) return 0;
    for (j=0;j<i;++j) if (!strcmp(f->name,functions[j].name)) return 0;
  }
  return 1;
}
static int valid_data(const dc_goal_data_export *data,uint32_t count) {
  uint32_t i,j;
  if (count>DC_GOAL_MAX_SYMBOLS || (count && !data)) return 0;
  for (i=0;i<count;++i) {
    if (!data[i].name || !*data[i].name || !data[i].data || !data[i].bytes ||
        data[i].address_offset>=data[i].bytes ||
        !valid_relocations(data[i].relocations,data[i].relocation_count,data[i].bytes)) return 0;
    for (j=0;j<i;++j) if (!strcmp(data[i].name,data[j].name)) return 0;
  }
  return 1;
}
static uint32_t resolve_import(dc_goal_runtime *rt,const char *reference,
                               const dc_goal_data_export *data,const uint32_t *addresses,uint32_t count) {
  enum import_kind kind;
  const char *name=import_name(reference,&kind);
  uint32_t address,i;
  if (!name) goto invalid;
  if (kind==IMPORT_DATA) {
    for (i=0;i<count;++i) if (!strcmp(name,data[i].name)) return addresses[i];
    goto invalid;
  }
  if (kind==IMPORT_DEFTYPE) {
    /* A type this module's own top level deftypes, referenced by its static data
     * before that deftype runs (e.g. a static array's element type). Like the
     * desktop linker's intern_type_from_c it gets a placeholder that the deftype
     * fills. deftype:NAME:COUNT carries the deftype's method count, as a
     * desktop link table does; without a count the placeholder has the kscheme
     * default of 12, and a deftype needing more fails, never shrinks. A plain
     * type: import of a missing type still refuses. */
    {
      char base[64];const char *colon=strrchr(name,':');unsigned long count=0;
      size_t length=colon?(size_t)(colon-name):strlen(name);
      if (colon) {
        char *end;
        if (colon[1]<'0' || colon[1]>'9') goto invalid;
        count=strtoul(colon+1,&end,10);
        if (*end || count<2 || count>=127) goto invalid;
      }
      if (!length || length>=sizeof base) goto invalid;
      memcpy(base,name,length);base[length]=0;
      /* An existing type is linked as it is: a real shortfall surfaces at its
       * deftype (new_type, sticky for the loader), where desktop would assert. */
      address=dc_goal_find(rt,base);
      address=address?dc_goal_symbol_value(rt,address):0;
      if (!address) address=dc_goal_intern_type(rt,base,(uint16_t)count);
    }
    if (!address) {
      if (rt->error!=DC_GOAL_OK) return 0;
      goto invalid;
    }
    if (dc_goal_type_of(rt,address)!=rt->type_type || !dc_goal_resolve(rt,address,2)) goto invalid;
    return address;
  }
  address=(kind==IMPORT_CELL || kind==IMPORT_POINTER)?dc_goal_intern(rt,name):dc_goal_find(rt,name);
  if (!address) {
    if (rt->error!=DC_GOAL_OK) return 0;
    goto invalid;
  }
  if (kind==IMPORT_FUNCTION || kind==IMPORT_TYPE) {
    address=dc_goal_symbol_value(rt,address);
    if (!address || dc_goal_type_of(rt,address)!=(kind==IMPORT_FUNCTION?rt->function_type:rt->type_type) ||
        !dc_goal_resolve(rt,address,2)) goto invalid;
  }
  if (kind==IMPORT_CELL && ((address&3u) || dc_goal_type_of(rt,address)!=rt->symbol_type)) goto invalid;
  return address;
invalid:
  rt->error=DC_GOAL_BAD_MODULE; return 0;
}
int dc_goal_load_module_data(dc_goal_runtime *rt,const dc_goal_code_export *functions,uint32_t count,
                              const dc_goal_data_export *data,uint32_t data_count,
                              dc_goal_cache_sync sync,void *context,dc_goal_module_result *result) {
  return dc_goal_load_module_temporary(rt,functions,count,data,data_count,NULL,sync,context,result);
}
/* loads whose rollback snapshot was taken in the arena, for tests (AI-assisted) */
volatile uint32_t dc_goal_arena_snapshots;
int dc_goal_load_module_temporary(dc_goal_runtime *rt,const dc_goal_code_export *functions,uint32_t count,
                                  const dc_goal_data_export *data,uint32_t data_count,const char *temporary,
                                  dc_goal_cache_sync sync,void *context,dc_goal_module_result *result) {
  dc_goal_runtime saved;
  /* The symbol table as it was, for a rollback: in SNAPSHOT_PIECE pieces
   * (AI-assisted). After the level's boot reserves the KOS heap has the room
   * but no single 256 KiB block, and a level fills the arena; 2 KiB pieces
   * once a loaded level leaves no 32 KiB block (check 437), nor an 8 KiB one
   * after the level ELF grew by the native dma-add-process-drawable, nor a
   * 4 KiB one after the C collide-shape-prim-mesh method 12. */
  enum {SNAPSHOT_PIECE=2048u,SNAPSHOT_PIECES=(DC_GOAL_SYMBOL_BYTES+SNAPSHOT_PIECE-1u)/SNAPSHOT_PIECE};
  unsigned char *snapshot[SNAPSHOT_PIECES];
  /* A module of a few functions with no data and no relocations (the native
   * installs' 12-byte stubs) changes the table only by interning its names
   * and setting their values. Its names are interned first, outside the
   * transaction (an interned name a failed load leaves is harmless), and a
   * rollback restores just those values: no 256 KiB copy, which once a level
   * is loaded the KOS heap may not have (AI-assisted). */
  enum {JOURNAL_MAX=8u};
  uint32_t journal_symbol[JOURNAL_MAX],journal_value[JOURNAL_MAX];
  int journal;
  /* When the KOS heap has no room for the pieces, the arena may: the snapshot
   * then sits just under the temporary region, which is widened over it for
   * the load (so nothing the load allocates can reach it) and narrowed after.
   * Not for a temporary load, which itself takes the temporary region. */
  uint32_t in_arena=0;
  uint32_t i,j,total_code=0,total_data=0,*data_addresses=NULL;
  if (result) memset(result,0,sizeof(*result));
  if (!rt || !rt->memory || !result || !valid_exports(functions,count) || !valid_data(data,data_count)) {
    if (rt) rt->error=DC_GOAL_BAD_MODULE;
    return 0;
  }
#ifdef __DREAMCAST__
  if (!sync) { rt->error=DC_GOAL_BAD_MODULE; return 0; }
#endif
  if (!dc_goal_resolve(rt,rt->table,DC_GOAL_SYMBOL_BYTES) ||
      dc_goal_type_of(rt,rt->function_type)!=rt->type_type) {
    rt->error=DC_GOAL_BAD_TYPE; return 0;
  }
  if(rt->code_registry_count>rt->used/sizeof(code_record) ||
     (!rt->code_registry_head)!=(rt->code_registry_count==0)) {
    rt->error=DC_GOAL_BAD_MODULE;return 0;
  }
  journal=!data_count && !temporary && count<=JOURNAL_MAX;
  for (i=0;journal && i<count;++i) journal=!functions[i].relocation_count;
  for (i=0;journal && i<count;++i) {
    if (!(journal_symbol[i]=dc_goal_intern(rt,functions[i].name))) return 0;
    journal_value[i]=dc_goal_symbol_value(rt,journal_symbol[i]);
    if (rt->error!=DC_GOAL_OK) return 0;
  }
  saved=*rt;
  memset(snapshot,0,sizeof snapshot);
  if (!journal) {
    const unsigned char *table=dc_goal_resolve(rt,rt->table,DC_GOAL_SYMBOL_BYTES);
    int short_of_memory=data_count && !(data_addresses=dc_goal_scratch(rt,data_count*4u,0));
    for (i=0;i<SNAPSHOT_PIECES && !short_of_memory;++i) {
      uint32_t at=i*SNAPSHOT_PIECE,n=DC_GOAL_SYMBOL_BYTES-at<SNAPSHOT_PIECE?DC_GOAL_SYMBOL_BYTES-at:SNAPSHOT_PIECE;
      if (!(snapshot[i]=dc_goal_scratch(rt,n,0))) short_of_memory=1;
      else memcpy(snapshot[i],table+at,n);
    }
    if (short_of_memory) {
      enum {NEED=(DC_GOAL_SYMBOL_BYTES+15u)&~15u};
      for (i=0;i<SNAPSHOT_PIECES;++i) {dc_goal_scratch_free(rt,snapshot[i]);snapshot[i]=NULL;}
      if (data_count && !data_addresses) { rt->error=DC_GOAL_OUT_OF_MEMORY; return 0; }
      /* the arena keeps at least as much again free for the load itself */
      if (temporary || rt->scratch_end || rt->temporary>rt->capacity || rt->used>rt->capacity-rt->temporary ||
          rt->capacity-rt->temporary-rt->used<2u*NEED) {
        dc_goal_scratch_free(rt,data_addresses);
        rt->error=DC_GOAL_OUT_OF_MEMORY; return 0;
      }
      rt->temporary+=NEED;in_arena=NEED;
      {unsigned char *at=rt->memory+(rt->capacity-rt->temporary);
       memcpy(at,table,DC_GOAL_SYMBOL_BYTES);
       for (i=0;i<SNAPSHOT_PIECES;++i) snapshot[i]=at+i*SNAPSHOT_PIECE;}
      ++dc_goal_arena_snapshots;
    }
  }
  /* Publish every code address before resolving mutual function references. */
  for (i=0;i<count;++i) {
    uint32_t symbol=dc_goal_intern(rt,functions[i].name),function,old;
    if (!symbol) goto rollback;
    old=dc_goal_symbol_value(rt,symbol);
    /* #f: a startup that ran and was released, or a level's function forgotten with its heap */
    if (old && old!=rt->s7 && dc_goal_type_of(rt,old)!=rt->function_type) {
      rt->error=DC_GOAL_BAD_MODULE; goto rollback;
    }
    if (temporary && !strcmp(functions[i].name,temporary)) {
      /* The top-level startup goes to the top of the arena, freed once it ran. */
      uint32_t allocation,type=rt->function_type;
      if (rt->temporary) { rt->error=DC_GOAL_BAD_MODULE; goto rollback; }
      allocation=dc_goal_alloc_temporary(rt,functions[i].bytes+4u);
      if (!allocation) goto rollback;
      memcpy(dc_goal_resolve(rt,allocation,4),&type,4);
      function=allocation+4u;
      rt->temporary_entry=function;rt->temporary_bytes=functions[i].bytes;rt->temporary_symbol=symbol;
    } else {
      /* a boxed function: the arena, or the level heap a loader diverted code to */
      uint32_t allocation=dc_goal_alloc_code(rt,functions[i].bytes+4u),type=rt->function_type;
      if (allocation) memcpy(dc_goal_resolve(rt,allocation,4),&type,4);
      function=allocation?allocation+4u:0;
    }
    if (!function || !dc_goal_set_symbol(rt,symbol,function)) goto rollback;
    memcpy(dc_goal_resolve(rt,function,functions[i].bytes),functions[i].code,functions[i].bytes);
    total_code+=functions[i].bytes;
  }
  for (i=0;i<data_count;++i) {
    uint32_t allocation=dc_goal_alloc_code(rt,data[i].bytes);
    if (!allocation) goto rollback;
    data_addresses[i]=allocation+data[i].address_offset;
    memcpy(dc_goal_resolve(rt,allocation,data[i].bytes),data[i].data,data[i].bytes);
    total_data+=data[i].bytes;
  }
  for (i=0;i<count;++i) {
    uint32_t symbol=dc_goal_find(rt,functions[i].name),function;
    if (!symbol) goto rollback;
    function=dc_goal_symbol_value(rt,symbol);
    for (j=0;j<functions[i].relocation_count;++j) {
      const dc_goal_code_relocation *r=&functions[i].relocations[j];
      uint32_t address=resolve_import(rt,r->symbol,data,data_addresses,data_count);
      void *destination;
      if (!address) goto rollback;
      destination=dc_goal_resolve(rt,function+r->offset,4);
      if (!destination) goto rollback;
      memcpy(destination,&address,4);
    }
  }
  for (i=0;i<data_count;++i) for (j=0;j<data[i].relocation_count;++j) {
    const dc_goal_code_relocation *r=&data[i].relocations[j];
    uint32_t address=resolve_import(rt,r->symbol,data,data_addresses,data_count);
    void *destination;
    if (!address) goto rollback;
    destination=dc_goal_resolve(rt,data_addresses[i]-data[i].address_offset+r->offset,4);
    if (!destination) goto rollback;
    memcpy(destination,&address,4);
  }
  /* Cache synchronization follows all relocations; no code executes mid-load. */
  if (sync) for (i=0;i<count;++i) {
    uint32_t function=dc_goal_symbol_value(rt,dc_goal_find(rt,functions[i].name));
    sync(function-4u,functions[i].bytes+4u,context);
  }
  /* Publish provenance only after relocation/cache work. These append-only
   * records share the allocator transaction: saved=*rt restores head/count and
   * used on any failure, with no older record modified. */
  for(i=0;i<count;++i) {
    code_record record;
    uint32_t allocation;
    if(temporary && !strcmp(functions[i].name,temporary)) continue;  /* rt->temporary_* */
    allocation=dc_goal_alloc_code(rt,sizeof record);
    if(!allocation) goto rollback;
    record.symbol=dc_goal_find(rt,functions[i].name);
    record.entry=dc_goal_symbol_value(rt,record.symbol);
    record.bytes=functions[i].bytes;record.next=rt->code_registry_head;
    memcpy(dc_goal_resolve(rt,allocation,sizeof record),&record,sizeof record);
    rt->code_registry_head=allocation;++rt->code_registry_count;
  }
  result->functions=count; result->code_bytes=total_code;
  result->arena_bytes=rt->used-saved.used; result->temporary_bytes=DC_GOAL_SYMBOL_BYTES+data_count*4u;
  result->data_objects=data_count; result->data_bytes=total_data;
  if (in_arena) rt->temporary-=in_arena;
  else for (i=0;i<SNAPSHOT_PIECES;++i) dc_goal_scratch_free(rt,snapshot[i]);
  dc_goal_scratch_free(rt,data_addresses); rt->error=DC_GOAL_OK; return 1;
rollback:
  {
    enum dc_goal_error error=rt->error==DC_GOAL_OK?DC_GOAL_BAD_MODULE:rt->error;
    if (journal) for (i=count;i-->0;) memcpy(saved.memory+(journal_symbol[i]-saved.base),&journal_value[i],4);
    else for (i=0;i<SNAPSHOT_PIECES;++i) {
      uint32_t at=i*SNAPSHOT_PIECE,n=DC_GOAL_SYMBOL_BYTES-at<SNAPSHOT_PIECE?DC_GOAL_SYMBOL_BYTES-at:SNAPSHOT_PIECE;
      memcpy(saved.memory+(saved.table-saved.base)+at,snapshot[i],n);
    }
    *rt=saved; rt->error=error;  /* the temporary region as it was */
  }
  if (!in_arena) for (i=0;i<SNAPSHOT_PIECES;++i) dc_goal_scratch_free(rt,snapshot[i]);
  dc_goal_scratch_free(rt,data_addresses); return 0;
}

/* Forget every registered entry whose record lies in [first, end): a level
 * heap about to be reused. The chain is relinked around them; the lookup
 * caches key on head and count, which change. Returns the records removed. */
uint32_t dc_goal_code_forget(dc_goal_runtime *rt,uint32_t first,uint32_t end) {
  uint32_t at,previous=0,removed=0,walked=0,total;
  if(!rt || first>=end)return 0;
  total=rt->code_registry_count;
  for(at=rt->code_registry_head;at && walked<total;++walked){
    code_record *record=dc_goal_resolve(rt,at,sizeof *record);uint32_t next;
    if(!record)break;
    next=record->next;
    if(at>=first && at<end){
      /* its symbol no longer names code: the heap is about to hold something else */
      if(dc_goal_symbol_value(rt,record->symbol)==record->entry)dc_goal_set_symbol(rt,record->symbol,rt->s7);
      rt->error=DC_GOAL_OK;
      if(previous){code_record *p=dc_goal_resolve(rt,previous,sizeof *p);if(!p)break;p->next=next;}
      else rt->code_registry_head=next;
      --rt->code_registry_count;++removed;
    } else previous=at;
    at=next;
  }
  /* the same head and count can come back with other records behind them */
  if(removed){code_index.complete=0;memset(code_cache,0,sizeof code_cache);}
  return removed;
}
int dc_goal_load_module(dc_goal_runtime *rt,const dc_goal_code_export *functions,uint32_t count,
                         dc_goal_cache_sync sync,void *context,dc_goal_module_result *result) {
  return dc_goal_load_module_data(rt,functions,count,NULL,0,sync,context,result);
}

static uint32_t initializer_entry(dc_goal_runtime *rt,const char *name) {
  uint32_t symbol,function;
  dc_goal_code_entry_info info;
  if (!rt || !name) {
    if (rt) rt->error=DC_GOAL_BAD_ARGUMENT;
    return 0;
  }
  symbol=dc_goal_find(rt,name);
  function=symbol?dc_goal_symbol_value(rt,symbol):0;
  if (!dc_goal_code_entry(rt,function,&info)) {
    rt->error=DC_GOAL_BAD_MODULE; return 0;
  }
  return function;
}

int dc_goal_run_initializer(dc_goal_runtime *rt,const char *name,uint64_t *value) {
  uint32_t function;
  if (!value) { if (rt) rt->error=DC_GOAL_BAD_ARGUMENT; return 0; }
  function=initializer_entry(rt,name);
  if (!function) return 0;
#ifdef __DREAMCAST__
  *value=((uint64_t (*)(void))(uintptr_t)function)();
  return 1;
#else
  rt->error=DC_GOAL_BAD_ARGUMENT;
  return 0;
#endif
}

int dc_goal_run_initializer_void(dc_goal_runtime *rt,const char *name) {
  uint32_t function=initializer_entry(rt,name);
  if (!function) return 0;
#ifdef __DREAMCAST__
  ((void (*)(void))(uintptr_t)function)();
  return 1;
#else
  rt->error=DC_GOAL_BAD_ARGUMENT;
  return 0;
#endif
}
