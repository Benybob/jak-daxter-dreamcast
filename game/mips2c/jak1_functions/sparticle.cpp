// clang-format off
//--------------------------MIPS2C---------------------
#include "game/mips2c/mips2c_private.h"
#include "game/kernel/jak1/kscheme.h"
using namespace jak1;
namespace Mips2C::jak1 {
namespace sp_process_block_3d {
struct Cache {
  void* sp_frame_time; // *sp-frame-time*
  void* quaternion; // quaternion*!
  void* sp_free_particle; // sp-free-particle
  void* sp_relaunch_particle_3d; // sp-relaunch-particle-3d
} cache;

u64 execute(void* ctxt) {
  auto* c = (ExecutionContext*)ctxt;
  bool bc = false;
  u32 call_addr = 0;
  bool cop1_bc = false;
  c->daddiu(sp, sp, -160);                          // daddiu sp, sp, -160
  c->sd(ra, 0, sp);                                 // sd ra, 0(sp)
  c->sd(fp, 8, sp);                                 // sd fp, 8(sp)
  c->mov64(fp, t9);                                 // or fp, t9, r0
  c->sq(s0, 48, sp);                                // sq s0, 48(sp)
  c->sq(s1, 64, sp);                                // sq s1, 64(sp)
  c->sq(s2, 80, sp);                                // sq s2, 80(sp)
  c->sq(s3, 96, sp);                                // sq s3, 96(sp)
  c->sq(s4, 112, sp);                               // sq s4, 112(sp)
  c->sq(s5, 128, sp);                               // sq s5, 128(sp)
  c->sq(gp, 144, sp);                               // sq gp, 144(sp)
  c->mov64(gp, a0);                                 // or gp, a0, r0
  c->mov64(s5, a1);                                 // or s5, a1, r0
  c->mov64(s4, a2);                                 // or s4, a2, r0
  c->mov64(s0, a3);                                 // or s0, a3, r0
  c->mov64(s3, t0);                                 // or s3, t0, r0
  c->mov64(s2, t1);                                 // or s2, t1, r0
  c->daddiu(s1, sp, 16);                            // daddiu s1, sp, 16
  c->sq(r0, 0, s1);                                 // sq r0, 0(s1)
  c->load_symbol(v1, cache.sp_frame_time);          // lw v1, *sp-frame-time*(s7)
  c->lqc2(vf16, 0, v1);                             // lqc2 vf16, 0(v1)
  c->mov128_gpr_vf(v1, vf16);                       // qmfc2.i v1, vf16
  c->andi(v1, v1, 255);                             // andi v1, v1, 255
  c->sq(v1, 32, sp);                                // sq v1, 32(sp)
  // nop                                            // sll r0, r0, 0

  block_1:
  c->lw(v1, 128, s5);                               // lw v1, 128(s5)
  bc = c->sgpr64(v1) == c->sgpr64(s7);              // beq v1, s7, L83
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_34;}                          // branch non-likely

  bc = c->sgpr64(s2) == c->sgpr64(s7);              // beq s2, s7, L71
  c->lw(v1, 104, s5);                               // lw v1, 104(s5)
  if (bc) {goto block_8;}                           // branch non-likely

  c->andi(v1, v1, 8192);                            // andi v1, v1, 8192
  bc = c->sgpr64(v1) != 0;                          // bne v1, r0, L71
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_8;}                           // branch non-likely

