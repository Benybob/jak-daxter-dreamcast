
//--------------------------MIPS2C---------------------
// clang-format off
#include "game/mips2c/mips2c_private.h"
#include "game/kernel/jak1/kscheme.h"
using namespace jak1;
namespace Mips2C::jak1 {
namespace collide_probe_node {
struct Cache {
  void* collide_probe_stack; // *collide-probe-stack*
  void* collide_work; // *collide-work*
} cache;

u64 execute(void* ctxt) {
  auto* c = (ExecutionContext*)ctxt;
  bool bc = false;
  c->daddiu(sp, sp, -96);                           // daddiu sp, sp, -96
  c->sd(ra, 0, sp);                                 // sd ra, 0(sp)
  c->sq(s2, 16, sp);                                // sq s2, 16(sp)
  c->sq(s3, 32, sp);                                // sq s3, 32(sp)
  c->sq(s4, 48, sp);                                // sq s4, 48(sp)
  c->sq(s5, 64, sp);                                // sq s5, 64(sp)
  c->sq(gp, 80, sp);                                // sq gp, 80(sp)
  c->load_symbol(t0, cache.collide_work);           // lw t0, *collide-work*(s7)
  c->load_symbol(v1, cache.collide_probe_stack);    // lw v1, *collide-probe-stack*(s7)
  c->sw(a0, 0, v1);                                 // sw a0, 0(v1)
  c->daddiu(a0, v1, 8);                             // daddiu a0, v1, 8
  c->sh(a1, 4, v1);                                 // sh a1, 4(v1)
  c->addiu(a1, r0, 1);                              // addiu a1, r0, 1
  c->sh(a1, 6, v1);                                 // sh a1, 6(v1)
  c->lq(a1, 16, t0);                                // lq a1, 16(t0)
  c->lq(a3, 32, t0);                                // lq a3, 32(t0)
  c->lqc2(vf1, 48, t0);                             // lqc2 vf1, 48(t0)
  c->lqc2(vf2, 64, t0);                             // lqc2 vf2, 64(t0)
  c->lqc2(vf3, 80, t0);                             // lqc2 vf3, 80(t0)
  c->lqc2(vf4, 96, t0);                             // lqc2 vf4, 96(t0)
  c->lw(t0, 0, a2);                                 // lw t0, 0(a2)
  c->sll(t1, t0, 4);                                // sll t1, t0, 4
  c->addu(t1, t1, a2);                              // addu t1, t1, a2
  c->addiu(t1, t1, 16);                             // addiu t1, t1, 16

  block_1:
  bc = c->sgpr64(a0) == c->sgpr64(v1);              // beq a0, v1, L71
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_32;}                          // branch non-likely

  c->daddiu(a0, a0, -8);                            // daddiu a0, a0, -8
  c->lw(t2, 0, a0);                                 // lw t2, 0(a0)
  c->lhu(t3, 4, a0);                                // lhu t3, 4(a0)
  c->lhu(t4, 6, a0);                                // lhu t4, 6(a0)

  block_3:
  c->lqc2(vf5, 12, t2);                             // lqc2 vf5, 12(t2)
  c->lqc2(vf6, 44, t2);                             // lqc2 vf6, 44(t2)
  c->daddiu(t5, t3, -4);                            // daddiu t5, t3, -4
  c->lqc2(vf7, 76, t2);                             // lqc2 vf7, 76(t2)
  bc = ((s64)c->sgpr64(t5)) < 0;                    // bltz t5, L61
  c->lqc2(vf8, 108, t2);                            // lqc2 vf8, 108(t2)
  if (bc) {goto block_5;}                           // branch non-likely

  // Unknown instr: pref r0, 140, t2

