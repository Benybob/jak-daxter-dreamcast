/* Native SH-4 services for the PC port's mips2c functions (AI-assisted), ISC.
 *
 * game/mips2c/jak1_functions/*.cpp build for SH-4 unchanged. On desktop, GOAL
 * calls a function through a trampoline (asm_funcs_x86_64.asm _mips2c_call_*)
 * that builds an ExecutionContext: arguments a0-t3, pp in s6, the symbol table
 * in s7, and a stack for the translated code in sp. Here, build_mips2c.py
 * generates one C wrapper per registered function with the GOAL function's own
 * native signature (floats in FPU registers, as the lowered GOAL code passes
 * them) and the wrapper builds the same context. Desktop GOAL passes every
 * argument in a GPR, so a float argument is stored as its bits, and a float
 * result is returned from v0's bits. */
#include <alloca.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/kernel/jak1/kscheme.h"
#include "game/mips2c/mips2c_private.h"

extern "C" {
#include "goal_runtime.h"
#include "mips2c_dc.h"
#include "goal_module.h"
#ifdef DC_MIPS2C_LEVEL
#include "res_native.h"
#endif
uint32_t dc_goal_mips2c_current_process(void);  /* goal_bridge.c */
}

/* GOAL addresses are C addresses (cached P0, MMU off): no base offset. Defined
 * here rather than as a constant so no translation unit can assume null. */
u8* g_ee_main_mem = nullptr;
u8* g_ee_main_mem_exec = nullptr;

extern "C" { volatile uint32_t dc_mips2c_unless_skips; }
namespace {
dc_goal_runtime* g_rt = nullptr;
uint32_t g_spad_symbol = 0;  /* *fake-scratchpad-data* */
uint32_t g_calls = 0;
uint32_t g_jalr = 0;
char g_assert[160];

struct Slot {
  u64 (*exec)(void*);
  u32 stack;
  bool skip;  /* dc_mips2c_skip: return 0 without running */
  u32 unless; /* dc_mips2c_skip_unless: a symbol; return 0 while its value is #f */
  /* A function whose work is C reads only its arguments: it runs from them,
   * without the 1.2 KB context cleared for it (AI-assisted). It returns false
   * to run the translation instead (method 32's comparisons). */
  bool (*direct)(const u64* args, u64* result);
};

u64 to_bits(float f) {
  u32 v;
  memcpy(&v, &f, 4);
  return v;
}
float from_bits(u64 v) {
  u32 low = (u32)v;
  float f;
  memcpy(&f, &low, 4);
  return f;
}
u64 dc_run(unsigned index, const u64* args);
}  // namespace

#ifdef DC_MIPS2C_LEVEL  /* build_mips2c.py --level: the level ELF's files */
#include "build/mips2c-level/mips2c_dc_table.inc"
#else
#include "build/mips2c/mips2c_dc_table.inc"
#endif

