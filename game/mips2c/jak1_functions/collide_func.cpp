//--------------------------MIPS2C---------------------
#include "game/kernel/jak1/kscheme.h"
#include "game/mips2c/mips2c_private.h"
using namespace jak1;
// clang-format off
namespace Mips2C::jak1 {
namespace collide_do_primitives {
struct Cache {
  void* ray_cylinder_intersect; // ray-cylinder-intersect
  void* ray_sphere_intersect; // ray-sphere-intersect
} cache;

u64 execute(void* ctxt) {
  auto* c = (ExecutionContext*)ctxt;
  bool bc = false;
  u32 call_addr = 0;
  bool cop1_bc = false;
  c->daddiu(sp, sp, -144);                          // daddiu sp, sp, -144
  c->sd(ra, 0, sp);                                 // sd ra, 0(sp)
  c->sd(fp, 8, sp);                                 // sd fp, 8(sp)
  c->mov64(fp, t9);                                 // or fp, t9, r0
  c->sq(s1, 32, sp);                                // sq s1, 32(sp)
  c->sq(s2, 48, sp);                                // sq s2, 48(sp)
  c->sq(s3, 64, sp);                                // sq s3, 64(sp)
  c->sq(s4, 80, sp);                                // sq s4, 80(sp)
  c->sq(s5, 96, sp);                                // sq s5, 96(sp)
  c->sq(gp, 112, sp);                               // sq gp, 112(sp)
  c->swc1(f28, 128, sp);                            // swc1 f28, 128(sp)
  c->swc1(f30, 132, sp);                            // swc1 f30, 132(sp)
  c->mov64(s4, a0);                                 // or s4, a0, r0
  c->mov64(s3, a1);                                 // or s3, a1, r0
  c->mov64(s1, a2);                                 // or s1, a2, r0
  c->mov64(s5, a3);                                 // or s5, a3, r0
  c->mov64(gp, t0);                                 // or gp, t0, r0
  c->daddiu(s2, sp, 16);                            // daddiu s2, sp, 16
  c->lw_float_constant(v1, 0x40000000);             // lw v1, L39(fp) 2.0
  c->mtc1(f31, v1);                                 // mtc1 f31, v1
  c->mtc1(f28, r0);                                 // mtc1 f28, r0
  c->load_symbol(t9, cache.ray_sphere_intersect);   // lw t9, ray-sphere-intersect(s7)
  c->mov64(a0, s4);                                 // or a0, s4, r0
  c->mov64(a1, s3);                                 // or a1, s3, r0
  c->daddu(a2, r0, s5);                             // daddu a2, r0, s5
  c->mov64(a3, s1);                                 // or a3, s1, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->mov64(v1, v0);                                 // or v1, v0, r0
  c->mtc1(f30, v0);                                 // mtc1 f30, v0
  cop1_bc = c->fprs[f30] < c->fprs[f28];            // c.lt.s f30, f28
  bc = cop1_bc;                                     // bc1t L17
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_2;}                           // branch non-likely

  c->mtc1(f31, v0);                                 // mtc1 f31, v0
  c->lqc2(vf31, 0, s5);                             // lqc2 vf31, 0(s5)

block_2:
  c->load_symbol(t9, cache.ray_sphere_intersect);   // lw t9, ray-sphere-intersect(s7)
  c->mov64(a0, s4);                                 // or a0, s4, r0
  c->mov64(a1, s3);                                 // or a1, s3, r0
  c->daddiu(a2, s5, 16);                            // daddiu a2, s5, 16
  c->mov64(a3, s1);                                 // or a3, s1, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->mov64(v1, v0);                                 // or v1, v0, r0
  c->mtc1(f30, v0);                                 // mtc1 f30, v0
  cop1_bc = c->fprs[f30] < c->fprs[f28];            // c.lt.s f30, f28
  bc = cop1_bc;                                     // bc1t L18
  cop1_bc = c->fprs[f30] < c->fprs[f31];            // c.lt.s f30, f31
  if (bc) {goto block_5;}                           // branch non-likely

  bc = !cop1_bc;                                    // bc1f L18
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_5;}                           // branch non-likely

  c->mtc1(f31, v0);                                 // mtc1 f31, v0
  c->lqc2(vf31, 16, s5);                            // lqc2 vf31, 16(s5)

block_5:
  c->load_symbol(t9, cache.ray_sphere_intersect);   // lw t9, ray-sphere-intersect(s7)
  c->mov64(a0, s4);                                 // or a0, s4, r0
  c->mov64(a1, s3);                                 // or a1, s3, r0
  c->daddiu(a2, s5, 32);                            // daddiu a2, s5, 32
  c->mov64(a3, s1);                                 // or a3, s1, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->mov64(v1, v0);                                 // or v1, v0, r0
  c->mtc1(f30, v0);                                 // mtc1 f30, v0
  cop1_bc = c->fprs[f30] < c->fprs[f28];            // c.lt.s f30, f28
  bc = cop1_bc;                                     // bc1t L19
  cop1_bc = c->fprs[f30] < c->fprs[f31];            // c.lt.s f30, f31
  if (bc) {goto block_8;}                           // branch non-likely

  bc = !cop1_bc;                                    // bc1f L19
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_8;}                           // branch non-likely

  c->mtc1(f31, v0);                                 // mtc1 f31, v0
  c->lqc2(vf31, 32, s5);                            // lqc2 vf31, 32(s5)