  c->lw(v1, 100, s5);                               // lw v1, 100(s5)
  c->addiu(a0, r0, -1);                             // addiu a0, r0, -1
  bc = c->sgpr64(v1) == c->sgpr64(a0);              // beq v1, a0, L70
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_6;}                           // branch non-likely

  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L82
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_33;}                          // branch non-likely


  block_6:
  c->lw(a0, 104, s5);                               // lw a0, 104(s5)
  c->andi(v1, a0, 64);                              // andi v1, a0, 64
  c->xor_(a0, a0, v1);                              // xor a0, a0, v1
  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L83
  c->sw(a0, 104, s5);                               // sw a0, 104(s5)
  if (bc) {goto block_34;}                          // branch non-likely

  c->lw(v1, 124, s5);                               // lw v1, 124(s5)
  //beq r0, r0, L83                                 // beq r0, r0, L83
  c->sw(v1, 44, s4);                                // sw v1, 44(s4)
  goto block_34;                                    // branch always


  block_8:
  c->lw(v1, 100, s5);                               // lw v1, 100(s5)
  c->addiu(a0, r0, -1);                             // addiu a0, r0, -1
  bc = c->sgpr64(v1) == c->sgpr64(a0);              // beq v1, a0, L72
  c->lq(a0, 32, sp);                                // lq a0, 32(sp)
  if (bc) {goto block_11;}                          // branch non-likely

  c->dsubu(a0, v1, a0);                             // dsubu a0, v1, a0
  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L82
  c->pmaxw(v1, a0, r0);                             // pmaxw v1, a0, r0
  if (bc) {goto block_33;}                          // branch non-likely

  c->sw(v1, 100, s5);                               // sw v1, 100(s5)

  block_11:
  c->lw(a0, 104, s5);                               // lw a0, 104(s5)
  c->andi(v1, a0, 64);                              // andi v1, a0, 64
  c->xor_(a0, a0, v1);                              // xor a0, a0, v1
  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L73
  c->sw(a0, 104, s5);                               // sw a0, 104(s5)
  if (bc) {goto block_13;}                          // branch non-likely

  c->lw(v1, 124, s5);                               // lw v1, 124(s5)
  c->sw(v1, 44, s4);                                // sw v1, 44(s4)

  block_13:
  c->lw(t9, 112, s5);                               // lw t9, 112(s5)
  bc = c->sgpr64(t9) == 0;                          // beq t9, r0, L74
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_15;}                          // branch non-likely

  c->daddiu(sp, sp, -96);                           // daddiu sp, sp, -96
  c->sq(gp, 0, sp);                                 // sq gp, 0(sp)
  c->sq(s5, 16, sp);                                // sq s5, 16(sp)
  c->sq(s4, 32, sp);                                // sq s4, 32(sp)
  c->sq(s0, 48, sp);                                // sq s0, 48(sp)
  c->sq(s3, 64, sp);                                // sq s3, 64(sp)
  c->mov64(a0, gp);                                 // or a0, gp, r0
  c->mov64(a1, s5);                                 // or a1, s5, r0
  c->mov64(a2, s4);                                 // or a2, s4, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sq(s2, 80, sp);                                // sq s2, 80(sp)
  c->jalr(call_addr);                               // jalr ra, t9
  c->lq(gp, 0, sp);                                 // lq gp, 0(sp)
  c->lq(s5, 16, sp);                                // lq s5, 16(sp)
  c->lq(s4, 32, sp);                                // lq s4, 32(sp)
  c->lq(s0, 48, sp);                                // lq s0, 48(sp)
  c->lq(s3, 64, sp);                                // lq s3, 64(sp)
  c->lq(s2, 80, sp);                                // lq s2, 80(sp)
  c->daddiu(sp, sp, 96);                            // daddiu sp, sp, 96

  block_15:
  c->lw(a1, 120, s5);                               // lw a1, 120(s5)
  c->lw(v1, 116, s5);                               // lw v1, 116(s5)
  bc = c->sgpr64(a1) == 0;                          // beq a1, r0, L75
  c->lq(a0, 32, sp);                                // lq a0, 32(sp)
  if (bc) {goto block_18;}                          // branch non-likely

  c->dsubu(v1, v1, a0);                             // dsubu v1, v1, a0
  bc = ((s64)c->sgpr64(v1)) >= 0;                   // bgez v1, L75
  c->sw(v1, 116, s5);                               // sw v1, 116(s5)
  if (bc) {goto block_18;}                          // branch non-likely

  c->daddiu(sp, sp, -96);                           // daddiu sp, sp, -96
  c->sq(gp, 0, sp);                                 // sq gp, 0(sp)
  c->sq(s5, 16, sp);                                // sq s5, 16(sp)
  c->sq(s4, 32, sp);                                // sq s4, 32(sp)
  c->sq(s0, 48, sp);                                // sq s0, 48(sp)
  c->sq(s3, 64, sp);                                // sq s3, 64(sp)
  c->sq(s2, 80, sp);                                // sq s2, 80(sp)
  c->mov64(a0, gp);                                 // or a0, gp, r0
  c->mov64(a3, s4);                                 // or a3, s4, r0
  c->mov64(a2, s5);                                 // or a2, s5, r0
  c->load_symbol(t9, cache.sp_relaunch_particle_3d);// lw t9, sp-relaunch-particle-3d(s7)
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->lq(gp, 0, sp);                                 // lq gp, 0(sp)
  c->lq(s5, 16, sp);                                // lq s5, 16(sp)
  c->lq(s4, 32, sp);                                // lq s4, 32(sp)
  c->lq(s0, 48, sp);                                // lq s0, 48(sp)
  c->lq(s3, 64, sp);                                // lq s3, 64(sp)
  c->lq(s2, 80, sp);                                // lq s2, 80(sp)
  c->daddiu(sp, sp, 96);                            // daddiu sp, sp, 96

  block_18:
  c->lqc2(vf8, 0, s4);                              // lqc2 vf8, 0(s4)
  c->lqc2(vf9, 16, s4);                             // lqc2 vf9, 16(s4)
  c->lqc2(vf10, 32, s4);                            // lqc2 vf10, 32(s4)
  c->lqc2(vf11, 16, s5);                            // lqc2 vf11, 16(s5)
  c->lqc2(vf12, 32, s5);                            // lqc2 vf12, 32(s5)
  c->lqc2(vf13, 48, s5);                            // lqc2 vf13, 48(s5)
  c->lqc2(vf14, 64, s5);                            // lqc2 vf14, 64(s5)
  c->lwc1(f0, 96, s5);                              // lwc1 f0, 96(s5)
  c->mfc1(v1, f0);                                  // mfc1 v1, f0
  c->vmul_bc(DEST::xyzw, BC::z, vf14, vf14, vf16);  // vmulz.xyzw vf14, vf14, vf16
  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L76
  c->vadd(DEST::xyz, vf11, vf11, vf14);             // vadd.xyz vf11, vf11, vf14
  if (bc) {goto block_20;}                          // branch non-likely

  c->mov128_vf_gpr(vf15, v1);                       // qmtc2.i vf15, v1
  c->vsub_bc(DEST::w, BC::x, vf15, vf0, vf15);      // vsubx.w vf15, vf0, vf15
  c->vmul_bc(DEST::xyzw, BC::w, vf15, vf15, vf16);  // vmulw.xyzw vf15, vf15, vf16
  c->vsub_bc(DEST::w, BC::w, vf15, vf0, vf15);      // vsubw.w vf15, vf0, vf15
  c->vmul_bc(DEST::xyz, BC::w, vf11, vf11, vf15);   // vmulw.xyz vf11, vf11, vf15

  block_20:
  c->vmul_bc(DEST::xyzw, BC::y, vf17, vf11, vf16);  // vmuly.xyzw vf17, vf11, vf16
  c->vmul_bc(DEST::xyzw, BC::y, vf18, vf12, vf16);  // vmuly.xyzw vf18, vf12, vf16
  c->vmul_bc(DEST::xyzw, BC::y, vf19, vf13, vf16);  // vmuly.xyzw vf19, vf13, vf16
  c->vadd(DEST::xyzw, vf8, vf8, vf17);              // vadd.xyzw vf8, vf8, vf17
  c->vadd_bc(DEST::w, BC::w, vf9, vf9, vf18);       // vaddw.w vf9, vf9, vf18
  c->vadd(DEST::xyzw, vf10, vf10, vf19);            // vadd.xyzw vf10, vf10, vf19
  c->vmax_bc(DEST::xyzw, BC::x, vf10, vf10, vf0);   // vmaxx.xyzw vf10, vf10, vf0
  c->sqc2(vf11, 16, s5);                            // sqc2 vf11, 16(s5)
  c->sqc2(vf8, 0, s4);                              // sqc2 vf8, 0(s4)
  c->sqc2(vf9, 16, s4);                             // sqc2 vf9, 16(s4)
  c->sqc2(vf10, 32, s4);                            // sqc2 vf10, 32(s4)
  c->mov64(v1, s1);                                 // or v1, s1, r0
  c->mov64(a0, s4);                                 // or a0, s4, r0
  c->lwc1(f0, 16, a0);                              // lwc1 f0, 16(a0)
  c->lwc1(f1, 20, a0);                              // lwc1 f1, 20(a0)
  c->lwc1(f3, 24, a0);                              // lwc1 f3, 24(a0)
  c->swc1(f0, 0, v1);                               // swc1 f0, 0(v1)
  c->swc1(f1, 4, v1);                               // swc1 f1, 4(v1)
  c->swc1(f3, 8, v1);                               // swc1 f3, 8(v1)
  c->fprs[f2] = 1.0;                                // lwc1 f2, L157(fp)
  c->muls(f3, f3, f3);                              // mul.s f3, f3, f3
  c->subs(f2, f2, f3);                              // sub.s f2, f2, f3
  c->muls(f1, f1, f1);                              // mul.s f1, f1, f1
  c->subs(f1, f2, f1);                              // sub.s f1, f2, f1
  c->muls(f0, f0, f0);                              // mul.s f0, f0, f0
  c->subs(f0, f1, f0);                              // sub.s f0, f1, f0
  c->sqrts(f0, f0);                                 // sqrt.s f0, f0
  c->swc1(f0, 12, v1);                              // swc1 f0, 12(v1)
  c->mfc1(a0, f0);                                  // mfc1 a0, f0
  c->load_symbol(v1, cache.sp_frame_time);          // lw v1, *sp-frame-time*(s7)
  c->lwc1(f0, 0, v1);                               // lwc1 f0, 0(v1)
  c->mfc1(v1, f0);                                  // mfc1 v1, f0
  c->andi(v1, v1, 255);                             // andi v1, v1, 255
  c->daddiu(v1, v1, -10);                           // daddiu v1, v1, -10
  bc = ((s64)c->sgpr64(v1)) < 0;                    // bltz v1, L77
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_22;}                          // branch non-likely

  c->load_symbol(t9, cache.quaternion);             // lw t9, quaternion*!(s7)
  c->mov64(a0, s1);                                 // or a0, s1, r0
  c->mov64(a1, s1);                                 // or a1, s1, r0
  c->daddiu(a2, s5, 80);                            // daddiu a2, s5, 80
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9

  block_22:
  c->load_symbol(t9, cache.quaternion);             // lw t9, quaternion*!(s7)
  c->mov64(a0, s1);                                 // or a0, s1, r0
  c->mov64(a1, s1);                                 // or a1, s1, r0
  c->daddiu(a2, s5, 80);                            // daddiu a2, s5, 80
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->mov64(a0, s4);                                 // or a0, s4, r0
  c->mov64(v1, s1);                                 // or v1, s1, r0
  c->lwc1(f0, 12, v1);                              // lwc1 f0, 12(v1)
  c->mtc1(f1, r0);                                  // mtc1 f1, r0
  cop1_bc = c->fprs[f0] < c->fprs[f1];              // c.lt.s f0, f1
  bc = !cop1_bc;                                    // bc1f L78
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_24;}                          // branch non-likely

  c->lqc2(vf1, 16, a0);                             // lqc2 vf1, 16(a0)
  c->lqc2(vf2, 0, v1);                              // lqc2 vf2, 0(v1)
  c->vsub(DEST::xyz, vf1, vf0, vf2);                // vsub.xyz vf1, vf0, vf2
  c->sqc2(vf1, 16, a0);                             // sqc2 vf1, 16(a0)
  c->mov128_gpr_vf(a0, vf1);                        // qmfc2.i a0, vf1
  //beq r0, r0, L79                                 // beq r0, r0, L79
  // nop                                            // sll r0, r0, 0
  goto block_25;                                    // branch always


  block_24:
  c->lqc2(vf1, 16, a0);                             // lqc2 vf1, 16(a0)
  c->lqc2(vf2, 0, v1);                              // lqc2 vf2, 0(v1)
  c->vadd(DEST::xyz, vf1, vf0, vf2);                // vadd.xyz vf1, vf0, vf2
  c->sqc2(vf1, 16, a0);                             // sqc2 vf1, 16(a0)
  c->mov128_gpr_vf(a0, vf1);                        // qmfc2.i a0, vf1

  block_25:
  c->mov128_gpr_vf(v1, vf10);                       // qmfc2.i v1, vf10
  c->lw(a0, 104, s5);                               // lw a0, 104(s5)
  c->andi(a1, a0, 2);                               // andi a1, a0, 2
  bc = c->sgpr64(a1) == 0;                          // beq a1, r0, L80
  c->andi(a1, a0, 4);                               // andi a1, a0, 4
  if (bc) {goto block_28;}                          // branch non-likely

  bc = c->sgpr64(v1) != 0;                          // bne v1, r0, L80
  c->pextuw(a2, v1, r0);                            // pextuw a2, v1, r0
  if (bc) {goto block_28;}                          // branch non-likely

  bc = c->sgpr64(a2) == 0;                          // beq a2, r0, L82
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_33;}                          // branch non-likely


  block_28:
  bc = c->sgpr64(a1) == 0;                          // beq a1, r0, L81
  c->andi(a0, a0, 1);                               // andi a0, a0, 1
  if (bc) {goto block_30;}                          // branch non-likely

  c->pcpyud(v1, v1, r0);                            // pcpyud v1, v1, r0
  c->pexew(v1, v1);                                 // pexew v1, v1
  bc = ((s64)c->sgpr64(v1)) <= 0;                   // blez v1, L82
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_33;}                          // branch non-likely


  block_30:
  bc = c->sgpr64(a0) == 0;                          // beq a0, r0, L83
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_34;}                          // branch non-likely

  c->mov128_gpr_vf(v1, vf8);                        // qmfc2.i v1, vf8
  c->pcpyud(v1, v1, r0);                            // pcpyud v1, v1, r0
  c->pexew(v1, v1);                                 // pexew v1, v1
  bc = ((s64)c->sgpr64(v1)) < 0;                    // bltz v1, L82
  c->mov128_gpr_vf(v1, vf9);                        // qmfc2.i v1, vf9
  if (bc) {goto block_33;}                          // branch non-likely

  c->pcpyud(v1, v1, r0);                            // pcpyud v1, v1, r0
  c->pexew(v1, v1);                                 // pexew v1, v1
  bc = ((s64)c->sgpr64(v1)) >= 0;                   // bgez v1, L83
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_34;}                          // branch non-likely


  block_33:
  c->load_symbol(t9, cache.sp_free_particle);       // lw t9, sp-free-particle(s7)
  c->mov64(a0, gp);                                 // or a0, gp, r0
  c->mov64(a1, s0);                                 // or a1, s0, r0
  c->mov64(a2, s5);                                 // or a2, s5, r0
  c->mov64(a3, s4);                                 // or a3, s4, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9

  block_34:
  c->daddiu(s3, s3, -1);                            // daddiu s3, s3, -1
  c->daddiu(s5, s5, 144);                           // daddiu s5, s5, 144
  c->daddiu(s4, s4, 48);                            // daddiu s4, s4, 48
  bc = c->sgpr64(s3) != 0;                          // bne s3, r0, L69
  c->daddiu(s0, s0, 1);                             // daddiu s0, s0, 1
  if (bc) {goto block_1;}                           // branch non-likely

  c->mov64(v0, s0);                                 // or v0, s0, r0
  c->ld(ra, 0, sp);                                 // ld ra, 0(sp)
  c->ld(fp, 8, sp);                                 // ld fp, 8(sp)
  c->lq(gp, 144, sp);                               // lq gp, 144(sp)
  c->lq(s5, 128, sp);                               // lq s5, 128(sp)
  c->lq(s4, 112, sp);                               // lq s4, 112(sp)
  c->lq(s3, 96, sp);                                // lq s3, 96(sp)
  c->lq(s2, 80, sp);                                // lq s2, 80(sp)
  c->lq(s1, 64, sp);                                // lq s1, 64(sp)
  c->lq(s0, 48, sp);                                // lq s0, 48(sp)
  //jr ra                                           // jr ra
  c->daddiu(sp, sp, 160);                           // daddiu sp, sp, 160
  goto end_of_function;                             // return

  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  end_of_function:
  return c->gprs[v0].du64[0];
}