  block_5:
  // Unknown instr: vcallms 0
  //  nop                        |  mulaw.xyzw ACC, vf04, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf4, vf0);
  //  nop                        |  maddax.xyzw ACC, vf01, vf05
  c->vmadda_bc(DEST::xyzw, BC::x, vf1, vf5);
  //  nop                        |  madday.xyzw ACC, vf02, vf05
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf5);
  //  nop                        |  maddz.xyz vf05, vf03, vf05
  c->vmadd_bc(DEST::xyz, BC::z, vf5, vf3, vf5);
  //  nop                        |  mulaw.xyzw ACC, vf04, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf4, vf0);
  //  nop                        |  maddax.xyzw ACC, vf01, vf06
  c->vmadda_bc(DEST::xyzw, BC::x, vf1, vf6);
  //  nop                        |  madday.xyzw ACC, vf02, vf06
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf6);
  //  nop                        |  maddz.xyz vf06, vf03, vf06
  c->vmadd_bc(DEST::xyz, BC::z, vf6, vf3, vf6);
  //  nop                        |  mulaw.xyzw ACC, vf04, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf4, vf0);
  //  nop                        |  maddax.xyzw ACC, vf01, vf07
  c->vmadda_bc(DEST::xyzw, BC::x, vf1, vf7);
  //  nop                        |  madday.xyzw ACC, vf02, vf07
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf7);
  //  nop                        |  maddz.xyz vf07, vf03, vf07
  c->vmadd_bc(DEST::xyz, BC::z, vf7, vf3, vf7);
  //  nop                        |  mulaw.xyzw ACC, vf04, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf4, vf0);
  //  nop                        |  maddax.xyzw ACC, vf01, vf08
  c->vmadda_bc(DEST::xyzw, BC::x, vf1, vf8);
  //  nop                        |  madday.xyzw ACC, vf02, vf08
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf8);
  //  nop                        |  maddz.xyz vf08, vf03, vf08
  c->vmadd_bc(DEST::xyz, BC::z, vf8, vf3, vf8);
  //  nop                        |  subw.xyz vf09, vf05, vf05
  c->vsub_bc(DEST::xyz, BC::w, vf9, vf5, vf5);
  //  nop                        |  subw.xyz vf11, vf06, vf06
  c->vsub_bc(DEST::xyz, BC::w, vf11, vf6, vf6);
  //  nop                        |  subw.xyz vf13, vf07, vf07
  c->vsub_bc(DEST::xyz, BC::w, vf13, vf7, vf7);
  //  nop                        |  subw.xyz vf15, vf08, vf08
  c->vsub_bc(DEST::xyz, BC::w, vf15, vf8, vf8);
  //  nop                        |  addw.xyz vf10, vf05, vf05
  c->vadd_bc(DEST::xyz, BC::w, vf10, vf5, vf5);
  //  nop                        |  addw.xyz vf12, vf06, vf06
  c->vadd_bc(DEST::xyz, BC::w, vf12, vf6, vf6);
  //  nop                        |  addw.xyz vf14, vf07, vf07
  c->vadd_bc(DEST::xyz, BC::w, vf14, vf7, vf7);
  //  nop                        |  addw.xyz vf16, vf08, vf08
  c->vadd_bc(DEST::xyz, BC::w, vf16, vf8, vf8);
  //  nop                        |  ftoi0.xyzw vf09, vf09
  c->vftoi0(DEST::xyzw, vf9, vf9);
  //  nop                        |  ftoi0.xyzw vf11, vf11
  c->vftoi0(DEST::xyzw, vf11, vf11);
  //  nop                        |  ftoi0.xyzw vf13, vf13
  c->vftoi0(DEST::xyzw, vf13, vf13);
  //  nop                        |  ftoi0.xyzw vf15, vf15
  c->vftoi0(DEST::xyzw, vf15, vf15);
  //  nop                        |  ftoi0.xyzw vf10, vf10
  c->vftoi0(DEST::xyzw, vf10, vf10);
  //  nop                        |  ftoi0.xyzw vf12, vf12
  c->vftoi0(DEST::xyzw, vf12, vf12);
  //  nop                        |  ftoi0.xyzw vf14, vf14 :e
  c->vftoi0(DEST::xyzw, vf14, vf14);
  //  nop                        |  ftoi0.xyzw vf16, vf16
  c->vftoi0(DEST::xyzw, vf16, vf16);
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(t5, vf9);                        // qmfc2.i t5, vf9
  c->mov128_gpr_vf(t6, vf10);                       // qmfc2.i t6, vf10
  c->mov128_gpr_vf(s2, vf11);                       // qmfc2.i s2, vf11
  c->mov128_gpr_vf(s3, vf12);                       // qmfc2.i s3, vf12
  c->mov128_gpr_vf(s4, vf13);                       // qmfc2.i s4, vf13
  c->mov128_gpr_vf(s5, vf14);                       // qmfc2.i s5, vf14
  c->mov128_gpr_vf(ra, vf15);                       // qmfc2.i ra, vf15
  c->mov128_gpr_vf(t9, vf16);                       // qmfc2.i t9, vf16
  c->pcgtw(t5, t5, a3);                             // pcgtw t5, t5, a3
  c->lw(t8, 4, t2);                                 // lw t8, 4(t2)
  c->pcgtw(t7, a1, t6);                             // pcgtw t7, a1, t6
  c->lw(t6, 36, t2);                                // lw t6, 36(t2)
  c->por(t5, t5, t7);                               // por t5, t5, t7
  c->lw(t7, 68, t2);                                // lw t7, 68(t2)
  c->ppach(gp, r0, t5);                             // ppach gp, r0, t5
  c->lw(t5, 100, t2);                               // lw t5, 100(t2)
  c->pcgtw(s2, s2, a3);                             // pcgtw s2, s2, a3
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(s3, a1, s3);                             // pcgtw s3, a1, s3
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(s3, s2, s3);                               // por s3, s2, s3
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(s3, r0, s3);                             // ppach s3, r0, s3
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(s4, s4, a3);                             // pcgtw s4, s4, a3
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(s5, a1, s5);                             // pcgtw s5, a1, s5
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(s5, s4, s5);                               // por s5, s4, s5
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(s5, r0, s5);                             // ppach s5, r0, s5
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(ra, ra, a3);                             // pcgtw ra, ra, a3
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t9, a1, t9);                             // pcgtw t9, a1, t9
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(t9, ra, t9);                               // por t9, ra, t9
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(t9, r0, t9);                             // ppach t9, r0, t9
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->dsll(s4, gp, 16);                              // dsll s4, gp, 16
  c->dsll(gp, s3, 16);                              // dsll gp, s3, 16
  c->dsll(ra, s5, 16);                              // dsll ra, s5, 16
  c->dsll(t9, t9, 16);                              // dsll t9, t9, 16
  bc = c->sgpr64(t4) == 0;                          // beq t4, r0, L66
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_19;}                          // branch non-likely

  bc = c->sgpr64(s4) != 0;                          // bne s4, r0, L62
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_8;}                           // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lbu(s5, 2, t2);                                // lbu s5, 2(t2)
  // nop                                            // sll r0, r0, 0
  c->lbu(s4, 3, t2);                                // lbu s4, 3(t2)
  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t8, -8, a0);                                // sw t8, -8(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(s5, -4, a0);                                // sh s5, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(s4, -2, a0);                                // sh s4, -2(a0)

  block_8:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L65
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_17;}                          // branch non-likely

  bc = c->sgpr64(gp) != 0;                          // bne gp, r0, L63
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_11;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lbu(t8, 34, t2);                               // lbu t8, 34(t2)
  // nop                                            // sll r0, r0, 0
  c->lbu(gp, 35, t2);                               // lbu gp, 35(t2)
  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t6, -8, a0);                                // sw t6, -8(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t8, -4, a0);                                // sh t8, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(gp, -2, a0);                                // sh gp, -2(a0)

  block_11:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L65
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_17;}                          // branch non-likely

  bc = c->sgpr64(ra) != 0;                          // bne ra, r0, L64
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_14;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lbu(t6, 66, t2);                               // lbu t6, 66(t2)
  // nop                                            // sll r0, r0, 0
  c->lbu(t8, 67, t2);                               // lbu t8, 67(t2)
  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t7, -8, a0);                                // sw t7, -8(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t6, -4, a0);                                // sh t6, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t8, -2, a0);                                // sh t8, -2(a0)

  block_14:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L65
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_17;}                          // branch non-likely

  bc = c->sgpr64(t9) != 0;                          // bne t9, r0, L65
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_17;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lbu(t6, 98, t2);                               // lbu t6, 98(t2)
  // nop                                            // sll r0, r0, 0
  c->lbu(t7, 99, t2);                               // lbu t7, 99(t2)
  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t5, -8, a0);                                // sw t5, -8(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t6, -4, a0);                                // sh t6, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t7, -2, a0);                                // sh t7, -2(a0)

  block_17:
  bc = ((s64)c->sgpr64(t3)) > 0;                    // bgtz t3, L60
  c->daddiu(t2, t2, 128);                           // daddiu t2, t2, 128
  if (bc) {goto block_3;}                           // branch non-likely

  //beq r0, r0, L59                                 // beq r0, r0, L59
  // nop                                            // sll r0, r0, 0
  goto block_1;                                     // branch always


  block_19:
  bc = c->sgpr64(s4) != 0;                          // bne s4, r0, L67
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_21;}                          // branch non-likely

  c->daddiu(t0, t0, 1);                             // daddiu t0, t0, 1
  c->sw(t8, 0, t1);                                 // sw t8, 0(t1)
  c->daddiu(t1, t1, 16);                            // daddiu t1, t1, 16
  c->sw(s7, -12, t1);                               // sw s7, -12(t1)

  block_21:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L70
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_30;}                          // branch non-likely

  bc = c->sgpr64(gp) != 0;                          // bne gp, r0, L68
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_24;}                          // branch non-likely

  c->daddiu(t0, t0, 1);                             // daddiu t0, t0, 1
  c->sw(t6, 0, t1);                                 // sw t6, 0(t1)
  c->daddiu(t1, t1, 16);                            // daddiu t1, t1, 16
  c->sw(s7, -12, t1);                               // sw s7, -12(t1)

  block_24:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L70
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_30;}                          // branch non-likely

  bc = c->sgpr64(ra) != 0;                          // bne ra, r0, L69
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_27;}                          // branch non-likely

  c->daddiu(t0, t0, 1);                             // daddiu t0, t0, 1
  c->sw(t7, 0, t1);                                 // sw t7, 0(t1)
  c->daddiu(t1, t1, 16);                            // daddiu t1, t1, 16
  c->sw(s7, -12, t1);                               // sw s7, -12(t1)

  block_27:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L70
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_30;}                          // branch non-likely

  bc = c->sgpr64(t9) != 0;                          // bne t9, r0, L70
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_30;}                          // branch non-likely

  c->daddiu(t0, t0, 1);                             // daddiu t0, t0, 1
  c->sw(t5, 0, t1);                                 // sw t5, 0(t1)
  c->daddiu(t1, t1, 16);                            // daddiu t1, t1, 16
  c->sw(s7, -12, t1);                               // sw s7, -12(t1)

  block_30:
  bc = ((s64)c->sgpr64(t3)) > 0;                    // bgtz t3, L60
  c->daddiu(t2, t2, 128);                           // daddiu t2, t2, 128
  if (bc) {goto block_3;}                           // branch non-likely

  //beq r0, r0, L59                                 // beq r0, r0, L59
  // nop                                            // sll r0, r0, 0
  goto block_1;                                     // branch always


  block_32:
  // nop                                            // sll r0, r0, 0
  c->sw(t0, 0, a2);                                 // sw t0, 0(a2)
  c->gprs[v0].du64[0] = 0;                          // or v0, r0, r0
  c->ld(ra, 0, sp);                                 // ld ra, 0(sp)
  c->lq(gp, 80, sp);                                // lq gp, 80(sp)
  c->lq(s5, 64, sp);                                // lq s5, 64(sp)
  c->lq(s4, 48, sp);                                // lq s4, 48(sp)
  c->lq(s3, 32, sp);                                // lq s3, 32(sp)
  c->lq(s2, 16, sp);                                // lq s2, 16(sp)
  //jr ra                                           // jr ra
  c->daddiu(sp, sp, 96);                            // daddiu sp, sp, 96
  goto end_of_function;                             // return

  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  end_of_function:
  return c->gprs[v0].du64[0];
}