block_8:
  c->lqc2(vf1, 0, s5);                              // lqc2 vf1, 0(s5)
  c->lqc2(vf2, 16, s5);                             // lqc2 vf2, 16(s5)
  c->vsub(DEST::xyzw, vf2, vf2, vf1);               // vsub.xyzw vf2, vf2, vf1
  c->vmul(DEST::xyzw, vf3, vf2, vf2);               // vmul.xyzw vf3, vf2, vf2
  c->vadd_bc(DEST::x, BC::y, vf3, vf3, vf3);        // vaddy.x vf3, vf3, vf3
  c->vadd_bc(DEST::x, BC::z, vf3, vf3, vf3);        // vaddz.x vf3, vf3, vf3
  c->vrsqrt(vf0, BC::w, vf3, BC::x);                // vrsqrt Q, vf0.w, vf3.x
  c->mov128_gpr_vf(v1, vf3);                        // qmfc2.i v1, vf3
  c->mtc1(f30, v1);                                 // mtc1 f30, v1
  c->sqrts(f30, f30);                               // sqrt.s f30, f30
  c->vwaitq();                                      // vwaitq
  c->vmulq(DEST::xyzw, vf2, vf2);                   // vmulq.xyzw vf2, vf2, Q
  c->sqc2(vf2, 0, s2);                              // sqc2 vf2, 0(s2)
  c->mfc1(t1, f30);                                 // mfc1 t1, f30
  c->load_symbol(t9, cache.ray_cylinder_intersect); // lw t9, ray-cylinder-intersect(s7)
  c->mov64(a0, s4);                                 // or a0, s4, r0
  c->mov64(a1, s3);                                 // or a1, s3, r0
  c->daddu(a2, r0, s5);                             // daddu a2, r0, s5
  c->mov64(a3, s2);                                 // or a3, s2, r0
  c->mov64(t0, s1);                                 // or t0, s1, r0
  c->mov64(t2, gp);                                 // or t2, gp, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->mov64(v1, v0);                                 // or v1, v0, r0
  c->mtc1(f30, v0);                                 // mtc1 f30, v0
  cop1_bc = c->fprs[f30] < c->fprs[f28];            // c.lt.s f30, f28
  bc = cop1_bc;                                     // bc1t L20
  cop1_bc = c->fprs[f30] < c->fprs[f31];            // c.lt.s f30, f31
  if (bc) {goto block_11;}                          // branch non-likely

  bc = !cop1_bc;                                    // bc1f L20
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_11;}                          // branch non-likely

  c->mtc1(f31, v0);                                 // mtc1 f31, v0
  c->lqc2(vf31, 0, gp);                             // lqc2 vf31, 0(gp)

block_11:
  c->lqc2(vf1, 16, s5);                             // lqc2 vf1, 16(s5)
  c->lqc2(vf2, 32, s5);                             // lqc2 vf2, 32(s5)
  c->vsub(DEST::xyzw, vf2, vf2, vf1);               // vsub.xyzw vf2, vf2, vf1
  c->vmul(DEST::xyzw, vf3, vf2, vf2);               // vmul.xyzw vf3, vf2, vf2
  c->vadd_bc(DEST::x, BC::y, vf3, vf3, vf3);        // vaddy.x vf3, vf3, vf3
  c->vadd_bc(DEST::x, BC::z, vf3, vf3, vf3);        // vaddz.x vf3, vf3, vf3
  c->vrsqrt(vf0, BC::w, vf3, BC::x);                // vrsqrt Q, vf0.w, vf3.x
  c->mov128_gpr_vf(v1, vf3);                        // qmfc2.i v1, vf3
  c->mtc1(f30, v1);                                 // mtc1 f30, v1
  c->sqrts(f30, f30);                               // sqrt.s f30, f30
  c->vwaitq();                                      // vwaitq
  c->vmulq(DEST::xyzw, vf2, vf2);                   // vmulq.xyzw vf2, vf2, Q
  c->sqc2(vf2, 0, s2);                              // sqc2 vf2, 0(s2)
  c->mfc1(t1, f30);                                 // mfc1 t1, f30
  c->load_symbol(t9, cache.ray_cylinder_intersect); // lw t9, ray-cylinder-intersect(s7)
  c->mov64(a0, s4);                                 // or a0, s4, r0
  c->mov64(a1, s3);                                 // or a1, s3, r0
  c->daddiu(a2, s5, 16);                            // daddiu a2, s5, 16
  c->mov64(a3, s2);                                 // or a3, s2, r0
  c->mov64(t0, s1);                                 // or t0, s1, r0
  c->mov64(t2, gp);                                 // or t2, gp, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->mov64(v1, v0);                                 // or v1, v0, r0
  c->mtc1(f30, v0);                                 // mtc1 f30, v0
  cop1_bc = c->fprs[f30] < c->fprs[f28];            // c.lt.s f30, f28
  bc = cop1_bc;                                     // bc1t L21
  cop1_bc = c->fprs[f30] < c->fprs[f31];            // c.lt.s f30, f31
  if (bc) {goto block_14;}                          // branch non-likely

  bc = !cop1_bc;                                    // bc1f L21
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_14;}                          // branch non-likely

  c->mtc1(f31, v0);                                 // mtc1 f31, v0
  c->lqc2(vf31, 0, gp);                             // lqc2 vf31, 0(gp)