namespace {
constexpr unsigned kEntries = sizeof(dc_entries) / sizeof(dc_entries[0]);
Slot g_slots[kEntries];

/* The context zeroed eight bytes a store: FPSCR.SZ=1 makes fmov.d a 64-bit move
 * (fschg), so 1.2 KB is about 190 instructions instead of memset's 600. The
 * translated code may read any register it did not write (collide-edge-grab
 * reads vector state), so all of it is cleared. */
static inline void clear_context(Mips2C::ExecutionContext* c) {
  static_assert(sizeof(*c) % 8 == 0 && alignof(Mips2C::ExecutionContext) >= 8, "context clear");
#if defined(__sh__) && defined(__SH_FPU_DOUBLE__)
  char* start = reinterpret_cast<char*>(c);
  char* end = start + sizeof(*c);
  char* blocks = start + sizeof(*c) % 64;
  asm volatile(
      "fldi0 fr0\n\tfldi0 fr1\n\tfschg\n"
      "1:\tfmov dr0,@-%0\n\tfmov dr0,@-%0\n\tfmov dr0,@-%0\n\tfmov dr0,@-%0\n"
      "\tfmov dr0,@-%0\n\tfmov dr0,@-%0\n\tfmov dr0,@-%0\n\tfmov dr0,@-%0\n"
      "\tcmp/hi %1,%0\n\tbt 1b\n"
      "\tcmp/hi %2,%0\n\tbf 3f\n"
      "2:\tfmov dr0,@-%0\n\tcmp/hi %2,%0\n\tbt 2b\n"
      "3:\tfschg\n"
      : "+r"(end)
      : "r"(blocks), "r"(start)
      : "fr0", "fr1", "t", "memory");
#else
  memset(c, 0, sizeof *c);
#endif
}

/* moving-sphere-triangle-intersect opens with a box test: the triangle's
 * extent against the swept sphere's, both relative to the second vertex, and
 * a negative difference (x or y of either, z of the sphere-side one) returns the no-hit constant before the
 * function writes anything. This is that test alone, the same operations in
 * the same order on the same FPU (std::min/std::max as ExecutionContext's
 * vmini/vmax, the sign bit as pcgtw 0 > x), so a triangle it rejects is one
 * the translated code would reject. The collide cache hands every triangle
 * near Jak to this function, about 600 a frame, and most miss the box. */
int g_msti = -1;
uint32_t g_msti_rejects = 0;
/* cspace<-parented-transformq-joint! runs as res_native.c's C version (the
 * level library, whose ELFs link it); its first CSPACE_CHECKED calls also run
 * translated and the bones are compared. */
int g_cspace = -1;
#ifdef DC_MIPS2C_LEVEL
constexpr uint32_t CSPACE_CHECKED = 256;
#endif
static inline bool msti_rejects(const u64* args) {
  /* GOAL vectors are word aligned: float loads in place, not three library
   * memcpy calls under -fno-builtin (AI-assisted) */
  typedef float __attribute__((may_alias)) af;
  const af* const o = (const af*)__builtin_assume_aligned((const void*)(uintptr_t)(u32)args[0], 4);
  const af* const m = (const af*)__builtin_assume_aligned((const void*)(uintptr_t)(u32)args[1], 4);
  const af* const v = (const af*)__builtin_assume_aligned((const void*)(uintptr_t)(u32)args[3], 4);
  u32 radius_bits = (u32)args[2];
  float r;
  __builtin_memcpy(&r, &radius_bits, 4);
  for (int i = 0; i < 3; ++i) {
    float end = o[i] + m[i];
    float a = v[i] - v[4 + i], c2 = v[8 + i] - v[4 + i];
    float from = o[i] - v[4 + i], to = end - v[4 + i];
    float lo = std::min(std::min(a, 0.0f), c2), hi = std::max(std::max(a, 0.0f), c2);
    float d1 = hi - (std::min(from, to) - r), d2 = (std::max(from, to) + r) - lo;
    u32 b1, b2;
    __builtin_memcpy(&b1, &d1, 4);
    __builtin_memcpy(&b2, &d2, 4);
    /* The function ORs the two differences with a 64-bit or: x and y of both,
     * z of the second only (the first's z never reaches the compare). */
    if ((i < 2 ? b1 | b2 : b2) & 0x80000000u) return true;
  }
  return false;
}

/* One call: the desktop trampoline's ExecutionContext and translated-code stack. */
u64 dc_run(unsigned index, const u64* args) {
  using Mips2C::ExecutionContext;
  const Slot& slot = g_slots[index];
  if (!slot.exec || !g_rt) {
    if (g_rt) g_rt->error = DC_GOAL_UNSUPPORTED_TRANSFER;
    return 0;
  }
  if (slot.skip) return 0;
  if (slot.unless && *(const volatile u32*)(uintptr_t)slot.unless == (u32)g_rt->s7) {
    ++dc_mips2c_unless_skips;
    return 0;
  }
  ++g_calls;
  if ((int)index == g_msti && msti_rejects(args)) {
    ++g_msti_rejects;
    return 0xffffffffccbebc20ull;  /* lui v0,-13122; ori v0,v0,48160 */
  }
  void* bone = nullptr;
#ifdef DC_MIPS2C_LEVEL
  float cspace[20];
  if ((int)index == g_cspace) {
    bone = (void*)(uintptr_t)*(const u32*)((uintptr_t)(u32)args[0] + 16);
    dc_native_cspace_ptq((u32)args[0], (u32)args[1], cspace);
    ++dc_cspace_native.calls;
    if (dc_cspace_native.checked >= CSPACE_CHECKED) {
      __builtin_memcpy(__builtin_assume_aligned(bone, 16), cspace, 80);
      return 0;  /* v0 of the cleared context: the translation never sets it */
    }
  }
#endif
  /* The current process only for a translation that names s6 (AI-assisted):
   * the collide functions never read it, and its lookup was a sixth of their
   * calls' overhead. */
  const bool pp = dc_entries[index].pp;
  if (slot.direct) {
    u64 result = 0;
    if (pp) (void)dc_goal_mips2c_current_process();  /* as below: its checks stay */
    if (slot.direct(args, &result)) return result;
  }
  ExecutionContext c;
  clear_context(&c);
  const int positions[8] = {Mips2C::a0, Mips2C::a1, Mips2C::a2, Mips2C::a3,
                            Mips2C::t0, Mips2C::t1, Mips2C::t2, Mips2C::t3};
  for (int i = 0; i < 8; ++i) c.gprs[positions[i]].du64[0] = args[i];
  if (pp) c.gprs[Mips2C::s6].du64[0] = dc_goal_mips2c_current_process();
  c.gprs[Mips2C::s7].du64[0] = g_rt->s7;
  /* The PS2 callers of the generic/merc functions enter with at holding the
   * scratchpad, and those functions save registers at 12432(at) and up (the
   * generic work's save area) before setting it. Desktop leaves at uninitialized. */
  /* a symbol's value cell is word aligned: one load, not memcpy (a library
   * call under -fno-builtin) on every call (AI-assisted) */
  if (g_spad_symbol) c.gprs[Mips2C::at].du32[0] = *(const u32*)(uintptr_t)g_spad_symbol;
  u8* stack = (u8*)alloca(slot.stack + 16);
  c.gprs[Mips2C::sp].du64[0] = ((uintptr_t)stack + slot.stack + 15) & ~(uintptr_t)15;
#ifdef DC_MIPS2C_LEVEL
  if (bone) {
    u64 result = slot.exec(&c);
    ++dc_cspace_native.checked;
    if (result != 0 || __builtin_memcmp(bone, cspace, 80)) ++dc_cspace_native.mismatches;
    return result;
  }
#endif
  (void)bone;
  return slot.exec(&c);
}
}  // namespace

