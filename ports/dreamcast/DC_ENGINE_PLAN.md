# A Dreamcast-native engine under Jak's gameplay

AI-assisted plan (2026-12-03). Until now the port has run the PS2 game as
written and sped up its hottest pieces one at a time. That has taken the
heaviest level from far off to 83 ms a frame, but each step now gains about
1 ms. This plan changes the approach. Jak's gameplay stays the original GOAL
code (98% of the game, and the part that makes it Jak and Daxter). The engine
underneath it is rebuilt around the Dreamcast's strengths, and the content is
adapted offline where the PS2 relied on hardware the Dreamcast lacks.

## Where a frame goes now

Robot Cave, the heaviest level (Flycast, frames 400 to 560):

| part | ms | what it is |
|---|---|---|
| GOAL logic | 52.4 | the frame's game code |
| &nbsp;&nbsp;target (Jak) | 13.0 | Jak's movement, collision queries, state machine |
| &nbsp;&nbsp;display | 10.9 | joint math and per-actor draw setup |
| &nbsp;&nbsp;camera-slave | 6.6 | camera collision and smoothing |
| &nbsp;&nbsp;~180 other actors | ~12 | their logic, mostly small |
| draw | 30.6 | terrain, instances, skinned models, particles to the PVR |
| total | 83.0 | 15 frames a second at best; 33 ms is 30 |

Lighter levels are already at 27 to 40 ms. Jungle (79), sunken (73),
village2/3 (57) and citadel (66) are the other heavy ones.

## What the Dreamcast is good at, and what it is not

| Dreamcast strength | How the engine uses it |
|---|---|
| PowerVR tile renderer: opaque overdraw is nearly free, translucency is sorted per pixel in hardware | One pass per object, no CPU sorting of translucent polygons |
| Modifier volumes | Jak's shadow as a hardware volume, instead of PS2 shadow geometry |
| VQ texture compression (1/8 the size) | All level textures VQ, which also frees memory |
| Hardware fog table | Distance fog without per-vertex work |
| SH-4 FPU: `ftrv` (4x4 matrix times vector in one instruction), `fipr`, `fsrra` | Native transform, skinning and collision math |
| Store queues to the TA | Already used for terrain; extend to every draw |

| PS2 strength the Dreamcast lacks | What the port does instead |
|---|---|
| VU0/VU1 vector units running beside the CPU | Fewer, prebuilt vertices; work moved offline |
| 64-bit integer registers (GOAL's int is 64-bit) | 32-bit code where values fit (most of them) |
| 32 MB main RAM (Dreamcast: 16 MB) | Smaller streamed chunks, VQ textures |
| Very high fill rate for multi-pass effects | Single-pass materials; cut where needed |

## The phases

Each phase keeps the rules already in force: the frame-500 screenshot must
match apart from particles, every continue point must load and play, and
LEVEL_PLAN.md gets the per-level frame table.

### A. Logic: the biggest share (52 of 83 ms in Robot Cave)

The first measurement (2026-12-04, Robot Cave, frames 400 to 560) split the
logic time by where the CPU actually was, not by process:

| where | share of the frame | ms |
|---|---|---|
| C translations of PS2 assembly (collision, joints) | 22% | 18 |
| runtime checks and bridges (process switches, spans, heap and stack checks, symbol lookups) | 17% | 14 |
| compiled GOAL | 14% | 12 |

The runtime that runs the game's processes re-checked its own state on
every switch and bridge call. It is built that way for the test ELFs, which
feed it bad input on purpose; the game never does.

0. **Lean runtime (done, 2026-12-04).** The play ELF builds the runtime with
   `DC_LEAN_RUNTIME`: a resume trusts the fiber its init checked, the span
   table and scope stack are checked at registration, and the kernel context
   and current process are read in place. The test ELFs keep every check.
   Robot Cave's logic went from 53.0 to 43.4 ms.
1. **The compiler.** GOAL is compiled to SH-4 by this port's own backend
   (GOAL_SH4.md), not an optimizing one, and GOAL's 64-bit integers become
   register pairs on a 32-bit CPU. Planned passes:
   - integers narrowed to 32 bits where the types allow (pointers, symbols,
     int32/uint32 fields, loop counters);
   - better register allocation, so values stay in registers;
   - small accessors inlined.

   This speeds up all game code at once. The first step is measuring how much
   of the logic time is pair arithmetic and stack traffic.
2. **Native systems.** These systems get rewritten in C for the SH-4, behind
   the same GOAL interfaces:
   - Jak's collision and movement core;
   - the camera;
   - the whole joint-animation pipeline (decompression, blending, matrices);
   - actor collision queries.

   The original GOAL stays callable for checking, as it is for the 20-odd
   functions already native.
3. **Actor tiers.** Actors far from Jak run their logic every other frame,
   or every fourth, as the animation LOD now does for joints. Off-screen idle
   actors sleep until they are near or in view. Gameplay timing must not
   change, so each tier keeps the game clock right.

### B. Draw (30 of 83 ms)

1. **Levels converted offline** into PVR display lists: strips already
   stripped, culled per cell, VQ textures. That leaves the frame little more
   than a matrix and a store-queue copy per cell.
2. **Skinned models** use offline-built LOD meshes for actors in the distance.
3. **Hardware features:** translucency autosort, modifier-volume shadows and
   fog tables replace the CPU work done for them now.

### C. Content adapted for the Dreamcast (cuts where it cannot keep up)

- **Particle caps** per level, plus a lower spawn distance.
- **Draw distance** per level, with fog hiding the edge.
- **Ocean:** coarser far detail.
- **Multi-pass effects** with no single-pass equivalent become one pass.
- **Background detail:** animated foliage and crowd counts reduced only
  where a level stays over budget after phases A and B.

### D. Where the Dreamcast does better

- **VMU saves:** done (2026-12-03). Each save is a VMU file with its own
  icon, and four slots take 24 of the VMU's 200 blocks.
- **VMU screen:** fuel cells, orbs and health on the controller's VMU.
- **Jump Pack rumble:** the PS2 vibration cues, sent to the Jump Pack.
- **Progressive output:** 480p over the VGA cable.

## Order and expectations

A0 (the lean runtime) came first: it was the cheapest large win. The compiler
(A1) now covers 12 ms of logic, and the C translations of the collision and
joint code 18 ms, so A2's native collision core is worth as much as A1. Then B1, the
largest draw win, then A2 for the remaining hot systems. C is used only for
levels still over budget after that.

**Goals:** a steady 30 frames a second in the light and medium levels, and a
steady 20 or better in the heaviest. Whether the heaviest reach 30 depends on
what A1 and B1 deliver, which will be measured, not assumed.

## Found while adding VMU saves (2026-12-03)

The Dreamcast build never set `*kernel-boot-message*` (the PC kernel sets
`'play` at boot), so the game took its demo-disc branches:

- the pause menu used the demo options list, which has no save or load;
- a reset went to "demo-start";
- other branches (crates, the sage, the muse, death animations) behaved as
  on the demo disc.

The play ELF now sets it to `'play`.