block_14:
  c->lqc2(vf1, 32, s5);                             // lqc2 vf1, 32(s5)
  c->lqc2(vf2, 0, s5);                              // lqc2 vf2, 0(s5)
  c->vsub(DEST::xyzw, vf2, vf2, vf1);               // vsub.xyzw vf2, vf2, vf1
  c->vmul(DEST::xyzw, vf3, vf2, vf2);               // vmul.xyzw vf3, vf2, vf2
  c->vadd_bc(DEST::x, BC::y, vf3, vf3, vf3);        // vaddy.x vf3, vf3, vf3
  c->vadd_bc(DEST::x, BC::z, vf3, vf3, vf3);        // vaddz.x vf3, vf3, vf3
  c->vrsqrt(vf0, BC::w, vf3, BC::x);                // vrsqrt Q, vf0.w, vf3.x
  c->mov128_gpr_vf(v1, vf3);                        // qmfc2.i v1, vf3
  c->mtc1(f30, v1);                                 // mtc1 f30, v1
  c->sqrts(f30, f30);                               // sqrt.s f30, f30
  c->vwaitq();                                      // vwaitq
  c->vmulq(DEST::xyzw, vf2, vf2);                   // vmulq.xyzw vf2, vf2, Q
  c->sqc2(vf2, 0, s2);                              // sqc2 vf2, 0(s2)
  c->mfc1(t1, f30);                                 // mfc1 t1, f30
  c->load_symbol(t9, cache.ray_cylinder_intersect); // lw t9, ray-cylinder-intersect(s7)
  c->daddiu(a2, s5, 32);                            // daddiu a2, s5, 32
  c->mov64(t2, gp);                                 // or t2, gp, r0
  c->mov64(a0, s4);                                 // or a0, s4, r0
  c->mov64(a1, s3);                                 // or a1, s3, r0
  c->mov64(a3, s2);                                 // or a3, s2, r0
  c->mov64(t0, s1);                                 // or t0, s1, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->mov64(v1, v0);                                 // or v1, v0, r0
  c->mtc1(f30, v0);                                 // mtc1 f30, v0
  cop1_bc = c->fprs[f30] < c->fprs[f28];            // c.lt.s f30, f28
  bc = cop1_bc;                                     // bc1t L22
  cop1_bc = c->fprs[f30] < c->fprs[f31];            // c.lt.s f30, f31
  if (bc) {goto block_17;}                          // branch non-likely

  bc = !cop1_bc;                                    // bc1f L22
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_17;}                          // branch non-likely

  c->mtc1(f31, v0);                                 // mtc1 f31, v0
  c->lqc2(vf31, 0, gp);                             // lqc2 vf31, 0(gp)

block_17:
  c->fprs[f0] = 1.0;                                // lwc1 f0, L40(fp)
  c->lw_float_constant(v1, 0xccbebc20);             // lw v1, L41(fp) -100000000.0
  cop1_bc = c->fprs[f0] < c->fprs[f31];             // c.lt.s f0, f31
  if (cop1_bc) {                                    // bc1tl L23
    c->mtc1(f31, v1);                               // mtc1 f31, v1
    goto block_19;
  }

block_19:
  c->mfc1(v0, f31);                                 // mfc1 v0, f31
  c->sqc2(vf31, 0, gp);                             // sqc2 vf31, 0(gp)
  c->ld(ra, 0, sp);                                 // ld ra, 0(sp)
  c->ld(fp, 8, sp);                                 // ld fp, 8(sp)
  c->lwc1(f30, 132, sp);                            // lwc1 f30, 132(sp)
  c->lwc1(f28, 128, sp);                            // lwc1 f28, 128(sp)
  c->lq(gp, 112, sp);                               // lq gp, 112(sp)
  c->lq(s5, 96, sp);                                // lq s5, 96(sp)
  c->lq(s4, 80, sp);                                // lq s4, 80(sp)
  c->lq(s3, 64, sp);                                // lq s3, 64(sp)
  c->lq(s2, 48, sp);                                // lq s2, 48(sp)
  c->lq(s1, 32, sp);                                // lq s1, 32(sp)
  //jr ra                                           // jr ra
  c->daddiu(sp, sp, 144);                           // daddiu sp, sp, 144
  goto end_of_function;                             // return

  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
end_of_function:
  return c->gprs[v0].du64[0];
}