void link() {
  cache.sp_frame_time = intern_from_c("*sp-frame-time*").c();
  cache.quaternion = intern_from_c("quaternion*!").c();
  cache.sp_free_particle = intern_from_c("sp-free-particle").c();
  cache.sp_relaunch_particle_3d = intern_from_c("sp-relaunch-particle-3d").c();
  gLinkedFunctionTable.reg("sp-process-block-3d", execute, 256);
}

} // namespace sp_process_block_3d
} // namespace Mips2C

//--------------------------MIPS2C---------------------
#include "game/mips2c/mips2c_private.h"

namespace Mips2C::jak1 {
namespace sp_process_block_2d {
struct Cache {
  void* sp_frame_time; // *sp-frame-time*
  void* sp_free_particle; // sp-free-particle
  void* sp_orbiter; // sp-orbiter
  void* sp_relaunch_particle_2d; // sp-relaunch-particle-2d
} cache;

#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
/* Dreamcast level ELF (AI-assisted): the loop over a block's particles in C.
 * Each MIPS op of the translation is memory traffic on the ExecutionContext;
 * this function was 7.6% of a Sandover frame's samples. A particle that needs
 * no call is updated here with the translation's own arithmetic, in its order.
 * One that does (its callback at +112, a relaunch, an orbiter or a free) is
 * handed to the translated block where that call is, and the translation's
 * block_31 comes back to the C loop for the next particle. The first 64 blocks
 * of at most 60 particles that need no call are also run by the translation
 * alone from the same memory, and the two results' bytes are compared
 * (dc_sp2d_checked / dc_sp2d_mismatches). */
extern "C" {
volatile u32 dc_sp2d_checked, dc_sp2d_mismatches, dc_sp2d_native, dc_sp2d_handed;
void dc_native_sp_orbiter(u32 cpuinfo, u32 sprite, float frame_y);  /* res_native.c */
typedef struct {u32 calls, checked, mismatches;} dc_orbiter_native_counts;
extern volatile dc_orbiter_native_counts dc_orbiter_native;
}
/* A particle with flag 128 orbits: sp-orbiter in C. Its first ORBIT_CHECKED
 * calls also run the GOAL function from the same bytes (the C results are
 * kept, the particle restored, then the call the translation makes) and the
 * bytes are compared. A GOAL call leaves the context's vector registers as
 * they were, so the checks after it read the values the C loop holds. */
constexpr u32 ORBIT_CHECKED = 256;
static void sp2d_orbit(ExecutionContext* c, u32 p, u32 v) {
  float frame_y;
  __builtin_memcpy(&frame_y, (const void*)(uintptr_t)(*(const u32*)cache.sp_frame_time + 4), 4);
  ++dc_orbiter_native.calls;
  if (dc_orbiter_native.checked < ORBIT_CHECKED) {
    u8 before_p[144], before_v[48], mine_p[144], mine_v[48];
    memcpy(before_p, (const void*)(uintptr_t)p, 144);
    memcpy(before_v, (const void*)(uintptr_t)v, 48);
    dc_native_sp_orbiter(p, v, frame_y);
    memcpy(mine_p, (const void*)(uintptr_t)p, 144);
    memcpy(mine_v, (const void*)(uintptr_t)v, 48);
    memcpy((void*)(uintptr_t)p, before_p, 144);
    memcpy((void*)(uintptr_t)v, before_v, 48);
    c->mov64(a0, gp);
    c->gprs[a1].du64[0] = p;
    c->gprs[a2].du64[0] = v;
    c->load_symbol(t9, cache.sp_orbiter);
    c->jalr(c->gprs[t9].du32[0]);
    ++dc_orbiter_native.checked;
    if (memcmp(mine_p, (const void*)(uintptr_t)p, 144) || memcmp(mine_v, (const void*)(uintptr_t)v, 48))
      ++dc_orbiter_native.mismatches;
    return;
  }
  dc_native_sp_orbiter(p, v, frame_y);
}
enum { SP2D_CHECK_MAX = 60 };
/* the checks' shared scratch buffer (res_native.c, AI-assisted) */
extern "C" unsigned char dc_check_scratch[];
extern "C" volatile uint32_t dc_check_scratch_taken;
#define sp2d_before (dc_check_scratch)
static_assert(SP2D_CHECK_MAX * 192 <= 2 * (128 + 48 * 128), "sp2d's copy fits the shared buffer");
/* Every address here is a MIPS lw/sw/lq/sq operand, aligned to its size (the
 * original would trap otherwise): with that said, GCC moves words inline
 * instead of calling memcpy (SH-4 has no unaligned access). */
#define SP2D_AT(a, n) __builtin_assume_aligned((void*)(uintptr_t)(a), n)
static inline s64 sp2d_lw(u32 a) { s32 v; __builtin_memcpy(&v, SP2D_AT(a, 4), 4); return v; }
static inline void sp2d_sw(u32 a, s64 v) { s32 w = (s32)v; __builtin_memcpy(SP2D_AT(a, 4), &w, 4); }
static inline u32 sp2d_bits(float f) { u32 b; __builtin_memcpy(&b, &f, 4); return b; }
static u32 sp2d_hash(u32 cpu, u32 vec, u32 n) {
  u32 h = 2166136261u;
  const u8* a = (const u8*)(uintptr_t)cpu;
  const u8* b = (const u8*)(uintptr_t)vec;
  for (u32 i = 0; i < 144 * n; ++i) h = (h ^ a[i]) * 16777619u;
  for (u32 i = 0; i < 48 * n; ++i) h = (h ^ b[i]) * 16777619u;
  return h;
}
/* Where the C loop stopped: done, or the translated block to continue the
 * current particle in (its registers s5, s4, s3 and s1 are written back).
 * stage is where the loop starts the current particle: 0 at the top, or
 * SP2D_AT_15 / SP2D_AT_18 when the translation has just made the particle's
 * callback or relaunch call and the C loop finishes that particle (the code
 * after those calls reads everything again from memory and the context, as
 * the C loop does at its entry). */
enum { SP2D_DONE = 0, SP2D_AT_13, SP2D_AT_15, SP2D_AT_18, SP2D_AT_30 };
static int sp2d_run(ExecutionContext* c, bool dry, int stage) {
  const u64 f7 = c->gprs[s7].du64[0], paused = c->gprs[s2].du64[0];
  const s64 t0 = (s64)c->gprs[s0].du64[0];
  const float* fv9 = c->vfs[vf9].f;
  u32 p = c->gprs[s5].du32[0], v = c->gprs[s4].du32[0];
  s64 left = (s64)c->gprs[s3].du64[0], index = (s64)c->gprs[s1].du64[0];
  int at = SP2D_DONE;
  if (stage == SP2D_AT_15) goto at15;
  if (stage == SP2D_AT_18) goto at18;
  while (left != 0) {
    s64 x;
    x = sp2d_lw(p + 128);
    if ((u64)x == f7) goto next;
    if (paused != f7 && !(sp2d_lw(p + 104) & 8192)) {
      /* paused: only the flag-64 latch, or a free at the end of life */
      x = sp2d_lw(p + 100);
      if (x != -1 && x == 0) { at = SP2D_AT_30; break; }
      {
        s64 flags = sp2d_lw(p + 104), bit = flags & 64;
        sp2d_sw(p + 104, flags ^ bit);
        if (bit) sp2d_sw(v + 44, sp2d_lw(p + 124));
      }
      goto next;
    }
    x = sp2d_lw(p + 100);
    if (x != -1) {
      if (x == 0) { at = SP2D_AT_30; break; }
      s32 d = (s32)(u32)(u64)(x - t0);
      sp2d_sw(p + 100, d > 0 ? d : 0);
    }
    {
      s64 flags = sp2d_lw(p + 104), bit = flags & 64;
      sp2d_sw(p + 104, flags ^ bit);
      if (bit) sp2d_sw(v + 44, sp2d_lw(p + 124));
    }
    if (sp2d_lw(p + 112) != 0) { at = SP2D_AT_13; break; }
  at15:
    {
      s64 relaunch = sp2d_lw(p + 120), timer = sp2d_lw(p + 116) - t0;
      if (relaunch != 0) {
        if (timer - 1 < 0) { at = SP2D_AT_15; break; }
        sp2d_sw(p + 116, timer);
      }
    }
  at18:
    {
      /* Lane by lane through the particle's own words (AI-assisted): the
       * seven vectors copied to locals were more than the FPU's registers,
       * and GCC spilled them to the stack and back. The same products and
       * sums in the same order; the cpu record (p) and the vector record (v)
       * are separate buffers. P: +16 velocity (P[4..7]), +32 (P[8..11]),
       * +48 (P[12..15]), +64 acceleration (P[16..19]), +96 friction (P[24]);
       * V: +0 (V[0..3]), +16 (V[4..7]), +32 (V[8..11]). */
      float* __restrict const P = (float*)SP2D_AT(p, 16);
      float* __restrict const V = (float*)SP2D_AT(v, 16);
      const float s1 = fv9[1], s2 = fv9[2];
      float a0 = P[4] + P[16] * s2, a1 = P[5] + P[17] * s2, a2 = P[6] + P[18] * s2;
      const float a3 = P[7];
      {
        const float f0 = P[24];
        if (sp2d_bits(f0) != 0) {
          float w = 1.f - f0;
          w = w * fv9[3];
          w = 1.f - w;
          a0 = a0 * w; a1 = a1 * w; a2 = a2 * w;
        }
      }
      P[4] = a0; P[5] = a1; P[6] = a2;
      const float r10 = V[0] + a0 * s1, r11 = V[1] + a1 * s1, r12 = V[2] + a2 * s1, r13 = V[3] + a3 * s1;
      const float r22 = V[6] + P[10] * s1, r23 = V[7] + P[11] * s1;
      float r30 = V[8] + P[12] * s1, r31 = V[9] + P[13] * s1, r32 = V[10] + P[14] * s1, r33 = V[11] + P[15] * s1;
      r30 = std::max(r30, 0.f); r31 = std::max(r31, 0.f); r32 = std::max(r32, 0.f); r33 = std::max(r33, 0.f);
      V[0] = r10; V[1] = r11; V[2] = r12; V[3] = r13;
      V[6] = r22; V[7] = r23;
      V[8] = r30; V[9] = r31; V[10] = r32; V[11] = r33;
      {
        s32 whole = (s32)r22;
        float rounded = (float)(s32)(s16)whole;
        V[6] = rounded;
      }
      if (sp2d_lw(p + 104) & 128) {
        if (dry) { at = SP2D_AT_18; break; }  /* the check runs blocks without orbiters */
        sp2d_orbit(c, p, v);
      }
      s64 flags = sp2d_lw(p + 104);
      u32 x3 = sp2d_bits(r30), y3 = sp2d_bits(r31), z3 = sp2d_bits(r32), w3 = sp2d_bits(r33);
      if ((flags & 2) && !x3 && !y3 && !z3) { at = SP2D_AT_30; break; }
      if ((flags & 4) && (w3 == 0 || (w3 & 0x80000000u))) { at = SP2D_AT_30; break; }
      if (flags & 1) {
        if (sp2d_bits(r13) & 0x80000000u) { at = SP2D_AT_30; break; }
        if (sp2d_bits(r23) & 0x80000000u) { at = SP2D_AT_30; break; }
      }
    }
  next:
    --left;
    p += 144;
    v += 48;
    ++index;
    ++dc_sp2d_native;
  }
  c->gprs[s5].du64[0] = p;
  c->gprs[s4].du64[0] = v;
  c->gprs[s3].du64[0] = (u64)left;
  c->gprs[s1].du64[0] = (u64)index;
  if (at != SP2D_DONE) {
    if (dry) return -1;
    ++dc_sp2d_handed;
  }
  return at;
}
static void sp2d_restore(ExecutionContext* c, u32 cpu, u32 vec, u32 n, const u64* regs) {
  memcpy((void*)(uintptr_t)cpu, sp2d_before, 144 * n);
  memcpy((void*)(uintptr_t)vec, sp2d_before + 144 * n, 48 * n);
  c->gprs[s5].du64[0] = regs[0];
  c->gprs[s4].du64[0] = regs[1];
  c->gprs[s3].du64[0] = regs[2];
  c->gprs[s1].du64[0] = regs[3];
}
#endif

u64 execute(void* ctxt) {
  auto* c = (ExecutionContext*)ctxt;
  bool bc = false;
  u32 call_addr = 0;
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  bool sp2d_native = true, sp2d_checking = false;
  u32 sp2d_check_hash = 0, sp2d_cpu = 0, sp2d_vec = 0, sp2d_count = 0;
  u64 sp2d_regs[4] = {0, 0, 0, 0};
  int sp2d_stage = 0;
#endif
  c->daddiu(sp, sp, -128);                          // daddiu sp, sp, -128
  c->sd(ra, 0, sp);                                 // sd ra, 0(sp)
  c->sq(s0, 16, sp);                                // sq s0, 16(sp)
  c->sq(s1, 32, sp);                                // sq s1, 32(sp)
  c->sq(s2, 48, sp);                                // sq s2, 48(sp)
  c->sq(s3, 64, sp);                                // sq s3, 64(sp)
  c->sq(s4, 80, sp);                                // sq s4, 80(sp)
  c->sq(s5, 96, sp);                                // sq s5, 96(sp)
  c->sq(gp, 112, sp);                               // sq gp, 112(sp)
  c->mov64(gp, a0);                                 // or gp, a0, r0
  c->mov64(s5, a1);                                 // or s5, a1, r0
  c->mov64(s4, a2);                                 // or s4, a2, r0
  c->mov64(s1, a3);                                 // or s1, a3, r0
  c->mov64(s3, t0);                                 // or s3, t0, r0
  c->mov64(s2, t1);                                 // or s2, t1, r0
  c->load_symbol(v1, cache.sp_frame_time);          // lw v1, *sp-frame-time*(s7)
  c->lqc2(vf9, 0, v1);                              // lqc2 vf9, 0(v1)
  c->mov128_gpr_vf(v1, vf9);                        // qmfc2.i v1, vf9
  c->andi(s0, v1, 255);                             // andi s0, v1, 255
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  if (dc_sp2d_checked < 64 && c->gprs[s3].du64[0] && c->gprs[s3].du64[0] <= SP2D_CHECK_MAX &&
      !dc_check_scratch_taken) {
    dc_check_scratch_taken = 1;
    sp2d_cpu = c->gprs[s5].du32[0];
    sp2d_vec = c->gprs[s4].du32[0];
    sp2d_count = c->gprs[s3].du32[0];
    sp2d_regs[0] = c->gprs[s5].du64[0];
    sp2d_regs[1] = c->gprs[s4].du64[0];
    sp2d_regs[2] = c->gprs[s3].du64[0];
    sp2d_regs[3] = c->gprs[s1].du64[0];
    memcpy(sp2d_before, (const void*)(uintptr_t)sp2d_cpu, 144 * sp2d_count);
    memcpy(sp2d_before + 144 * sp2d_count, (const void*)(uintptr_t)sp2d_vec, 48 * sp2d_count);
    if (sp2d_run(c, true, 0) == SP2D_DONE) {
      /* no particle needed a call: keep the C result's hash, then run the
       * translation alone from the same memory and compare at the end */
      sp2d_check_hash = sp2d_hash(sp2d_cpu, sp2d_vec, sp2d_count);
      sp2d_checking = true;
    }
    sp2d_restore(c, sp2d_cpu, sp2d_vec, sp2d_count, sp2d_regs);
    dc_check_scratch_taken = 0;
    sp2d_native = false;  /* this block: the translation alone */
  }
  sp2d_loop:
  if (sp2d_native) {
    const int stage = sp2d_stage;
    sp2d_stage = 0;
    switch (sp2d_run(c, false, stage)) {
      case SP2D_AT_13: goto block_13;
      case SP2D_AT_15: goto block_15;
      case SP2D_AT_18: goto block_18;
      case SP2D_AT_30: goto block_30;
      default: goto sp2d_end;
    }
  }
#endif

  block_1:
  c->lw(v1, 128, s5);                               // lw v1, 128(s5)
  bc = c->sgpr64(v1) == c->sgpr64(s7);              // beq v1, s7, L97
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_31;}                          // branch non-likely