#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
/* Dreamcast level ELF (AI-assisted): collide-probe-node in C, dc_run's direct
 * path. A walk of the probe's node tree on *collide-probe-stack*: each node's
 * children four at a time, each child's sphere (at +12) transformed by
 * *collide-work*'s matrix (acc = row4 * vf0.w, + row1 x, + row2 y, + row3 z,
 * each one binary32 operation, as the translation's ExecutionContext does it),
 * its box centre -+ radius truncated to integers (vftoi0) and tested against
 * the work's box in x, y and z (pcgtw, por, ppach and dsll drop w). An
 * overlapping child of an inner node is pushed; of a leaf node, appended to
 * the output list with #f. The count is decremented before it is tested, as
 * the translation does, so a group of four is always visited. The same memory
 * writes as the translation (the stack's entries, the list's entries and its
 * count). The first PROBE_CHECKED calls also run the translation from the same
 * memory and compare the list and the stack (dc_probe_node_native: calls,
 * checked, mismatches). */
}  // namespace collide_probe_node
}  // namespace Mips2C::jak1
extern "C" {
volatile u32 dc_probe_node_native[3];
u32 dc_mips2c_s7(void);
void dc_mips2c_direct(const char* name, bool (*direct)(const u64*, u64*));
}
namespace Mips2C::jak1 {
namespace collide_probe_node {
constexpr u32 PROBE_CHECKED = 256;
static volatile float probe_one = 1.f;
typedef u32 __attribute__((may_alias)) pw;
typedef u16 __attribute__((may_alias)) ph;
typedef s32 __attribute__((may_alias)) pi;
typedef float __attribute__((may_alias)) pf;
static inline u32 rw(u32 a) { return *(const pw*)(uintptr_t)a; }
/* the walk; returns the stack's highest end and the list's end, for the check */
static void walk(u32 root, u32 count0, u32 list, u32 false_v, u32* stack_end, u32* list_end) {
  const u32 work = *(const u32*)cache.collide_work, stack = *(const u32*)cache.collide_probe_stack;
  const pi* bmin = (const pi*)(uintptr_t)(work + 16);
  const pi* bmax = (const pi*)(uintptr_t)(work + 32);
  const pf* m = (const pf*)(uintptr_t)(work + 48);
  const float one = probe_one;
  s32 lo[3], hi[3];
  float r1[4], r2[4], r3[4], r4[4];
  for (int i = 0; i < 4; ++i) { r1[i] = m[i]; r2[i] = m[4 + i]; r3[i] = m[8 + i]; r4[i] = m[12 + i]; }
  for (int i = 0; i < 3; ++i) { lo[i] = bmin[i]; hi[i] = bmax[i]; }
  u32 top = stack, highest = stack;
  *(pw*)(uintptr_t)top = root;
  *(ph*)(uintptr_t)(top + 4) = (u16)count0;
  *(ph*)(uintptr_t)(top + 6) = 1;
  top += 8;
  if (top > highest) highest = top;
  s32 n_out = (s32)rw(list);
  u32 out = list + 16 + ((u32)n_out << 4);
  while (top != stack) {
    top -= 8;
    u32 node = rw(top);
    s64 left = *(const ph*)(uintptr_t)(top + 4);
    const u32 inner = *(const ph*)(uintptr_t)(top + 6);
    for (;;) {
      bool sep[4];
      _Pragma("GCC unroll 4")
      for (int k = 0; k < 4; ++k) {
        const pf* sp = (const pf*)(uintptr_t)(node + 12 + 32 * k);
        const float x = sp[0], y = sp[1], z = sp[2], r = sp[3];
        bool any = false;
        _Pragma("GCC unroll 3")
        for (int i = 0; i < 3; ++i) {
          float acc = r4[i] * one;
          acc = acc + r1[i] * x;
          acc = acc + r2[i] * y;
          const float c = acc + r3[i] * z;
          const s32 mn = (s32)(c - r), mx = (s32)(c + r);
          any = any || mn > hi[i] || lo[i] > mx;
        }
        sep[k] = any;
      }
      for (int k = 0; k < 4; ++k) {
        if (k && left == 0) break;
        --left;
        if (sep[k]) continue;
        const u32 child = node + 32 * k;
        if (inner) {
          *(pw*)(uintptr_t)top = rw(child + 4);
          *(ph*)(uintptr_t)(top + 4) = *(const u8*)(uintptr_t)(child + 2);
          *(ph*)(uintptr_t)(top + 6) = *(const u8*)(uintptr_t)(child + 3);
          top += 8;
          if (top > highest) highest = top;
        } else {
          ++n_out;
          *(pw*)(uintptr_t)out = rw(child + 4);
          *(pw*)(uintptr_t)(out + 4) = false_v;
          out += 16;
        }
      }
      if (left > 0) { node += 128; continue; }
      break;
    }
  }
  *(pw*)(uintptr_t)list = (u32)n_out;
  *stack_end = highest;
  *list_end = out;
}
enum { PROBE_LIST_BYTES = 4096, PROBE_STACK_BYTES = 2048 };
static u8 probe_list_before[PROBE_LIST_BYTES], probe_list_mine[PROBE_LIST_BYTES];
static u8 probe_stack_before[PROBE_STACK_BYTES], probe_stack_mine[PROBE_STACK_BYTES];
static bool direct(const u64* args, u64* result) {
  const u32 root = (u32)args[0], count0 = (u32)args[1], list = (u32)args[2], false_v = dc_mips2c_s7();
  const u32 stack = *(const u32*)cache.collide_probe_stack;
  u32 stack_end = 0, list_end = 0;
  *result = 0;
  ++dc_probe_node_native[0];
  if (dc_probe_node_native[1] >= PROBE_CHECKED) {
    walk(root, count0, list, false_v, &stack_end, &list_end);
    return true;
  }
  memcpy(probe_list_before, (const void*)(uintptr_t)list, PROBE_LIST_BYTES);
  memcpy(probe_stack_before, (const void*)(uintptr_t)stack, PROBE_STACK_BYTES);
  walk(root, count0, list, false_v, &stack_end, &list_end);
  if (list_end - list > PROBE_LIST_BYTES || stack_end - stack > PROBE_STACK_BYTES) return true;  /* beyond the check's copies */
  memcpy(probe_list_mine, (const void*)(uintptr_t)list, PROBE_LIST_BYTES);
  memcpy(probe_stack_mine, (const void*)(uintptr_t)stack, PROBE_STACK_BYTES);
  memcpy((void*)(uintptr_t)list, probe_list_before, PROBE_LIST_BYTES);
  memcpy((void*)(uintptr_t)stack, probe_stack_before, PROBE_STACK_BYTES);
  {
    static ExecutionContext ctx;
    static u8 ctx_stack[512] __attribute__((aligned(16)));
    memset(&ctx, 0, sizeof ctx);
    ctx.gprs[a0].du64[0] = args[0];
    ctx.gprs[a1].du64[0] = args[1];
    ctx.gprs[a2].du64[0] = args[2];
    ctx.gprs[a3].du64[0] = args[3];
    ctx.gprs[s7].du64[0] = false_v;
    ctx.gprs[sp].du64[0] = (uintptr_t)(ctx_stack + sizeof ctx_stack);
    execute(&ctx);
  }
  ++dc_probe_node_native[1];
  if (memcmp(probe_list_mine, (const void*)(uintptr_t)list, list_end - list) ||
      memcmp(probe_stack_mine, (const void*)(uintptr_t)stack, stack_end - stack))
    ++dc_probe_node_native[2];
  return true;
}
#endif

void link() {
  cache.collide_probe_stack = intern_from_c("*collide-probe-stack*").c();
  cache.collide_work = intern_from_c("*collide-work*").c();
  gLinkedFunctionTable.reg("collide-probe-node", execute, 256);
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  dc_mips2c_direct("collide-probe-node", direct);
#endif
}

} // namespace collide_probe_node
} // namespace Mips2C

//--------------------------MIPS2C---------------------
#include "game/mips2c/mips2c_private.h"

namespace Mips2C::jak1 {
namespace collide_probe_instance_tie {
struct Cache {
  void* collide_probe_stack; // *collide-probe-stack*
  void* collide_work; // *collide-work*
} cache;

u64 execute(void* ctxt) {
  auto* c = (ExecutionContext*)ctxt;
  bool bc = false;
  c->daddiu(sp, sp, -80);                           // daddiu sp, sp, -80
  c->sd(ra, 0, sp);                                 // sd ra, 0(sp)
  c->sq(s3, 16, sp);                                // sq s3, 16(sp)
  c->sq(s4, 32, sp);                                // sq s4, 32(sp)
  c->sq(s5, 48, sp);                                // sq s5, 48(sp)
  c->sq(gp, 64, sp);                                // sq gp, 64(sp)
  c->load_symbol(t2, cache.collide_work);           // lw t2, *collide-work*(s7)
  c->load_symbol(v1, cache.collide_probe_stack);    // lw v1, *collide-probe-stack*(s7)
  c->sw(a0, 0, v1);                                 // sw a0, 0(v1)
  c->daddiu(a0, v1, 8);                             // daddiu a0, v1, 8
  c->sh(a1, 4, v1);                                 // sh a1, 4(v1)
  c->sh(a3, 6, v1);                                 // sh a3, 6(v1)
  c->addiu(a1, r0, 0);                              // addiu a1, r0, 0
  c->addiu(a3, r0, 0);                              // addiu a3, r0, 0
  c->lq(t0, 16, t2);                                // lq t0, 16(t2)
  c->lq(t1, 32, t2);                                // lq t1, 32(t2)
  c->lqc2(vf1, 48, t2);                             // lqc2 vf1, 48(t2)
  c->lqc2(vf2, 64, t2);                             // lqc2 vf2, 64(t2)
  c->lqc2(vf3, 80, t2);                             // lqc2 vf3, 80(t2)
  c->lqc2(vf4, 96, t2);                             // lqc2 vf4, 96(t2)

  block_1:
  bc = c->sgpr64(a0) == c->sgpr64(v1);              // beq a0, v1, L55
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_59;}                          // branch non-likely

  c->daddiu(a0, a0, -8);                            // daddiu a0, a0, -8
  c->lw(t4, 0, a0);                                 // lw t4, 0(a0)
  c->lh(t2, 6, a0);                                 // lh t2, 6(a0)
  c->lhu(t3, 4, a0);                                // lhu t3, 4(a0)
  bc = ((s64)c->sgpr64(t2)) < 0;                    // bltz t2, L45
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_36;}                          // branch non-likely