/* s7, for C versions that store #f as the translation does (AI-assisted). */
extern "C" u32 dc_mips2c_s7(void) { return g_rt ? g_rt->s7 : 0; }
/* A translated file's C version of one of its functions (Slot::direct). */
extern "C" void dc_mips2c_direct(const char* name, bool (*direct)(const u64*, u64*)) {
  for (unsigned i = 0; i < kEntries; ++i)
    if (!strcmp(name, dc_entries[i].name)) g_slots[i].direct = direct;
}
/* kscheme intern_from_c: the symbol's native (P0) address, as an offset from 0. */
Ptr<jak1::Symbol> jak1::intern_from_c(const char* name) {
  return Ptr<jak1::Symbol>(g_rt ? dc_goal_intern(g_rt, name) : 0);
}

/* Registrations from each file's link(): matched to the generated wrapper by name. */
void Mips2C::LinkedFunctionTable::reg(const std::string& name, u64 (*exec)(void*), u32 stack_size) {
  for (unsigned i = 0; i < kEntries; ++i) {
    if (name == dc_entries[i].name) {
      g_slots[i].exec = exec;
      g_slots[i].stack = stack_size;
      if (name == "moving-sphere-triangle-intersect") g_msti = (int)i;
      if (name == "cspace<-parented-transformq-joint!") g_cspace = (int)i;
      return;
    }
  }
}
u32 Mips2C::LinkedFunctionTable::get(const std::string& name) {
  return dc_mips2c_find(name.c_str());
}
Mips2C::LinkedFunctionTable Mips2C::gLinkedFunctionTable;