  bc = c->sgpr64(s2) == c->sgpr64(s7);              // beq s2, s7, L87
  c->lw(v1, 104, s5);                               // lw v1, 104(s5)
  if (bc) {goto block_8;}                           // branch non-likely

  c->andi(v1, v1, 8192);                            // andi v1, v1, 8192
  bc = c->sgpr64(v1) != 0;                          // bne v1, r0, L87
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_8;}                           // branch non-likely

  c->lw(v1, 100, s5);                               // lw v1, 100(s5)
  c->addiu(a0, r0, -1);                             // addiu a0, r0, -1
  bc = c->sgpr64(v1) == c->sgpr64(a0);              // beq v1, a0, L86
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_6;}                           // branch non-likely

  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L96
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_30;}                          // branch non-likely


  block_6:
  c->lw(a0, 104, s5);                               // lw a0, 104(s5)
  c->andi(v1, a0, 64);                              // andi v1, a0, 64
  c->xor_(a0, a0, v1);                              // xor a0, a0, v1
  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L97
  c->sw(a0, 104, s5);                               // sw a0, 104(s5)
  if (bc) {goto block_31;}                          // branch non-likely

  c->lw(v1, 124, s5);                               // lw v1, 124(s5)
  //beq r0, r0, L97                                 // beq r0, r0, L97
  c->sw(v1, 44, s4);                                // sw v1, 44(s4)
  goto block_31;                                    // branch always


  block_8:
  c->lw(v1, 100, s5);                               // lw v1, 100(s5)
  c->addiu(a0, r0, -1);                             // addiu a0, r0, -1
  bc = c->sgpr64(v1) == c->sgpr64(a0);              // beq v1, a0, L88
  c->dsubu(a0, v1, s0);                             // dsubu a0, v1, s0
  if (bc) {goto block_11;}                          // branch non-likely

  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L96
  c->pmaxw(v1, a0, r0);                             // pmaxw v1, a0, r0
  if (bc) {goto block_30;}                          // branch non-likely

  c->sw(v1, 100, s5);                               // sw v1, 100(s5)

  block_11:
  c->lw(a0, 104, s5);                               // lw a0, 104(s5)
  c->andi(v1, a0, 64);                              // andi v1, a0, 64
  c->xor_(a0, a0, v1);                              // xor a0, a0, v1
  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L89
  c->sw(a0, 104, s5);                               // sw a0, 104(s5)
  if (bc) {goto block_13;}                          // branch non-likely

  c->lw(v1, 124, s5);                               // lw v1, 124(s5)
  c->sw(v1, 44, s4);                                // sw v1, 44(s4)

  block_13:
  c->lw(t9, 112, s5);                               // lw t9, 112(s5)
  bc = c->sgpr64(t9) == 0;                          // beq t9, r0, L90
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_15;}                          // branch non-likely

  c->daddiu(sp, sp, -80);                           // daddiu sp, sp, -80
  c->sq(gp, 0, sp);                                 // sq gp, 0(sp)
  c->sq(s5, 16, sp);                                // sq s5, 16(sp)
  c->sq(s4, 32, sp);                                // sq s4, 32(sp)
  c->sq(s1, 48, sp);                                // sq s1, 48(sp)
  c->mov64(a0, gp);                                 // or a0, gp, r0
  c->mov64(a1, s5);                                 // or a1, s5, r0
  c->mov64(a2, s4);                                 // or a2, s4, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sq(s3, 64, sp);                                // sq s3, 64(sp)
  c->jalr(call_addr);                               // jalr ra, t9
  c->lq(gp, 0, sp);                                 // lq gp, 0(sp)
  c->lq(s5, 16, sp);                                // lq s5, 16(sp)
  c->lq(s4, 32, sp);                                // lq s4, 32(sp)
  c->lq(s1, 48, sp);                                // lq s1, 48(sp)
  c->lq(s3, 64, sp);                                // lq s3, 64(sp)
  c->daddiu(sp, sp, 80);                            // daddiu sp, sp, 80
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  if (sp2d_native) {sp2d_stage = SP2D_AT_15; goto sp2d_loop;}
#endif

  block_15:
  c->lw(a1, 120, s5);                               // lw a1, 120(s5)
  c->lw(v1, 116, s5);                               // lw v1, 116(s5)
  bc = c->sgpr64(a1) == 0;                          // beq a1, r0, L91
  c->dsubu(a0, v1, s0);                             // dsubu a0, v1, s0
  if (bc) {goto block_18;}                          // branch non-likely

  c->daddiu(v1, a0, -1);                            // daddiu v1, a0, -1
  bc = ((s64)c->sgpr64(v1)) >= 0;                   // bgez v1, L91
  c->sw(a0, 116, s5);                               // sw a0, 116(s5)
  if (bc) {goto block_18;}                          // branch non-likely

  c->daddiu(sp, sp, -96);                           // daddiu sp, sp, -96
  c->sq(gp, 0, sp);                                 // sq gp, 0(sp)
  c->sq(s5, 16, sp);                                // sq s5, 16(sp)
  c->sq(s4, 32, sp);                                // sq s4, 32(sp)
  c->sq(s1, 48, sp);                                // sq s1, 48(sp)
  c->sq(s3, 64, sp);                                // sq s3, 64(sp)
  c->sq(s2, 80, sp);                                // sq s2, 80(sp)
  c->mov64(a0, gp);                                 // or a0, gp, r0
  c->mov64(a3, s4);                                 // or a3, s4, r0
  c->mov64(a2, s5);                                 // or a2, s5, r0
  c->load_symbol(t9, cache.sp_relaunch_particle_2d);// lw t9, sp-relaunch-particle-2d(s7)
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9
  c->lq(gp, 0, sp);                                 // lq gp, 0(sp)
  c->lq(s5, 16, sp);                                // lq s5, 16(sp)
  c->lq(s4, 32, sp);                                // lq s4, 32(sp)
  c->lq(s1, 48, sp);                                // lq s1, 48(sp)
  c->lq(s3, 64, sp);                                // lq s3, 64(sp)
  c->lq(s2, 80, sp);                                // lq s2, 80(sp)
  c->daddiu(sp, sp, 96);                            // daddiu sp, sp, 96
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  if (sp2d_native) {sp2d_stage = SP2D_AT_18; goto sp2d_loop;}
#endif

  block_18:
  c->lqc2(vf1, 0, s4);                              // lqc2 vf1, 0(s4)
  c->lqc2(vf2, 16, s4);                             // lqc2 vf2, 16(s4)
  c->lqc2(vf3, 32, s4);                             // lqc2 vf3, 32(s4)
  c->lqc2(vf4, 16, s5);                             // lqc2 vf4, 16(s5)
  c->lqc2(vf5, 32, s5);                             // lqc2 vf5, 32(s5)
  c->lqc2(vf6, 48, s5);                             // lqc2 vf6, 48(s5)
  c->lqc2(vf7, 64, s5);                             // lqc2 vf7, 64(s5)
  c->lwc1(f0, 96, s5);                              // lwc1 f0, 96(s5)
  c->mfc1(v1, f0);                                  // mfc1 v1, f0
  c->vmul_bc(DEST::xyzw, BC::z, vf7, vf7, vf9);     // vmulz.xyzw vf7, vf7, vf9
  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L92
  c->vadd(DEST::xyz, vf4, vf4, vf7);                // vadd.xyz vf4, vf4, vf7
  if (bc) {goto block_20;}                          // branch non-likely

  c->mov128_vf_gpr(vf8, v1);                        // qmtc2.i vf8, v1
  c->vsub_bc(DEST::w, BC::x, vf8, vf0, vf8);        // vsubx.w vf8, vf0, vf8
  c->vmul_bc(DEST::xyzw, BC::w, vf8, vf8, vf9);     // vmulw.xyzw vf8, vf8, vf9
  c->vsub_bc(DEST::w, BC::w, vf8, vf0, vf8);        // vsubw.w vf8, vf0, vf8
  c->vmul_bc(DEST::xyz, BC::w, vf4, vf4, vf8);      // vmulw.xyz vf4, vf4, vf8

  block_20:
  c->vmul_bc(DEST::xyzw, BC::y, vf10, vf4, vf9);    // vmuly.xyzw vf10, vf4, vf9
  c->vmul_bc(DEST::xyzw, BC::y, vf11, vf5, vf9);    // vmuly.xyzw vf11, vf5, vf9
  c->vmul_bc(DEST::xyzw, BC::y, vf12, vf6, vf9);    // vmuly.xyzw vf12, vf6, vf9
  c->vadd(DEST::xyzw, vf1, vf1, vf10);              // vadd.xyzw vf1, vf1, vf10
  c->vadd(DEST::zw, vf2, vf2, vf11);                // vadd.zw vf2, vf2, vf11
  c->vadd(DEST::xyzw, vf3, vf3, vf12);              // vadd.xyzw vf3, vf3, vf12
  c->vmax_bc(DEST::xyzw, BC::x, vf3, vf3, vf0);     // vmaxx.xyzw vf3, vf3, vf0
  c->sqc2(vf4, 16, s5);                             // sqc2 vf4, 16(s5)
  c->sqc2(vf1, 0, s4);                              // sqc2 vf1, 0(s4)
  c->sqc2(vf2, 16, s4);                             // sqc2 vf2, 16(s4)
  c->sqc2(vf3, 32, s4);                             // sqc2 vf3, 32(s4)
  c->lwc1(f0, 24, s4);                              // lwc1 f0, 24(s4)
  c->cvtws(f0, f0);                                 // cvt.w.s f0, f0
  c->mfc1(v1, f0);                                  // mfc1 v1, f0
  c->dsll32(v1, v1, 16);                            // dsll32 v1, v1, 16
  c->dsra32(v1, v1, 16);                            // dsra32 v1, v1, 16
  c->mtc1(f0, v1);                                  // mtc1 f0, v1
  c->cvtsw(f0, f0);                                 // cvt.s.w f0, f0
  c->swc1(f0, 24, s4);                              // swc1 f0, 24(s4)
  c->lw(v1, 104, s5);                               // lw v1, 104(s5)
  c->andi(v1, v1, 128);                             // andi v1, v1, 128
  bc = c->sgpr64(v1) == 0;                          // beq v1, r0, L93
  c->load_symbol(t9, cache.sp_orbiter);             // lw t9, sp-orbiter(s7)
  if (bc) {goto block_22;}                          // branch non-likely

  c->daddiu(sp, sp, -96);                           // daddiu sp, sp, -96
  c->sq(gp, 0, sp);                                 // sq gp, 0(sp)
  c->sq(s5, 16, sp);                                // sq s5, 16(sp)
  c->sq(s4, 32, sp);                                // sq s4, 32(sp)
  c->sq(s1, 48, sp);                                // sq s1, 48(sp)
  c->sq(s3, 64, sp);                                // sq s3, 64(sp)
  c->mov64(a0, gp);                                 // or a0, gp, r0
  c->mov64(a1, s5);                                 // or a1, s5, r0
  c->mov64(a2, s4);                                 // or a2, s4, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sq(s2, 80, sp);                                // sq s2, 80(sp)
  c->jalr(call_addr);                               // jalr ra, t9
  c->lq(gp, 0, sp);                                 // lq gp, 0(sp)
  c->lq(s5, 16, sp);                                // lq s5, 16(sp)
  c->lq(s4, 32, sp);                                // lq s4, 32(sp)
  c->lq(s1, 48, sp);                                // lq s1, 48(sp)
  c->lq(s3, 64, sp);                                // lq s3, 64(sp)
  c->lq(s2, 80, sp);                                // lq s2, 80(sp)
  c->daddiu(sp, sp, 96);                            // daddiu sp, sp, 96

  block_22:
  c->lq(v1, 32, s4);                                // lq v1, 32(s4)
  c->lw(a0, 104, s5);                               // lw a0, 104(s5)
  c->andi(a1, a0, 2);                               // andi a1, a0, 2
  bc = c->sgpr64(a1) == 0;                          // beq a1, r0, L94
  c->andi(a1, a0, 4);                               // andi a1, a0, 4
  if (bc) {goto block_25;}                          // branch non-likely

  bc = c->sgpr64(v1) != 0;                          // bne v1, r0, L94
  c->pextuw(t4, v1, r0);                            // pextuw t4, v1, r0
  if (bc) {goto block_25;}                          // branch non-likely

  bc = c->sgpr64(t4) == 0;                          // beq t4, r0, L96
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_30;}                          // branch non-likely


  block_25:
  bc = c->sgpr64(a1) == 0;                          // beq a1, r0, L95
  c->andi(a0, a0, 1);                               // andi a0, a0, 1
  if (bc) {goto block_27;}                          // branch non-likely

  c->pcpyud(t4, v1, r0);                            // pcpyud t4, v1, r0
  c->pexew(t4, t4);                                 // pexew t4, r0, t4
  bc = ((s64)c->sgpr64(t4)) <= 0;                   // blez t4, L96
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_30;}                          // branch non-likely


  block_27:
  bc = c->sgpr64(a0) == 0;                          // beq a0, r0, L97
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_31;}                          // branch non-likely

  c->mov128_gpr_vf(v1, vf1);                        // qmfc2.i v1, vf1
  c->pcpyud(v1, v1, r0);                            // pcpyud v1, v1, r0
  c->pexew(v1, v1);                                 // pexew v1, r0, v1
  bc = ((s64)c->sgpr64(v1)) < 0;                    // bltz v1, L96
  c->mov128_gpr_vf(v1, vf2);                        // qmfc2.i v1, vf2
  if (bc) {goto block_30;}                          // branch non-likely

  c->pcpyud(v1, v1, r0);                            // pcpyud v1, v1, r0
  c->pexew(v1, v1);                                 // pexew v1, r0, v1
  bc = ((s64)c->sgpr64(v1)) >= 0;                   // bgez v1, L97
  // nop                                            // sll r0, r0, 0
  if (bc) {goto block_31;}                          // branch non-likely

  block_30:
  c->load_symbol(t9, cache.sp_free_particle);       // lw t9, sp-free-particle(s7)
  c->mov64(a0, gp);                                 // or a0, gp, r0
  c->mov64(a1, s1);                                 // or a1, s1, r0
  c->mov64(a2, s5);                                 // or a2, s5, r0
  c->mov64(a3, s4);                                 // or a3, s4, r0
  call_addr = c->gprs[t9].du32[0];                  // function call:
  c->sll(v0, ra, 0);                                // sll v0, ra, 0
  c->jalr(call_addr);                               // jalr ra, t9

  block_31:
  c->daddiu(s3, s3, -1);                            // daddiu s3, s3, -1
  c->daddiu(s5, s5, 144);                           // daddiu s5, s5, 144
  c->daddiu(s4, s4, 48);                            // daddiu s4, s4, 48
  bc = c->sgpr64(s3) != 0;                          // bne s3, r0, L85
  c->daddiu(s1, s1, 1);                             // daddiu s1, s1, 1
