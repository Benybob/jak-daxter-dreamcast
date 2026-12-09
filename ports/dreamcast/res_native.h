/* res-lump lookup-tag-idx in C for the level ELF (AI-assisted), ISC. res_native.c */
#ifndef DC_RES_NATIVE_H
#define DC_RES_NATIVE_H
#include <stdint.h>
#include "goal_runtime.h"
#include "goal_module.h"
/* Calls since install; how many also ran the original GOAL method; how many
 * of those differed, with the first one's results and name symbol.
 * The by_name counts are entity-by-name's (calls, answers from the table,
 * hits also run in GOAL, of those that differed, table clears).
 * --dump dc_res_native 56 */
typedef struct {uint32_t calls,checked,mismatches,name;uint64_t got,want;
 uint32_t by_name_calls,by_name_hits,by_name_checked,by_name_mismatches,by_name_flushes,bones_skipped;} dc_res_native_counts;
extern volatile dc_res_native_counts dc_res_native;
/* After GAME.CGO: res-lump's method 19 (and descendants holding it) becomes
 * the C version. Returns 0, changing nothing, if the type or method is not
 * as expected. */
int dc_res_native_install(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* entity-by-name answered from a table under the levels' signature. */
int dc_res_native_install_by_name(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* bones-mtx-calc-execute only empties its list (the PS2 renderers are off). */
int dc_res_native_install_bones(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* draw-bones a no-op unless a ripple or death-timer needs it. --dump
 * dc_draw_bones_native 8: calls, calls that ran the original. */
extern volatile uint32_t dc_draw_bones_native[2];
int dc_res_native_install_draw_bones(dc_goal_runtime *rt,dc_goal_cache_sync sync);
extern volatile uint32_t dc_dapd_native[4];
int dc_res_native_install_dapd(dc_goal_runtime *rt,dc_goal_cache_sync sync);
extern volatile uint32_t dc_rcyl_native[3];
int dc_res_native_install_rcyl(dc_goal_runtime *rt,dc_goal_cache_sync sync);
enum {DC_CHECK_SCRATCH_BYTES=2*(128+48*128)};
extern unsigned char dc_check_scratch[DC_CHECK_SCRATCH_BYTES];
extern volatile uint32_t dc_check_scratch_taken;
extern volatile uint32_t dc_curve_native[3];
int dc_res_native_install_curve(dc_goal_runtime *rt,dc_goal_cache_sync sync);
extern volatile uint32_t dc_maxis_native[3];
int dc_res_native_install_maxis(dc_goal_runtime *rt,dc_goal_cache_sync sync);
extern volatile uint32_t dc_qzxy_native[3];
int dc_res_native_install_qzxy(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* drawable-tree-instance-tie's draw a no-op: the logic BSP keeps the tie trees
 * for their collision only (build_logic_bsp.py). Counts calls. */
extern volatile uint32_t dc_res_native_tie_draws;
int dc_res_native_install_tie_draw(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* quaternion->matrix, quaternion*! and quaternion-normalize! in C: per
 * function (in that order) calls, calls also run in GOAL and compared, and
 * of those the ones whose bytes differed. --dump dc_quat_native 36 */
typedef struct {uint32_t calls[3],checked[3],mismatches[3];} dc_quat_native_counts;
extern volatile dc_quat_native_counts dc_quat_native;
int dc_res_native_install_quaternion(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* collide-cache-using-box-test in C: calls, calls also run in GOAL and
 * compared, and of those the ones whose answers differed. --dump dc_box_native 12 */
typedef struct {uint32_t calls,checked,mismatches;} dc_box_native_counts;
extern volatile dc_box_native_counts dc_box_native;
int dc_res_native_install_box_test(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* decomp-fixed and decomp-frame (joint.gc) in C: each joint's animation data
 * added into the frame. --dump dc_decomp_native 24: calls, calls also run in
 * GOAL and compared, and of those the ones whose bytes differed, for fixed
 * then frame. */
typedef struct {uint32_t calls[2],checked[2],mismatches[2];} dc_decomp_native_counts;
extern volatile dc_decomp_native_counts dc_decomp_native;
int dc_res_native_install_decomp(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* sp-get-particle in C. --dump dc_getp_native 12: calls, calls also run in
 * GOAL and compared, and of those the ones that differed. */
typedef struct {uint32_t calls,checked,mismatches;} dc_getp_native_counts;
extern volatile dc_getp_native_counts dc_getp_native;
/* vector-vector-distance and vector-length in C. --dump dc_vlen_native 24:
 * calls, calls also run in GOAL and compared, mismatches; distance then length. */
typedef struct {uint32_t calls[2],checked[2],mismatches[2];} dc_vlen_native_counts;
extern volatile dc_vlen_native_counts dc_vlen_native;
/* vector-cross! and vector-matrix*! in C. --dump dc_vops_native 24: calls,
 * compared, mismatches (each a pair: cross, then matrix). */
typedef struct {uint32_t calls[2],checked[2],mismatches[2];} dc_vops_native_counts;
extern volatile dc_vops_native_counts dc_vops_native;
/* mem-copy! in C. --dump dc_mcopy_native 16: calls, compared, mismatches,
 * installed. */
typedef struct {uint32_t calls,checked,mismatches,installed;} dc_mcopy_native_counts;
extern volatile dc_mcopy_native_counts dc_mcopy_native;
/* ps2-parts? on: the original's particle density falloff (each frame). */
void dc_res_native_ps2_particles(dc_goal_runtime *rt);
/* art-group's lookup-art in C. --dump dc_art_native 40: calls, compared,
 * mismatches, whether it is installed, and the first mismatch's group, name,
 * type, C result and GOAL result (two words). */
typedef struct {uint32_t calls,checked,mismatches,installed,first[6];} dc_art_native_counts;
extern volatile dc_art_native_counts dc_art_native;
/* cspace<-parented-transformq-joint! in C (mips2c_dc.cpp's dc_run calls it for
 * that function): its 80 bytes for the cspace's bone, from the cspace and the
 * transformq. --dump dc_cspace_native 12: calls, calls also run translated and
 * compared, and of those the ones whose bytes differed. */
typedef struct {uint32_t calls,checked,mismatches;} dc_cspace_native_counts;
extern volatile dc_cspace_native_counts dc_cspace_native;
void dc_native_cspace_ptq(uint32_t cspace,uint32_t transformq,float out[20]);
int dc_res_native_install_cspace(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* vector-orient-by-quat! in C. --dump dc_vorient_native 12: calls, checked, mismatches. */
int dc_res_native_install_vorient(dc_goal_runtime *rt,dc_goal_cache_sync sync);
extern volatile uint32_t dc_vorient_native[3];
/* sp-orbiter in C (sparticle.cpp's particle loop calls it for a particle with
 * flag 128): the cpuinfo's omega, radius and rotvel3d and the sprite's x, y
 * and z, as the GOAL function stores them. frame_y is *sp-frame-time*'s y.
 * --dump dc_orbiter_native 12: calls, calls also run in GOAL and compared, and
 * of those the ones whose bytes differed. */
typedef struct {uint32_t calls,checked,mismatches;} dc_orbiter_native_counts;
extern volatile dc_orbiter_native_counts dc_orbiter_native;
void dc_native_sp_orbiter(uint32_t cpuinfo,uint32_t sprite,float frame_y);
/* dead-pool-heap's find-gap-by-size in C. --dump dc_gap_native 20: calls,
 * records walked, calls with no gap (the spawn fails), compared, mismatches. */
extern volatile uint32_t dc_gap_native[5];
/* Actor births through init-entity. --dump dc_actor_births 336: inits, actors
 * left 'ready (never initialized), viewer stand-ins (type code not loaded),
 * then up to 8 names of each. */
typedef struct {uint32_t inits,ready,viewers;char ready_name[8][20],viewer_name[8][20];uint32_t pad;} dc_actor_births_counts;
extern volatile dc_actor_births_counts dc_actor_births;
#endif