/* Assert.cpp: a failed mips2c assertion is recorded and faults the runtime; the
 * translated code is not resumed. */
[[noreturn]] static void assert_failed(const char* expr, const char* file, int line) {
  if (!g_assert[0]) snprintf(g_assert, sizeof g_assert, "%s:%d: %s", file, line, expr);
  if (g_rt) g_rt->error = DC_GOAL_BAD_ARGUMENT;
  printf("mips2c assertion failed: %s\n", g_assert);
  for (;;) {
  }
}
[[noreturn]] void private_assert_failed(const char* expr,
                                        const char* file,
                                        int line,
                                        const char*,
                                        const char*) {
  assert_failed(expr, file, line);
}
[[noreturn]] void private_assert_failed(const char* expr,
                                        const char* file,
                                        int line,
                                        const char*,
                                        const std::string_view&) {
  assert_failed(expr, file, line);
}

static uint32_t g_callee_addr[sizeof dc_callees / sizeof dc_callees[0]];
/* Each callee's symbol, found once: translated code makes hundreds of jalr
 * calls a frame, and a name lookup for every callee not yet bound on each one
 * was most of the level frame's symbol lookups. A name not yet interned is
 * looked up again only after the symbol table grows. */
static uint32_t g_callee_symbol[sizeof dc_callees / sizeof dc_callees[0]];
static uint32_t g_callee_symbols_seen[sizeof dc_callees / sizeof dc_callees[0]];
/* Each found symbol's value cell, resolved once (AI-assisted): a symbol's cell
 * does not move, and the checked resolve for each unbound callee on every
 * jalr was most of dc_mips2c_jalr's time. */
static const u32* g_callee_cell[sizeof dc_callees / sizeof dc_callees[0]];
extern "C" unsigned dc_mips2c_install(dc_goal_runtime* rt) {
  unsigned i, linked = 0;
  if (!rt) return 0;
  g_rt = rt;
  memset(g_callee_addr, 0, sizeof g_callee_addr);
  memset(g_callee_symbol, 0, sizeof g_callee_symbol);
  memset(g_callee_symbols_seen, 0, sizeof g_callee_symbols_seen);
  memset(g_callee_cell, 0, sizeof g_callee_cell);
  g_spad_symbol = dc_goal_intern(rt, "*fake-scratchpad-data*");
  for (i = 0; i < sizeof dc_links / sizeof dc_links[0]; ++i) dc_links[i]();
  for (i = 0; i < kEntries; ++i) linked += g_slots[i].exec != nullptr;
  return linked == kEntries ? linked : 0;
}
/* A translated file's C version calling another mips2c function directly
 * (AI-assisted): its index, the call as dc_run makes it (fast paths and C
 * versions included), and the translation alone, for C versions that compare
 * themselves with it. */
extern "C" int dc_mips2c_index(const char* name) {
  for (unsigned i = 0; i < kEntries; ++i)
    if (!strcmp(name, dc_entries[i].name) && g_slots[i].exec) return (int)i;
  return -1;
}
extern "C" uint64_t dc_mips2c_run(unsigned index, const uint64_t* args) {
  return index < kEntries ? dc_run(index, args) : 0;
}
extern "C" uint64_t dc_mips2c_run_translated(unsigned index, const uint64_t* args) {
  if (index >= kEntries) return 0;
  bool (*const direct)(const u64*, u64*) = g_slots[index].direct;
  g_slots[index].direct = nullptr;
  const uint64_t r = dc_run(index, args);
  g_slots[index].direct = direct;
  return r;
}
extern "C" uint32_t dc_mips2c_find(const char* name) {
  for (unsigned i = 0; i < kEntries; ++i)
    if (!strcmp(name, dc_entries[i].name) && g_slots[i].exec) return dc_entries[i].entry;
  return 0;
}
/* goal_bridge.c's dc-mips2c:NAME stub: mov.l (the entry at +8),r0; jmp @r0; nop; nop; then the
 * C entry. */