#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  if (bc && sp2d_native) {goto sp2d_loop;}
#endif
  if (bc) {goto block_1;}                           // branch non-likely

#if defined(__sh__) && defined(DC_MIPS2C_LEVEL)
  sp2d_end:
  if (sp2d_checking) {
    ++dc_sp2d_checked;
    if (sp2d_hash(sp2d_cpu, sp2d_vec, sp2d_count) != sp2d_check_hash) ++dc_sp2d_mismatches;
  }
#endif
  c->mov64(v0, s1);                                 // or v0, s1, r0
  c->ld(ra, 0, sp);                                 // ld ra, 0(sp)
  c->lq(gp, 112, sp);                               // lq gp, 112(sp)
  c->lq(s5, 96, sp);                                // lq s5, 96(sp)
  c->lq(s4, 80, sp);                                // lq s4, 80(sp)
  c->lq(s3, 64, sp);                                // lq s3, 64(sp)
  c->lq(s2, 48, sp);                                // lq s2, 48(sp)
  c->lq(s1, 32, sp);                                // lq s1, 32(sp)
  c->lq(s0, 16, sp);                                // lq s0, 16(sp)
  //jr ra                                           // jr ra
  c->daddiu(sp, sp, 128);                           // daddiu sp, sp, 128
  goto end_of_function;                             // return

  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  // nop                                            // sll r0, r0, 0
  end_of_function:
  return c->gprs[v0].du64[0];
}

void link() {
  cache.sp_frame_time = intern_from_c("*sp-frame-time*").c();
  cache.sp_free_particle = intern_from_c("sp-free-particle").c();
  cache.sp_orbiter = intern_from_c("sp-orbiter").c();
  cache.sp_relaunch_particle_2d = intern_from_c("sp-relaunch-particle-2d").c();
  gLinkedFunctionTable.reg("sp-process-block-2d", execute, 256);
}

} // namespace sp_process_block_2d
} // namespace Mips2C