  block_3:
  bc = c->sgpr64(t2) == 0;                          // beq t2, r0, L34
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_7;}                           // branch non-likely

  c->lqc2(vf5, 12, t4);                             // lqc2 vf5, 12(t4)
  c->daddiu(a3, a3, 1);                             // daddiu a3, a3, 1
  c->lqc2(vf6, 44, t4);                             // lqc2 vf6, 44(t4)
  c->daddiu(t5, t3, -4);                            // daddiu t5, t3, -4
  c->lqc2(vf7, 76, t4);                             // lqc2 vf7, 76(t4)
  bc = ((s64)c->sgpr64(t5)) < 0;                    // bltz t5, L33
  c->lqc2(vf8, 108, t4);                            // lqc2 vf8, 108(t4)
  if (bc) {goto block_6;}                           // branch non-likely

  // Unknown instr: pref r0, 140, t4

  block_6:
  //beq r0, r0, L35                                 // beq r0, r0, L35
  // nop                                            // sll r0, r0, 0
  goto block_9;                                     // branch always


  block_7:
  c->lqc2(vf5, 12, t4);                             // lqc2 vf5, 12(t4)
  c->daddiu(a1, a1, 1);                             // daddiu a1, a1, 1
  c->lqc2(vf6, 76, t4);                             // lqc2 vf6, 76(t4)
  c->daddiu(t5, t3, -4);                            // daddiu t5, t3, -4
  c->lqc2(vf7, 140, t4);                            // lqc2 vf7, 140(t4)
  bc = ((s64)c->sgpr64(t5)) < 0;                    // bltz t5, L35
  c->lqc2(vf8, 204, t4);                            // lqc2 vf8, 204(t4)
  if (bc) {goto block_9;}                           // branch non-likely

  // Unknown instr: pref r0, 268, t4
  // Unknown instr: pref r0, 396, t4

  block_9:
  // Unknown instr: vcallms 0
  // fmt::print("vcallms 0\n");
  //  nop                        |  mulaw.xyzw ACC, vf04, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf4, vf0);
  //  nop                        |  maddax.xyzw ACC, vf01, vf05
  c->vmadda_bc(DEST::xyzw, BC::x, vf1, vf5);
  //  nop                        |  madday.xyzw ACC, vf02, vf05
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf5);
  //  nop                        |  maddz.xyz vf05, vf03, vf05
  c->vmadd_bc(DEST::xyz, BC::z, vf5, vf3, vf5);
  //  nop                        |  mulaw.xyzw ACC, vf04, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf4, vf0);
  //  nop                        |  maddax.xyzw ACC, vf01, vf06
  c->vmadda_bc(DEST::xyzw, BC::x, vf1, vf6);
  //  nop                        |  madday.xyzw ACC, vf02, vf06
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf6);
  //  nop                        |  maddz.xyz vf06, vf03, vf06
  c->vmadd_bc(DEST::xyz, BC::z, vf6, vf3, vf6);
  //  nop                        |  mulaw.xyzw ACC, vf04, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf4, vf0);
  //  nop                        |  maddax.xyzw ACC, vf01, vf07
  c->vmadda_bc(DEST::xyzw, BC::x, vf1, vf7);
  //  nop                        |  madday.xyzw ACC, vf02, vf07
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf7);
  //  nop                        |  maddz.xyz vf07, vf03, vf07
  c->vmadd_bc(DEST::xyz, BC::z, vf7, vf3, vf7);
  //  nop                        |  mulaw.xyzw ACC, vf04, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf4, vf0);
  //  nop                        |  maddax.xyzw ACC, vf01, vf08
  c->vmadda_bc(DEST::xyzw, BC::x, vf1, vf8);
  //  nop                        |  madday.xyzw ACC, vf02, vf08
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf8);
  //  nop                        |  maddz.xyz vf08, vf03, vf08
  c->vmadd_bc(DEST::xyz, BC::z, vf8, vf3, vf8);
  //  nop                        |  subw.xyz vf09, vf05, vf05
  c->vsub_bc(DEST::xyz, BC::w, vf9, vf5, vf5);
  //  nop                        |  subw.xyz vf11, vf06, vf06
  c->vsub_bc(DEST::xyz, BC::w, vf11, vf6, vf6);
  //  nop                        |  subw.xyz vf13, vf07, vf07
  c->vsub_bc(DEST::xyz, BC::w, vf13, vf7, vf7);
  //  nop                        |  subw.xyz vf15, vf08, vf08
  c->vsub_bc(DEST::xyz, BC::w, vf15, vf8, vf8);
  //  nop                        |  addw.xyz vf10, vf05, vf05
  c->vadd_bc(DEST::xyz, BC::w, vf10, vf5, vf5);
  //  nop                        |  addw.xyz vf12, vf06, vf06
  c->vadd_bc(DEST::xyz, BC::w, vf12, vf6, vf6);
  //  nop                        |  addw.xyz vf14, vf07, vf07
  c->vadd_bc(DEST::xyz, BC::w, vf14, vf7, vf7);
  //  nop                        |  addw.xyz vf16, vf08, vf08
  c->vadd_bc(DEST::xyz, BC::w, vf16, vf8, vf8);
  //  nop                        |  ftoi0.xyzw vf09, vf09
  c->vftoi0(DEST::xyzw, vf9, vf9);
  //  nop                        |  ftoi0.xyzw vf11, vf11
  c->vftoi0(DEST::xyzw, vf11, vf11);
  //  nop                        |  ftoi0.xyzw vf13, vf13
  c->vftoi0(DEST::xyzw, vf13, vf13);
  //  nop                        |  ftoi0.xyzw vf15, vf15
  c->vftoi0(DEST::xyzw, vf15, vf15);
  //  nop                        |  ftoi0.xyzw vf10, vf10
  c->vftoi0(DEST::xyzw, vf10, vf10);
  //  nop                        |  ftoi0.xyzw vf12, vf12
  c->vftoi0(DEST::xyzw, vf12, vf12);
  //  nop                        |  ftoi0.xyzw vf14, vf14 :e
  c->vftoi0(DEST::xyzw, vf14, vf14);
  //  nop                        |  ftoi0.xyzw vf16, vf16
  c->vftoi0(DEST::xyzw, vf16, vf16);
  c->mov128_gpr_vf(s5, vf9);                        // qmfc2.i s5, vf9
  c->mov128_gpr_vf(t7, vf10);                       // qmfc2.i t7, vf10
  c->mov128_gpr_vf(gp, vf11);                       // qmfc2.i gp, vf11
  c->mov128_gpr_vf(ra, vf12);                       // qmfc2.i ra, vf12
  c->mov128_gpr_vf(t9, vf13);                       // qmfc2.i t9, vf13
  c->mov128_gpr_vf(t8, vf14);                       // qmfc2.i t8, vf14
  c->mov128_gpr_vf(t6, vf15);                       // qmfc2.i t6, vf15
  c->mov128_gpr_vf(t5, vf16);                       // qmfc2.i t5, vf16
  // nop                                            // sll r0, r0, 0
  c->pcgtw(s5, s5, t1);                             // pcgtw s5, s5, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t7, t0, t7);                             // pcgtw t7, t0, t7
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(t7, s5, t7);                               // por t7, s5, t7
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(t7, r0, t7);                             // ppach t7, r0, t7
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(gp, gp, t1);                             // pcgtw gp, gp, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(ra, t0, ra);                             // pcgtw ra, t0, ra
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(ra, gp, ra);                               // por ra, gp, ra
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(ra, r0, ra);                             // ppach ra, r0, ra
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t9, t9, t1);                             // pcgtw t9, t9, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t8, t0, t8);                             // pcgtw t8, t0, t8
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(t8, t9, t8);                               // por t8, t9, t8
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(t8, r0, t8);                             // ppach t8, r0, t8
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t6, t6, t1);                             // pcgtw t6, t6, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t5, t0, t5);                             // pcgtw t5, t0, t5
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(t5, t6, t5);                               // por t5, t6, t5
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(t5, r0, t5);                             // ppach t5, r0, t5
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->dsll(t9, t7, 16);                              // dsll t9, t7, 16
  c->dsll(t7, ra, 16);                              // dsll t7, ra, 16
  c->dsll(t6, t8, 16);                              // dsll t6, t8, 16
  c->dsll(t5, t5, 16);                              // dsll t5, t5, 16
  bc = c->sgpr64(t2) == 0;                          // beq t2, r0, L40
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_23;}                          // branch non-likely

  bc = c->sgpr64(t9) != 0;                          // bne t9, r0, L36
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_12;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t8, 4, t4);                                 // lw t8, 4(t4)
  // nop                                            // sll r0, r0, 0
  c->lbu(t9, 2, t4);                                // lbu t9, 2(t4)
  // nop                                            // sll r0, r0, 0
  c->lbu(ra, 3, t4);                                // lbu ra, 3(t4)
  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t8, -8, a0);                                // sw t8, -8(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t9, -4, a0);                                // sh t9, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(ra, -2, a0);                                // sh ra, -2(a0)

  block_12:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L39
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_21;}                          // branch non-likely

  bc = c->sgpr64(t7) != 0;                          // bne t7, r0, L37
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_15;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t7, 36, t4);                                // lw t7, 36(t4)
  // nop                                            // sll r0, r0, 0
  c->lbu(t8, 34, t4);                               // lbu t8, 34(t4)
  // nop                                            // sll r0, r0, 0
  c->lbu(t9, 35, t4);                               // lbu t9, 35(t4)
  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t7, -8, a0);                                // sw t7, -8(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t8, -4, a0);                                // sh t8, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t9, -2, a0);                                // sh t9, -2(a0)

  block_15:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L39
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_21;}                          // branch non-likely

  bc = c->sgpr64(t6) != 0;                          // bne t6, r0, L38
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_18;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t6, 68, t4);                                // lw t6, 68(t4)
  // nop                                            // sll r0, r0, 0
  c->lbu(t7, 66, t4);                               // lbu t7, 66(t4)
  // nop                                            // sll r0, r0, 0
  c->lbu(t8, 67, t4);                               // lbu t8, 67(t4)
  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t6, -8, a0);                                // sw t6, -8(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t7, -4, a0);                                // sh t7, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t8, -2, a0);                                // sh t8, -2(a0)

  block_18:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L39
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_21;}                          // branch non-likely

  bc = c->sgpr64(t5) != 0;                          // bne t5, r0, L39
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_21;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t5, 100, t4);                               // lw t5, 100(t4)
  // nop                                            // sll r0, r0, 0
  c->lbu(t6, 98, t4);                               // lbu t6, 98(t4)
  // nop                                            // sll r0, r0, 0
  c->lbu(t7, 99, t4);                               // lbu t7, 99(t4)
  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t5, -8, a0);                                // sw t5, -8(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t6, -4, a0);                                // sh t6, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t7, -2, a0);                                // sh t7, -2(a0)

  block_21:
  bc = ((s64)c->sgpr64(t3)) > 0;                    // bgtz t3, L32
  c->daddiu(t4, t4, 128);                           // daddiu t4, t4, 128
  if (bc) {goto block_3;}                           // branch non-likely

  //beq r0, r0, L31                                 // beq r0, r0, L31
  // nop                                            // sll r0, r0, 0
  goto block_1;                                     // branch always


  block_23:
  bc = c->sgpr64(t9) != 0;                          // bne t9, r0, L41
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_25;}                          // branch non-likely

  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t4, -8, a0);                                // sw t4, -8(a0)
  c->daddiu(t8, r0, -1);                            // daddiu t8, r0, -1
  c->sh(r0, -4, a0);                                // sh r0, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t8, -2, a0);                                // sh t8, -2(a0)

  block_25:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L44
  c->daddiu(t4, t4, 64);                            // daddiu t4, t4, 64
  if (bc) {goto block_34;}                          // branch non-likely

  bc = c->sgpr64(t7) != 0;                          // bne t7, r0, L42
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_28;}                          // branch non-likely

  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t4, -8, a0);                                // sw t4, -8(a0)
  c->daddiu(t7, r0, -1);                            // daddiu t7, r0, -1
  c->sh(r0, -4, a0);                                // sh r0, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t7, -2, a0);                                // sh t7, -2(a0)

  block_28:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L44
  c->daddiu(t4, t4, 64);                            // daddiu t4, t4, 64
  if (bc) {goto block_34;}                          // branch non-likely

  bc = c->sgpr64(t6) != 0;                          // bne t6, r0, L43
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_31;}                          // branch non-likely

  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t4, -8, a0);                                // sw t4, -8(a0)
  c->daddiu(t6, r0, -1);                            // daddiu t6, r0, -1
  c->sh(r0, -4, a0);                                // sh r0, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t6, -2, a0);                                // sh t6, -2(a0)

  block_31:
  bc = c->sgpr64(t3) == 0;                          // beq t3, r0, L44
  c->daddiu(t4, t4, 64);                            // daddiu t4, t4, 64
  if (bc) {goto block_34;}                          // branch non-likely

  bc = c->sgpr64(t5) != 0;                          // bne t5, r0, L44
  c->daddiu(t3, t3, -1);                            // daddiu t3, t3, -1
  if (bc) {goto block_34;}                          // branch non-likely

  c->daddiu(a0, a0, 8);                             // daddiu a0, a0, 8
  c->sw(t4, -8, a0);                                // sw t4, -8(a0)
  c->daddiu(t5, r0, -1);                            // daddiu t5, r0, -1
  c->sh(r0, -4, a0);                                // sh r0, -4(a0)
  // nop                                            // sll r0, r0, 0
  c->sh(t5, -2, a0);                                // sh t5, -2(a0)

  block_34:
  bc = ((s64)c->sgpr64(t3)) > 0;                    // bgtz t3, L32
  c->daddiu(t4, t4, 64);                            // daddiu t4, t4, 64
  if (bc) {goto block_3;}                           // branch non-likely

  //beq r0, r0, L31                                 // beq r0, r0, L31
  // nop                                            // sll r0, r0, 0
  goto block_1;                                     // branch always


  block_36:
  c->mov64(t2, t4);                                 // or t2, t4, r0
  c->lhu(t4, 42, t4);                               // lhu t4, 42(t4)
  // nop                                            // sll r0, r0, 0
  c->lw(t3, 8, t2);                                 // lw t3, 8(t2)
  bc = c->sgpr64(t4) != 0;                          // bne t4, r0, L54
  c->lhu(t4, 34, t2);                               // lhu t4, 34(t2)
  if (bc) {goto block_58;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t6, 136, t3);                               // lw t6, 136(t3)
  // nop                                            // sll r0, r0, 0
  c->lq(t3, 44, t2);                                // lq t3, 44(t2)
  bc = c->sgpr64(t6) == 0;                          // beq t6, r0, L54
  c->lq(t5, 28, t2);                                // lq t5, 28(t2)
  if (bc) {goto block_58;}                          // branch non-likely

  c->pextlw(t4, t4, t4);                            // pextlw t4, t4, t4
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcpyld(t4, t4, t4);                            // pcpyld t4, t4, t4
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcpyud(t8, t3, r0);                            // pcpyud t8, t3, r0
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcpyud(t7, t5, r0);                            // pcpyud t7, t5, r0
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pextlh(t8, t8, r0);                            // pextlh t8, t8, r0
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->psraw(t8, t8, 10);                             // psraw t8, t8, 10
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pextlh(t9, t5, r0);                            // pextlh t9, t5, r0
  c->lhu(t5, 2, t6);                                // lhu t5, 2(t6)
  c->psraw(t9, t9, 16);                             // psraw t9, t9, 16
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pextlh(t7, t7, r0);                            // pextlh t7, t7, r0
  c->mov128_vf_gpr(vf20, t8);                       // qmtc2.i vf20, t8
  c->psraw(t7, t7, 16);                             // psraw t7, t7, 16
  c->mov128_vf_gpr(vf17, t9);                       // qmtc2.i vf17, t9
  c->pextlh(t3, t3, r0);                            // pextlh t3, t3, r0
  c->mov128_vf_gpr(vf18, t7);                       // qmtc2.i vf18, t7
  c->psraw(t3, t3, 16);                             // psraw t3, t3, 16
  c->lqc2(vf23, 12, t2);                            // lqc2 vf23, 12(t2)
  c->mov128_vf_gpr(vf19, t3);                       // qmtc2.i vf19, t3
  c->lw(t3, 0, a2);                                 // lw t3, 0(a2)
  c->mov128_vf_gpr(vf21, t4);                       // qmtc2.i vf21, t4
  c->daddiu(t7, t5, -4);                            // daddiu t7, t5, -4
  // Unknown instr: vcallms 32
  //  nop                        |  ftoi0.xyzw vf16, vf16
  c->vftoi0(DEST::xyzw, vf16, vf16);
  //  nop                        |  itof0.xyzw vf20, vf20
  c->vitof0(DEST::xyzw, vf20, vf20);
  //  nop                        |  itof12.xyzw vf17, vf17
  c->vitof12(DEST::xyzw, vf17, vf17);
  //  nop                        |  itof12.xyzw vf18, vf18
  c->vitof12(DEST::xyzw, vf18, vf18);
  //  nop                        |  itof12.xyzw vf19, vf19
  c->vitof12(DEST::xyzw, vf19, vf19);
  //  nop                        |  add.xyz vf20, vf20, vf23
  c->vadd(DEST::xyz, vf20, vf20, vf23);
  //  nop                        |  itof12.xyzw vf21, vf21
  c->vitof12(DEST::xyzw, vf21, vf21);
  //  nop                        |  mulax.xyzw ACC, vf01, vf20
  c->vmula_bc(DEST::xyzw, BC::x, vf1, vf20);
  //  nop                        |  madday.xyzw ACC, vf02, vf20
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf20);
  //  nop                        |  maddaz.xyzw ACC, vf03, vf20
  c->vmadda_bc(DEST::xyzw, BC::z, vf3, vf20);
  //  nop                        |  maddw.xyz vf20, vf04, vf00
  c->vmadd_bc(DEST::xyz, BC::w, vf20, vf4, vf0);
  //  nop                        |  mulax.xyzw ACC, vf01, vf17
  c->vmula_bc(DEST::xyzw, BC::x, vf1, vf17);
  //  nop                        |  madday.xyzw ACC, vf02, vf17
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf17);
  //  nop                        |  maddaz.xyzw ACC, vf03, vf17
  c->vmadda_bc(DEST::xyzw, BC::z, vf3, vf17);
  //  nop                        |  maddx.xyz vf17, vf04, vf00
  c->vmadd_bc(DEST::xyz, BC::x, vf17, vf4, vf0);
  //  nop                        |  mulax.xyzw ACC, vf01, vf18
  c->vmula_bc(DEST::xyzw, BC::x, vf1, vf18);
  //  nop                        |  madday.xyzw ACC, vf02, vf18
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf18);
  //  nop                        |  maddaz.xyzw ACC, vf03, vf18
  c->vmadda_bc(DEST::xyzw, BC::z, vf3, vf18);
  //  nop                        |  maddx.xyz vf18, vf04, vf00
  c->vmadd_bc(DEST::xyz, BC::x, vf18, vf4, vf0);
  //  nop                        |  mulax.xyzw ACC, vf01, vf19
  c->vmula_bc(DEST::xyzw, BC::x, vf1, vf19);
  //  nop                        |  madday.xyzw ACC, vf02, vf19
  c->vmadda_bc(DEST::xyzw, BC::y, vf2, vf19);
  //  nop                        |  maddaz.xyzw ACC, vf03, vf19 :e
  c->vmadda_bc(DEST::xyzw, BC::z, vf3, vf19);
  //  nop                        |  maddx.xyz vf19, vf04, vf00
  c->vmadd_bc(DEST::xyz, BC::x, vf19, vf4, vf0);

  c->sll(t4, t3, 4);                                // sll t4, t3, 4
  c->addu(t4, t4, a2);                              // addu t4, t4, a2
  c->addu(t5, t5, r0);                              // addu t5, t5, r0
  c->addiu(t4, t4, 16);                             // addiu t4, t4, 16
  c->daddiu(t6, t6, 32);                            // daddiu t6, t6, 32
  bc = ((s64)c->sgpr64(t7)) < 0;                    // bltz t7, L52
  c->lq(t7, 12, t6);                                // lq t7, 12(t6)
  if (bc) {goto block_54;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lq(t8, 44, t6);                                // lq t8, 44(t6)
  // nop                                            // sll r0, r0, 0
  c->lq(t9, 76, t6);                                // lq t9, 76(t6)
  // nop                                            // sll r0, r0, 0
  c->lq(ra, 108, t6);                               // lq ra, 108(t6)
  // nop                                            // sll r0, r0, 0
  c->mov128_vf_gpr(vf5, t7);                        // qmtc2.ni vf5, t7
  // nop                                            // sll r0, r0, 0
  c->mov128_vf_gpr(vf6, t8);                        // qmtc2.ni vf6, t8
  // nop                                            // sll r0, r0, 0
  c->mov128_vf_gpr(vf7, t9);                        // qmtc2.ni vf7, t9
  // nop                                            // sll r0, r0, 0
  c->mov128_vf_gpr(vf8, ra);                        // qmtc2.ni vf8, ra


  block_40:
  // Unknown instr: vcallms 54
  // fmt::print("vcallms54\n");
  //  nop                        |  mulaw.xyzw ACC, vf20, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf20, vf0);
  //  nop                        |  maddax.xyzw ACC, vf17, vf05
  c->vmadda_bc(DEST::xyzw, BC::x, vf17, vf5);
  //  nop                        |  madday.xyzw ACC, vf18, vf05
  c->vmadda_bc(DEST::xyzw, BC::y, vf18, vf5);
  //  nop                        |  maddz.xyzw vf09, vf19, vf05
  c->vmadd_bc(DEST::xyzw, BC::z, vf9, vf19, vf5);
  //  nop                        |  mulaw.xyzw ACC, vf20, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf20, vf0);
  //  nop                        |  maddax.xyzw ACC, vf17, vf06
  c->vmadda_bc(DEST::xyzw, BC::x, vf17, vf6);
  //  nop                        |  madday.xyzw ACC, vf18, vf06
  c->vmadda_bc(DEST::xyzw, BC::y, vf18, vf6);
  //  nop                        |  maddz.xyzw vf11, vf19, vf06
  c->vmadd_bc(DEST::xyzw, BC::z, vf11, vf19, vf6);
  //  nop                        |  mulaw.xyzw ACC, vf20, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf20, vf0);
  //  nop                        |  maddax.xyzw ACC, vf17, vf07
  c->vmadda_bc(DEST::xyzw, BC::x, vf17, vf7);
  //  nop                        |  madday.xyzw ACC, vf18, vf07
  c->vmadda_bc(DEST::xyzw, BC::y, vf18, vf7);
  //  nop                        |  maddz.xyzw vf13, vf19, vf07
  c->vmadd_bc(DEST::xyzw, BC::z, vf13, vf19, vf7);
  //  nop                        |  mulaw.xyzw ACC, vf20, vf00
  c->vmula_bc(DEST::xyzw, BC::w, vf20, vf0);
  //  nop                        |  maddax.xyzw ACC, vf17, vf08
  c->vmadda_bc(DEST::xyzw, BC::x, vf17, vf8);
  //  nop                        |  madday.xyzw ACC, vf18, vf08
  c->vmadda_bc(DEST::xyzw, BC::y, vf18, vf8);
  //  nop                        |  maddz.xyzw vf15, vf19, vf08
  c->vmadd_bc(DEST::xyzw, BC::z, vf15, vf19, vf8);
  //  nop                        |  mulw.x vf22, vf21, vf05
  c->vmul_bc(DEST::x, BC::w, vf22, vf21, vf5);
  //  nop                        |  mulw.y vf22, vf21, vf06
  c->vmul_bc(DEST::y, BC::w, vf22, vf21, vf6);
  //  nop                        |  mulw.z vf22, vf21, vf07
  c->vmul_bc(DEST::z, BC::w, vf22, vf21, vf7);
  //  nop                        |  mulw.w vf22, vf21, vf08
  c->vmul_bc(DEST::w, BC::w, vf22, vf21, vf8);
  //  nop                        |  addx.xyz vf10, vf09, vf22
  c->vadd_bc(DEST::xyz, BC::x, vf10, vf9, vf22);
  //  nop                        |  subx.xyz vf09, vf09, vf22
  c->vsub_bc(DEST::xyz, BC::x, vf9, vf9, vf22);
  //  nop                        |  addy.xyz vf12, vf11, vf22
  c->vadd_bc(DEST::xyz, BC::y, vf12, vf11, vf22);
  //  nop                        |  suby.xyz vf11, vf11, vf22
  c->vsub_bc(DEST::xyz, BC::y, vf11, vf11, vf22);
  //  nop                        |  addz.xyz vf14, vf13, vf22
  c->vadd_bc(DEST::xyz, BC::z, vf14, vf13, vf22);
  //  nop                        |  subz.xyz vf13, vf13, vf22
  c->vsub_bc(DEST::xyz, BC::z, vf13, vf13, vf22);
  //  nop                        |  addw.xyz vf16, vf15, vf22
  c->vadd_bc(DEST::xyz, BC::w, vf16, vf15, vf22);
  //  nop                        |  subw.xyz vf15, vf15, vf22
  c->vsub_bc(DEST::xyz, BC::w, vf15, vf15, vf22);
  //  nop                        |  ftoi0.xyzw vf10, vf10
  c->vftoi0(DEST::xyzw, vf10, vf10);
  //  nop                        |  ftoi0.xyzw vf09, vf09
  c->vftoi0(DEST::xyzw, vf9, vf9);
  //  nop                        |  ftoi0.xyzw vf12, vf12
  c->vftoi0(DEST::xyzw, vf12, vf12);
  //  nop                        |  ftoi0.xyzw vf11, vf11
  c->vftoi0(DEST::xyzw, vf11, vf11);
  //  nop                        |  ftoi0.xyzw vf14, vf14
  c->vftoi0(DEST::xyzw, vf14, vf14);
  //  nop                        |  ftoi0.xyzw vf13, vf13
  c->vftoi0(DEST::xyzw, vf13, vf13);
  //  nop                        |  ftoi0.xyzw vf16, vf16 :e
  c->vftoi0(DEST::xyzw, vf16, vf16);
  //  nop                        |  ftoi0.xyzw vf15, vf15
  c->vftoi0(DEST::xyzw, vf15, vf15);

  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  // nop                                            // vnop
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(s3, vf10);                       // qmfc2.i s3, vf10
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(t9, vf9);                        // qmfc2.i t9, vf9
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(s4, vf12);                       // qmfc2.i s4, vf12
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(s5, vf11);                       // qmfc2.i s5, vf11
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(gp, vf14);                       // qmfc2.i gp, vf14
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(ra, vf13);                       // qmfc2.i ra, vf13
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(t8, vf16);                       // qmfc2.i t8, vf16
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(t7, vf15);                       // qmfc2.i t7, vf15
  // nop                                            // sll r0, r0, 0
  c->pcgtw(s3, t0, s3);                             // pcgtw s3, t0, s3
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t9, t9, t1);                             // pcgtw t9, t9, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(t9, t9, s3);                               // por t9, t9, s3
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(t9, r0, t9);                             // ppach t9, r0, t9
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(s4, t0, s4);                             // pcgtw s4, t0, s4
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(s5, s5, t1);                             // pcgtw s5, s5, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(s5, s5, s4);                               // por s5, s5, s4
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(s5, r0, s5);                             // ppach s5, r0, s5
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(gp, t0, gp);                             // pcgtw gp, t0, gp
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(ra, ra, t1);                             // pcgtw ra, ra, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(ra, ra, gp);                               // por ra, ra, gp
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(ra, r0, ra);                             // ppach ra, r0, ra
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t8, t0, t8);                             // pcgtw t8, t0, t8
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t7, t7, t1);                             // pcgtw t7, t7, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(t7, t7, t8);                               // por t7, t7, t8
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(t7, r0, t7);                             // ppach t7, r0, t7
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->dsll(gp, t9, 16);                              // dsll gp, t9, 16
  c->dsll(t9, s5, 16);                              // dsll t9, s5, 16
  c->dsll(t8, ra, 16);                              // dsll t8, ra, 16
  c->dsll(t7, t7, 16);                              // dsll t7, t7, 16
  bc = c->sgpr64(gp) != 0;                          // bne gp, r0, L47
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_42;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(ra, 4, t6);                                 // lw ra, 4(t6)
  c->daddiu(t3, t3, 1);                             // daddiu t3, t3, 1
  c->sw(t2, 4, t4);                                 // sw t2, 4(t4)
  c->daddiu(t4, t4, 16);                            // daddiu t4, t4, 16
  c->sw(ra, -16, t4);                               // sw ra, -16(t4)

  block_42:
  c->daddiu(t5, t5, -1);                            // daddiu t5, t5, -1
  c->daddiu(t6, t6, 32);                            // daddiu t6, t6, 32
  bc = c->sgpr64(t5) == 0;                          // beq t5, r0, L51
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_53;}                          // branch non-likely

  bc = c->sgpr64(t9) != 0;                          // bne t9, r0, L48
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_45;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t9, 4, t6);                                 // lw t9, 4(t6)
  c->daddiu(t3, t3, 1);                             // daddiu t3, t3, 1
  c->sw(t2, 4, t4);                                 // sw t2, 4(t4)
  c->daddiu(t4, t4, 16);                            // daddiu t4, t4, 16
  c->sw(t9, -16, t4);                               // sw t9, -16(t4)

  block_45:
  c->daddiu(t5, t5, -1);                            // daddiu t5, t5, -1
  c->daddiu(t6, t6, 32);                            // daddiu t6, t6, 32
  bc = c->sgpr64(t5) == 0;                          // beq t5, r0, L51
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_53;}                          // branch non-likely

  bc = c->sgpr64(t8) != 0;                          // bne t8, r0, L49
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_48;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t8, 4, t6);                                 // lw t8, 4(t6)
  c->daddiu(t3, t3, 1);                             // daddiu t3, t3, 1
  c->sw(t2, 4, t4);                                 // sw t2, 4(t4)
  c->daddiu(t4, t4, 16);                            // daddiu t4, t4, 16
  c->sw(t8, -16, t4);                               // sw t8, -16(t4)

  block_48:
  c->daddiu(t5, t5, -1);                            // daddiu t5, t5, -1
  c->daddiu(t6, t6, 32);                            // daddiu t6, t6, 32
  bc = c->sgpr64(t5) == 0;                          // beq t5, r0, L51
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_53;}                          // branch non-likely

  bc = c->sgpr64(t7) != 0;                          // bne t7, r0, L50
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_51;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t7, 4, t6);                                 // lw t7, 4(t6)
  c->daddiu(t3, t3, 1);                             // daddiu t3, t3, 1
  c->sw(t2, 4, t4);                                 // sw t2, 4(t4)
  c->daddiu(t4, t4, 16);                            // daddiu t4, t4, 16
  c->sw(t7, -16, t4);                               // sw t7, -16(t4)

  block_51:
  c->daddiu(t5, t5, -1);                            // daddiu t5, t5, -1
  c->daddiu(t6, t6, 32);                            // daddiu t6, t6, 32
  bc = c->sgpr64(t5) == 0;                          // beq t5, r0, L51
  c->lqc2(vf5, 12, t6);                             // lqc2 vf5, 12(t6)
  if (bc) {goto block_53;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lqc2(vf6, 44, t6);                             // lqc2 vf6, 44(t6)
  // nop                                            // sll r0, r0, 0
  c->lqc2(vf7, 76, t6);                             // lqc2 vf7, 76(t6)
  //beq r0, r0, L46                                 // beq r0, r0, L46
  c->lqc2(vf8, 108, t6);                            // lqc2 vf8, 108(t6)
  goto block_40;                                    // branch always


  block_53:
  // nop                                            // sll r0, r0, 0
  c->sw(t3, 0, a2);                                 // sw t3, 0(a2)
  //beq r0, r0, L31                                 // beq r0, r0, L31
  // nop                                            // sll r0, r0, 0
  goto block_1;                                     // branch always


  block_54:
  c->mov128_vf_gpr(vf5, t7);                        // qmtc2.i vf5, t7
  // nop                                            // sll r0, r0, 0
  c->vmula_bc(DEST::xyzw, BC::w, vf20, vf0);        // vmulaw.xyzw acc, vf20, vf0
  // nop                                            // sll r0, r0, 0
  c->vmadda_bc(DEST::xyzw, BC::x, vf17, vf5);       // vmaddax.xyzw acc, vf17, vf5
  // nop                                            // sll r0, r0, 0
  c->vmadda_bc(DEST::xyzw, BC::y, vf18, vf5);       // vmadday.xyzw acc, vf18, vf5
  // nop                                            // sll r0, r0, 0
  c->vmadd_bc(DEST::xyzw, BC::z, vf24, vf19, vf5);  // vmaddz.xyzw vf24, vf19, vf5

  // nop                                            // sll r0, r0, 0
  c->vmul_bc(DEST::x, BC::w, vf22, vf21, vf5);      // vmulw.x vf22, vf21, vf5
  // nop                                            // sll r0, r0, 0
  c->vadd_bc(DEST::xyz, BC::x, vf25, vf24, vf22);   // vaddx.xyz vf25, vf24, vf22
  // nop                                            // sll r0, r0, 0
  c->vsub_bc(DEST::xyz, BC::x, vf24, vf24, vf22);   // vsubx.xyz vf24, vf24, vf22
  // nop                                            // sll r0, r0, 0
  c->vftoi0(DEST::xyzw, vf25, vf25);                // vftoi0.xyzw vf25, vf25
  // nop                                            // sll r0, r0, 0
  c->vftoi0(DEST::xyzw, vf24, vf24);                // vftoi0.xyzw vf24, vf24
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(t8, vf25);                       // qmfc2.i t8, vf25
  // nop                                            // sll r0, r0, 0
  c->mov128_gpr_vf(t7, vf24);                       // qmfc2.i t7, vf24
  // nop                                            // sll r0, r0, 0
  c->pcgtw(t8, t0, t8);                             // pcgtw t8, t0, t8
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->pcgtw(t7, t7, t1);                             // pcgtw t7, t7, t1
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->por(t7, t7, t8);                               // por t7, t7, t8
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->ppach(t7, r0, t7);                             // ppach t7, r0, t7
  c->mfc1(r0, f31);                                 // mfc1 r0, f31
  c->dsll(t7, t7, 16);                              // dsll t7, t7, 16
  // nop                                            // sll r0, r0, 0
  bc = c->sgpr64(t7) != 0;                          // bne t7, r0, L53
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_56;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->lw(t7, 4, t6);                                 // lw t7, 4(t6)
  c->daddiu(t3, t3, 1);                             // daddiu t3, t3, 1
  c->sw(t2, 4, t4);                                 // sw t2, 4(t4)
  c->daddiu(t4, t4, 16);                            // daddiu t4, t4, 16
  c->sw(t7, -16, t4);                               // sw t7, -16(t4)

  block_56:
  c->daddiu(t5, t5, -1);                            // daddiu t5, t5, -1
  c->daddiu(t6, t6, 32);                            // daddiu t6, t6, 32
  bc = ((s64)c->sgpr64(t5)) > 0;                    // bgtz t5, L52
  c->lq(t7, 12, t6);                                // lq t7, 12(t6)
  if (bc) {goto block_54;}                          // branch non-likely

  // nop                                            // sll r0, r0, 0
  c->sw(t3, 0, a2);                                 // sw t3, 0(a2)

  block_58:
  //beq r0, r0, L31                                 // beq r0, r0, L31
  // nop                                            // sll r0, r0, 0
  goto block_1;                                     // branch always


  block_59:
  c->gprs[v0].du64[0] = 0;                          // or v0, r0, r0
  c->ld(ra, 0, sp);                                 // ld ra, 0(sp)
  c->lq(gp, 64, sp);                                // lq gp, 64(sp)
  c->lq(s5, 48, sp);                                // lq s5, 48(sp)
  c->lq(s4, 32, sp);                                // lq s4, 32(sp)
  c->lq(s3, 16, sp);                                // lq s3, 16(sp)
  //jr ra                                           // jr ra
  c->daddiu(sp, sp, 80);                            // daddiu sp, sp, 80
  goto end_of_function;                             // return

  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  end_of_function:
  return c->gprs[v0].du64[0];
}