#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
/* dc_run's direct entry (AI-assisted): the execute's calls and compares in C,
 * without the 1.2 KB ExecutionContext. a0 and a1 the ray, a2 the radius, a3
 * the triangle's three vertices, t0 the point out. The three vertex spheres
 * and the three edge cylinders are tried in the execute's order; the nearest
 * hit's point (vf31, zero while nothing has hit) is stored. Its first
 * CDP_CHECKED calls also run the translation, and the result and the 16
 * bytes stored are compared (dc_cdp_native: calls, checked, mismatches). */
}  // namespace collide_do_primitives
}  // namespace Mips2C::jak1
extern "C" {
volatile u32 dc_cdp_native[3];
int dc_mips2c_index(const char* name);
u64 dc_mips2c_run_translated(unsigned index, const u64* args);
void dc_mips2c_direct(const char* name, bool (*direct)(const u64*, u64*));
}
namespace Mips2C::jak1 {
namespace collide_do_primitives {
constexpr u32 CDP_CHECKED = 256;
static int cdp_index = -1;
static float cdp_f(u32 b) { float f; __builtin_memcpy(&f, &b, 4); return f; }
static u32 cdp_w(float f) { u32 b; __builtin_memcpy(&b, &f, 4); return b; }
static u32 cdp_call(void* sym, const u64* a) {
  const u32 fn = *(const u32*)sym;
  u64 r;
  if (!dc_mips2c_jalr(fn, a, &r)) {
    using Goal8 = u64 (*)(u64, u64, u64, u64, u64, u64, u64, u64);
    r = reinterpret_cast<Goal8>((uintptr_t)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
  }
  return (u32)r;
}
static u64 cdp_native(const u64* args) {
  typedef float __attribute__((may_alias)) af;
  typedef u32 __attribute__((may_alias)) aw;
  const u32 tri = (u32)args[3], out = (u32)args[4];
  float best = 2.f;
  u32 point[4] = {0, 0, 0, 0};  /* vf31 */
  u64 a[8] = {args[0], args[1], 0, args[2], args[4], args[5], args[6], args[7]};
  for (int k = 0; k < 3; ++k) {
    a[2] = tri + 16u * k;
    const float r = cdp_f(cdp_call(cache.ray_sphere_intersect, a));
    if (r < 0.f) continue;
    if (k && !(r < best)) continue;
    best = r;
    __builtin_memcpy(point, (const void*)(uintptr_t)(tri + 16u * k), 16);
  }
  float dir[4] __attribute__((aligned(16)));
  a[3] = (u32)(uintptr_t)dir;
  a[4] = args[2];
  a[6] = out;
  for (int k = 0; k < 3; ++k) {
    const af* const p0 = (const af*)(uintptr_t)(tri + 16u * k);
    const af* const p1 = (const af*)(uintptr_t)(tri + 16u * ((k + 1) % 3));
    float e[4], sq[4];
    for (int i = 0; i < 4; ++i) e[i] = p1[i] - p0[i];
    for (int i = 0; i < 4; ++i) sq[i] = e[i] * e[i];
    float len2 = sq[0] + sq[1];
    len2 = len2 + sq[2];
    const float s = __builtin_sqrtf(__builtin_fabsf(len2));
    const float q = s == 0.f ? 0.f : 1.f / s;
    for (int i = 0; i < 4; ++i) dir[i] = e[i] * q;
    a[2] = tri + 16u * k;
    a[5] = (u64)(s64)(s32)cdp_w(s);
    const float r = cdp_f(cdp_call(cache.ray_cylinder_intersect, a));
    if (r < 0.f || !(r < best)) continue;
    best = r;
    __builtin_memcpy(point, (const void*)(uintptr_t)out, 16);
  }
  u32 bits = cdp_w(best);
  if (1.f < best) bits = 0xccbebc20u;
  __builtin_memcpy((void*)(uintptr_t)out, point, 16);
  return (u64)(s64)(s32)bits;
}
static bool direct(const u64* args, u64* result) {
  if (cdp_index < 0) {
    cdp_index = dc_mips2c_index("collide-do-primitives");
    if (cdp_index < 0) return false;
  }
  ++dc_cdp_native[0];
  if (dc_cdp_native[1] >= CDP_CHECKED) {
    *result = cdp_native(args);
    return true;
  }
  ++dc_cdp_native[1];
  u8* const out = (u8*)(uintptr_t)(u32)args[4];
  u8 before[16], mine[16];
  __builtin_memcpy(before, out, 16);
  const u64 r = cdp_native(args);
  __builtin_memcpy(mine, out, 16);
  __builtin_memcpy(out, before, 16);
  *result = dc_mips2c_run_translated((unsigned)cdp_index, args);
  if (r != *result || __builtin_memcmp(mine, out, 16)) ++dc_cdp_native[2];
  return true;
}
#endif

void link() {
  cache.ray_cylinder_intersect = intern_from_c("ray-cylinder-intersect").c();
  cache.ray_sphere_intersect = intern_from_c("ray-sphere-intersect").c();
  gLinkedFunctionTable.reg("collide-do-primitives", execute, 512);
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  dc_mips2c_direct("collide-do-primitives", direct);
#endif
}

} // namespace collide_do_primitives
} // namespace Mips2C

//--------------------------MIPS2C---------------------
#include "game/mips2c/mips2c_private.h"

namespace Mips2C::jak1 {
namespace moving_sphere_triangle_intersect {
struct Cache {
  void* collide_do_primitives; // collide-do-primitives
} cache;

u64 execute(void* ctxt) {
  auto* c = (ExecutionContext*)ctxt;
  bool bc = false;
  u32 call_addr = 0;
  c->daddiu(sp, sp, -16);                           // daddiu sp, sp, -16
  c->sd(ra, 0, sp);                                 // sd ra, 0(sp)
  c->lqc2(vf14, 0, a0);                             // lqc2 vf14, 0(a0)
  c->lqc2(vf15, 0, a1);                             // lqc2 vf15, 0(a1)
  c->lqc2(vf11, 0, a3);                             // lqc2 vf11, 0(a3)
  c->lqc2(vf12, 16, a3);                            // lqc2 vf12, 16(a3)
  c->lqc2(vf13, 32, a3);                            // lqc2 vf13, 32(a3)
  c->mov128_vf_gpr(vf1, a2);                        // qmtc2.i vf1, a2
  c->vadd(DEST::xyzw, vf6, vf14, vf15);             // vadd.xyzw vf6, vf14, vf15
  c->vsub(DEST::xyzw, vf11, vf11, vf12);            // vsub.xyzw vf11, vf11, vf12
  c->vsub(DEST::xyzw, vf13, vf13, vf12);            // vsub.xyzw vf13, vf13, vf12
  c->vsub(DEST::xyzw, vf14, vf14, vf12);            // vsub.xyzw vf14, vf14, vf12
  c->vsub(DEST::xyzw, vf6, vf6, vf12);              // vsub.xyzw vf6, vf6, vf12
  c->vmini(DEST::xyzw, vf2, vf11, vf0);             // vmini.xyzw vf2, vf11, vf0
  c->vopmula(vf13, vf11);                           // vopmula.xyz acc, vf13, vf11
  c->vopmsub(vf16, vf11, vf13);                     // vopmsub.xyz vf16, vf11, vf13
  c->vmax(DEST::xyzw, vf3, vf11, vf0);              // vmax.xyzw vf3, vf11, vf0
  c->vmini(DEST::xyzw, vf4, vf14, vf6);             // vmini.xyzw vf4, vf14, vf6
  c->vmax(DEST::xyzw, vf5, vf14, vf6);              // vmax.xyzw vf5, vf14, vf6
  c->vmul(DEST::xyzw, vf7, vf16, vf16);             // vmul.xyzw vf7, vf16, vf16
  c->vmini(DEST::xyzw, vf2, vf2, vf13);             // vmini.xyzw vf2, vf2, vf13
  c->vmax(DEST::xyzw, vf3, vf3, vf13);              // vmax.xyzw vf3, vf3, vf13
  c->vsub_bc(DEST::xyzw, BC::x, vf4, vf4, vf1);     // vsubx.xyzw vf4, vf4, vf1
  c->vadd_bc(DEST::x, BC::y, vf7, vf7, vf7);        // vaddy.x vf7, vf7, vf7
  c->vadd_bc(DEST::xyzw, BC::x, vf5, vf5, vf1);     // vaddx.xyzw vf5, vf5, vf1
  // nop                                            // sll r0, r0, 0
  c->vsub(DEST::xyzw, vf3, vf3, vf4);               // vsub.xyzw vf3, vf3, vf4
  c->vadd_bc(DEST::x, BC::z, vf7, vf7, vf7);        // vaddz.x vf7, vf7, vf7
  c->vsub(DEST::xyzw, vf5, vf5, vf2);               // vsub.xyzw vf5, vf5, vf2
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(t2, vf3);                        // qmfc2.i t2, vf3
  c->mov128_gpr_vf(v1, vf5);                        // qmfc2.i v1, vf5
  c->vrsqrt(vf0, BC::w, vf7, BC::x);                // vrsqrt Q, vf0.w, vf7.x
  c->or_(v1, t2, v1);                               // or v1, t2, v1
  c->pcgtw(v1, r0, v1);                             // pcgtw v1, r0, v1
  c->ppach(v1, r0, v1);                             // ppach v1, r0, v1
  c->dsll(v1, v1, 16);                              // dsll v1, v1, 16
  bc = c->sgpr64(v1) != 0;                          // bne v1, r0, L14
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_14;}                          // branch non-likely