/* A native GOAL function with a float argument or result (dc_callees), called
 * with its own prototype. Each is an engine function GAME.CGO binds once; its
 * address is cached once the symbol's value is an export entry named by that
 * symbol (the compiled function itself, not a stand-in bound in its place). */
static uint64_t g_typed_calls;
static bool typed_callee(u32 addr, const u64* args, u64* result) {
  if (!g_rt) return false;
  for (unsigned i = 0; dc_callees[i].name; ++i) {
    const DcCallee* c = &dc_callees[i];
    if (!g_callee_addr[i]) {
      enum dc_goal_error prior = g_rt->error;
      dc_goal_code_entry_info info;
      if (!g_callee_symbol[i] && g_callee_symbols_seen[i] != g_rt->symbol_count + 1u) {
        g_callee_symbol[i] = dc_goal_find(g_rt, c->name);
        g_callee_symbols_seen[i] = g_rt->symbol_count + 1u;
      }
      uint32_t symbol = g_callee_symbol[i];
      /* Most calls are to some other function: the checked read below (three
       * bounds-checked loads) ran for every unresolved callee on every jalr,
       * about 1,600 a frame. The slot's raw word says whether this is it. */
      if (symbol) {
        const u32* cell = g_callee_cell[i];
        if (!cell) {
          cell = (const u32*)dc_goal_resolve(g_rt, symbol, 4);
          g_rt->error = prior;
          if (!cell) continue;  /* raw 0: never this address */
          g_callee_cell[i] = cell;
        }
        if (*cell != addr) continue;
      } else {
        continue;
      }
      uint32_t value = symbol ? dc_goal_symbol_value(g_rt, symbol) : 0;
      if (symbol && g_rt->error != DC_GOAL_OK) { g_callee_symbol[i] = 0; g_callee_cell[i] = nullptr; }  /* no longer a symbol */
      /* The symbol's current value is what GOAL would call, whoever owns the
       * code: a C replacement's stub (res_native.c rebind) is owned by its own
       * dc-native- symbol, and requiring the callee's name here sent each of
       * its calls back through this lookup (AI-assisted). */
      if (value && value == addr && dc_goal_code_entry(g_rt, value, &info))
        g_callee_addr[i] = value;
      g_rt->error = prior;
    }
    if (g_callee_addr[i] && g_callee_addr[i] == addr) {
      ++g_typed_calls;
      *result = c->call(addr, args);
      return true;
    }
  }
  return false;
}
/* A runner that does not use a function's output turns it off by name: the
 * call returns 0 at once. For functions whose only effect is data for a PS2
 * renderer the runner has disabled (ocean-generate-verts fills *ocean-verts*
 * for draw-ocean-texture). Returns whether the name is a registered function. */
extern "C" int dc_mips2c_skip(const char* name, int skip) {
  for (unsigned i = 0; i < kEntries; ++i) {
    if (!strcmp(name, dc_entries[i].name)) {
      g_slots[i].skip = skip != 0;
      return 1;
    }
  }
  return 0;
}
/* The same, while a symbol's value is #f (AI-assisted): ocean-interp-wave
 * fills *ocean-heights*, which ocean-get-height reads only when *ocean-map* is
 * set, and update-ocean sets *ocean-map* just before draw-ocean calls it. The
 * port's ocean draw (level_ocean.c) does not read the heights. */