#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
/* Dreamcast level ELF (AI-assisted): collide-probe-instance-tie in C, dc_run's
 * direct path. The same walk as collide-probe-node's C version on
 * *collide-probe-stack* (8-byte entries: node, u16 count, s16 kind): a node of
 * kind > 0 pushes each overlapping child's node (children 32 bytes apart,
 * groups of four 128 apart); kind 0 pushes each overlapping child itself (64
 * bytes apart, groups 256 apart) as kind -1, an instance. An instance whose
 * flags (u16 at +42) are clear and whose prototype (+8) has a collide mesh
 * (+136) puts its matrix (s16 rows at +28, +36 and +44 in 1/4096, the
 * translation at +52 times 64 plus the bounding sphere's centre) through
 * *collide-work*'s, and appends each mesh sphere (count u16 at +2, at least
 * one; entries 32 bytes apart from +32, sphere at +12; radius times the
 * instance's u16 scale at +34 in 1/4096) that overlaps the work's box, as
 * (fragment at +4, instance), then stores the list's count. Each sum is the
 * translation's: one binary32 multiply or multiply-add a step, in its order.
 * The first TIE_CHECKED calls also run the translation from the same memory
 * and compare the list and the stack (dc_probe_tie_native: calls, checked,
 * mismatches). */
}  // namespace collide_probe_instance_tie
}  // namespace Mips2C::jak1
extern "C" {
volatile u32 dc_probe_tie_native[3];
}
namespace Mips2C::jak1 {
namespace collide_probe_instance_tie {
constexpr u32 TIE_CHECKED = 256;
static volatile float tie_one = 1.f, tie_zero = 0.f;
typedef u32 __attribute__((may_alias)) pw;
typedef u16 __attribute__((may_alias)) ph;
typedef s16 __attribute__((may_alias)) psh;
typedef s32 __attribute__((may_alias)) pi;
typedef float __attribute__((may_alias)) pf;
static inline u32 rw(u32 a) { return *(const pw*)(uintptr_t)a; }
struct Work {
  s32 lo[3], hi[3];
  float r1[3], r2[3], r3[3], r4[3];
  float one, zero;
};
/* a box centre -+ radius truncated against the work's box, x y z
 * (vftoi0, pcgtw, por, ppach; dsll drops w) */
static inline bool separate(const Work& w, const float c[3], float r) {
  bool any = false;
  _Pragma("GCC unroll 3")
  for (int i = 0; i < 3; ++i) {
    const s32 mn = (s32)(c[i] - r), mx = (s32)(c[i] + r);
    any = any || mn > w.hi[i] || w.lo[i] > mx;
  }
  return any;
}
/* a tree child's sphere: acc = row4 * vf0.w, + row1 x, + row2 y, + row3 z */
static inline bool node_separate(const Work& w, u32 sphere) {
  const pf* sp = (const pf*)(uintptr_t)sphere;
  const float x = sp[0], y = sp[1], z = sp[2], r = sp[3];
  float c[3];
  _Pragma("GCC unroll 3")
  for (int i = 0; i < 3; ++i) {
    float acc = w.r4[i] * w.one;
    acc = acc + w.r1[i] * x;
    acc = acc + w.r2[i] * y;
    c[i] = acc + w.r3[i] * z;
  }
  return separate(w, c, r);
}
static void instance(const Work& w, u32 inst, u32 list) {
  if (*(const ph*)(uintptr_t)(inst + 42)) return;
  const u32 cm = rw(rw(inst + 8) + 136);
  if (!cm) return;
  const float scale = ((float)(s32) * (const ph*)(uintptr_t)(inst + 34)) * (1.f / 4096.f);
  const psh* h = (const psh*)(uintptr_t)(inst + 28);
  const pf* bs = (const pf*)(uintptr_t)(inst + 12);
  float a[3], b[3], cc[3], t[3], A[3], B[3], C[3], T[3];
  for (int i = 0; i < 3; ++i) {
    a[i] = ((float)(s32)h[i]) * (1.f / 4096.f);
    b[i] = ((float)(s32)h[4 + i]) * (1.f / 4096.f);
    cc[i] = ((float)(s32)h[8 + i]) * (1.f / 4096.f);
    t[i] = (float)((s32)h[12 + i] * 64);
    t[i] = t[i] + bs[i];
  }
  /* the instance's rows through the work's matrix: mulax, madday, maddaz,
   * then the work's row 4 times vf0's w (1) or x (0) */
  _Pragma("GCC unroll 3")
  for (int i = 0; i < 3; ++i) {
    float acc;
    acc = w.r1[i] * t[0]; acc = acc + w.r2[i] * t[1]; acc = acc + w.r3[i] * t[2]; T[i] = acc + w.r4[i] * w.one;
    acc = w.r1[i] * a[0]; acc = acc + w.r2[i] * a[1]; acc = acc + w.r3[i] * a[2]; A[i] = acc + w.r4[i] * w.zero;
    acc = w.r1[i] * b[0]; acc = acc + w.r2[i] * b[1]; acc = acc + w.r3[i] * b[2]; B[i] = acc + w.r4[i] * w.zero;
    acc = w.r1[i] * cc[0]; acc = acc + w.r2[i] * cc[1]; acc = acc + w.r3[i] * cc[2]; C[i] = acc + w.r4[i] * w.zero;
  }
  s32 n = (s32) * (const ph*)(uintptr_t)(cm + 2);
  u32 count = rw(list), out = list + 16 + (count << 4), entry = cm + 32;
  do {  /* a mesh without spheres still tests its first entry, as the translation does */
    const pf* sp = (const pf*)(uintptr_t)(entry + 12);
    const float x = sp[0], y = sp[1], z = sp[2], r = scale * sp[3];
    float c[3];
    _Pragma("GCC unroll 3")
    for (int i = 0; i < 3; ++i) {
      float acc = T[i] * w.one;
      acc = acc + A[i] * x;
      acc = acc + B[i] * y;
      c[i] = acc + C[i] * z;
    }
    if (!separate(w, c, r)) {
      *(pw*)(uintptr_t)out = rw(entry + 4);
      *(pw*)(uintptr_t)(out + 4) = inst;
      out += 16;
      ++count;
    }
    entry += 32;
  } while (--n > 0);
  *(pw*)(uintptr_t)list = count;
}
static void walk(u32 root, u32 count0, u32 list, u32 kind0, u32* stack_end) {
  const u32 work = *(const u32*)cache.collide_work, stack = *(const u32*)cache.collide_probe_stack;
  Work w;
  {
    const pi* bmin = (const pi*)(uintptr_t)(work + 16);
    const pi* bmax = (const pi*)(uintptr_t)(work + 32);
    const pf* m = (const pf*)(uintptr_t)(work + 48);
    for (int i = 0; i < 3; ++i) {
      w.lo[i] = bmin[i];
      w.hi[i] = bmax[i];
      w.r1[i] = m[i];
      w.r2[i] = m[4 + i];
      w.r3[i] = m[8 + i];
      w.r4[i] = m[12 + i];
    }
    w.one = tie_one;
    w.zero = tie_zero;
  }
  u32 top = stack, highest;
  *(pw*)(uintptr_t)top = root;
  *(ph*)(uintptr_t)(top + 4) = (u16)count0;
  *(ph*)(uintptr_t)(top + 6) = (u16)kind0;
  top += 8;
  highest = top;
  while (top != stack) {
    top -= 8;
    u32 node = rw(top);
    const s32 kind = *(const psh*)(uintptr_t)(top + 6);
    s64 left = *(const ph*)(uintptr_t)(top + 4);
    if (kind < 0) {
      instance(w, node, list);
      continue;
    }
    const u32 stride = kind ? 32 : 64;
    for (;;) {
      for (int k = 0; k < 4; ++k) {
        if (k && left == 0) break;
        --left;
        const u32 child = node + stride * k;
        if (node_separate(w, child + 12)) continue;
        if (kind) {
          *(pw*)(uintptr_t)top = rw(child + 4);
          *(ph*)(uintptr_t)(top + 4) = *(const u8*)(uintptr_t)(child + 2);
          *(ph*)(uintptr_t)(top + 6) = *(const u8*)(uintptr_t)(child + 3);
        } else {
          *(pw*)(uintptr_t)top = child;
          *(ph*)(uintptr_t)(top + 4) = 0;
          *(ph*)(uintptr_t)(top + 6) = 0xffff;
        }
        top += 8;
        if (top > highest) highest = top;
      }
      if (left > 0) {
        node += 4 * stride;
        continue;
      }
      break;
    }
  }
  *stack_end = highest;
}
/* the check borrows collide-probe-node's copies (the level ELF's KOS heap
 * has no room for more) */
enum { TIE_LIST_BYTES = collide_probe_node::PROBE_LIST_BYTES, TIE_STACK_BYTES = collide_probe_node::PROBE_STACK_BYTES };
static u8* const tie_list_before = collide_probe_node::probe_list_before;
static u8* const tie_list_mine = collide_probe_node::probe_list_mine;
static u8* const tie_stack_before = collide_probe_node::probe_stack_before;
static u8* const tie_stack_mine = collide_probe_node::probe_stack_mine;
static bool direct(const u64* args, u64* result) {
  const u32 root = (u32)args[0], count0 = (u32)args[1], list = (u32)args[2], kind0 = (u32)args[3];
  const u32 stack = *(const u32*)cache.collide_probe_stack;
  u32 stack_end = 0;
  *result = 0;
  ++dc_probe_tie_native[0];
  if (dc_probe_tie_native[1] >= TIE_CHECKED) {
    walk(root, count0, list, kind0, &stack_end);
    return true;
  }
  memcpy(tie_list_before, (const void*)(uintptr_t)list, TIE_LIST_BYTES);
  memcpy(tie_stack_before, (const void*)(uintptr_t)stack, TIE_STACK_BYTES);
  walk(root, count0, list, kind0, &stack_end);
  const u32 list_end = list + 16 + (rw(list) << 4);
  if (list_end - list > TIE_LIST_BYTES || stack_end - stack > TIE_STACK_BYTES) return true;  /* beyond the check's copies */
  memcpy(tie_list_mine, (const void*)(uintptr_t)list, TIE_LIST_BYTES);
  memcpy(tie_stack_mine, (const void*)(uintptr_t)stack, TIE_STACK_BYTES);
  memcpy((void*)(uintptr_t)list, tie_list_before, TIE_LIST_BYTES);
  memcpy((void*)(uintptr_t)stack, tie_stack_before, TIE_STACK_BYTES);
  {
    ExecutionContext ctx;  /* on the stack, as dc_run's */
    u8 ctx_stack[512] __attribute__((aligned(16)));
    memset(&ctx, 0, sizeof ctx);
    ctx.gprs[a0].du64[0] = args[0];
    ctx.gprs[a1].du64[0] = args[1];
    ctx.gprs[a2].du64[0] = args[2];
    ctx.gprs[a3].du64[0] = args[3];
    ctx.gprs[s7].du64[0] = dc_mips2c_s7();
    ctx.gprs[sp].du64[0] = (uintptr_t)(ctx_stack + sizeof ctx_stack);
    execute(&ctx);
  }
  ++dc_probe_tie_native[1];
  if (memcmp(tie_list_mine, (const void*)(uintptr_t)list, list_end - list) ||
      memcmp(tie_stack_mine, (const void*)(uintptr_t)stack, stack_end - stack))
    ++dc_probe_tie_native[2];
  return true;
}
#endif

void link() {
  cache.collide_probe_stack = intern_from_c("*collide-probe-stack*").c();
  cache.collide_work = intern_from_c("*collide-work*").c();
  gLinkedFunctionTable.reg("collide-probe-instance-tie", execute, 512);
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  dc_mips2c_direct("collide-probe-instance-tie", direct);
#endif
}

} // namespace collide_probe_instance_tie
} // namespace Mips2C