  c->vmul(DEST::xyzw, vf2, vf16, vf15);             // vmul.xyzw vf2, vf16, vf15
  c->vmul(DEST::xyzw, vf3, vf16, vf14);             // vmul.xyzw vf3, vf16, vf14
  c->vadd_bc(DEST::x, BC::y, vf2, vf2, vf2);        // vaddy.x vf2, vf2, vf2
  c->vsub_bc(DEST::y, BC::y, vf3, vf0, vf3);        // vsuby.y vf3, vf0, vf3
  c->vadd_bc(DEST::x, BC::z, vf2, vf2, vf2);        // vaddz.x vf2, vf2, vf2
  c->vsub_bc(DEST::y, BC::x, vf3, vf3, vf3);        // vsubx.y vf3, vf3, vf3
  c->vsub_bc(DEST::y, BC::z, vf3, vf3, vf3);        // vsubz.y vf3, vf3, vf3
  c->vadd_bc(DEST::x, BC::x, vf3, vf0, vf0);        // vaddx.x vf3, vf0, vf0
  c->vadd_bc(DEST::x, BC::x, vf4, vf0, vf0);        // vaddx.x vf4, vf0, vf0
  c->vwaitq();                                      // vwaitq
  c->vmulq(DEST::xyzw, vf16, vf16);                 // vmulq.xyzw vf16, vf16, Q
  c->vmove(DEST::w, vf16, vf0);                     // vmove.w vf16, vf0
  c->vmulq(DEST::xyzw, vf2, vf2);                   // vmulq.xyzw vf2, vf2, Q
  c->vmulq(DEST::xyzw, vf4, vf3);                   // vmulq.xyzw vf4, vf3, Q
  c->vmulq(DEST::xyzw, vf3, vf3);                   // vmulq.xyzw vf3, vf3, Q
  c->sqc2(vf16, 0, t1);                             // sqc2 vf16, 0(t1)
  // nop                                            // vnop
  // nop                                            // vnop
  c->vdiv(vf0, BC::w, vf2, BC::x);                  // vdiv Q, vf0.w, vf2.x
  c->vadd_bc(DEST::y, BC::x, vf3, vf3, vf1);        // vaddx.y vf3, vf3, vf1
  c->vsub_bc(DEST::y, BC::x, vf4, vf4, vf1);        // vsubx.y vf4, vf4, vf1
  c->vwaitq();                                      // vwaitq
  c->vmulq(DEST::xyzw, vf3, vf3);                   // vmulq.xyzw vf3, vf3, Q
  c->vmulq(DEST::xyzw, vf4, vf4);                   // vmulq.xyzw vf4, vf4, Q
  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(v1, vf3);                        // qmfc2.i v1, vf3
  c->mov128_gpr_vf(t1, vf4);                        // qmfc2.i t1, vf4
  bc = ((s64)c->sgpr64(v1)) < 0;                    // bltz v1, L12
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_11;}                          // branch non-likely

  bc = ((s64)c->sgpr64(t1)) < 0;                    // bltz t1, L13
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_12;}                          // branch non-likely

  c->dsubu(v1, v1, t1);                             // dsubu v1, v1, t1
  bc = ((s64)c->sgpr64(v1)) < 0;                    // bltz v1, L9
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_6;}                           // branch non-likely

  c->vsub_bc(DEST::xyzw, BC::w, vf2, vf4, vf0);     // vsubw.xyzw vf2, vf4, vf0
  c->mov128_gpr_vf(v1, vf2);                        // qmfc2.i v1, vf2
  bc = ((s64)c->sgpr64(v1)) >= 0;                   // bgez v1, L14
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_14;}                          // branch non-likely

  c->mov128_gpr_vf(v0, vf4);                        // qmfc2.i v0, vf4
  c->vmula_bc(DEST::xyzw, BC::w, vf14, vf0);        // vmulaw.xyzw acc, vf14, vf0
  c->vmadd_bc(DEST::xyzw, BC::y, vf8, vf15, vf4);   // vmaddy.xyzw vf8, vf15, vf4
  //beq r0, r0, L10                                 // beq r0, r0, L10
  // nop                                            // sll r0, r0, 0
  goto block_8;                                     // branch always


block_6:
  c->vsub_bc(DEST::xyzw, BC::w, vf2, vf3, vf0);     // vsubw.xyzw vf2, vf3, vf0
  c->mov128_gpr_vf(v1, vf2);                        // qmfc2.i v1, vf2
  bc = ((s64)c->sgpr64(v1)) >= 0;                   // bgez v1, L14
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_14;}                          // branch non-likely

  c->vmula_bc(DEST::xyzw, BC::w, vf14, vf0);        // vmulaw.xyzw acc, vf14, vf0
  c->vmadd_bc(DEST::xyzw, BC::y, vf8, vf15, vf3);   // vmaddy.xyzw vf8, vf15, vf3
  c->mov128_gpr_vf(v0, vf3);                        // qmfc2.i v0, vf3