extern "C" int dc_mips2c_skip_unless(const char* name, uint32_t symbol) {
  for (unsigned i = 0; i < kEntries; ++i) {
    if (!strcmp(name, dc_entries[i].name)) {
      g_slots[i].unless = symbol;
      return symbol != 0;
    }
  }
  return 0;
}
extern "C" uint32_t dc_mips2c_typed_calls(void) {
  return (uint32_t)g_typed_calls;
}
extern "C" bool dc_mips2c_jalr(u32 addr, const u64* args, u64* result) {
  static const unsigned char stub[8] = {1, 0xd0, 0x2b, 0x40, 9, 0, 9, 0};
  uint32_t target;
  /* the stub's two words compared as words (AI-assisted): memcmp is a library
   * call under -fno-builtin, and translated code makes this call thousands
   * of times a frame */
  bool is_stub = false;
  if (addr && !(addr & 1)) {
    if (!(addr & 3)) {
      const u32* w = (const u32*)(uintptr_t)addr;
      is_stub = w[0] == 0x402bd001u && w[1] == 0x00090009u;
    } else {
      is_stub = !memcmp((const void*)(uintptr_t)addr, stub, 8);
    }
  }
  if (addr && !(addr & 1) && !is_stub && typed_callee(addr, args, result))
    return true;
  if (!is_stub) return false;
  /* the target word loaded as a word when aligned, and the entry found
   * through a 16-slot cache of recent hits, checked against dc_entries on
   * every use (AI-assisted): memcpy is a library call under -fno-builtin, and
   * the scan of every entry was most of this function's time */
  static uint8_t recent[16];
  if (!(addr & 3))
    target = ((const u32*)(uintptr_t)addr)[2];
  else
    memcpy(&target, (const void*)(uintptr_t)(addr + 8), 4);
  {
    const unsigned r = recent[(target >> 2) & 15u];
    if (r < kEntries && dc_entries[r].entry == target) {
      ++g_jalr;
      *result = dc_entries[r].generic(args);
      return true;
    }
  }
  for (unsigned i = 0; i < kEntries; ++i) {
    if (dc_entries[i].entry == target) {
      ++g_jalr;
      if (i < 256u) recent[(target >> 2) & 15u] = (uint8_t)i;
      *result = dc_entries[i].generic(args);
      return true;
    }
  }
  return false;
}
/* For the differential cases: calls NAME the way translated code calls another
 * mips2c function, with jalr on the GOAL stub GAME.CGO's lookup made. */
extern "C" uint32_t dc_mips2c_stub(const char* name) {
  char label[96];
  uint32_t symbol;
  if (!g_rt) return 0;
  snprintf(label, sizeof label, "dc-mips2c:%s", name);
  symbol = dc_goal_find(g_rt, label);
  return symbol ? dc_goal_symbol_value(g_rt, symbol) : 0;
}
extern "C" uint64_t dc_mips2c_call_jalr(const char* name, const uint64_t* args) {
  uint32_t stub = dc_mips2c_stub(name);
  if (!g_rt) return 0;
  if (!stub) {
    g_rt->error = DC_GOAL_BAD_FUNCTION;
    return 0;
  }
  Mips2C::ExecutionContext c;
  clear_context(&c);
  const int positions[8] = {Mips2C::a0, Mips2C::a1, Mips2C::a2, Mips2C::a3,
                            Mips2C::t0, Mips2C::t1, Mips2C::t2, Mips2C::t3};
  for (int i = 0; i < 8; ++i) c.gprs[positions[i]].du64[0] = args[i];
  c.jalr(stub);
  return c.gprs[Mips2C::v0].du64[0];
}
extern "C" uint32_t dc_mips2c_jalr_calls(void) {
  return g_jalr;
}
extern "C" uint64_t dc_mips2c_call(const char* name, const uint64_t* args) {
  for (unsigned i = 0; i < kEntries; ++i)
    if (!strcmp(name, dc_entries[i].name) && g_slots[i].exec) return dc_entries[i].generic(args);
  if (g_rt) g_rt->error = DC_GOAL_BAD_FUNCTION;
  return 0;
}
extern "C" uint32_t dc_mips2c_calls(void) {
  return g_calls;
}
extern "C" const char* dc_mips2c_assert_text(void) {
  return g_assert[0] ? g_assert : nullptr;
}