block_8:
  c->dsra32(v0, v0, 0);                             // dsra32 v0, v0, 0
  c->vsub(DEST::xyzw, vf9, vf8, vf13);              // vsub.xyzw vf9, vf8, vf13
  c->vsub(DEST::xyzw, vf10, vf8, vf11);             // vsub.xyzw vf10, vf8, vf11
  c->vopmula(vf13, vf8);                            // vopmula.xyz acc, vf13, vf8
  c->vopmsub(vf5, vf8, vf13);                       // vopmsub.xyz vf5, vf8, vf13
  c->vopmula(vf8, vf11);                            // vopmula.xyz acc, vf8, vf11
  c->vopmsub(vf6, vf11, vf8);                       // vopmsub.xyz vf6, vf11, vf8
  c->vopmula(vf9, vf10);                            // vopmula.xyz acc, vf9, vf10
  c->vopmsub(vf7, vf10, vf9);                       // vopmsub.xyz vf7, vf10, vf9
  c->vmul(DEST::xyzw, vf5, vf5, vf16);              // vmul.xyzw vf5, vf5, vf16
  c->vmul(DEST::xyzw, vf6, vf6, vf16);              // vmul.xyzw vf6, vf6, vf16
  c->vmul(DEST::xyzw, vf7, vf7, vf16);              // vmul.xyzw vf7, vf7, vf16
  c->vadd_bc(DEST::y, BC::x, vf5, vf5, vf5);        // vaddx.y vf5, vf5, vf5
  c->vadd_bc(DEST::y, BC::x, vf6, vf6, vf6);        // vaddx.y vf6, vf6, vf6
  c->vadd_bc(DEST::y, BC::x, vf7, vf7, vf7);        // vaddx.y vf7, vf7, vf7
  c->vadd_bc(DEST::y, BC::z, vf5, vf5, vf5);        // vaddz.y vf5, vf5, vf5
  c->vadd_bc(DEST::y, BC::z, vf6, vf6, vf6);        // vaddz.y vf6, vf6, vf6
  c->vadd_bc(DEST::y, BC::z, vf7, vf7, vf7);        // vaddz.y vf7, vf7, vf7
  c->mov128_gpr_vf(t1, vf5);                        // qmfc2.i t1, vf5
  c->mov128_gpr_vf(t2, vf6);                        // qmfc2.i t2, vf6
  c->mov128_gpr_vf(v1, vf7);                        // qmfc2.i v1, vf7
  c->or_(t1, t1, t2);                               // or t1, t1, t2
  c->or_(v1, t1, v1);                               // or v1, t1, v1
  bc = ((s64)c->sgpr64(v1)) < 0;                    // bltz v1, L11
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_10;}                          // branch non-likely

  c->vopmula(vf8, vf16);                            // vopmula.xyz acc, vf8, vf16
  c->vopmsub(vf5, vf16, vf8);                       // vopmsub.xyz vf5, vf16, vf8
  c->vopmula(vf16, vf5);                            // vopmula.xyz acc, vf16, vf5
  c->vopmsub(vf5, vf5, vf16);                       // vopmsub.xyz vf5, vf5, vf16
  c->vadd(DEST::xyzw, vf5, vf5, vf12);              // vadd.xyzw vf5, vf5, vf12
  c->sqc2(vf5, 0, t0);                              // sqc2 vf5, 0(t0)
  //beq r0, r0, L15                                 // beq r0, r0, L15
  // nop                                            // sll r0, r0, 0
  goto block_15;                                    // branch always


block_10:
  c->load_symbol(t9, cache.collide_do_primitives);  // lw t9, collide-do-primitives(s7)
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->mov64(v1, v0);                                 // or v1, v0, r0
  //beq r0, r0, L15                                 // beq r0, r0, L15
  // nop                                            // sll r0, r0, 0
  goto block_15;                                    // branch always


block_11:
  bc = ((s64)c->sgpr64(t1)) < 0;                    // bltz t1, L14
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_14;}                          // branch non-likely


block_12:
  c->vsub(DEST::xyzw, vf9, vf14, vf13);             // vsub.xyzw vf9, vf14, vf13
  c->vsub(DEST::xyzw, vf10, vf14, vf11);            // vsub.xyzw vf10, vf14, vf11
  c->vopmula(vf13, vf14);                           // vopmula.xyz acc, vf13, vf14
  c->vopmsub(vf5, vf14, vf13);                      // vopmsub.xyz vf5, vf14, vf13
  c->vopmula(vf14, vf11);                           // vopmula.xyz acc, vf14, vf11
  c->vopmsub(vf6, vf11, vf14);                      // vopmsub.xyz vf6, vf11, vf14
  c->vopmula(vf9, vf10);                            // vopmula.xyz acc, vf9, vf10
  c->vopmsub(vf7, vf10, vf9);                       // vopmsub.xyz vf7, vf10, vf9
  c->vmul(DEST::xyzw, vf5, vf5, vf16);              // vmul.xyzw vf5, vf5, vf16
  c->vmul(DEST::xyzw, vf6, vf6, vf16);              // vmul.xyzw vf6, vf6, vf16
  c->vmul(DEST::xyzw, vf7, vf7, vf16);              // vmul.xyzw vf7, vf7, vf16
  c->vadd_bc(DEST::y, BC::x, vf5, vf5, vf5);        // vaddx.y vf5, vf5, vf5
  c->vadd_bc(DEST::y, BC::x, vf6, vf6, vf6);        // vaddx.y vf6, vf6, vf6
  c->vadd_bc(DEST::y, BC::x, vf7, vf7, vf7);        // vaddx.y vf7, vf7, vf7
  c->vadd_bc(DEST::y, BC::z, vf5, vf5, vf5);        // vaddz.y vf5, vf5, vf5
  c->vadd_bc(DEST::y, BC::z, vf6, vf6, vf6);        // vaddz.y vf6, vf6, vf6
  c->vadd_bc(DEST::y, BC::z, vf7, vf7, vf7);        // vaddz.y vf7, vf7, vf7
  c->mov128_gpr_vf(t1, vf5);                        // qmfc2.i t1, vf5
  c->mov128_gpr_vf(t2, vf6);                        // qmfc2.i t2, vf6
  c->mov128_gpr_vf(v1, vf7);                        // qmfc2.i v1, vf7
  c->or_(t1, t1, t2);                               // or t1, t1, t2
  c->or_(v1, t1, v1);                               // or v1, t1, v1
  bc = ((s64)c->sgpr64(v1)) < 0;                    // bltz v1, L11
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_10;}                          // branch non-likely

  c->vopmula(vf14, vf16);                           // vopmula.xyz acc, vf14, vf16
  c->vopmsub(vf5, vf16, vf14);                      // vopmsub.xyz vf5, vf16, vf14
  c->vopmula(vf16, vf5);                            // vopmula.xyz acc, vf16, vf5
  c->vopmsub(vf5, vf5, vf16);                       // vopmsub.xyz vf5, vf5, vf16
  c->vadd(DEST::xyzw, vf5, vf5, vf12);              // vadd.xyzw vf5, vf5, vf12
  c->sqc2(vf5, 0, t0);                              // sqc2 vf5, 0(t0)
  //beq r0, r0, L15                                 // beq r0, r0, L15
  c->addiu(v0, r0, 0);                              // addiu v0, r0, 0
  goto block_15;                                    // branch always


block_14:
  c->lui(v0, -13122);                               // lui v0, -13122
  c->ori(v0, v0, 48160);                            // ori v0, v0, 48160

block_15:
  c->ld(ra, 0, sp);                                 // ld ra, 0(sp)
  //jr ra                                           // jr ra
  c->daddiu(sp, sp, 16);                            // daddiu sp, sp, 16
  goto end_of_function;                             // return

  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
end_of_function:
  return c->gprs[v0].du64[0];
}

#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
/* The function in C (AI-assisted): the translation's float operations in its
 * order, with no ExecutionContext, for the lanes that reach a result. a0 the sphere's centre, a1 the
 * move, a2 the radius, a3 the triangle (three vertices), t0 the hit point, t1
 * the normal. An edge or corner hit still goes through collide-do-primitives,
 * called as the translation's jalr calls it.
 * Its first 256 calls also run the translation and compare the result and the
 * 32 bytes it writes (dc_msti_native: calls, checked, mismatches). */
}  // namespace moving_sphere_triangle_intersect
}  // namespace Mips2C::jak1
extern "C" {
volatile u32 dc_msti_native[3];
void dc_mips2c_direct(const char* name, bool (*direct)(const u64*, u64*));
int dc_mips2c_index(const char* name);
u64 dc_mips2c_run(unsigned index, const u64* args);
u64 dc_mips2c_run_translated(unsigned index, const u64* args);
}
namespace Mips2C::jak1 {
namespace moving_sphere_triangle_intersect {
static int msti_index = -1, msti_prims = -1;
typedef float __attribute__((may_alias)) msti_f;
static inline u32 msti_bits(float f) { u32 b; __builtin_memcpy(&b, &f, 4); return b; }
static inline void msti_load(float* d, u32 addr) {
  const msti_f* s = (const msti_f*)__builtin_assume_aligned((const void*)(uintptr_t)addr, 16);
  d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
}
static inline void msti_store(u32 addr, const float* v) {
  msti_f* d = (msti_f*)__builtin_assume_aligned((void*)(uintptr_t)addr, 16);
  d[0] = v[0]; d[1] = v[1]; d[2] = v[2]; d[3] = v[3];
}
static inline u32 msti_sign(float f) { return msti_bits(f) & 0x80000000u; }
/* collide-do-primitives as the translation's jalr calls it: through its
 * generic entry, five arguments, the float result's bits zero-extended. */
static inline u64 msti_edges(const u64* args) {
  const u64 call[8] = {args[0], args[1], args[2], args[3], args[4], 0, 0, 0};
  return (u32)dc_mips2c_run((unsigned)msti_prims, call);
}
/* The three edge tests along the normal (block 8 / block 12): true when the
 * y sum of each is non-negative. */
static inline bool msti_inside(float x0, float x1, float x2, const float* a, const float* c,
                               const float* n) {
  const float v9_0 = x0 - c[0], v9_1 = x1 - c[1], v9_2 = x2 - c[2];
  const float v10_0 = x0 - a[0], v10_1 = x1 - a[1], v10_2 = x2 - a[2];
  const float p0 = c[1] * x2 - x1 * c[2], p1 = c[2] * x0 - x2 * c[0], p2 = c[0] * x1 - x0 * c[1];
  const float q0 = x1 * a[2] - a[1] * x2, q1 = x2 * a[0] - a[2] * x0, q2 = x0 * a[1] - a[0] * x1;
  const float s0 = v9_1 * v10_2 - v10_1 * v9_2, s1 = v9_2 * v10_0 - v10_2 * v9_0,
              s2 = v9_0 * v10_1 - v10_0 * v9_1;
  const float e5 = (p1 * n[1] + p0 * n[0]) + p2 * n[2];
  const float e6 = (q1 * n[1] + q0 * n[0]) + q2 * n[2];
  const float e7 = (s1 * n[1] + s0 * n[0]) + s2 * n[2];
  return !(msti_sign(e5) | msti_sign(e6) | msti_sign(e7));
}
/* The hit point: N x (X x N) plus the second vertex; w is the box test's w
 * (times the normal's w, 1) plus the vertex's. */
static inline void msti_point(u32 out, float x0, float x1, float x2, const float* n, float w,
                              const float* b) {
  const float u0 = x1 * n[2] - n[1] * x2, u1 = x2 * n[0] - n[2] * x0, u2 = x0 * n[1] - n[0] * x1;
  float o[4];
  o[0] = (n[1] * u2 - u1 * n[2]) + b[0];
  o[1] = (n[2] * u0 - u2 * n[0]) + b[1];
  o[2] = (n[0] * u1 - u0 * n[1]) + b[2];
  o[3] = w + b[3];
  msti_store(out, o);
}
static u64 msti_native(const u64* args) {
  float P[4], M[4], A[4], B[4], C[4];
  msti_load(P, (u32)args[0]);
  msti_load(M, (u32)args[1]);
  msti_load(A, (u32)args[3]);
  msti_load(B, (u32)args[3] + 16);
  msti_load(C, (u32)args[3] + 32);
  float r;
  {
    const u32 rb = (u32)args[2];
    __builtin_memcpy(&r, &rb, 4);
  }
  float a[4], c[4], p[4], e[4];
  for (int i = 0; i < 4; ++i) {
    e[i] = (P[i] + M[i]) - B[i];
    a[i] = A[i] - B[i];
    c[i] = C[i] - B[i];
    p[i] = P[i] - B[i];
  }
  float v3[3], v5[3];
  for (int i = 0; i < 3; ++i) {
    const float lo = std::min(std::min(a[i], 0.f), c[i]);
    const float hi = std::max(std::max(a[i], 0.f), c[i]);
    v3[i] = hi - (std::min(p[i], e[i]) - r);
    v5[i] = (std::max(p[i], e[i]) + r) - lo;
  }
  if ((msti_bits(v3[0]) | msti_bits(v5[0]) | msti_bits(v3[1]) | msti_bits(v5[1]) |
       msti_bits(v5[2])) & 0x80000000u)
    return 0xffffffffccbebc20ull;
  float n[4];
  n[0] = c[1] * a[2] - a[1] * c[2];
  n[1] = c[2] * a[0] - a[2] * c[0];
  n[2] = c[0] * a[1] - a[0] * c[1];
  const float len2 = (n[0] * n[0] + n[1] * n[1]) + n[2] * n[2];
  float Q;
  {
    const float s = std::sqrt(std::abs(len2));
    Q = s == 0 ? 0.f : 1.f / s;
  }
  float m = (n[0] * M[0] + n[1] * M[1]) + n[2] * M[2];
  float y3 = ((0.f - n[1] * p[1]) - n[0] * p[0]) - n[2] * p[2];
  float x3 = 0.f * Q, x4 = 0.f * Q;
  n[0] = n[0] * Q;
  n[1] = n[1] * Q;
  n[2] = n[2] * Q;
  n[3] = 1.f;
  m = m * Q;
  float y4 = y3 * Q;
  y3 = y3 * Q;
  msti_store((u32)args[5], n);
  Q = 1.f / m;
  y3 = y3 + r;
  y4 = y4 - r;
  x3 = x3 * Q;
  y3 = y3 * Q;
  x4 = x4 * Q;
  y4 = y4 * Q;
  const u64 b3 = (u64)msti_bits(x3) | ((u64)msti_bits(y3) << 32);
  const u64 b4 = (u64)msti_bits(x4) | ((u64)msti_bits(y4) << 32);
  /* the box test's w, for a hit point's w */
  const float lw = std::min(std::min(a[3], 1.f), c[3]);
  const float w = (std::max(p[3], e[3]) + r) - lw;
  if ((s64)b3 < 0 || (s64)b4 < 0) {
    if ((s64)b3 < 0 && (s64)b4 < 0) return 0xffffffffccbebc20ull;
    if (!msti_inside(p[0], p[1], p[2], a, c, n)) return msti_edges(args);
    msti_point((u32)args[4], p[0], p[1], p[2], n, w, B);
    return 0;
  }
  const float t = (s64)(b3 - b4) < 0 ? y3 : y4;
  if (!msti_sign(t - 1.f)) return 0xffffffffccbebc20ull;
  const float x0 = p[0] + M[0] * t, x1 = p[1] + M[1] * t, x2 = p[2] + M[2] * t;
  if (!msti_inside(x0, x1, x2, a, c, n)) return msti_edges(args);
  msti_point((u32)args[4], x0, x1, x2, n, w, B);
  return (u64)(s64)(s32)msti_bits(t);
}
static bool direct(const u64* args, u64* result) {
  if (msti_prims < 0) {
    msti_prims = dc_mips2c_index("collide-do-primitives");
    msti_index = dc_mips2c_index("moving-sphere-triangle-intersect");
    if (msti_prims < 0 || msti_index < 0) { msti_prims = -1; return false; }
  }
  ++dc_msti_native[0];
  if (dc_msti_native[1] >= 256u) {
    *result = msti_native(args);
    return true;
  }
  ++dc_msti_native[1];
  u8* const point = (u8*)(uintptr_t)(u32)args[4];
  u8* const normal = (u8*)(uintptr_t)(u32)args[5];
  u8 before[32], mine[32];
  __builtin_memcpy(before, point, 16);
  __builtin_memcpy(before + 16, normal, 16);
  const u64 r = msti_native(args);
  __builtin_memcpy(mine, point, 16);
  __builtin_memcpy(mine + 16, normal, 16);
  __builtin_memcpy(point, before, 16);
  __builtin_memcpy(normal, before + 16, 16);
  *result = dc_mips2c_run_translated((unsigned)msti_index, args);
  if (r != *result || __builtin_memcmp(mine, point, 16) || __builtin_memcmp(mine + 16, normal, 16))
    ++dc_msti_native[2];
  return true;
}
#endif

void link() {
  cache.collide_do_primitives = intern_from_c("collide-do-primitives").c();
  gLinkedFunctionTable.reg("moving-sphere-triangle-intersect", execute, 512);
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  dc_mips2c_direct("moving-sphere-triangle-intersect", direct);
#endif
}

} // namespace moving_sphere_triangle_intersect
} // namespace Mips2C
