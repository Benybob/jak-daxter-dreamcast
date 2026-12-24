# Level plan: what a retail level needs in Dreamcast RAM (2026-11-04, AI-assisted)

The Jak arena now runs the original target, sidekick, HUD and camera processes
with original dead-pool compaction (7652 of 7652, see
[ARENA_JAK_NOTES.md](ARENA_JAK_NOTES.md)). After GAME.CGO and the player art,
the GOAL arena has about 100 KB free and the KOS heap a few KB. A level is the
next blocker. This page measures what one needs.

`audit_level_dgo.py <DGO>` reads the owner's extracted level DGO and prints
each object's kind and size, then attributes the BSP's bytes to GOAL types
from the v4 link table (each basic's tag is a type binding; bytes up to the
next tag count toward it, so trailing inline data is included in the basic
before it). It writes nothing.

## Measured (retail DGOs, bytes)

| Level | BSP | of which render-only | BSP for logic | Texture pages | Other data (art, entities) | Code |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| TIT (title) | 193,216 | 1,200 | 185,856 | 643,440 | 462,160 | 26,048 |
| INT (intro) | 789,776 | 728,308 | 54,028 | 564,704 | 291,952 | 4,336 |
| TRA (Geyser Rock) | 4,507,296 resident | 4,143,496 (91.9%) | 363,800 | 1,603,264 | 570,800 | 47,968 |
| BEA (Sentinel Beach) | 6,378,976 | 5,365,780 (84.9%) | 954,684 | 2,192,192 | 1,690,416 | 237,584 |
| VI1 (Sandover Village) | 7,479,408 | 5,951,212 (80.3%) | 1,464,180 | 1,982,816 | 1,606,592 | 259,968 |

Render-only types are the ones only the PS2 renderers read: `instance-tie`,
`tfragment`, `tie-fragment`, `time-of-day-palette`, `instance-shrubbery`,
`generic-shrub-fragment`, `shrubbery`, the tie/shrub prototypes and
`adgif-shader-array`. For Geyser Rock the rest is mainly `collide-frag-mesh`
(164,848) and `collide-fragment`, the `draw-node` tree (23,296), `nav-mesh`
(13,720), `level-vis-info` (9,072), 152 `entity-actor`s and their
`drawable-actor`s, ambients, and floats (94,880, attribution includes the data
that follows them).

## What this means

On PS2 a level is one 10 MiB level heap and two are resident. On a 16 MiB
Dreamcast running all of GAME.CGO that cannot work, but most of a level is
render data the Dreamcast draws differently anyway:

1. **Render data stays out of the GOAL arena.** The port already draws levels
   from offline-converted packages (`render_package`, sector and instance
   caches, the beach/village flythroughs) streamed from VRAM or disc. A level
   keeps those packages, built from the same BSP by the existing converters.
2. **A logic BSP.** Rebuild the level's BSP object without the render-only
   trees: the same bsp-header, collision, nav, vis info, entities and actors,
   with the drawable trees that held tfrag/tie/shrub emptied. For Geyser Rock
   that is about 364 KB instead of 4.5 MB. It must be a valid v4 object
   (pointer and type tables rebuilt) so original `login`, entity birth and
   collision run unchanged.
3. **Textures in VRAM.** The 1.6 MB of Geyser Rock texture pages go to VRAM as
   PowerVR textures; the GOAL side keeps the texture-page records.
4. **Level code** (48 KB for Geyser Rock) compiles to SH-4 like GAME.CGO.
5. **Art and entity data** (571 KB for Geyser Rock: scarecrow, sharkey,
   platforms...) are loaded as now, through original art login.

Even the smallest real level needs about 1 MB resident (logic BSP, art, code),
against about 100 KB free. That room has to come from the options in
[MEMORY_PLAN.md](MEMORY_PLAN.md): smaller GAME.CGO code (a register
allocator), the 984 KiB `*nk-dead-pool*` sized for the level actually loaded,
and the KOS loader buffers returned to the arena after boot.

## Logic BSP builder (done)

`build_logic_bsp.py <DGO>` writes `build/logic-bsp/<LEVEL>-LOGIC.DGO` (one
retail-format v4 object) and a JSON report. `bsp_graph.py` splits the BSP into
objects at 16-aligned basic tags, folding pieces nothing points into
(inline-array elements, array content-type tags) into the object before them.
The builder removes the render trees from `drawable-trees` (length rewritten,
kept trees first, freed slots zeroed and no longer relocated), keeps
everything reachable from the bsp-header without entering a render tree,
compacts it, remaps every pointer and binding, re-encodes the link table and
decodes the result to check that the pointer and binding tables round-trip.
It refuses if any kept pointer reaches dropped data.
`tests/test_logic_bsp.py` round-trips synthetic tables (runs of 255 and
more, an exact multiple of 255, 1- to 4-byte binding deltas).

| Level | BSP data | Logic BSP | Kept trees | Dropped trees |
| --- | ---: | ---: | --- | --- |
| INT | 782,336 | 44,576 | actor, collide-fragment, ambient | render |
| TRA | 4,507,296 | 378,128 | actor, collide-fragment, ambient | tfrag, 2 instance-tie, lowres-tfrag, instance-shrub |
| BEA | 6,320,464 | 994,832 | actor, collide-fragment, ambient | tfrag, trans-tfrag, instance-tie, instance-shrub |
| VI1 | 7,415,392 | 1,509,632 | actor, collide-fragment, ambient | tfrag, trans-, lowres-, dirt-tfrag, 3 instance-tie, instance-shrub |

Not yet shown: that original `login`, entity birth and collision accept it.
Tie collision (11,744 bytes of `collide-frag-mesh` under Geyser Rock's ties)
was dropped with the tie trees; it is kept since 2026-11-13 (below).

## Original login accepts it (Flycast)

`jak-dc-level.elf` is the DGO boot (532 checks) plus one phase
(`level_logic.c`, `-DDC_LEVEL_LOGIC`): it reads `/cd/TRA-LOGIC.DGO`, links it
with `dc_goal_load_v4_single` (`goal_art.c`), checks the root is a typed
`bsp-header` whose `drawable-trees` is a `drawable-tree-array`, and calls the
original `(method login bsp-header)` (method 9, authenticated by its code
entry). Result: **533 of 533**. 378,128 bytes linked, 3,545 pointers and 3,111
bindings, 3 trees (actor, collide-fragment, ambient), login returned the header
and left no fault. `--dump dc_level_logic_evidence 128`.

Two things it needed:
- Level data binds actor types its own code defines later (`tra-pontoon`,
  `training-cam`, `warpgate`, `scarecrow-a`...). The original linker interns a
  forward type for those; the art loader refused them. `links()` now takes a
  flag, and only the single-object level loader interns forward types
  (`dc_goal_intern_type`, the binding's method count). 20 new symbols.
- A disc boot loads the flat binary, so this ELF links its boot romdisk at
  0x8cb00000 like the Jak ELF; at 0x8cd80000 `KERNEL.CGO` did not open.
  `make_boot_gdi.py --require` names the staged files the disc must have.

Build and run (from the repo root). Current disc, in `build/level-disc`:
`TRAINING.DGO` (`TRA-LEVEL.DGO`, art groups and logic BSP), `VILLAGE1.DGO`
(`VI1-LOGIC.DGO`), `TRA-CODE.DGO`, `VI1-CODE.DGO`, `TRA.VIS`, `VI1.VIS`,
`EICHAR.DGO`, `DIR-TPAGES.DGO`:

```text
python ports/dreamcast/build_logic_bsp.py --art <TRA.DGO>
python ports/dreamcast/build_logic_bsp.py <VI1.DGO>
python ports/dreamcast/build_level_code.py TRA   (and VI1)
make ... jak-dc-level.elf
python ports/dreamcast/make_boot_gdi.py ports/dreamcast/jak-dc-level.elf --ip-template <ip.tmpl> \
  --staged ports/dreamcast/build/level-disc --require TRAINING.DGO --require VILLAGE1.DGO --output ports/dreamcast/build/level-gdi
python ports/dreamcast/verify_backend.py <flycast> ports/dreamcast/jak-dc-level.elf \
  --disc ports/dreamcast/build/level-gdi/jak-arena.gdi --nm <sh-elf-nm> --tests 543 --timeout 300
```

### The level's code

`build_level_code.py TRA` compiles the `.o` entries of `dgos/tra.gd`
(training-obs, training-part) from goal_src after all of GAME.CGO, through the
same frontend batch and whole-module SH-4 lowering as `build_game_cgo.py`, into
`build/level-code/TRA-CODE.DGO` (DCSH: 65,520 + 36,742 bytes). Both compiled on
the first try. `jak-dc-level.elf` loads it from `/cd` with the native DGO loader
before the BSP, as TRA.DGO orders code before data. Result: **537 of 537**:
both startups run, the seven training actor types the BSP binds
(`tra-pontoon`, `training-cam`, `scarecrow-a`/`-b`, `tra-iris-door`,
`training-water`, `training-part`) are the code's deftypes, not forward types,
and login still passes. The code costs 75 KB of arena. `warpgate` and
`warp-gate-switch` come from `villagep-obs` (VILLAGEP.CGO) and stay forward
types.

### Original level loading (Flycast, 538 of 538)

`jak-dc-level.elf` now loads Geyser Rock the way the game does. Before the
headless display-loop frames it loads TRA-CODE.DGO, installs the DGO server
(`level_dgo_rpc.c`) and calls the original `want-levels` and
`want-display-level` of `*load-state*` for `'training`. Then display-loop's
original `level-update` does the rest: `load-state update!` calls
`level-get-for-use`, `alloc-levels!` takes two level heaps, `load-begin` sends
the RPC-DGO request, `load-continue` links the object, `login-begin` and
`level-update-after-load` log it in, and the next frame births it and makes it
active. `dc_level_check` then asks the original `level-status`: `'active`; the
bsp-header the original relocate attached points back at the level, with all
152 actors.

Pieces:
- **Level heaps.** `dreamcast_memory_budget.gc` sets `LEVEL_HEAP_SIZE` and
  `LEVEL_HEAP_SIZE_DEBUG` to 1 MiB (PS2 10,416 KiB). GAME.CGO was rebuilt; the
  kernel boot still passes 90 and 532.
- **RPC-DGO server** (`level_dgo_rpc.c`). The shared bridge binds original
  `rpc-call`, `link-begin` and `link-resume` to optional hooks
  (`dc_goal_rpc_handler`, `dc_goal_link_begin_handler`); without them every
  other ELF behaves as before. The server reads each object to the request's
  `bt` (align64 of the heap's current) and links a v4 data object in place
  there (`dc_goal_link_v4_at`); `link-begin` advances the heap past it and,
  with execute-login, calls its original relocate (method 7). Loading is
  synchronous, so `rpc-busy?` stays 0.
- **The file name.** With vis off, `load-begin` asks for `<name>.DGO`, so the
  disc holds the logic BSP as `TRAINING.DGO`.
- **A pending fault.** `load-begin` kmallocs two 2 MiB load buffers from the
  1 MiB heap; they are refused (as PS2 would refuse) and leave a BAD_ARGUMENT
  pending. The server records it (`prior_error`) and starts clean, as the IOP
  never saw EE faults. The buffers are not needed: objects go straight to `bt`.

### Toward actors: birth's entity table

After the level was active no actor spawned, and `bsp-header birth` (method
18, wrapped by a diagnostic probe) left the level's `entity` field (+280) at 0
with BAD_ARGUMENT: its `(new 'loading-level 'entity-links-array ...)` failed.
- `'loading-level` is the C kernel's fixed heap symbol, whose value is a kheap:
  the global heap, or a level's heap while that level loads and births
  (`load-begin`, level `birth`). The bridge refused it. `new` on it now
  kmallocs from that kheap (16-byte aligned from `current`, refused at `top`,
  zeroed), or uses the arena when its value is the global heap's.
- The port does not bind the fixed slot, so compiled code links an interned
  `loading-level`; the bridge finds that symbol by name.
- `alloc-levels!` called `load-package "art"` and `"common"`, which reached the
  unbound C `dgo-load` (BAD_FUNCTION from `load-package`, found with
  `dc_goal_missing_call_probe`, which records the GOAL caller of a call to a
  non-function). The DGO boot now records the resident packages in
  `*kernel-packages*` after GAME.CGO, as the C kernel does: kernel, engine,
  art, common.

Observed after these (Flycast, 538 of 538): `bsp-header birth` runs once with
no fault and allocates the level's `entity-links-array` (152 links) and
ambient table from the level heap; no call reaches a non-function.

### Why no actor is born yet

`actors-update` (wrapped: it runs every one of the 60 frames) has
`*vis-actors*` on, and the level's `vis-info` 0 is set while `all-visible?` is
`'loading`, so its vis branch births nothing. That is the original behaviour
until a VIS file arrives: `init-vis` marks the level `'loading`, and
`load-state update!` only calls `load-vis-info` (a ramdisk RPC fill of the
level's VIS file, then `ramdisk-load` chunks) once the camera is inside the
level's boxes. In this headless boot nothing puts a camera there: there is no
target or camera process, and the camera position is the origin, about
1,500 m from Geyser Rock's first actor (-1,199 m, 16 m, 925 m). Actors need the
player in the level (its camera inside the boxes) and an IOP ramdisk server
for the VIS file, as the PC port's overlord provides.

### Jak in the level ELF (Flycast, 539 of 539)

To put a camera in the level, `jak-dc-level.elf` now spawns Jak too
(`level_player.c`, the Jak ELF's player path without its arena renderer):
the texture-page directory and eichar load from `/cd` through their original
relocate methods, the original `get-or-create-continue!` gives the continue
point, original `start 'play` runs with the listener as caller, and the
target's armed main thread on `*dram-stack*` is imported as a native fiber;
the display frames then run him beside the loading level.
- Room: `LEVEL_HEAP_SIZE` is now 512 KiB per level (Geyser Rock uses about
  400 KB after birth), so eichar (1,318,288 bytes) fits beside the two level
  heaps; 1.54 MB of arena is free after the player starts.
- The level ELF links the Jak player's bridge and span ledger
  (`level_goal_bridge.o`, `level_process_spans.o`, `-DDC_ARENA_JAK_PLAYER`
  without the arena renderer flags): start's spawns (target, sidekick, HUD)
  are admitted under the bound listener and the ledger follows shrunk heaps.
  With the generic bridge the scope entry refused them (BAD_ARGUMENT).
- The disc adds EICHAR.DGO and DIR-TPAGES.DGO from `build/jak-art-disc`.

### Actors are born (Flycast, 539 of 539, 180 frames)

With Jak at Geyser Rock's `training-start` (original `get-continue-by-name`),
the original camera follows him into the level, the level asks the IOP
ramdisk for its VIS file, and original `actors-update` births actors: 90
processes under `*entity-pool*` after 180 frames (training-cam, viewer, eco,
...). Jak is in `target-stance-ambient` at (-1316.8, 6.9, 1057.8) m, the camera
at (-1325.1, 11.3, 1063.3) m. What it took:
- **Process spawns from a running process.** `run-function-in-process` runs
  every init under a catch frame; the catch bridge only supported catches on
  the root C stack, so a spawn from a process's own code (target-continue's
  `cam-start`, every actor birth) left the child `initialize-dead` without
  running its init. A catch now lives on whichever stack makes it: a running
  fiber's working stack, or the KOS thread's. Its body cannot yield (the pp
  bracket blocks stack transfers), so it is thrown to and returns on the same
  stack. The Jak bridge's spawn admission now also applies under a fiber's
  bound process context.
- **loado.** Original `texture-page-login` asks the C kernel's `loado` for any
  texture page not resident; the port had none, so a missing-function stub
  returned 0, which GOAL treats as a page and relocates. It now answers #f, as
  a disc kernel with nothing to load from would.
- **The IOP ramdisk** (RPC port 2, `level_dgo_rpc.c`): fill opens `/cd/` plus
  the requested name (`TRA.VIS`, staged at `build/level-disc/VIS/TRA.VIS` and
  the disc root) and load reads the requested range on demand.
- **The continue point.** `get-or-create-continue!` gave the default continue
  at the origin; Geyser Rock's new-game point is `training-start`.
- `jak-dc-level.elf` runs 180 display frames.

### village1 beside Geyser Rock (Flycast, 543 of 543, 2026-11-05)

Every Geyser Rock continue point also wants village1 displayed (`lev1`), and
`target-continue` waits for it. Until now the test cleared `lev1`, because
village1's 1,509,632-byte logic BSP did not fit a 512 KiB level heap. The code
shrinking freed the room, so the original continue point now runs unchanged:
- **Level heaps** are 1,664 KiB each (`dreamcast_memory_budget.gc`). Either
  level can land in either heap, so both take village1's size.
- **village1's code** (`build_level_code.py VI1`: 12 objects, 576,416 bytes,
  from villagep-obs to sequence-a-village1) loads at boot after TRA-CODE.
- **The disc** adds `VILLAGE1.DGO` (VI1-LOGIC.DGO), `VI1-CODE.DGO` and
  `VI1.VIS`.

Measured after 180 frames: both levels `'active`; Geyser Rock's heap holds
389,664 bytes and village1's 1,526,064 (178 KB to spare); 115 actors born
under `*entity-pool*` (90 before). The arena ends at 13,076,032 of 13,631,488
bytes: **555 KB free**. village1's art groups and texture pages are not loaded
(as for Geyser Rock), so none of its actors would draw, and none is near Jak.

### Geyser Rock's art groups (Flycast, 543 of 543, 2026-11-05)

`build_logic_bsp.py --art TRA.DGO` writes `TRA-LEVEL.DGO`: the level's 11 art
groups (570,800 bytes: ecovalve, jng-iris-door, plat-eco, pontoonfive,
scarecrow-a/b, sharkey, trainingcam, warp-gate-switch, warpgate,
water-anim-training) in retail order, then the logic BSP. The disc serves it as
`TRAINING.DGO`. Texture pages stay out (1.6 MB; they belong in VRAM). Original
level loading links each one in the level heap and calls its relocate method;
art-group relocate adds it to the loading level's art directory, and level
login logs them in. After 180 frames all 11 are in Geyser Rock's directory
(`dc_level_spawn_probe.art_groups`), its heap holds 955,552 of 1,703,936 bytes,
and the arena is unchanged.

Loading 12 objects made the load take minutes in Flycast: the in-place linker's
validation pass read each pointer word from the disc with its own seek.
`dc_goal_link_v4_at` now reads an object once, into its destination (heap space
nothing owns until the link succeeds), and validates from there; symbols are
still interned only by the apply pass.

### Actors run their init (Flycast, 543 of 543)

The art loaded, but of 115 processes under `*entity-pool*` 103 stayed `'ready`:
entity `birth!` activated them and `init-from-entity!` never ran. The earlier
"actors are born" count had measured processes, not initialized actors. Four
port faults, found by wrapping original `init-entity`:

1. **`format` ~S and ~A were swapped.** kprint.cpp prints a string's characters
   for ~S and the object (quoted) for ~A. med-res actors build their skeleton
   group's name with `"med-res-~S~S"` and `"*~S-sg*"`, which came out as
   `*"med-res-jungle"""-sg*`.
2. **`string->symbol` was unbound** (kscheme.cpp's `intern`), so
   `initialize-skeleton-by-name` called a non-function. The first actor born is
   such a village1 scenery actor; its fault stayed set and refused every later
   birth. Now a bridge interns the string.
3. **Stale process-span rows refused new actors.** The ledger never retired a
   row when its process died or moved, so when the original dead-pool heap
   reused that memory the new process's note refused (line 100 overlap).
   Original compaction (`actors-update` → `compact`) copies a live process
   lower and repoints its pool record, leaving a whole stale copy, with a
   registered spawned fiber, at the old address. The ledger now takes an
   optional `unheld` hook: a row the fresh extent overlaps is dropped when
   nothing holds its process (catch frame, fiber, scope frame or allocation
   binding). Before answering, the bridge releases spawned fibers of a process
   whose `ppointer` (+20) record no longer names it, or that is `'dead`.
4. **Too few slots.** The ledger had 32 rows, the bridge 28 spawned fibers and
   36 registered thread fibers, sized for the Jak ELF's 18 live processes. Now
   256 rows, 192 spawned and 200 registered fibers (about 60 KB of bss). With
   the old sizes the first 15 actors initialized and the rest silently stayed
   `'ready`.

After 180 frames all 103 `init-entity` calls leave their process
`'waiting-to-run`; no `*entity-pool*` actor is `'ready`; 6 actors made a
draw-control from a Geyser Rock art group; one is in
`process-drawable-art-error`; the actor heap holds 230,776 bytes after their
heaps shrank. `dc_level_check` now requires no `'ready` actor and at least one
draw-control. With live actors the 180 frames take about 5.5 minutes in
Flycast, so the level suite runs with a 900 s deadline (verify_backend.py's cap
is now 900).

### Level heaps sized per slot (Flycast, 543 of 543, 2026-11-06)

Original `alloc-levels!` takes two equal level heaps, so either level fits
either slot; at 1,664 KiB each, Geyser Rock left about 700 KB of its heap
unused. The level ELF now allocates them itself before the first frame
(`alloc_level_heaps` in `level_logic.c`): level0 1 MiB for Geyser Rock (wanted
first; 955,584 bytes used) and level1 1,664 KiB for village1 (1,526,064).
`alloc-levels!` allocates only while level0's heap base is 0, so it keeps
these; the art and common packages it would also note are recorded by the DGO
boot. `dc_level_check` requires Geyser Rock in level0. The arena ends at
12,157,216 of 13,631,488 bytes: **1.47 MB free** (819 KB before), room for
the renderer's measured 1.37 MB slab. This is a choice for this pair of
levels, not the original's symmetric layout: a level larger than 1 MiB in
level0 would not fit.

### Actors run each frame; no call reaches a non-function (Flycast, 543 of 543)

- **Born actors never ran.** After their init every actor stayed
  `'waiting-to-run`: the dispatcher reached them (prevent-from-run is the normal
  execute|sleep, run-logic? is true), but `thread_resume` found no fiber,
  because registering the imported one refused it as a duplicate. The fiber
  release above ran inside the display fiber, where
  `dc_goal_unregister_thread_fiber` refuses, yet still zeroed the fiber: the
  registry kept a slot that looked free and was handed out again. The release
  now clears that registry slot itself (the released fiber is never the running
  one). Now the cameras are `idle`, eco pills `wait`, the scarecrows `idle`,
  sharkey `nav-enemy-idle`, the pontoon `rigid-body-platform-idle`, the warp
  gate switch `basebutton-up-idle`, the particle spawners active.
  `dc_level_check` requires actors that ran and suspended.
- **The streamed-art loader called a non-function every frame.**
  `external-art-buffer update` asked the IOP's STR server (RPC port 4) for
  spooled animation chunks; nothing answered, the reply kept its `invalid`
  result, `str-load-status` read that as complete and the buffer called the
  C kernel's `link` (unbound) on PS2 kernel address #x84000. The bridge now
  answers every STR request with load-msg-result error, as an IOP with no
  .STR files would, and the buffer drops it. Missing calls after 180 frames: 0
  (163 before).
- **Why only some actors draw.** Of the first 24 actors, the five with a
  Geyser Rock art group (scarecrow-b ×2, sharkey, tra-pontoon,
  warp-gate-switch) have a draw-control. Cameras, eco pills and particle
  spawners have none by design; `money` stays `'waiting-to-run` because its
  original run-logic? waits for `was-drawn`, which only a renderer sets.
  `dc_level_actor_table` lists type, state, draw-control and mask.

The actor heap (`*nk-dead-pool*`, 984 KiB as on PS2) is not a place to save:
after those 180 frames original `memory-used` reports 844,120 of 1,007,616
bytes, from Geyser Rock's actors alone (`dc_level_spawn_probe`).

Not yet: level code served through the same RPC (it loads at boot), the
level's art groups and texture pages, actor spawning over later frames,
collision queries, and the level inside the Jak ELF (its arena has no room for
two level heaps).

## Order

1. Done: the logic-BSP builder above, and original login of its output.
2. Make 1 MB: measure the boot again with the register allocator work or a
   smaller actor heap, and return the loader's KOS heap to the arena.
3. Load Geyser Rock's logic BSP, art and code through the original
   `load-dgo`/`login` path (RPC-DGO returned buffers, `link-begin`/`link-resume`),
   with the converted render package drawn by the existing renderer.
4. `start 'play` at Geyser Rock's continue point; collision under Jak.

None of this is implemented yet. The measurements above are the only result.

### The level ELF beside the PVR (Flycast, 1480 of 1480, 2026-11-06)

First step toward drawing Geyser Rock. `jak-dc-level.elf` is now built with
`DC_ARENA_COEXIST` and `arena_coexist.c`'s new `DC_LEVEL_DRAW` variant, the
same path `jak-dc-arena.elf` uses: `pvr_init`, VRAM loans from
`pvr_mem_malloc` for the PS2 DMA buffers and the boot romdisk (checked to read
back), a renderer slab of 1,507,392 bytes (the Jak ELF's measured high water
plus its margin) allocated before the GOAL arena, and a PVR scene after every
one of the 184 dispatcher calls. The GOAL arena is the rest of the 13 MiB the
level ELF had: 12,124,096 bytes, of which the run ends using 12,048,464 (75 KB
spare). The arena ELF's syncv and DMA-chain checks are skipped here: the level
ELF's frames reach neither. Nothing is drawn yet; the scenes are clears.

Next: Geyser Rock's render data (`tie_lods.py --textured --compact` on
`training-background.glb` gives an 817,744-byte DCI3 instance package; the
terrain sectors and cell split come from `make_flythrough_fixture.py`), read
from the disc, and a level renderer that takes its camera from the game's
`*math-camera*` each frame, with the same render libraries as
`arena_live_render.c`.

### Geyser Rock drawn from the game camera (Flycast, 3157 of 3157, 2026-11-06)

![first frame](build/geyser-first-frame.png) (git-ignored capture)

`level_draw.c` draws Geyser Rock in `jak-dc-level.elf` with the render
libraries `arena_live_render.c` draws beach with: the catalog and textures,
base bank, block cache, draw window, DCI3 instance package and instance cells.
Its camera is the original `*math-camera*` each frame (`dc_live_read`,
`dc_live_convert` from `arena_live_math.c`), the target 12 m ahead of the eye;
terrain comes from a ±14 m window around that target and instances out to
60 m. At the first draw the boot romdisk's VRAM loan is freed for textures and
the slab is handed to the renderer; all its allocations and file handles stay
in the slab (`DC_ARENA_SLAB_REDIRECT`). Level render data is read from the
disc, `/cd/GEYSER`:

```text
python tie_lods.py --textured --compact training-background.glb TRA.DGO debug_out --out build/geyser-render/package.dci3
python make_level_render_assets.py training-background.glb build/geyser-render/package.dci3 build/geyser-render/assets --at=-1316.8,6.9,1057.8 --area=-1390,790,-1040,1265
copy build/geyser-render/assets (without *.json) to build/level-disc/GEYSER
```

Measured over 184 frames: every frame drawn from the game camera; about 730
terrain faces, 485 instances and 38,915 instance triangles a frame; textures
383,872 bytes of VRAM with 2,268,136 left; renderer slab high water 1,454,048
of 1,507,392 bytes; no PVR errors. The GOAL arena still ends at 12,048,464 of
12,124,096. The capture shows the grass slope, palms, rocks and the warp gate.

Not yet: Jak and the actors (their art is loaded but nothing draws merc
models), distant terrain (only the ±14 m window around the target), sky and
water, and the frame rate (180 frames take about 7 minutes in Flycast).

### Jak and actors skinned from the game's joints (Flycast, 3164 of 3164, 2026-11-07)

![Jak at Geyser Rock](build/geyser-jak-frame.png) (git-ignored capture)

`level_models.c` draws the merc models of the level ELF's processes. Each frame
it walks the original process tree from `*active-pool*` and keeps every
`process-drawable` that is not hidden, lies within the 60 m draw distance and
the viewport, and whose draw-control merc model (`mgeo` name, e.g.
`eichar-lod0`) is in the disc bundle `GEYSER/MODELS.DSK`. Skinning reads only
the game's own data: for each cspace of the node-list, the joint's bind-pose
times the cspace bone's transform (what `bones-mtx-calc` uploads to VU1),
divided to meters, folded with the instance camera; each vertex blends up to
three joints. The original `ja-post` / `do-joint-math!` fill the bones every
frame, so no animation data is converted. A model loads the first time a
process shows it: geometry to the KOS heap, textures to VRAM.

The bundle comes from the decompiler's skinned GLB exports:

```text
python make_skin_models.py common/eichar-lod0.glb training/{jng-iris-door,plat-eco-lit,plat-eco,pontoonfive,scarecrow-a,scarecrow-b,sharkey,warp-gate-switch,water-anim-training-lake}-lod0.glb --out build/geyser-render/MODELS.DSK
copy MODELS.DSK to build/level-disc/GEYSER
```

1,179,616 bytes for 10 models (Jak: 2,998 vertices, 3,593 triangles). At a
model's first use its GLB inverse bind matrices are compared with the game's
joint bind-poses: the largest difference is 0, so the bundle's joint numbers
are the game's.

Measured over 184 frames: Jak drawn in 180 frames, an actor in 171; up to 2
models and 3,655 triangles a frame; 2 models loaded (88,068 bytes of geometry,
77,824 bytes of textures); no load failure, missing joint or invalid clip;
skinning Jak takes up to 2.6 ms in Flycast. The KOS heap had 1,312,184 bytes
free before the first model and 1,184,784 after. The 5 other drawables in the
tree were outside the draw distance or the viewport.

Not yet: lighting (vertex colours only, no merc lights or environment map),
lower LODs, eyes and blend shapes, shadows, back-face culling (all models are
double-sided), village1's models, and collision under Jak.

### Jak walks on Geyser Rock's original collision (Flycast, 3168 of 3168, 2026-11-07)

The level ELF's controller is now a scripted stick (`dc_level_pad_state`,
`goal_pad.c` with `-DDC_LEVEL_PAD`): neutral, then held forward from frame 12
for 100 frames, then neutral, through the original cpad service. The original
target code does the rest: `target-stance` -> `target-walk` -> `target-stance`,
moved by the original `target-post` and `integrate-and-collide!` against the
level's original `collide-fragment` tree (kept by the logic BSP) through the
ported collide-cache functions. `dc_level_target_trace` records Jak's position,
state, control status, poly-pat, coverage and surface angle every frame
(`--dump dc_level_target_trace 6216`).

Measured: 88 frames in `target-walk`, 3.95 m travelled up the grass slope, his
height following the ground (6.85 m to 7.05 m). Offline, against the
`training-background.glb` terrain under each sampled position, Jak stands 0 to
12 cm above the render mesh the whole way (the collision mesh is coarser); he
never sinks below it. New checks: target-walk for 40+ frames, 2+ m travelled,
within 1 m of his start height, on a surface for two thirds of the walk.

What it took:
- **A go from a trans hook.** `target-stance`'s trans does `(go target-walk)`.
  Trans hooks now run as a temporary fiber (`reset_and_call`, entered through a
  `dc-c-run-trans-hook` trampoline because the original trans thread lives inside
  the main stack, which a thread view refuses). enter-state re-arms the main
  thread with set-to-run; when a state change is pending after the trans
  (`next-state` != `state`, main thread armed at set-to-run-bootstrap) the
  bridge imports the armed main thread again in place (`rearm_main`), so the
  next resume runs enter-state on the main thread. 13 re-arms in the run.
- **Idle ambient.** Before this, Jak went idle into `target-stance-ambient`
  (30 game seconds standing), whose code waits for a spooled animation that
  never streams (STR requests are refused), so he never left it. The walk now
  starts before that; streaming is still missing.
- **Renderer memory.** The 652,592-byte instance package moved from the slab to
  the KOS heap, so the block cache can load terrain as the camera follows Jak
  (slab high water 1,033,728).
- **Stale ledger rows.** Walking births more actors. `dc_goal_enter_known_scope`
  now drops a row a newer, larger process outgrew at the same address, shrinks a
  row whose process was shrunk (shrink-heap) when nothing holds it, and a
  spawned fiber imported for an earlier PID at that address no longer counts as
  holding it. Before, 12 actors stayed 'ready (their birth hit BAD_ARGUMENT in
  process-heap validation). `dc_level_check` now asks that no actor stays
  'ready from one frame to the next (`dc_level_ready_probe`), since actors born
  in the last frame have not run yet.

### Contact normals: float arguments through jalr (Flycast, 3160 of 3160, 2026-11-07)

The cached collision tris under Jak were right (a `dc_level_cache_snapshot`
at frame 60: 18 grass tris on a 2 m grid, 6.7 to 7.1 m, pat 0x1c0, poly-normal
(0.048, 0.999, -0.013)), but the contact point was not: coverage and surface
angle were 0.20 to 0.27. When the projected point falls outside a tri,
`moving-sphere-triangle-intersect` hands over to `collide-do-primitives`, which
calls the GOAL functions `ray-sphere-intersect` (a float radius) and
`ray-cylinder-intersect` (float radius and length) through `jalr`. The SH-4
`jalr` passed eight u64, the desktop convention; native SH-4 GOAL takes float
arguments in FPU registers and counts only the integers on the stack, so the
radii were garbage and the edge result was written through a float's bits; the
contact point fell back to a tri corner, 2 to 3 m away.

`build_mips2c.py` now finds every GOAL function translated code calls through
`jalr` and, for those with a float argument or result in `all-types.gc`
(moving-sphere-sphere-intersect, atan, cos, sin, ray-sphere-intersect,
ray-cylinder-intersect, quaternion-axis-angle!), generates a thunk with the
native prototype. `dc_mips2c_jalr` calls it when the address is that function's
own export entry (named by its symbol), so the differential cases' stand-ins
keep the integer convention. sin, cos and atan were broken the same way for
ripples and particles.

Now: coverage 1.0, surface angle 0.99, `onground` in 171 of 181 frames (the 10
are target-continue). Jak walks at full speed: 8.27 m in 25 frames along the
hilltop, 0.56 m up, then stance and stance-ambient. With the longer 100-frame
walk he crosses the hill and goes down the far side to the shore. A new check
asks for onground in most frames; the walk is 25 frames so he stays on the
hilltop.

The camera that leaves Jak is the game's: a `training-cam` grabs Jak when he
comes in range and spawns a `pov-camera` (orbcam and the others) whose
animation is spooled. STR requests are refused, so it rests at its base pose
near sea level, under the hill, and the last frame shows the hill from below.
Streaming (spooled animations) is the next gap: it also holds
`target-stance-ambient`.

### Streaming: spooled animations and game text (Flycast, 3163 of 3163, 2026-11-07)

`level_str.c` is the IOP's STR server and the C kernel's `link` for the level
ELF, through two optional bridge hooks (`dc_goal_str_handler` for rpc-call port
4, `dc_goal_link_handler` for `link`, a new PC-port service; without them port 4
answers error and `link` refuses, as before).

- **STR server.** A chunk request (load-chunk-msg: address, chunk, length,
  name) maps the animation name to its ISO name as the overlord does
  (`eichar-ambient-4` -> `EIA4`), reads `/cd/STR/EIA4.STR`'s 64-entry chunk
  table (start sectors, then sizes) and the chunk into the buffer, and answers
  done with the length. A chunk id of -1 loads a whole file by name from `/cd`
  or `/cd/TEXT` (the game text `0COMMON.TXT`; the PC-only `0subtit.TXT` is not
  on the disc and is answered error, as the overlord would).
- **link.** Streamed chunks and text files are retail v2 objects (klink.cpp
  `jak1_work_v2`): `{0xffffffff, link block length, 2}`, a byte-coded pointer
  table, then symbol and type names each followed by the offsets of the words
  (0xffffffff) that take them, then the data. The data moves to the heap's
  current, pointers get its address, names are interned, and link returns data+4.
- **Spool heaps.** Original external-art-buffer puts its two heaps at #x84000 +
  index * 247 KiB, PS2 kernel memory the game reuses. That is not RAM here. The
  first request into it moves both heaps to 128 KiB each of KOS memory (the
  runtime's resident region) and is answered error; the buffer drops it and asks
  again into its new heap. A chunk larger than 128 KiB is refused the same way.

Measured: three objects link (the game text twice, then the chunk: 1,638
pointers, 12 types, 3 symbols in all); when Jak goes idle,
`eichar-ambient-4` chunk 0 (49,152 bytes) is read and linked, and the buffer is
'active for the last 16 frames: the original target-stance-ambient plays its
spooled animation. On the disc: `STR/EIA1..4.STR` (Jak's four idle animations)
and `TEXT/0COMMON.TXT`, copied from the extracted ISO (git-ignored).

Not yet: every other .STR (197 on the retail disc, 107 MB), larger chunks
(Dreamcast spool heaps are half the PS2's), and the hint dialogue the training
cameras wait for, which is sound streaming (a different RPC), not STR.

### Dialogue streaming and the follow camera (Flycast, 3177 of 3177, 2026-11-08)

`level_sound.c` is the IOP sound player and loader for the level ELF
(SOUND_PLAN.md milestones 3 and 8), in front of the DGO server's rpc hook and
installed before GAME.CGO so gsound's check-irx-version gets 2.0 and
`*sound-iop-info*`'s address. A play of `spool-NAME` finds NAME in
`/cd/VAG/VAGDIR.AYB`, opens its big-endian VAGp in `/cd/VAG/VAGWAD.ENG`
(`make_vag_subset.py` stages Geyser Rock's eight lines, 1.9 MB), decodes the SPU
ADPCM as vag_adpcm.py does and streams it on the AICA (KOS snd_stream, polled
each frame). Each frame `*sound-iop-info*` gets frame, strpos (1024 a second,
following the game's base-frame-counter, -1 when nothing plays) and the stream
id. Measured: the level hint `asstvb40` (5.95 s) streams and ends.

- **The follow camera.** The camera slave stayed `cam-free-floating` (the debug
  free camera, which the scripted stick was flying): target-continue's
  `change-state cam-string` reaches the slave as an event from another process,
  whose go re-arms the slave's main thread with set-to-run without the slave
  running. `thread_resume` now re-imports any suspended main fiber whose state
  change is pending (`rearm_main`, as after a trans hook). The slave is
  `cam-string` from frame 12. The test also requires process-mask `going`
  (bit 10), which enter-state sets for a deferred go and clears on entering:
  `next-state != state` alone matched change-state-no-go writes and stalled the
  scripted Jak ELF at 7615 of 7652 (diagnosis by Grok, verified in gstate.gc).
- **KOS heap.** KOS's break stops short of the end of RAM, so the heap was near
  full; the level's renderer slab is now 1 MiB (high water 921,824), the GOAL
  arena unchanged, returning 458,816 bytes to the KOS heap. The instance package
  and the spool heaps are reserved right after GAME.CGO.
- **Checks.** The game text streams and links; every spooled chunk asked for is
  served (Jak's idle no longer comes in this run: hints keep him busy); the
  version is answered; a dialogue line streams, ends and feeds the AICA.

Not yet: bank sound effects and music (milestones 2, 4 to 7); real-time audio
in Flycast is choppy because a frame takes about 2 s there.


### Where a frame goes (Flycast, 3177 of 3177, 2026-11-10)

`dc_level_frame_timing` (level_draw.c) times each draw stage and the GOAL
frame between draws with the TMU. Over 184 frames, before any change:

| Stage | Average |
| --- | --- |
| GOAL frame between two draws (median) | 1,692 ms |
| Instances, punch-through list | 83 ms (skinned models 20 ms of all lists) |
| Render done | 13 ms |
| Skinning, cells, terrain window | 9, 6, 6 ms |
| Instances, opaque list | 8 ms |

The draw is about 115 ms. Most of the 2 s frame was GOAL. A Grok review
traced it, and the code confirms it: `dc_goal_code_entry` walked and checked
every record of the code registry, several thousand, for each lookup. Fiber
steps, stack calls and main-thread starts make hundreds of lookups a frame.
The level ELF now turns on a lookup cache for its display frames
(`dc_goal_code_cache_enabled`). The cache is keyed by the registry head and
count; a hit re-checks its one record, the function type and the symbol
binding. With the cache on, the GOAL frame median is 404 ms and the
framebuffer is unchanged. The cache stays off elsewhere: the registry tests
expect a corrupt record anywhere in the chain to fail every lookup closed.

The instance pass is almost all punch-through: 43,444 triangles visited and
10,134 submitted a frame, against 729 opaque. Each proto is transformed only in
its own list, so the first gain there is fewer triangles (LOD and draw
distance), not a merged pass.

After the find cache (2026-11-10), a timer profile of the bridge shows 22
symbol lookups a frame (down from about 3,200). The GOAL frame median is
301 ms. The rest is mostly the GOAL code that `thread_resume` and fiber steps
run. `current_process` still costs about 31 ms a frame (35 us a call), and
about one registry miss a frame costs 17 ms (a full walk).

### The Jak ELF "stall" was slowness, and the event go re-arm is on everywhere (Flycast, 7652 of 7652, 2026-11-10)

With the resume-time re-arm, the scripted Jak ELF stopped short of 7652 at
the 300 s timeout. A re-arm log showed what is re-armed: the camera slave,
into `cam-fixed` and then `cam-string` (a genuine `'change-state` go from the
master), and Jak's trans go into `target-falling` (the arena has no floor). A
KOS thread sampled the main thread's saved pc every few ms. The samples were
spread over `dc_goal_code_entry_diagnose`, `dc_goal_type_of` and
`dc_goal_resolve`, not one loop. The Jak ELF never turned on the lookup
caches, so cam-string's extra work ran at one full code-registry walk per
call. With the caches on for the player frames (`arena_jak_player.c`), the
suite passes 7652 of 7652 with the re-arm. The `#ifndef DC_ARENA_LIVE` guard
is gone.

Inside `current_process` (37 us a call, about 890 calls a frame, 2026-11-10
profile): `dc_goal_process_heap_open` is 14 us a call (about 1,100 calls a
frame), `context_fields` is 12 us (about 980), `dc_goal_pp_scope_resolve` is
2 us, and `root_context` is under 1 us. Together these validations cost about
30 ms of the 301 ms GOAL frame. The rest is GOAL code: `thread_resume` and fiber
steps, which include it, are about 330 to 390 ms inclusive. The next frame-rate
gains are in the game code paths (collision, the camera, actors), not in the
bridge.

### A sampling profile of the frame (Flycast, 3178 of 3178, 2026-11-11)

A temporary KOS thread sampled the main thread's saved pc and pr each
millisecond while `dispatch()` ran, into a hash table of 64-byte buckets, and
resolved the buckets in GOAL code against the code registry at the end. (The
tables must stay small: 160 KiB of them made the level startups fail for want
of memory; 33 KiB fits.) It is not in the tree. What it showed, and what
changed:

| Step | GOAL frame median | Punch-through list | Draw median |
| --- | --- | --- | --- |
| Before | 301 ms | 83 ms | 115 ms |
| Word copies in the mips2c accessors | 225 ms (profiler running) | | |
| Six hot mips2c files at -O2 | 176 ms (profiler running) | | |
| The same, without the profiler thread | 146 ms | | |
| One projection and colour per vertex | | 62 ms | 91 ms |
| Early reject, then the guard band | | 46 ms | 75 ms |
| PS2 renderers off (below) | 123 ms | 46 ms | 72 ms |

- **mips2c accessors.** About 22% of the samples were in newlib `memcpy`,
  called from `ExecutionContext` (game/mips2c/mips2c_private.h). The mips2c
  files build with `-Os`, where GCC makes every 16-byte struct copy
  (`gpr_src`, `vf_src`) and every fixed `memcpy` in a load or store a library
  call: one or two calls per translated MIPS instruction. On SH-4 the
  accessors now move whole words (`m2c_copy`); a MIPS load or store traps
  unless its address is aligned to its size, so the original code only makes
  aligned accesses. Symbol loads and the variable-size scratchpad copies keep
  `memcpy`. The library shrank by 21 KiB.
- **-O2 for six files.** `collide_cache`, `sky_tng`, `ocean`, `ocean_vu0`,
  `sparticle` and `bones` (`HOT_FILES` in build_mips2c.py) carry most of the
  translated-code samples. At `-O2` they inline the accessors and add about
  41 KiB of code; the other 18 files stay at `-Os`.
- **Not the disc, and mostly not waiting.** 45% of the samples were in
  `genwait_wait`, but that share is the sampler's bias, not blocked time. KOS
  preempts at `THD_SCHED_HZ` (100), so while the main thread runs the sampler
  wakes once per 10 ms tick; when the main thread blocks, the scheduler runs
  at once and the sampler takes a sample on every block (the PVR waits, DMA
  and sound locks). Timed `fread`/`fopen` calls in level_str.c, level_sound.c
  and level_dgo_rpc.c come to about 2 ms a frame, and the draw's timed PVR
  waits to about 13 ms. Read the other entries as shares of the running
  samples. A few very long frames (`dispatch` peaks at 12.6 s, the GOAL frame
  at 45 s) are not in the medians and are not yet explained.
- **Tried, no gain:** `__builtin_memcpy` for the fixed copies in goal_runtime.c,
  goal_bridge.c and the other bridge files (KOS compiles with `-fno-builtin`).
  The median did not move (175.7 to 175.2 ms), so it is not in the tree.

- **The PS2 renderers are off.** `real-main-draw-hook` still built the sky,
  ocean, tfrag, tie, shrub, merc, generic, shadow, sprite and depth-cue
  display lists and the texture uploads every frame, for a GS that is not
  there. The level ELF clears the original debug menu's enables
  (`*vu1-enable-user-menu*` and `*texture-enable-user-menu*`), which the hook
  copies each frame; with the sky off the hook queues the original's plain
  gradient instead. The level draw uses its own packages and the joints'
  bones, which the joint math writes regardless, and the framebuffer is
  unchanged. One check is added (3178).

After these the profile is flat. The largest single entries are
`dc_goal_resolve` (about 15% of the samples outside the waits, called from the
symbol, type and code-entry checks and from `dc_goal_mmi`), the out-of-line
`vf_src`/`gpr_src` of the files still at `-Os`, and the 1.2 KiB `memset` of
each mips2c call's context. The sky, ocean, sprite and shadow functions still
build PS2 display lists that this port does not draw.

What the steady frames spend (Flycast, after the renderers went off):

- Frames 3 to 5 are the level and player load (45 s, 8 s and 12.6 s of GOAL
  frame); from about frame 40 the GOAL frame is a steady 118 to 124 ms. The
  profiles above include those load frames, which weigh far more than all the
  steady ones together. A profile of frames 30 on is the one to read.
- In those frames the code-entry cache hits about 90 times a frame and walks
  the registry two times every six or seven frames (15 ms a walk) until frame
  100, then not at all. A two-way cache changed nothing, so it is not in the
  tree.
- A caller count of the runtime's checks in frames 30 on: about 70,000
  `dc_goal_resolve` calls a frame, 26,000 of them from `type_fields` (the
  parent walks of `dc_goal_is_subtype`, such as the process check of each of
  the about 1,100 `dc_goal_process_heap_open` calls), 13,500 from
  `symbol_address` and 11,600 from `dc_goal_symbol_name`. 2,850 of the
  symbol-name calls are find-cache hits re-checking their name, almost all
  from `typed_callee` (mips2c_dc.cpp), which looks each typed callee not yet
  bound up by name on every jalr (865 lookups a frame).
- Looking those callees up once removed every one of those lookups, with the
  same 35,868 typed and 55,249 generic calls, but the GOAL frame median went
  from 122.6 to 149.3 ms on two runs, and the run drew different models
  (163,666 kept against 211,994). The baseline reproduces exactly (122,561 us
  both times), so the run is deterministic, but its path depends on time: the
  dialogue position follows real time, so a change in frame cost can change
  what the game does in later frames. A change smaller than that effect cannot
  be timed this way; it needs a fixed-step benchmark. Not in the tree.

### A fixed clock, and the frame from 195 ms to 122 ms (Flycast, 2811 of 2811, 2026-11-11)

**The runner's clock is fixed.** `display-frame-start` takes its time ratio
from `timer-count`, which the port reads from `__read-ee-timer`, and the
dialogue position followed KOS's clock. Both now read `dc_goal_clock_ns`
(goal_bridge.c), and the level runner sets it to 200 ms a frame
(`dc_goal_clock_fix`), about what a frame took when the checks were written:
the ratio is its largest, 4, and the dialogue line the checks wait for ends
within the run. At 33 ms a frame (the ratio of 30 frames a second) that line
does not end in 184 frames. The frames a run checks and times are now the same
frames whatever each one costs. Timings below are the median of frames 40 to
95 (`scratch` timing dump; the dump also carries each frame's code-registry
walks).

Even so, a build could time 5 to 25 ms slower than the one before it for no
reason in the change. The cause was the lookup caches: one way a set, indexed
by address, so which entries shared a slot moved with the ELF's layout, and a
code-entry miss walks the registry (15 ms). Both caches are two-way now, and
the first walk made with the caches on builds an index of every record
(goal_module.c `code_index`, four bytes a record), so no steady frame walks.

| Step | GOAL frame | Draw |
| --- | --- | --- |
| Start (fixed clock) | 122.6 ms | 71.9 ms |
| `current_process` remembers its answer; `typed_callee` finds each symbol once; two-way caches | 96.9 ms | |
| `dc_goal_resolve` tests the arena in line | 92.9 ms | 68.1 ms |
| No wait for the TA and the render at the end of the draw | | |
| Vertices written at their store-queue address | | 53.2 ms |
| Ocean vertices off, MMI word copies, serial output off, more mips2c files at -O2 | 75.2 ms | |
| Models: one skin and one projection per vertex | | 50.7 ms |
| Instances: one projection per vertex, whole geometries rejected; the registry index | 75.3 ms | 47.9 ms |
| Fixed 4-, 8- and 16-byte copies in line (`dc_goal_copy`) | 73.0 ms | 47.6 ms |
| `joint` back at -Os (the Jak ELF's arena) | 74.2 ms | 47.6 ms |

- **`current_process`** is asked for about 900 times a frame. While the
  caches are on it remembers an answer that passed its whole check, with the
  three words that show it is still the answer (the value of
  `*kernel-context*`, the process's type tag and the context's
  current-process field).
- **`typed_callee`** (mips2c_dc.cpp) looked every typed callee not yet bound
  up by name on every jalr, 865 lookups a frame. It finds each symbol once.
- **`dc_goal_resolve`** was a fifth of the steady frame and the C library's
  `memcpy` a seventh, both leaves called about 100,000 times a frame.
  `dc_goal_resolve` now tests the arena's allocated part in line
  (goal_runtime.h). For `memcpy`, `__builtin_memcpy` is no help: for SH-4, GCC
  still calls the library for four bytes when it cannot see the alignment.
  `dc_goal_copy` moves words when the size is 4, 8 or 16 and both addresses
  are word aligned.
- **The draw does not wait at its end.** The TA and the render finish during
  the next GOAL frame, and the next draw waits for the PVR before its scene.
  The two checks a frame that went with the waits are gone (3178 to 2810).
- **Direct rendering.** Instance and model vertices and headers are written
  at their store-queue address and flushed, not built in a buffer for
  `pvr_prim` to copy.
- **Models** skinned every vertex once per list and tested, divided and
  clipped each triangle corner. A vertex is now skinned and projected once;
  a triangle in front of the near plane and within the guard band goes to
  the PVR whole, one clearly outside a plane is dropped, and the rest are
  skinned again for the clipper.
- **`ocean-generate-verts`** runs before `draw-ocean` tests the renderer's
  enable. The runner turns the mips2c function off by name
  (`dc_mips2c_skip`), with one check that it was found (2811).
- **GOAL's console output** went to the serial port in every frame, about 4%
  of the GOAL time; `dbgio` is off for the frames.
- **mips2c at -O2** now covers `collide_func` and `collide_probe` as well.
  Code size is the limit here, because the ELF's code and the GOAL arena
  share the 16 MiB and the level's arena is 12,048,560 of 12,124,096 bytes
  full. With `joint` at -O2 too, the Jak ELF's GAME.CGO load ran out of
  arena at object 274. Raising GCC's inlining limits for the hot files adds
  41 KiB, and with that the level's code startups fail. Neither is in the
  tree.

A frame is now about 122 ms, 8 frames a second, against about 195 ms this
morning. What a steady GOAL frame still spends, by a sampling profile:

- mips2c, about a third: collision (`collide_cache` methods 26, 27, 29 and
  32, `moving_sphere_triangle_intersect`, `collide_probe_node`), joints,
  particles, each instruction a call into an accessor where GCC did not
  inline it.
- Lowered GOAL code, about a quarter and rising as the rest shrinks. The
  largest single part is `(method lookup-tag-idx res-lump)` and its callers
  (`get-property-struct`, `entity-by-name`), about 15% of the frame: a
  binary search over 64-bit names, in code that keeps every value in a stack
  slot and calls a helper for a 64-bit shift.
- The 1.2 KiB context each mips2c call clears, about 5%.

Twenty frames a second is a 50 ms frame. The bridge's own checks are no
longer where the time is; the next factor of two is in the code generator
(registers for values, in-line shifts) and in the translated collision code,
not in more caches.

### The level links only the mips2c files it calls (Flycast, 2728 of 2728, 2026-11-11)

A call count of every mips2c function over a level run, outside the
differential cases: the frames call functions from 11 of the 24 files
(collision, edge grab, collide-mesh, ripple, joints, the ocean's waves,
particles, time of day). The other 13 only build data for PS2 renderers the
level has turned off: sky, generic, merc and blend shapes, shadow, tfrag, tie,
the ocean's renderer, text and textures.

`build_mips2c.py --level` builds `LEVEL_FILES` into
`build/mips2c-level/libdcmips2c.a`, which the level ELF links instead of the
full library; `build_kernel_boot.py` builds both. GAME.CGO's lookups of the
other files' functions get the bridge's missing-function stub, which faults
the runtime (`DC_GOAL_UNSUPPORTED_TRANSFER`) if it is ever called. The level
checks 39 native lookups, not 76. The differential cases no longer run in the
level ELF; every file's cases still run in the kernel and arena ELFs, which
link the full library (level 2811 to 2728 checks).

The level ELF's code went from 3,100,680 to 2,465,889 bytes: 635 KB back to
the KOS heap. With that, all 11 files build at -O2 with GCC's inlining limits
raised (`LEVEL_FLAGS`), which failed for want of memory with the full library.
That costs 93 KB of the 635. The GOAL frame went from 74.2 ms to 67.4 ms; the
draw is unchanged at 47.6 ms, so a frame is about 115 ms.

The instance pass (instance_pass.c) had three costs in the punch-through list:

- Each triangle corner was tested against the viewport, divided and coloured
  again for every triangle that shares it. A cache of 1,024 entries now does
  that once per vertex of a geometry; a triangle whose corners are all inside
  the viewport is submitted from it with the same arithmetic as before.
- `dc_render_clip_viewport` clips in binary64, which is software arithmetic
  with `-m4-single`; the clipper, `append` and `distance` were 45% of the pass.
  A triangle whose corners are all clearly outside one plane, by the clipper's
  own single-precision test, is now counted as culled without the call.
- A triangle in front of the near plane whose corners project within the
  guard band (x from -1024 to 1664, y from -1024 to 1504) goes to the PVR
  whole; the PVR clips it to the screen. Only triangles that cross the near
  plane or leave the guard band reach the clipper. This changes the submitted
  count slightly (10,130 to 10,005 a frame: a clipped triangle was a fan).

An instance's matrix is composed only when one of its geometries is drawn in
the list. The remaining cost of the pass is the vertex transform and the
submission itself: about 30,000 vertices a frame as separate triangles.
Strips would cut that.

### Scenery LOD and distance, and Jak skinned once (Flycast, 2728 of 2728, 2026-11-11)

The package carries TIE's own four LODs a prototype, with planes mostly at 25,
35.5 and 60 m. LOD 1 is usually the same geometry as LOD 0, and the lowest LOD
(about a quarter of the triangles) started at 60 m, the draw distance, so no
instance ever drew it. `dc_instance_camera` now has a `lod_bias` that divides
the planes (0 or 1: the package's own), and `dc_level_frame_timing` counts the
instances drawn at each LOD (1128 bytes).

| Change | Instances at LOD 0-3 a frame | Triangles visited / submitted | Draw median |
| --- | --- | --- | --- |
| Before (60 m, the package's planes) | 386, 25, 142, 0 | 43,446 / 11,111 | 47.6 ms |
| LOD planes halved | 370, 3, 22, 157 | 23,210 / 7,018 | 40.3 ms |
| Draw distance 45 m | 202, 3, 22, 50 | 14,165 / 4,088 | 32.3 ms |
| Skinned models once a frame | | | 27.6 ms |

Jak is in more than one PVR list, and `dc_level_models_draw` skinned and
projected his 3,400 triangles again for each (up to 7.3 ms a pass). The kept
model whose joints and vertices are in the scratch is remembered for the frame;
a later list reuses them. The GOAL frame is unchanged at 67.4 ms, so a frame is
about 95 ms (10.5 fps in Flycast), and the game logic is now 70% of it.

### A real-hardware test disc (2026-11-12)

The level ELF now ends on a results screen in the BIOS font, for a photo of the
TV (level_draw.c `dc_results_show`, hooked into runtime_main.c by weak
symbols the other ELFs leave empty). It shows the checks passed, the run
time, the steady median logic and draw times and the fps, the draw stages'
averages, the scenery's triangles and LODs, and memory; A on a controller
shows each frame's logic and draw time. An unhandled exception shows the
same screen in red with its code, pc and pr (`EXC_UNHANDLED_EXC`), and a
watchdog thread shows it after 90 s without a check or a draw frame, with
the main thread's saved pc.

`make_boot_cdr.py` builds the second session of a self-booting CD-R:
IP.BIN in the system area, 1ST_READ.BIN scrambled (the same bytes as KOS's
utils/scramble), and the staged /cd files, with ISO extents absolute from
the session's first block. `burn_cdr.py` burns it through Windows SCSI
pass-through, without administrator rights: session 1 is 300 silent audio
sectors, closed with the next session allowed; session 2 is written
track-at-once as CD-ROM XA Mode 2 Form 1 and closed, which finalizes the
disc. It refuses session 2 unless the drive's next writable address is the
track's. `--test` runs a step with the laser off. On the LG WH14NS40 the
second session starts at 11702; the burned disc's TOC is an audio track at
0 and a data track at 11702 in an XA session, and its 12,527 data sectors
read back identical as Mode 2 Form 1.

```
py make_boot_cdr.py jak-dc-level.elf --ip-template ../../../kos-source/utils/makeip/rsrc/templates/ip.tmpl --staged build/level-disc --lba 11702 --output build/cdr
py burn_cdr.py D: session1
py burn_cdr.py D: nwa
py burn_cdr.py D: session2 build/cdr/session2.iso
```

The first disc, burned at 48x, did not boot on a September 1999 US console
(revision 1, which boots CD-Rs): the console played it as a one-track music
CD. Its TOC (B0 pointer to 02:36:02, the data track at 11702 in an XA
session) and its raw sectors (Mode 2, subheader 00 00 08 00) are correct.
The drive had rounded the 8x request up to 48x; it offers 16x to 48x for
this media. `burn_cdr.py` now sets the slowest offered speed and refuses to
burn unless the drive reports it.

### res lookups in C, and the mips2c context cleared eight bytes a store (Flycast, 2731 of 2731, 2026-11-12)

A sampling profile of the logic frames, after the draw work:

| Where | Share of logic samples |
| --- | --- |
| res-lump lookup-tag-idx, get-property-struct, make-property-data, entity-by-name, name=, string= | about 14% |
| memset of each mips2c call's 1.2 KB ExecutionContext (from dc_run) | 6.8% |
| collide-cache methods 26-32, moving-sphere-triangle-intersect, collide-probe-node (mips2c) | about 20% |
| new-bones-mtx-calc, mmi_native, mem-move | about 10% |

- **lookup-tag-idx** (res.gc) binary-searches a lump's tags on the first
  eight characters of each name as a 64-bit integer; entity-by-name runs it
  for every actor, ambient and camera it passes. The backend keeps GOAL
  integers in register pairs, so the search was pair arithmetic.
  `res_native.c` is the same method in C, installed in res-lump's method 19
  and the descendants that hold it (`dc_goal_method_set`). The first 4,096
  calls also run the original GOAL method and compare the 64-bit result; the
  level checks that over 1,000 were compared and none differed (2728 to 2731
  checks).
- **The context clear.** The profiler's 64-byte buckets put memset's 8-byte
  store loop under its byte-loop label. `clear_context` (mips2c_dc.cpp) sets
  FPSCR.SZ, so each fmov.d stores 8 bytes: about a third of the instructions.
  KOS saves FPSCR and resets it on each interrupt. The whole context is still
  cleared (collide-edge-grab reads vector state it does not write).

| Change | GOAL frame median (steady) |
| --- | --- |
| Before | 67.4 ms |
| Native lookup-tag-idx | 63.8 ms |
| The FPU clear | 61.4 ms |

With the draw at 27.6 ms, a frame is about 89 ms (11.2 fps in Flycast).

### entity-by-name remembered, and MMI ops on whole lanes (Flycast, 2734 of 2734, 2026-11-12)

A count of the native lookup's names over the level run: 175,755 of 196,858
were `'name`. entity-by-name ran 370 times (about two a frame), and each
call scanned about 475 actors, ambients and cameras, one res lookup each.
Its answer depends only on the name and the levels it scans, so
`res_native.c` remembers it: 64 names, under a signature of *level*'s length
and each level's status and bsp (+16, +44); a change to any of them clears
the table, and a miss runs the original GOAL function. The first 64 answers
from the table also run the original and must match (2731 to 2734 checks).

`goal_mmi.c`'s word and halfword operations now work on whole 32- and 16-bit
lanes instead of assembling each element from bytes (all three hosts are
little-endian); tests/test_mmi_pad.py still matches its independent model.

| Change | GOAL frame median (steady) |
| --- | --- |
| Before | 61.4 ms |
| entity-by-name remembered | 55.0 ms |
| MMI lanes | 54.7 ms |

A frame is about 82 ms (12.2 fps in Flycast).

### Cheaper symbol-cache hits, and collide-cache method 27's strip walk in C (Flycast, 2736 of 2736, 2026-11-12)

- **dc_goal_find hits.** The bridge looks up `*kernel-context*`,
  `kernel-context` and others by name on each process switch. With the code
  cache on, a hit re-validated the slot through the checked accessors
  (symbol_address, read32, string_data): about 7% of the logic samples. A
  cache entry now also keeps the slot's name-string pointer from when it was
  remembered; a hit reads that one word back and compares the name with its
  text. A rebound or rolled-back slot names another string and misses.
  54.7 to 53.6 ms.
- **collide-cache method 27** (game/mips2c/jak1_functions/collide_cache.cpp)
  walks a mesh's triangle strips over the scratchpad vertices, keeps the
  triangles whose integer bounds meet the box and whose pat passes the ignore
  mask, and copies them into the cache. Under `__sh__` the walk is C on 32-bit
  integers, with the MIPS order of tests (the first triangle of a strip checks
  for a full cache before the pat mask, the rest after). The translated
  prologue (its method 29 call) is unchanged. The first 64 calls also run the
  translation and compare a hash of the count and the triangles written; the
  level checks that at least 32 were compared and none differed (2734 to 2736
  checks). 53.6 to 50.2 ms.

A frame is about 78 ms (12.9 fps in Flycast).

### collide-cache methods 26 and 29 in C (Flycast, 2740 of 2740, 2026-11-12)

Method 26 is method 27's strip walk on the scratchpad vertices' own integer
positions (+0) with the box at the cache's +60 and +76; both now share one C
walk (`m27_walk`, with the bounds' offset). Method 29 transforms each
scratchpad vertex by *collide-work*'s matrix and truncates it to integers at
+4096, four vertices a group; its C loop keeps the translation's order of
products and sums, and the library is built with -ffp-contract=off, so the
bits are the same. Each compares its first 64 calls with the translation
(2736 to 2740 checks). The GOAL frame goes from 50.2 to 47.9 ms; a frame is
about 75.5 ms (13.2 fps in Flycast).

Tried and left out: turning the Jak ELF's heartbeat and heap records off in
the level frames, and memcpy for non-overlapping `__mem-move`s (no gain,
50.5 ms).

The C paths are compiled only into the level library (`DC_MIPS2C_LEVEL`):
with them in the full library the Jak ELF ran out of arena loading GAME.CGO
(object 285, out of memory). The kernel, arena and Jak ELFs run the
translation alone, as before.

### Where the logic goes by process; work for renderers the level does not have (Flycast, 2743 of 2743, 2026-11-12)

The sampling profiler, tagging each sample with `*kernel-context*`'s current
process: target (Jak) 39%, the display process 24%, the cameras 19%
(camera-voicebox and camera-slave 8% each, master 3%), crates 5%, everything
else under 3% each. Updating far actors less often would gain almost
nothing in Geyser Rock: the cost is Jak, the camera and the frame's own
passes.

Two of those passes only feed renderers the level ELF does not have:

- **bones-mtx-calc-execute** builds the PS2 renderers' skinning matrices
  (merc, generic, shadow) in the DMA buffer. `level_models.c` skins from the
  cspace bones, so `res_native.c` replaces the function with one that only
  empties *bone-calculation-list* (the original bone-list-init).
  47.9 to 46.0 ms.
- **process-particles.** The level draw has no sprite renderer yet. The
  original debug menu's `*particles-flag*` turns the particle update off:
  46.0 to 37.7 ms, far more than its samples suggested (the mips2c block
  processing, its GOAL callbacks and the sprite arrays). Turn it back on
  when particles are drawn.

The framebuffer is unchanged by both. A frame is about 65 ms (15.3 fps in
Flycast).

### Geyser Rock played with the controller: jak-dc-level-play.elf (Flycast, 2026-11-12)

`jak-dc-level-play.elf` is the level ELF's sources with `DC_LEVEL_PLAY`: the
cpad path reads the maple controller in port A (level_player.c) instead of
the scripted stick, the clock is the real one, and the display frames run
until A+B+X+Y+Start, then the results screen. The level ELF itself is
unchanged (the suites' scripted run).

```
make jak-dc-level-play.elf
python make_boot_gdi.py jak-dc-level-play.elf --ip-template ../../../kos-source/utils/makeip/rsrc/templates/ip.tmpl --staged build/level-disc --require TRAINING.DGO --output build/play-gdi
flycast build/play-gdi/jak-arena.gdi
```

A Flycast run driven by Lua (stick forward, A, stick left, the chord): Jak
walks, jumps and turns, and the run ends on the results screen with no
runtime fault. Standing, a frame is about 39 ms of logic and 35 of draw;
while he runs into new ground the draw rises to 45-180 ms a frame (terrain
blocks and instance cells read from the disc as the window moves), which is
the next thing for play to feel right. The pad map is goal_pad.c's: A is X
(jump), B circle, X square, Y triangle, the triggers L1 and R1. Nothing is
mapped to L2/R2 (the camera) yet.

### Hitches while Jak moves (Flycast, 2746 of 2746, 2026-11-12)

A per-frame trace of the play ELF's draw stages while the Lua run walks Jak
(stick forward, jump, stick left) showed three causes, all disc reads in the
frame:

| Cause | Before | After |
| --- | --- | --- |
| Instance cells: a 16 m cell's file opened as it comes into range | 17-51 ms on many frames | under 4 ms |
| Terrain window: merged again every frame the target moved; a sector's .drx read when first needed | 18 ms a moving frame, 80-470 ms on a new sector | 0 most frames; 30-45 ms on a rebuild every 25 frames or so |
| Dialogue: snd_stream_poll decoding and reading VAGWAD in the frame | 10-39 ms a frame while a line plays | 0 |

- **cells.pak.** `instance_cells.py pack` (run by make_level_render_assets.py)
  writes every cell as one blob, 170 KB for Geyser Rock; the level draw reads
  it once into the KOS heap and `dc_instance_cells_use_pack` copies a cell's
  records from it. No file is opened for a cell (3 more checks).
- **The window's margin.** level_draw.c builds the terrain window 4 m wider
  than the 14 m it needs and keeps it while it still covers that, so the
  merge runs once every few meters. The per-frame check stays.
- **Read-ahead** (level_prefetch.c). The sector files of a window 10 m wider
  still that the cache does not hold (`dc_render_block_cache_holds`) are
  queued each meter the target moves; a KOS thread reads each whole into the
  KOS heap (24 files, 160 KB at most), and the renderer's fopen
  (arena_slab.c, a weak hook) takes a staged file from memory. In the level
  run 13 files were staged and none was read in a frame.
- **The dialogue feed thread** (level_sound.c). The stream is polled, and a
  line started (snd_stream_start fills the whole buffer), on a thread under
  a lock that the game's thread takes only to start, stop, pause or continue
  a line.

Tried and left out: the sectors as one pack file with a memory index. It
doubled the rebuild spikes: KOS reads an unaligned range as single sectors at
each end, and the cost is per disc command, not per directory lookup.

What is left: two logic frames of 270-390 ms in the run, where
external-art-buffer's `str-load` (level_str.c) reads a spooled animation
chunk in the call. On the PS2 the IOP read it while the game polled
`str-load-status`; here the read should move to a thread the same way.

### Disc reads as one DMA command; spooled animation served on a thread; the camera on the D-pad (Flycast, 2026-11-12)

The two logic frames of 270-440 ms left in the play ELF's walk were not one
slow call (a log of every RPC, link and thread resume over 15 ms found
none): they were disc reads elsewhere stalling the game's thread. KOS's
fs_iso9660 reads whole sectors with one DMA command only into a 32-byte
aligned buffer from a sector boundary; anything else goes a 2 KB sector at a
time through its block cache, a disc command each. The read-ahead's malloc
buffers, a spool heap's 16-byte aligned address, the VIS image and the
dialogue's 2 KB unaligned runs all took that path: a 128 KB chunk was 64
commands.

- **level_prefetch.c** stages into memalign(32) buffers of whole sectors.
- **level_str.c** (`dc_level_str_async`, set by the play ELF): a request
  returns at once and a thread serves it (opening the .STR, its header, the
  chunk or a whole file by name) through `read_aligned`, a 32-byte aligned
  buffer copied to the heap; `rpc-busy?` on port 4 (a new
  `dc_goal_rpc_busy_handler`) answers 1 until it is in place and writes the
  reply when it first answers 0, as the IOP's server did while the game
  polled str-load-status. The level ELF's scripted run keeps the answer in
  the call.
- **level_dgo_rpc.c**: the RPC-RAMDISK file (TRA.VIS, 215 KB) is held whole
  when it is at most 256 KB, as the IOP held it; a load is a copy.
- **level_sound.c**: the dialogue is read 16 KB at a time from a sector
  boundary into an aligned buffer through the KOS descriptor.
- **goal_pad.c** (level ELFs): the D-pad is the PS2 right stick, which turns
  and raises the original camera.

| Play ELF's walk, frames 80-240 | Before today | After |
| --- | --- | --- |
| Worst frame | 472 ms | 156 ms |
| Logic spikes when a line or its animation starts | 270-440 ms | 80-95 ms |
| Terrain rebuild frames (draw) | 160-470 ms | 70-85 ms |
| Median logic / draw | 45 / 37 ms | 48 / 36 ms |

### The black walls and cliffs (2026-11-13)

The large black shapes at a distance were the package's colours, not the LODs
or the terrain: tinting each LOD in the play ELF showed the black faces
textured and drawn at LOD 3 and LOD 0 alike. A package holds one colour a
vertex for every placement of a prototype, taken from one placement (the
donor). TIE paints a placement's buried corners black, and Geyser Rock's
donors were buried: 43% of `walllarge-01`'s vertices and 30% of `cliffmed`'s
were black on all 54 and 21 placements.

`tie_lods.py --lit-colours` (`prototype_geometry.mean_vertex_colours(lit=True)`)
takes each corner's mean over the placements that do not black it out; a
corner black everywhere stays black (`coralrocks`' undersides). Geyser Rock's
package is built with it:

```text
python tie_lods.py --textured --compact --lit-colours training-background.glb TRA.DGO debug_out --out build/geyser-render/package.dci3
```

The package is 208 bytes larger (817,952); the cells, sectors and manifest
are unchanged. The walls and cliffs are now lit rock in every capture of the
play ELF's walk. Per-placement colour (DCI4 palettes) would be exact; it is
not in the level draw.

### The sea, the whole of Geyser Rock staged, and room for it (Flycast, 2747 of 2747, 2026-11-13)

**The sea.** `level_ocean.c` draws the ocean in the opaque list before the
terrain: eleven rings of 24 sectors around the eye (6 m to 3 km) at the
height of `*ocean-map*`'s start corner, each vertex coloured from the map's
own colour grid (52 by 49 words, 96 m cells, 128 full) and textured with a
64 by 64 wave pattern made at boot (mipmapped, 8 m a tile, drifting a tile in
1024 frames). It is clipped and projected as the instance pass does. Nothing
is drawn while `*ocean-map*` is `#f`. The opaque list's time is unchanged
(about 11 ms). Not there: the original's waves and near-field mesh, shore
masks, time of day, and the original texture.

**All of Geyser Rock.** The staged square (100 m around the start) held half
of the level; the lake is 145 m away. `make_level_render_assets.py --area
X0,Z0,X1,Z1` stages a rectangle and takes the window caps and instance records
from an 8 m grid over it (34 s). The manifest's own bounds are no guide to
the level: far scenery and a sentinel stretch them to 100 km, and a sweep of
them never ends.

```text
python make_level_render_assets.py training-background.glb build/geyser-render/package.dci3 build/geyser-render/assets --at=-1316.8,6.9,1057.8 --area=-1390,790,-1040,1265
```

353 sectors (223 before); caps 2149 faces, 2103 vertices, 3709 remap, 149,896
cache bytes, 1893 instance records. The header marks swept caps (`FLY_SWEPT`)
and `level_draw.c` then adds 512 faces and 128 KiB of cache above them, not
the 2048 and 256 KiB a ring of sixteen targets needed.

**Room.** With the rectangle staged the renderer slab's high water rose from
921,824 to 1,252,896 bytes, and the KOS heap then had no 32 KB left for a
model's texture (`dc_level_model_fail_line`). 476,608 of the slab's bytes were
the manifest's texture pixels, kept after they were in VRAM:
`dc_render_catalog_drop_pixels` now moves the catalog to a block without them
once the bank is made. High water 784,608 at the lake; the slab is 832 KiB
(1 MiB before), and the KOS heap has 196 KB more than it had with the square
staged. The block cache gives up its oldest blocks when the slab, not its
budget, is the limit.

**Models take the draw control's `color-mult`.** `training-water` sets
(0.01, 0.45, 0.5, 0.75) on its surface; a model's vertex colours are
multiplied by it, and translucent batches modulate alpha too. A model's
colours are untouched while it is all ones.

**The lake itself was not yet seen** (it is now; below). Its model is in the bundle
(`water-anim-training-lake-lod0`: flat, 88 by 62 m about (-1240, 16, 936),
texture alpha 4 of 15). The original `actors-update` births an actor only
when the level's visibility data shows it from the camera, and kills it when
it does not: with Jak put near the lake by a test the `training-water`
process lived seven frames in `water-vol-idle` with that model, and the four
sea `water-vol`s were alive. A test that drops Jak into the lake before it
is born finds nothing: he sinks, and from under the surface the lake is never
visible. Jak put on the shore went back to the start within the run, so no
capture holds the lake; it wants a walk there. Two actors are visible and
never born in every sample; which two is not known.

Two hooks for tests, both zero unless a script writes them:
`dc_level_warp` (meters, then a flag) puts Jak somewhere, and
`dc_level_draw_view` (eye, yaw, pitch, then a flag) replaces the draw's
camera. `dc_level_model_fates` lists what became of each shown model's
process in the last frame.

### Two consoles for Flycast: stock and modded (2026-11-13)

Every launcher takes Flycast's RAM and clock from `flycast_profile.py`. Stock
(16 MB, 200 MHz) is the default, the console the port has to run on, and the
one every suite's counts and timings are for. `DC_FLYCAST_PROFILE=modded` is a
console with the 32 MB RAM modification and a 250 MHz SH-4, for getting a
build running before it fits; `verify_backend.py` writes the profile in its
result. The boot check takes 16 or 32 MiB (it wanted 16, and the level ELF
went on to fault). Under modded the play ELF passes 3439 of 3439; the second
16 MiB is KOS heap only. The GOAL arena is still 13 MiB less the slab:
a larger arena for the modded console is a build option not yet written.

### Rock walls are solid: the tie trees kept for their collision (Flycast, 2748 of 2748, 2026-11-13)

A walk steered toward the lake showed why a test that put Jak on the shore
found him back at the start: he walked into the rock wall between the start
and the scarecrows, found no floor behind it, fell to -147 m and the original
death plane sent him to his continue point. That wall, and every wall and
cliff of Geyser Rock, is TIE: its collision is the `collide-frag` meshes of
35 of the 42 tie prototypes, and the logic BSP dropped them with the tie
trees.

`build_logic_bsp.py` now keeps the two `drawable-tree-instance-tie` trees and
cuts (zeroes) the pointers only the PS2 tie renderer reads: each prototype's
four geometry slots, its envmap shader and its colour palette, each
instance's colour indices and the proxy's wind vectors (1,693 pointers).
Login skips a zero geometry or shader. The logic BSP grows from 378,128 to
529,440 bytes (the trees with their geometry would be 1,096,912), and
`TRAINING.DGO` from 961,248 to 1,118,416. `--no-tie-collision` builds the
old one.

```text
python build_logic_bsp.py --art TRA.DGO --output build/logic-bsp-tie
```

The tree's original `draw` would hand it to the PS2 tie renderer in
`finish-background`; `res_native.c` (`dc_res_native_install_tie_draw`) sets
`drawable-tree-instance-tie`'s method 10 to a native function that only
counts. Level0's heap is 1,152 KiB (1 MiB before) and the arena 256 KiB larger,
taken from the KOS heap the smaller renderer slab left (1.34 MB of it still
free in the play ELF). The level ELF's arena ends at 12,176,224 of 12,386,240
bytes.

With the walls solid, the steered walk is stopped by the rock in front of
the start, as on PS2, and goes round it with a sidestep when it stops making
progress.

The cost is in the logic frame: the original collision now visits the tie
instances near Jak and transforms their meshes. The standard scripted walk
takes 63 ms of logic a frame on open ground (54 without the ties) and 85 to
100 ms while Jak pushes into the rock (about 55 without, when he walked
through it). It is the original's work; making it cheaper is for the
performance pass.

### Tie floors hold; a play ELF must be relinked after the mips2c library (Flycast, 2026-11-13)

Steered walks toward the lake (a Lua script that reads Jak's position and the
camera's yaw, steers the stick toward waypoints and sidesteps when it stops
making progress) found three more falls, two of them through the top of a
`cliffplatsmall` tie: that prototype's two collide fragments (61 and 62
vertices, the largest on Geyser Rock) under an instance scaled 1.43 by 1.0 by
1.22. Jak put 2 m above one went straight through it.

Probes around the original code showed the instance passing every test
(`collide-cache-using-box-test`, `drawable-sphere-box-intersect?`,
`instance-sphere-box-intersect?` for both fragments), both fragments joining
the collide list, and method 26 importing the platform's top triangles
(y 17.3, facing up, pat `#x11c0`: grass, `nolineofsight`) right under Jak.
With every method 26 call compared against the translation there were no
mismatches in 2,269 calls, and Jak landed. With the comparison off, the probes
removed and the level mips2c library rebuilt, he lands too (17.2 m, then
`target-hit-ground`, `target-stance`), and the walk that had fallen through
the second platform crosses it at 17.2 m. The falls were the play ELF of that
afternoon, linked before `build_kernel_boot.py` last rebuilt
`build/mips2c-level/libdcmips2c.a`; the cause inside the old library is not
known. Rebuild the library (`build_mips2c.py --level`, or the kernel boot)
before a play ELF that is going to be measured.

One fall is still open: on the beach east of the rock wall, a sidestep put Jak
at 4.2 m under a cliff overhang (7.8 m), where nothing is below, and he fell.
It may be his large steps at about 11 frames a second.

**The lake is drawn.** With Jak standing on the platform above it (17.2 m) and
the draw camera put 60 m over the lake's north shore (`dc_level_draw_view`),
the original `actors-update` births `training-water`, its model
(`water-anim-training-lake-lod0`, model 9) is kept at (-1240, 16, 936), and
the basin shows its tinted surface (about RGB 41, 113, 131); the lake bed
under it is 8 to 12 m of beach and geyser terrain, so this is not the sea at
0 m showing through.

### Crates, precursor orbs, fuel cells and scout flies have art (Flycast, 2748 of 2748, 2026-11-13)

A census of the process-drawables by the crates near the start: all 7 `crate`
and 7 `crate-buzzer` processes in `process-drawable-art-error`, 31 `money`
and 2 `fuel-cell` without a draw control. Their skeleton groups are
`:texture-level 2`, which `initialize-skeleton` looks up in the default
level's art groups, where retail GAME.CGO's art lands at boot; the port's
GAME.CGO load runs code only, and only eichar was staged.

`stage_common_art.py GAME.CGO` writes `CRATE.DGO`, `MONEY.DGO`,
`FUELCELL.DGO` and `BUZZER.DGO` (one retail art group each, 102,352 bytes
resident) to `build/level-disc`; `level_player.c` loads each after
`EICHAR.DGO` with `dc_goal_load_v4_single` and the original art-group
relocate under the default loading level (`dc_level_common_art` counts them;
a file the disc lacks is skipped). Putting them in the level DGO instead does
not work: level loading files them under Geyser Rock, not the default level.

The model bundle gains `crate-wood`, `crate-steel`, `crate-iron`, `money`,
`fuel-cell` and `buzzer` (LOD 0): 1,336,608 bytes for 16 models.

```text
python stage_common_art.py GAME.CGO
python make_skin_models.py common/eichar-lod0.glb training/{jng-iris-door,plat-eco-lit,plat-eco,pontoonfive,scarecrow-a,scarecrow-b,sharkey,warp-gate-switch,water-anim-training-lake}-lod0.glb common/{crate-wood,crate-steel,crate-iron,money,fuel-cell,buzzer}-lod0.glb --out build/geyser-render/MODELS.DSK
```

By the start the crates now stand (and block Jak), and the orbs along the
rock wall are drawn; 49 process-drawables with a bundled model in one frame
against 9 before. Not yet: orb and fuel-cell glow, and the eco pickups
(particles). Only LOD 0 is bundled; if a draw control ever asks for its
lod1 or lod2 geometry, `dc_level_model_metrics.missing_name` will say so.

### Tutorial cameras release Jak: no actor heap compaction (Flycast, 2748 of 2748, 2026-11-14)

Jak put by the first training camera (`training-cam-1`, by the orbs) stayed in
`target-grab` for good. The camera waits until no hint, talk, spool or ambient
setting is held, and the hint held it: a `level-hint` in
`level-hint-sidekick` playing `asstvb40`. That stream played its 5,953 ms and
ended (`dc_level_sound_evidence`), `current-str-pos` answered -1 (checked from
C, sign-extended), `*sound-player-enable*` was `#t`, and the frontend's IR for
the loop was right. Markers compiled into GAME.CGO's `ambient.gc` showed the
hint's playback loop running 19 times (frames 79 to 97, the stream at 4.1 s)
and then never again: its process stayed `'suspended` with mask
`heap-shrunk`.

The original actor heap compaction (`actors-update` -> `compact`) had moved
it. Compaction copies a live process lower and the original relocate fixes
its pointers, but a suspended process's code is a native fiber stack in the
port; it cannot move with the copy, and the bridge releases the fiber left at
the old address, so the moved process is never resumed. With
`*compact-actors*` `#f` the same hint ran 72 times, saw the stream end and
exited; the camera played `orbcam` with its own hint and let Jak go after
about 20 s (frame 230), and he walked on.

`level_player.c` now sets `*compact-actors*` to `#f` after the art loads.
Geyser Rock's actor heap is about a fifth used, so nothing needs compacting
yet; a longer session across levels may fragment it. Making a suspended
process movable (re-homing its fiber) is the real fix.

With compaction off the level ELF's 180 frames reach more of the game: a fuel
cell (its art is in now) plays its victory, and the spooler asks for
`fuel-cell-victory-3` and `-7`. The disc now carries the fuel-cell victory
STRs (`FUC*.STR`, 2.5 MB, copied from the extracted ISO beside `EIA1..4`; all
197 retail STRs, 107 MB, do not fit the test disc's low-density area), and
the spool heaps are 192 KiB each (128 before): `FUCV3`'s largest chunk is
167,936 bytes and a chunk must fit the heap it starts in. All 4 chunks asked
for are served; the check allows one still in flight rather than requiring
it. `0subtit.TXT` is asked for 176 times and is not on the retail disc
either.

Not yet: Daxter. His art (661,456 bytes, mostly animation) is in GAME.CGO
like the crates', but with it the 16 MB console has no 652 KB block left for
the instance package; the `sidekick` process stays in
`process-drawable-art-error`, so Daxter is not drawn on Jak's shoulder.

### Orbs are collected; a particle pass, off for now (Flycast, 2749 of 2749, 2026-11-14)

Jak walked through two precursor orbs by the first training camera and
`*game-info*`'s money went from 0 to 2 (`dc_level_collected`: money,
buzzer-total and fuel each frame, for tests).

Particles have no renderer, and blue eco, the eco vents' glow and the HUD are
sprites. The pieces of one are in:

- **Textures.** The decompiler exports texture pages as PNGs
  (`save_texture_pngs`; it finds its project only when the executable sits
  under a `jak-project` folder, so a copy runs from `jak-project/build-tex`).
  `make_sprite_textures.py GAME.CGO <export>/jak1/textures` reads each
  retail texture-page object for its id and texture names and packs a page's
  textures as twiddled ARGB4444 into `SPRITES.DSK` (`effects`, page 2: 48
  textures, 220 KB; the other 7 entries have no PNG).

```text
decompiler jak1_config.jsonc iso_data build/decomp-tex --version ntsc_v1 --config-override '{"decompile_code": false, "levels_extract": false, "save_texture_pngs": true, "process_art_groups": false, "dgo_names": ["CGO/GAME.CGO", "DGO/TRA.DGO"]}'
python make_sprite_textures.py GAME.CGO build/decomp-tex/jak1/textures --out build/level-disc/GEYSER/SPRITES.DSK
```

- **Texture ids.** A particle's adgif gets its texture in `particle-adgif`
  (mips2c), whose texture-page lookup finds nothing in the port.
  `level_sprites.c` puts a native function in front of it that records the
  texture-id per slot of `*sp-particle-system-2d*` and calls the original.
- **Drawing.** Each valid slot whose texture is known is a camera-facing quad
  in the translucent list: size `sx` by `sy` (corners at +-0.5, as
  sprite.gc's `cdata`), rotation in 65,536ths of a turn, colour with 128
  full, additive when the adgif's alpha has b = 0. Slots with a matrix
  (screen sprites) are skipped.

With the original particle update on, the shore's sparkles alone are about
1,500 particles and game logic goes from about 55 to 115 ms a frame. Telling
the 2d system it has 4 blocks (256 slots; launches past them are dropped)
brings it to 76 ms, with about 230 valid and 100 drawn a frame. The blue eco
by the third training camera did not show in a capture (it may be crowded
out, or be 3d sprites, which are not drawn). `*particles-flag*` stays off in
every ELF until the pass shows what play needs at a cost the frame can take.

### Blue eco glows; particles on, spawned near the camera (Flycast, 2026-11-14)

Texture ids now come from a stand-in `lookup-texture-by-id`: for a texture
`SPRITES.DSK` has it answers a texture object whose tex0 base is a marker
(0x3000 + the texture's number), and every adgif built from it, or copied
from one by `particle-adgif`'s cache, carries the marker to its slot. The
draw reads the slot's tex0 instead of a per-slot record.

The blue eco was missing because of the 4-block cap, not its art. A probe on
`sparticle-launch-control` `spawn` showed `group-eco-blue` spawning every
frame with its first launcher (part 2, the hotdot tracker, `launch-asap`)
marked as launched, and its bound launchers (bigpuff, starflash, lightning)
never woken: the mips2c `sp-launch-particles-var` wakes a binding only when
the tracker gets a slot, and in a full system it gets none, never to try
again. Without the cap the eco's hotdots, puffs, sparks and lightning are
live and drawn (capture from (-1193, 23, 958) looking at it: a blue glow
by the crates).

The cap is gone. Instead `spawn` (method 11) has a native front that calls
the original only when the group's position is within 40 m of the camera's
target, as a group past fade-after spawns nothing in the original. On the
default walk, 690 spawns ran and 8,857 were skipped, about 760 particles
were drawn at most, and game logic was about 4.5 ms over a build whose
particle update is off. `*particles-flag*` is now left on in every ELF.
A group past 40 m (the second eco by the flower in the same capture) shows
nothing until Jak comes near.

### The subtitle process asked for a missing file every frame (Flycast, 2749 of 2749, 2026-11-14)

A sampling profile of the play ELF's logic frames (frames 150 to 400 of the
default walk, by `*kernel-context*`'s process): target 32%, the display
process 15%, **subtitle 14%**, the cameras 14%, the rest under 4% each. By
function the C side holds about 70% of the samples and the profile is flat
(the largest are read32 at 6.6% and moving-sphere-triangle-intersect at 4.2%).

- **subtitle.** The PC port's subtitle process calls
  `load-subtitle-text-info` each frame while `*subtitle-text*` is #f. The
  disc has no subtitle file, so each call was a request to the STR thread
  (two directory lookups) with the game spinning on `str-load-status` until
  it answered. `level_str.c` now remembers eight whole-file names found
  missing and answers error at once. Logic on the default walk: about 80 to
  about 74 ms (runs differ by about 3 ms).
- **Counted, not measurable.** `dc_mips2c_jalr` made a checked symbol read
  for every unresolved typed callee on every call (1,630 a frame); it now
  looks at the slot's raw word first. `context_fields` (406 calls a frame,
  eight checked reads each) keeps its last answer while the code cache is
  on. Neither moved the median outside the noise. Still per frame:
  process-heap `validate` 442 calls and thread-stack `inspect` 200.

A frame of the play ELF at the start is about 74 ms of logic and about 50 ms
of draw. No single cost is left to remove; what would move it is fewer
checked crossings between GOAL and C per process switch, or less work per
frame in target's collision.

### Word-wise MMI ops are emitted inline

A second profile after the subtitle fix (target 39%, the display process
19%, the cameras 16%) had `dc_goal_mmi` and its bridge at about 7% of the
logic samples. Counted: about 5,500 helper calls a frame. `.ppach` alone is
six of them (the desktop expansion: vpshuflw and vpshufhw 0x88 and vpsrldq 4
on each operand), about 550 times a frame; pcgtw, por and pand are about
1,800 more.

`lower_sh4_ir.py` now writes the kinds that are whole-word moves or
word-wise arithmetic straight into the function (`mmi_inline`): pextlw,
pextuw, pceqw, pcgtw, psubw, por, pxor, pand, vpsrldq/vpslldq by 4, 8 or 12
bytes, and vpshuflw/vpshufhw with 0x88. The others still call `dc-c-mmi`;
`goal_mmi.c` stays the reference for all of them. GOAL code grows by about
5 KB. Logic on the default walk: about 74 to about 68 ms.

### The sphere-triangle box test runs before the translated function

By process after that: target's samples were 18% in
`moving-sphere-triangle-intersect`, with `dc_run` (a 1.2 KB context cleared
per call) behind it. The function opens with a box test and returns the
no-hit constant before writing anything. `mips2c_dc.cpp` now makes that test
natively in `dc_run` (`msti_rejects`) and returns the constant without a
context: about 580 of the function's calls a frame end there. It is the
function's own arithmetic in the same order, including its quirk: the two
differences are joined with a 64-bit `or`, so on z only the sphere-side one
is tested (the collide_func case fails if both are). Logic on the default
walk: about 68 to about 66 ms.

A memo for `dc_mips2c_jalr`'s stub walk was tried and measured nothing
(about 830 calls a frame); not kept.

### Link-time optimisation

The recent Dreamcast ports that publish their build settings (the GTA 3
port's SH4ZAM notes, oot-dc) call link-time optimisation the most important
flag. The Makefile now appends `-flto -ffat-lto-objects` to KOS's flags
(`DC_OPT`; `DC_OPT=` builds as before). The C side of a logic frame is small
checked accessors called across a dozen files, which is what it inlines.
Logic on the default walk: about 66 to about 62 to 63 ms.

The Jak ELF links with `-fno-lto` (fat objects carry both forms): its
GAME.CGO load is within a few KiB of the arena and failed at object 274 with
the inlined code. `-fbuiltin` over KOS's `-fno-builtin` measured about 1 ms
and made the same ELF fail on the objects' own growth; not kept. The
approximate-math flags those ports use (`-ffast-math`) are not for the code
the host oracle compares bit for bit.

Play ELF at the start of the walk after this section and the two before it:
about 63 ms of logic (from 74) and about 45 ms of draw.

### One level resident; its code and art in its own heap (Flycast, 2746 of 2746, 2026-11-16)

Toward a game that can be finished: every level, and the way from one to the
next. Until now an ELF was tied to Geyser Rock: its code was loaded at boot
into the arena for good, Sandover Village's logic BSP and code sat beside it
because every retail continue point wants a second level, and the renderer's
numbers were a compiled header.

**What a level needs** (`build_logic_bsp.py --art --strip-merc` on all 23
level DGOs; it failed on seven, a sort of bindings that compared `None` with a
method count): logic BSP plus art is 0.1 MB (intro) to 2.7 MB (snow), Sandover
2.5 MB, before code. Two hub neighbours (Sandover and Sentinel Beach, 4.1 MB)
do not fit a 16 MB console beside the engine; any one level does.

- **Art without merc geometry** (`strip_art.py`). A level's art groups are
  mostly VU1 fragment data the Dreamcast never reads: each merc-ctrl keeps its
  header and one zeroed effect with effect-count 0, and every 16-byte piece
  nothing reaches any more is dropped. Geyser Rock 570,800 to 153,680 bytes,
  Sandover 1,606,592 to 361,040.
- **One level resident** (`level_player.c`, `level_logic.c`). Every continue
  point of `*level-load-list*` is rewritten at boot to want its own level
  alone, and a front on load-state `update!` shows it one of two wanted
  levels (the one whose nickname is the vis-nick, else the resident one) and
  puts the wants back afterwards. Level 0's heap is 2,816 KiB and level 1's a
  4 KiB stub.
- **Code in the level DGO** (`make_level_dgo.py`, `level_dgo_rpc.c`). As on
  PS2 a level's code objects come first in its DGO (`build_level_code.py TRA
  --with villagep-obs`). The server links each DCSH module at the level heap's
  current (`dc_goal_alloc_code`, a divert of the loader's code allocations),
  runs its startup on a 64 KiB stack of its own, and hands GOAL the first data
  object after them. When a heap is loaded again the entries registered inside
  it are forgotten (`dc_goal_code_forget`); the registry walk exempts records
  inside the level heaps from its allocation-order check.
- **The renderer opens a level** (`level_draw.c`). `LEVEL.DRH` beside a
  level's render data carries what the header did (`make_level_drh.py`), and
  `dc_level_draw_open`, called when a level DGO starts loading, gives back the
  last level's models, textures, package and slab. Model bundles take 64-byte
  names (version 2) and 64 models; a staged terrain package may be 64 MiB.

After 184 frames of Geyser Rock alone the arena ends at 11,966,128 of
12,386,240 bytes: 420 KB free with the level heap already taken (106 KB
before, with 1 MiB less of level heap).

A fault worth remembering: the continue-point rewrite walked GOAL lists until
the pointer was not pair-tagged. The empty list is pair-tagged and its car and
cdr are itself, so the walk "patched" `'()` and wrote `#f` over the fixed
symbols 100 bytes above it (`int8`'s tag), which surfaced much later as a
level art group refusing to link. A list ends at `s7-10`.

Sandover Village is converted and staged (`VILLAGE1.DGO` 3.06 MB with 12 code
objects, a 1.1 MB instance package, 6.8 MB of terrain, 47 models); going there
is the next step, and its heap needs about 3.1 MB.

### Geyser Rock to Sandover Village: the first level change (Flycast, 2745 of 2745, 2026-11-16)

`jak-dc-level-play.elf` with a test hook (`dc_level_goto`, a continue point's
name) sends Jak the `'continue` event a warp gate sends. Original
target-continue changes level: Geyser Rock is discarded and unloaded,
Sandover Village's DGO loads into the same level heap (its 12 code objects
linked and started there, 37 art groups and the logic BSP after them), its
renderer opens, and the run goes on in Sandover to frame 551. Captures show
Jak by the fence on the sea cliff and Sandover's windmill.

What it took:

- **Kernel `unload` bound** (`goal_bridge.c`, a no-op as in kscheme.cpp, which
  only tells the listener). Original `unload!` calls it for each package of
  the level; unbound, the missing-call guard stopped `unload!` before its last
  step, the level heap reset, and the next level loaded on top of the last
  one's 1.19 MB.
- **Neighbour visibility cut** (`build_logic_bsp.py`). bsp-header vis-info
  1..7 hold visibility from a neighbouring level's leaves: 897 KB of
  Sandover's 911 KB (jungle 319 KB, beach 474 KB, fire canyon 90 KB, misty
  15 KB). With one level resident no neighbour's leaves are loaded, and
  original `init-vis` takes an empty slot as no table. Sandover's logic BSP
  2,105,232 to 1,297,664 bytes; Geyser Rock has none.
- **Objects bounded by the heap top** (`level_dgo_rpc.c`). A data object is
  linked in place, not allocated: Sandover's overran its heap into the wrapper
  code and registry records allocated after it, and a later call through them
  hit an illegal instruction. An object past the top is now refused,
  out of memory (`dc_level_heap_need`: most, size, refused).
- **Loader buffers in the level heap** (`dc_goal_scratch`). A module's file
  image, decoded tables and 128 KB symbol snapshot come from the free top of
  the level heap while a level's code loads; the C heap had no such run once
  the renderer held its blocks. Boot loads still use the C heap.
- **Renderer memory** (`level_draw.c`). One 832 KiB block, reserved at boot
  and kept, takes each level's instance package and its cell pack after it
  when that fits (Geyser Rock 652,800 + 170,344 bytes; Sandover 722,064 bytes
  of package, and its 388,416 bytes of cells are read from the disc). The
  terrain window's half width is the level's own (`LEVEL.DRH` version 2:
  Sandover 9 m, Geyser Rock 14 m); the slab is 1,024 KiB (192 KiB from the
  level heap, now 2,944 KiB) and the cache slack 32 KiB.
- **A reloaded startup** (`goal_module.c`): a symbol a released startup or a
  forgotten level function left `#f` may be bound again (the warp gate's
  `villagep-obs` is in both levels' DGOs).
- **The Jak ELF's C heap** (`arena_jak_memory.h`): its arena and renderer
  share 16 KiB less of 13 MiB; GAME.CGO object 285 found the C heap short by a
  few hundred bytes after these changes.

Measured in Sandover: level heap 1,993,664 of 3,014,656 bytes taken by its
code and data; slab high water 989,536 of 1,048,576. The level ELF's arena
ends at 12,097,232 of 12,189,632 bytes.

Not yet: Jak is out of frame in the last capture and one model fails to load
(`dc_level_model_fail_line`); walking in Sandover, its villagers and the
other 20 levels are untried. Seven level DGOs fail `build_logic_bsp.py`.

### Jak and the villagers in Sandover (Flycast, 2745 of 2745, 2026-11-16)

With the trip working, Jak was out of frame in Sandover and models failed to
load. Sandover shows far more character models than Geyser Rock (47 in its
bundle; villagers up to 260 KB of geometry) and the KOS heap holds only some:

- **Idle models unloaded** (`level_models.c`). When a model does not fit,
  every other loaded model not within the draw distance for 30 model frames
  gives back its geometry, headers and VRAM textures, and the load is tried
  again (for Jak: every model not drawn this frame).
- **Jak's geometry kept.** `eichar-lod0`'s 127 KB geometry block survives a
  level change and is reused when the next bundle loads him, so he never
  needs a run the next level's models have split. His textures are freed
  with the rest: kept, they left VRAM short of Sandover's terrain textures.
- **Link tables in the level heap.** A data object's link table comes from
  the free heap above it, not the C heap (`goal_art.c` through
  `dc_goal_scratch`); with Jak's block held, Sandover's logic BSP's table no
  longer fitted.

Measured over the trip and a walk (Flycast): Jak drawn in 581 of 590 model
frames, other actors in 277; 3 models unloaded. Jak walks on the hut's cliff
(34 m), walks off it along the test route and swims in the sea under the
rock arch. Not yet: `assistant-lod0` (Keira's model) still fails at times for
want of KOS heap; VRAM had 1.57 MB free when it did.

### Sentinel Beach staged by one script; Jak on the sand (Flycast, 2745 of 2745, 2026-11-16)

`stage_level.py <NICK>` stages a level for the play disc in one run: its code
(`build_level_code.py`, villagep-obs first where the level uses it), logic BSP
and stripped art, the DGO load-begin asks for (the level's name cut to 8
characters, e.g. `BEACH.DGO`), its `.VIS`, the TIE package, terrain sectors
and cells over the rectangle holding 99.6% of its tfrag vertices, and its model
bundle, into `build/level-disc/<NAME>`. All 23 level DGOs now convert (the
seven that failed did so on the binding sort fixed with the merc stripper).

Sentinel Beach: `BEACH.DGO` 2,293,696 bytes with 18 code objects, 8.6 MB of
render data; package 359,944 and cell pack 193,172 bytes, both in the reserved
block. `beach-obs` needed one reviewed partial return (the flutflutegg
`:trans` lambda's `cond` sets nothing where `play-ambient` answers `#f`).

Sent there from Geyser Rock, the level loads (1,989,776 bytes of level heap),
and moved onto the sand at (-200, 6, -250) Jak stands at 2.8 m, is drawn
(about 210 frames after the trip) and the sand, sea and sparkles draw. A
model's 32 KB texture staging buffer now comes from the renderer slab: on the
beach the KOS heap had about 110 KB left, in pieces.

Not yet:

- **Seams.** `beach-start` lies on the seam with Sandover, off the beach's own
  geometry; the original keeps both levels resident there. With one level, Jak
  arriving there falls, dies and is put back there. Every continue point and
  load boundary on a seam needs both levels' collision; that is the next
  memory question.
- Two models (the last a fuel cell) fail for want of KOS heap on the beach.
- The other 19 levels are not staged.

### Smaller PS2 DMA buffers give VRAM back; a KOS heap floor for models (Flycast, 2745 of 2745, 2026-11-16)

Toward a second resident level, VRAM can take what RAM cannot. The two global
PS2 DMA buffers (`display.gc`, 1,712 KiB each) are placed in VRAM and their
`base` reaches their end every frame, but the PowerVR renderer reads none of
them: a marker fill showed 99.5 KB really written per frame on Geyser Rock and
135 KB in Sandover, the rest only reserved. `DMA_BUFFER_GLOBAL_SIZE` is now
384 KiB (`dreamcast_memory_budget.gc`), the VRAM loan in every ELF 786,432
bytes, and dma-buffers from 256 KiB up are still placed in VRAM. Sandover
has 4,423,976 bytes of VRAM free after its textures (about 1.6 MB before).

Model loading had a hidden throttle. A texture's 32 KB staging buffer now lives
in a fixed block (so Jak loads on Sentinel Beach), and with that Sandover
loaded every model it showed until the KOS heap was empty; the run then drew
skins with garbage bind poses and hung in malloc. Models now load only while
the KOS heap keeps 160 KB free (`MODEL_HEAP_FLOOR`; Jak's kept geometry is
exempt); a refused load is deferred, not failed, and idle models are evicted
first. A model whose bind pose is far from the bundle's is refused, and a
triangle the clipper refuses is skipped instead of failing the frame.

Sandover over the trip and walk: 591 frames, Jak drawn in 583, other actors
in 219, 7 models evicted, no bad bind poses. On Geyser Rock the floor defers a
load about 1.6 times a frame, so one or two models there may not show.

### Jak's art in VRAM: 1.3 MB of the arena back (Flycast, 2745 of 2745, 2026-11-16)

`dc_goal_load_art_dgo` can place an art object in the VRAM extension
(`dc_goal_art_to_extension`, set by `level_player.c` for `EICHAR.DGO`). VRAM
takes no byte writes, so the object is read through a stack buffer and stored
in words (`read_words`), and the linker's pointer fixups are word stores
(`put`). The level ELFs' VRAM loan grows by 1,344 KiB (`ART_VRAM_BYTES`).

1,318,288 bytes of Jak's art now live in VRAM; the level ELF's arena ends the
boot at 10,778,944 of 12,189,632 bytes, 1.41 MB free (92 KB before). Sandover
keeps 3.05 MB of VRAM free after its textures. Jak loads, animates and draws in
Geyser Rock and Sandover (591 frames, drawn in 583). The cost is the CPU's
uncached reads of VRAM: game logic on Geyser Rock about 75.7 ms a frame against
68.7. Not testable in Flycast: a byte store into the art after login would be
lost on hardware; nothing seen so far writes it.

### Seams: Sentinel Beach and Sandover walked across (Flycast, 2745 of 2745, 2026-11-17)

Where two levels meet, the original keeps both resident; a 16 MB console holds
one whole level. The second level slot now holds the two levels' **seam**: a
level of its own with both levels' collision near the line between them.

- **`slice_level.py BEA VI1`** writes `build/level-disc/BEAVI1.DGO`. For each
  of the two levels it keeps the collide fragments and the tie instances whose
  bounding spheres lie within 20 m of the other level's collide fragments or
  continue points, or, across the ground, within 40 m of a vis boundary
  between the two (`load-boundary-data.gc`: a vis command naming either level
  and no third). A tie instance is kept only if its prototype has collide
  meshes (grass and lamps never collide). Each collision tree is rebuilt with
  two levels, a row of draw-nodes (flags 0) over the kept leaves; actors,
  ambients, cameras, visibility tables and the visibility BSP are dropped,
  and unused tie prototypes' slots name a kept one (prototype login reads only
  the render fields, cut). The second level's slice is appended to the first
  and its trees join the first's tree array. The tool splits the BSP at what a
  collide mesh points to (its packed vertices carry no tag), keeps each
  inline array it compacts in one piece, remaps a pointer by its value (a
  basic's is its tag + 4, plain data's its address), and checks that every
  kept pointer stays inside what is kept; the kept meshes' packed data match
  the retail bytes. BEAVI1.DGO: 285,264 bytes (beach 72,864, Sandover 207,328).
- **Registered at boot** (`level_logic.c`): for each seam of the game's 20
  pairs found on the disc, a level-load-info copied from its first level's,
  with the seam's name as name, visname and nickname (load-begin then asks for
  BEAVI1.DGO; no vis-nick names it), no packages, sound banks, continue points,
  tasks or load commands, wait-for-load #f, added to `*level-load-list*`.
- **The want filter** gives load-state update! the whole level the vis-nick
  names (a seam want stands for its level other than the other want) and the
  pair's seam beside it, shown (only active levels are collided with). The
  seam holds the ground on both sides, so when Jak crosses a vis line the level
  he left is discarded, the other loads into level0, and Jak waits on the seam
  in original target-load-wait. A slot-ordering scheme that swapped two
  one-sided slices failed both ways: crossing into Sandover Jak stood on its
  slice, crossing back on Sandover itself.
- **Continue points** on a seam (`beach-start`) want their level and the seam
  (`level_player.c`); the default continue point gets the same cut.
- **Load boundaries run.** This boot calls start directly, not original play,
  which sets the level-group's `play?`; without it target-continue's exit left
  `border?` off and render-boundaries never checked a boundary (168 linked).
  `dc_level_want` now sets `play?`.
- A seam loads into level1 (384 KiB heap; the level ELF's arena ends the boot
  at 11,168,224 of 12,189,632 bytes, 1.02 MB free) without opening a render folder:
  `level_dgo_rpc.c` opens one only for level0's heap.

Measured in Flycast from `beach-start` (sent from Geyser Rock): Jak stands
where he fell before (on Sandover's ground, from the seam), walks north over
the vis line into Sandover (the beach is discarded, Sandover loads and draws),
and back south onto the beach (Sandover discarded, the beach reloads) without
falling: TRAINING, BEACH, BEAVI1, VILLAGE1, BEACH loaded, slots ending beach
and beavi1 active.

Not yet: the seam's ground is not drawn (the renderer draws level0's package,
so at beach-start Jak stands on undrawn ground over the sea); only the beach
and Sandover seam is staged; whole levels still carry tie instances that never
collide (Sandover: 489 KB of them).

### Tie instances that never collide are cut; inline arrays stay whole (Flycast, 2745 of 2745, 2026-11-17)

A tie instance collides only through its prototype's collide meshes; grass,
plants and lamps have none. `build_logic_bsp.py` now keeps only instances whose
prototype has them and rebuilds each tie tree over them with two levels
(`slice_level.py`'s rebuild in whole mode: everything else in the BSP stays as
it was); `--all-ties` keeps them all. Logic BSP bytes, before and after:
Geyser Rock 546,928 to 530,272 (1,273 of 1,472 instances collide), Sandover
1,089,552 to 745,440 (1,302 of 3,853), Sentinel Beach 1,194,064 to 1,095,216
(1,102 of 1,421). BEACH.DGO is 2,194,928 bytes (2,293,696 before).

It found an older fault. `bsp_graph.py` split an object only where a pointer
lands, and a draw-node's child points into an inline array of instances: the
array's last eight-element piece became its own region, and Geyser Rock's
first tie array lost its last element (1,440 long, the tree after it linked in
the last element's place). An inline array of drawables (nodes, collide
fragments, tie instances, actors, ambients) is now one region ending with its
last element; `tie_cuts` cuts each instance's colour pointer over the whole
array.

The beach to Sandover and back walk runs as before (five loads, no fall).

### Art on demand (Flycast, 2745 of 2745, 2026-11-17)

A level staged with `make_level_dgo.py --art-out` (`stage_level.py` does) has
no art groups in its DGO; each is `<FOLDER>/ART/<NAME>.DGO`, a one-object DGO
(Sandover 37 files, 361,040 bytes; Sentinel Beach 27, 472,672). Original
initialize-skeleton asks its level's load-dir for the actor's art group by
name (`load-to-heap-by-name`), which loads a missing one from disc only with a
debug segment. `level_logic.c` wraps that method of `load-dir-art-group`: when
the original answers #f for level0's or level1's directory, it links the file
in place in the art pool (`dc_goal_link_v4_at`), runs original art-group login
and adds it to the directory as the original does. A file the disc lacks
answers #f as before. Geyser Rock keeps its art in TRAINING.DGO (the level
suite counts its 11 art groups at boot).

The art pool is 512 KiB of the arena, taken from level0's heap (now 2,432 KiB;
Sentinel Beach with its art took 1,989,776 bytes). It is first-fit; when an art
group does not fit, every art group no live process points into (the words of
each process's own memory, from `*active-pool*` down: draw-control art group,
joint geometry, animation channels' frame groups) is taken out of the level
directories and freed, and the load is tried again.

Measured in Flycast at `village1-hut`: 25 of Sandover's 37 art groups loaded
(317,056 bytes), villagers drawn (116 actor model frames); with the pool cut to
192 KiB for a test, 27 art groups were evicted over 28 sweeps, 28 loads were
refused (those actors go to original process-drawable-art-error) and the run
went on without a fault.

Not yet: the saving is small where most of a level's actors are in birth range
at once (Sandover from the hut: 44 KB); each load is a synchronous disc read in
the frame an actor is born, which on a real drive is a seek of about 100 ms
(not measurable in Flycast). A walk from the hut toward (-60, 100) ends at about
frame 810 with or without art on demand; not yet looked into.

### Forbidden Jungle, Misty Island and Fire Canyon staged; actors born by distance (Flycast, 2745 of 2745, 2026-11-17)

`stage_level.py` staged JUN, MIS and FIC, each with its seam with Sandover
(JUNVI1 383,920 bytes, MISVI1 288,000, FICVI1 297,344; level DGOs JUNGLE
1,431,920, MISTY 1,811,728, FIRECANY 656,896, art apart). Sent there from
Geyser Rock in Flycast: `jungle-start` 203 of 248 actors born, 25 art groups
loaded; `misty-start` 163 actors, 17 art groups (349 KB); `firecanyon-start`
the level and its seam active, Jak walking at 31 m.

What it took:

- **Actors born by distance.** Original actors-update, with `*vis-actors*`,
  births an actor only when the level's visibility bits from the camera's leaf
  say it is visible. Those bits are unpacked (decompression type 1, original
  unpack-vis) against the BSP's drawable trees in order, tfrag first, and the
  logic BSP has never carried the tfrag trees (nor, since the tie trim, the
  retail tie trees' shape): every actor bit came from the wrong place. On
  Geyser Rock and in Sandover that read as visible, in Forbidden Jungle as
  none (0 of 248). `dc_level_want` sets `*vis-actors*` #f: the original's own
  other mode, an actor born within `*ACTOR-bank*` birth-dist of the camera and
  killed beyond it.
- **A seam has no level boxes** (`slice_level.py`). With its first level's
  boxes the seam counted as a level Jak was inside, and original level-update
  then never marked the whole level's own visibility as the only one, so its
  all-visible? stayed 'loading.
- **VIS files in VIS/.** Original vis-load asks the ramdisk for VIS/<NICK>.VIS;
  `stage_level.py` had copied them beside the DGOs.
- **Art file names** are letters, digits, `-` and `_` (`eichar-fish+0` is
  `EICHAR-FISH_0.DGO`), as the disc builder accepts; `level_logic.c` maps the
  same.
- **Model bundles hold up to 64 models** (Misty's has 53; `level_models.c`).
- **The second level heap is 480 KiB** for the jungle's seam.
- Two more reviewed unassigned locals (`dreamcast_unassigned_locals.json`):
  the fisher's fish death `:code` (a case branch returns nothing) and Misty's
  boat paddle, which reads last frame's value on its first pass.

Not yet: the other 15 levels; the tests only send Jak to a continue point and
walk a few meters; Fire Canyon's zoomer is not tried.

### Rock Village, Lost Precursor City, Boggy Swamp, Precursor Basin and Mountain Pass staged; files in the high-density area (Flycast, 2745 of 2745, 2026-11-17)

`stage_level.py` staged VI2, SUN, SUB, SWA, ROL and OGR with their seams
(FICVI2, SUNVI2, SUNSUB, SWAVI2, ROLVI2, OGRVI2). Sent there from Geyser Rock
in Flycast, each level loads with its seam and its actors are born:
`village2-start` 128 actors, 19 art groups; `sunken-start` 190, 17;
`sunkenb-start` 157, 8; `swamp-start` (on Rock Village's side: Rock Village
whole, swamp seam) 112, 26 art loads and the first evictions; `rolling-start`
81; `ogre-start` 56, 6.

What it took:

- **Files in the high-density area.** The staged disc is 132 MB, past the
  GD-ROM's low-density area. `make_boot_gdi.py --high-density` puts the files
  in track 3 beside the boot image; KOS's ISO reader asks only for the
  low-density table of contents, so the level ELFs link with
  `--wrap=cdrom_read_toc` (`level_dgo_rpc.c`): a low-density request takes the
  high-density table when it has a data track, else the low one (a CD-R).
  `dc_level_disc_area` reads 2 in Flycast.
- **The instance package reserve is 896 KiB** (Precursor Basin's package is
  887,288 bytes).
- **Lowering** (`lower_sh4_ir.py`): a fieldless static basic (its 4-byte tag
  alone) is padded to 16 bytes so its address lies inside its data, as the
  module loader requires (target-tube); a quadword already narrowed to a
  64-bit register passes as an integer argument, its low 64 bits as a PS2
  callee reads it (double-lurker's `go` with a quadword argument its state
  never reads); a reviewed partial return may be copied into the returned
  register before the return (billy); and a reviewed `"call_args"` function's
  never-written `(local-vars (x none))` argument starts as 0
  (swamp-rat-nest-spawn-rat: spawned rats are then never actor-paused).
- Three more reviewed partial returns: target-tube's slide-control, the race
  ring's and billy's `:trans` (`dreamcast_unassigned_locals.json`).
- **Art across a seam.** An art group a level's folder lacks is looked for in
  the folder of the level across the resident seam (the original keeps both);
  not yet exercised: the lower city's 40 misses are names neither city has.

Not yet: Snowy Mountain, Spider Cave, Volcanic Crater, Lava Tube, Gol and
Maia's Citadel and the final boss; the tests only send Jak to a continue point.

### The last eight levels staged; seven reach their continue points in Flycast (2026-11-18)

`stage_level.py` staged VI3, SNO, MAI, DAR, ROB, LAV, CIT and FIN with their
seams. Sent there from Geyser Rock in Flycast, seven pass every check with
their seams resident and their actors born: `village3-start` 153 actors,
`snow-start` 193, `darkcave-start` 145, `robocave-start` 265,
`lavatube-start` 145, `citadel-start` 191, `finalboss-start` 224 (its
continue point's level is Citadel, as in the original).

What it took:

- **Floats into a new process.** `run-function-in-process` (`process-spawn`)
  calls an init with six uint64 arguments, a float as its bit pattern in an
  integer position, as desktop GOAL passes every argument; the lowering gave
  every typed function the GCC float ABI, so an init's float parameters came
  from FR5.. and the integers after them one position early. The snowball
  roller (entity, snow-ball, float, int, pointer) read its path index from
  the float's bits, its curve's key frame missed, and `curve-length` searched
  a zero-knot curve forever. A function named `*-init-by-other` now takes its
  float parameters in integer positions, and the five direct calls to one
  pass them the same way (`lower_sh4_ir.py`). Fifteen inits take floats,
  the launcher's among them.
- **Code a neighbour's DGO carries.** Dark cave's `darkcave-obs` drives Spider
  Cave's crystal lights and the robot cave's trap spawns Spider Cave's baby
  spiders; the original keeps Spider Cave resident beside both, here it is a
  seam, so `BORROWED` in `stage_level.py` compiles those objects into the
  level that uses them.
- **Sector sizes per level.** 16 m sectors past the runtime's 4096 faces
  (Spider Cave's scaffolding: 8,702 in one) step to 8 m, then 4 m; past 8192
  sectors or the 4096-face global list (the final boss: 38,473 sectors,
  11,435 faces wider than 64 m) they step to 32 m, then 64 m, where a face up
  to two cells wide stays in its sectors (`axis_span_limit`;
  `render_package.c` accepts the same rule). A large staged level's sweep
  takes the block cache's window cap (65535), not the older render cache's
  8192, which `LEVEL.DRH` sizes.
- **Memory.** The renderer slab, which holds the draw window and its block
  cache, is 1,540,096 bytes (was 1 MiB: Village3 needs about 1.42 MB); the
  package reserve is 1,184 KiB (Citadel's package is 1,182,752 bytes), taken
  at boot while a block that large is free. Both came from the GOAL arena,
  which ends the boot 921,632 bytes short of full and grows 34 KB in play.
  Terrain windows are narrower where they are dense (`HALF`): Village3 7 m,
  dark cave 8 m, robot cave 5 m, Spider Cave 4 m (`level_draw.c` reads 4..32).
- **The final boss's model** has 17,020 vertices at every distance; a model
  may now have 32,768 (`make_skin_models.py`, `level_models.c`).
- Three more reviewed partial returns (assistant-citadel, robotboss-misc,
  sage-finalboss: an empty `when` or `cond` clause in a `:trans` or `:enter`).

Not yet: Spider Cave stops on a failed slab request at 1.42 MB of its 1.54 MB
(fixed on 2026-11-25, below: the slab was full, not fragmented); the original's 100 m
scaffolding shaft is the densest terrain in the game. The tests only send Jak
to a continue point; seam ground is still not drawn.

### Spider Cave: the slab was full, not fragmented, and a recovered miss counted as a failure (Flycast, 2026-11-25)

`level_trip.py` sends Jak to a continue point in the play ELF and reports its
checks and the renderer slab. `arena_slab.c` now records the slab's blocks, in
address order with the function that took each, at its first failed request
(`dc_arena_slab_fail`), and, built with `-DDC_ARENA_SLAB_PEAK_MAP`, at each
new 16 KiB of high water (`dc_arena_slab_peak`); the script prints both.

```
python ports/dreamcast/level_trip.py --flycast <flycast.exe> --goal maincave-start --walk 0,0 --gdi
```

Walking from `maincave-start` toward the origin, the slab peaks at 1,420,384
of its 1,540,096 bytes:

| Holder | Bytes | Blocks |
| --- | --- | --- |
| The draw window's fixed arrays and the level's other setup (`initialize`) | 714,336 | 14 |
| Cached DRX2 terrain blocks (`read_draw_file`) | 624,704 | 108 |
| Free | 120,032 | 6 holes, the largest 102,816 |

So the slab is not fragmented; the block cache fills it. When a block does
not fit, `read_draw_file` evicts the oldest blocks and asks again, which was
already the design, but each refused ask went through `dc_arena_malloc` and
counted as a slab failure, and the check "level draw frame slab has no failed
requests" failed on a run the renderer had recovered from. Whether a run
needed that retry depended on the path and timing, which is why Spider Cave
failed in one run and not in another.

`dc_arena_try_malloc` is a request its caller recovers from: a miss there is
neither counted nor recorded. The cache's ask and its asks after each
eviction use it; if the block still does not fit with nothing else cached,
the last ask goes through `dc_arena_malloc` and counts, so a real failure
still fails the check.

With the slab cut by 256 KiB for one run (1,277,952 bytes), Spider Cave
walked the same path and passed 11,317 of 11,317 checks: the slab filled to
within 22,016 bytes, the cache evicted, and nothing failed. With the real
slab, walking: 11,317 of 11,317, peak 1,420,096, no slab failure; Lava Tube
standing: 11,317 of 11,317.

**The dialogue stream's memory is taken at boot.** The first build of this
change failed the level suite on "level the dialogue played on the AICA
stream" (2,743 of 2,744), every run, and passed without it. The change adds
about 1 KB of static data (the failure map). `snd_stream_init` asks the KOS
heap for a 64 KB aligned separation buffer, and the feed thread's stack comes
from there too; both were taken when the first line played, after the
level's package, cells and art, and that run's dump showed `snd_stream_init`
failing with 3,408 bytes free in the malloc arena. The heap had been that
close to full with nothing to say so. `dc_level_sound_install` now takes the
stream and the thread at its first call, at boot, so a line never needs new
heap mid-game and a heap too small fails at boot where it shows
(`level_sound.c`, `failed_step` in the evidence: 1 init, 2 alloc, 3 thread).
The level suite: 2,745 of 2,745, the line streamed 425,984 PCM bytes.

Not yet: the slab has about 256 KiB more than Spider Cave needs once
evictions are allowed, which could go back to the GOAL arena, at the cost of
more terrain reads from the disc while Jak moves. That trade has not been
measured. The KOS heap has no measured headroom: what else takes it late
(models, art, cells) should be listed and its peak logged at every level load,
as the slab's now is.

### The KOS heap watched: two opportunistic users took it to 24 and 36 KB free (Flycast, 2026-11-25)

`level_models.c` keeps `dc_level_heap_watch`: the KOS heap's low water at
each drawn frame's end, and at each level's renderer setup its free bytes and
the largest block a malloc can get there (found by halving). `heap_free()` now
leaves out the 64 KiB `mm_sbrk` keeps below the top of RAM for the kernel
stack, which it had counted as free; the models' floor goes from 160 to 96 KiB
of the new figure, the same bytes. `level_trip.py` prints the watch, and
`--trace SYMBOL[:OFFSET]` writes words to `trace.txt` at every game frame.

```
python ports/dreamcast/level_trip.py --flycast <flycast.exe> --goal village1-hut --walk 0,0 --trace dc_level_heap_watch:16
```

At each level's setup the heap has about 204 KB free, its largest block about
187 KB. Over a run it went lower, in two ways, each a buffer taken because
there was room and held regardless of what else needed it:

- **The STR reader's bounce buffer.** `read_aligned` (`level_str.c`) took a
  chunk-sized block (up to 168 KB) so a spooled chunk landed 32-byte aligned
  for one DMA command, then copied it into the spool heap: Geyser Rock's heap
  went from 194 KB free to 24 KB for the frame it read, twice in 300 frames.
  The spool heap's chunk is 16-byte aligned with room past it, so the read
  now lands 16 bytes up in the destination itself and slides down; the
  bounce buffer is the fallback when there is no room (`dc_level_str_bounces`:
  0 on Geyser Rock). The STR evidence is the same as before byte for byte.
  Geyser Rock's low water: 24,216 to 192,032.
- **The read-ahead.** `level_prefetch.c` checked its 160 KiB budget after
  reading a file, so it could hold that and a file more; in Sandover it held
  148 KB with 41 KB free, and the models' floor refused 669 loads. It now
  checks the budget first, and reads only when the heap keeps 160 KiB free
  after it, above the models' floor, so a model wins. Sandover's low water:
  35,992 to 98,816; model refusals 669 to 350. Staging there falls from 49
  files (18 used, 28 stale) to 7 (none used); the mean terrain-window stage
  goes from 2.2 to 2.8 ms and the models' from 9.6 to 10.6 ms (more of them
  drawn).

Low water walking from each continue point toward the origin: Geyser Rock
192,032; Spider Cave 204,248 at setup; Citadel 171,520; final boss 166,000;
Sandover 98,816.

### Daxter on Jak's shoulder: his art in VRAM beside Jak's (Flycast, 2752 of 2752, 2026-11-26)

Daxter's art (`sidekick`, 661,456 bytes, mostly animation) had no room: the
16 MB console's main RAM had no block that size once a level was in, so the
`sidekick` process sat in `process-drawable-art-error`. It now goes to VRAM
with Jak's, the way Jak's 1.3 MB went there on 2026-11-16:

- `level_player.c` loads `/cd/JAKART.DGO` (both art groups, from
  `stage_jak_art.py`) with `dc_goal_art_to_extension` set, and falls back to
  `EICHAR.DGO` (Jak alone) on a disc without it. The level ELFs' VRAM loan
  (`ART_VRAM_BYTES`, `arena_coexist.c`) grows from 1,344 to 1,936 KiB; the
  pair is 1,979,744 bytes.
- `stage_level.py` bundles `sidekick-lod0` (1,178 vertices, 1,296 triangles,
  63,512 bytes) beside `eichar-lod0` in every level's `MODELS.DSK`. Every
  staged level's bundle was rebuilt with it (each 63.5 KB larger).
- `level_models.c` keeps Daxter's geometry block across level changes as it
  keeps Jak's (`kept_slot`), so it is never refused by the models' heap floor
  and never fragments the KOS heap at a load. Both always show: a load that
  needs room for either evicts every model not drawn this frame.
- `dc_level_model_metrics.daxter_frames` counts frames that drew him; the
  level suite checks it (2752 checks, 2751 before).

Observed (play ELF, 900 frames each): Geyser Rock, art linked 2 of 2 and
relocated 2 of 2, 11,294 checks pass. Sandover (`village1-hut`), Jak drawn in
894 frames and Daxter in 894, bind-pose error 0, KOS heap low water 98,296
(98,816 before). Citadel (`citadel-start`), 11,316 checks pass, but after the
level change neither Jak nor Daxter is drawn (156 frames each, all on Geyser
Rock) and `green-sagecage-lod0` fails to load with 1.97 MB of VRAM free. A run
without Daxter shows the same 156 frames and the same failure, so that
predates this change (next section).

### Citadel's arrival cutscene plays; model geometry falls back to VRAM (Flycast, 2026-11-26)

Two things kept Jak out of sight in Citadel:

- **The cutscene's STRs were not on the disc.** Arriving at `citadel-start`
  plays `assistant-lavatube-end-resolution` and `green-sagecage-introduction`,
  spooled from `/cd/STR`. The test disc carried only the training and
  fuel-cell STRs, so 128 of 130 chunk requests failed and Jak stayed in
  `target-clone-anim` (hidden while a clone acts) for good. The play disc uses
  the high-density area now, so all 197 retail STRs (107 MB) are staged in
  `build/level-disc/STR`, copied from the extracted ISO. The cutscene streams
  its 9 chunks and Jak walks off afterwards.
- **The sage cage had no heap block.** The cutscene shows four sages of 90 to
  112 KB of geometry each beside Jak and Daxter; `green-sagecage-lod0`
  (112 KB) found 216 KB of KOS heap free but no block that size, and failed
  at its `malloc`. A model whose geometry the heap cannot take (below the
  floor, or no block) now puts it in VRAM (`pvr_mem_malloc`, written in words
  through the staging buffer), counted in `dc_level_model_metrics.vram_geometry`;
  the CPU reads it uncached when skinning. Jak's and Daxter's kept blocks stay
  in the heap. `MAX_MODELS` goes from 64 to 80: Citadel's bundle has 64.

Observed (play ELF, `citadel-start`, 900 frames): 9 STR chunks served, no
model load failures, 2 models' geometry in VRAM, Jak and Daxter drawn in 864
frames each, the worst skin 7.7 ms (as before), KOS heap low water 114,040.

### Speed in Sandover: a profiler, particles in C, models skinned per list (Flycast, 2754 of 2754, 2026-11-27)

The play ELF in Sandover Village (`village1-hut`, Jak standing, draw frames
400 to 560 on the stock console) was **142.5 ms a frame (7.0 fps): 93.5 ms
of game logic and 49.3 ms of draw.** Geyser Rock's 137 ms is the same order.

**Tools** (play ELF; the level suite never turns them on):

- `level_trip.py --time-from N` writes `dc_level_time_from`. At draw frame N,
  `level_draw.c` restarts `dc_level_frame_timing` (sums, maxima, the 96
  per-frame entries) and the script prints the window's medians and stage
  averages. Two stages are new: the instances' and the terrain's share of
  each PVR list.
- **Per-process time** (`goal_bridge.c`, `dc_goal_process_time`): each
  process's run in `thread_resume`, summed by its name (a string, or a symbol
  such as `display`'s), on only inside the window.
- **A sampling profiler** (`level_draw.c`): TMU1, which KOS uses only for
  `timer_spin_sleep`, interrupts 4,000 times a second, and the handler counts
  the interrupted pc in 32-byte buckets (a 2,048-slot table). A sample inside
  `memcpy`/`memset`/`memmove` is charged to its caller (pr). After 96 frames
  the buckets in GOAL code are summed into functions by the code registry
  (GOAL runs at the P0 mirror, `0x0c...`), and the script names the native
  ones with nm. `profile_lines.py` lists one function's buckets by source line.

**What a Sandover frame spends.** By process: `display` 36 ms (the frame's
passes: particles, joint math, the draw hooks), `camera-slave` 9.6 ms
(collision probes), the particle launchers (`villagea-part-*`) 8.4 ms, the
rest under 1.2 ms each. By function: particle block update 7.6% of all
samples, `memcpy` called from C paths that copy aligned GOAL data
(about 6%), the model draw 8.5%, the instance draw 8.5%, the clipper 4.4%.

**Changed:**

- **Models skin each list's own vertices.** The kept model whose joints were
  in the scratch was remembered for the next list, but with Daxter and the
  villagers drawn, a model in the opaque and punch-through lists was skinned
  in full again for the second. A vertex is now skinned and projected the
  first time a triangle of the list being drawn uses it (`VERTEX_DONE`), and
  each joint row is one `fipr` (the SH-4's four-term inner product). Draw
  49.3 to 45.0 ms (models 25.9 to 21.7 ms).
- **The particle block loop in C** (`sp_process_block_2d`, sparticle.cpp,
  level library only). A particle that needs no call is updated in C, with
  the translation's arithmetic in its order; one that does (its callback,
  a relaunch, an orbiter or a free) goes to the translated block where that
  call is, and the translation's last block returns to the C loop. About a
  third of Sandover's particles take a call. The first 64 blocks that need
  none are also run by the translation alone from the same memory, and the
  bytes are compared: 64 of 64 match. The level suite checks that at least 16
  were compared and none differed (2752 to 2754 checks).
- **Aligned copies stay inline.** KOS builds with `-fno-builtin`, and on the
  SH-4 GCC calls `memcpy` for any copy whose alignment it cannot prove. The C
  particle loop and collide-cache's strip walk (methods 26 and 27) and
  transform (29) copy MIPS `lq`/`lw` operands, which the original's own
  alignment guarantees; `__builtin_assume_aligned` says so and the copies
  become word moves. Logic 94.2 to 89.3 (particles) to 86.6 ms (collide-cache).

Sandover after these: **131.7 ms a frame (7.6 fps): 86.6 ms of logic and
45.5 ms of draw.**

`level_trip.py --focus NAME` keeps the profiler to one process's samples
(`dc_goal_profile_focus`). The `display` process was then about a third
particles (the scratchpad copies alone 12.9%) and a quarter joint animation:
`quaternion->matrix` 9.6%, `quaternion*!` 7.9%, `quaternion-normalize!` 3.3%,
all GOAL.

- **The quaternion functions in C** (`res_native.c`). Each is VU0 code that
  the SH-4 backend lowers lane by lane as the desktop's x86 macros (goalc
  Asm.cpp): one binary32 operation per multiply, add, subtract, square root
  and divide, never fused, and the outer product's w lane is a.x*b.x. The C
  versions are the same operations in the same order, bound over the GOAL
  symbols by the trampoline the bones replacement uses. The first 256 calls
  of each also run the GOAL function and compare the bytes it stores: 768 of
  768 match. The level suite checks the install, that each was compared at
  least 64 times and that none differed (2754 to 2757 checks). Logic 86.7 to
  83.1 ms.
- **`__mem-move` in register pairs.** A copy between 8-byte aligned buffers
  that do not overlap moves whole 32-byte runs with `fmov` of register pairs
  (FPSCR.SZ set for the loop) and the rest with memcpy; the first 256 such
  copies are compared afterwards (`dc_goal_mem_move_fast`): 256 of 256 match.
  Logic 83.1 to 81.2 ms.
- **The draw loops' store-queue state in a register.** `level_models.c` and
  `instance_pass.c` kept the direct-rendering state in a static, so every
  vertex reloaded and stored it; it is a local now, and the model loop keeps
  its arrays and triangle count in locals. Draw 45.5 to 44.4 ms.

Sandover now: **124.9 ms a frame (8.0 fps): 81.2 ms of logic and 44.4 ms of
draw**, from 142.5 ms.

- **The clipper's vertices by pointer** (`render_frustum.c`). Its 72-byte
  binary64 vertices went by value through `distance`, `equal`, `append` and
  `crossing`, each copy a library `memcpy`; they go by pointer now, with the
  same arithmetic (the host cases: 12,620 of 12,620). Draw 44.4 to 42.7 ms.

`level_trip.py --caller-of FUNCTION` (up to eight) charges a leaf function's
samples to its caller, as `mem*` is. With `read32`, `type_fields` and the
other checked accessors charged: `read32` is mostly `type_fields`, the type
check each step of `dc_goal_is_subtype`'s parent walk makes.

Sandover: **123.4 ms a frame (8.1 fps): 81.8 ms of logic and 42.7 ms of
draw.**

- **No memcpy for the translated code's lane loops.** The camera's samples
  (`--focus camera-slave`: collide-probe-instance-tie 30%, collide-cache
  method 32 20%) had 7% in `memcpy` called from method 32: GCC's loop
  distribution turned the ExecutionContext accessors' four-lane loops
  (`vmove` and others) into `memcpy` calls. The mips2c library now builds with
  `-fno-tree-loop-distribute-patterns`, and symbol loads (`load_symbol`,
  `get_fake_spad_addr`) read their word-aligned slot directly. Logic 81.8 to
  81.1 ms (the camera 9.6 to 9.3 ms).
- **The ocean's triangles skip the clipper.** `level_ocean.c` sent all of its
  ring grid's triangles (11 rings of 24 sectors) through the binary64
  clipper: 1.5% of all samples. Each ring vertex is projected once now; a
  triangle with three corners in the guard band goes to the PVR as the
  models' and instances' do, one wholly outside a plane is dropped, and the
  rest are clipped. A Geyser Rock frame (`level_trip.py --shot 300`, the
  framebuffer at frame 300) differs from the clipped version only on a few
  horizon pixels and Jak's idle pose. Opaque list 7.9 to 5.7 ms.

Sandover: **120.4 ms a frame (8.3 fps): 80.9 ms of logic and 40.5 ms of
draw.**

`level_trip.py --focus -` keeps the profiler to the samples outside both the
processes' main code and the draw. In Sandover that is 30 ms of the 81 ms of
logic: the processes' trans hooks, which the kernel runs through
`reset-and-call` rather than `thread_resume`, mostly collision
(`collide-cache-using-box-test` 10% of them, collide-cache method 32 7%), and
the bridge's checks (type, symbol and process-heap validation, about 12,000
checked reads a frame).

- **collide-cache-using-box-test in C** (`res_native.c`). Collision's box
  queries call it for every bounding sphere they visit, about 1,600 times a
  frame. vf3 is <1, 1, 1, 1>, so each lane is ((dx*dx + dy*dy) + dz*dz) -
  dw*dw in binary32, and the answer is that float's bits as a signed word
  <= 0 (the low doubleword's x and y lanes are the same float). The first 256
  calls also run the GOAL function: 256 of 256 answers match. Logic 80.9 to
  79.1 ms.
- **The instance draw's loops** (`instance_pass.c`). The geometry's arrays are
  locals, so the transform and vertex loops no longer reload them each vertex;
  a vertex-cache entry is laid out as a `pvr_vertex_t`, so a guard-band
  triangle's vertices go to the store queue as word copies instead of a float
  load, an address add and a store per field; the triangle counters are kept
  in registers. The same values reach the PVR: a Sandover frame before and
  after differs only in the sky's sparkles. Punch-through instances 10.8 to
  8.3 ms, draw 40.6 to 38.0 ms.
- **cspace<-parented-transformq-joint! in C** (`res_native.c`, called by
  `mips2c_dc.cpp`'s `dc_run` for that function in the level library). Each
  animated joint runs it every frame (about 290 a frame): through
  ExecutionContext each VU0 lane op was a 16-byte copy and the call cleared
  the 1.2 KB context. The C version does the translation's operations in its
  order (each one binary32 operation; the library builds with
  `-ffp-contract=off`), div.s as `divs_accurate`, and the parent-scale branch's
  inverse vector as pextlw and pcpyld build it. The first 256 calls also run
  the translation: 256 of 256 bones match byte for byte. Logic 78.8 to 76.3
  ms.

The level suite checks that both were installed, compared at least 64 times
and never differed (2757 to 2762 checks).

Sandover: **114.3 ms a frame (8.7 fps): 76.3 ms of logic and 38.1 ms of
draw**, from 123.2 ms at the start of this round.

Tried and dropped: the model draw's guard-band vertices as word copies with
the tint made once per vertex saved 0.3 ms but needed 4 more bytes of scratch
per vertex (7.5 KB of a KOS heap whose low water is 75 KB).

### Orbiting particles in C (Flycast, 2764 of 2764, 2026-11-27)

The particle block loop (`sparticle.cpp`'s `sp2d_run`) still handed about 500
particles a frame back to the translation. Counted by where it stopped: 420
were orbiters (flag 128: Sandover's fireflies and sparkles), 65 were frees,
and the callback and relaunch cases were a few each.

- **sp-orbiter in C** (`res_native.c`). The C loop now does an orbiter's
  motion itself and calls `dc_native_sp_orbiter`: GOAL's operations in its
  order, `sin` as `trigonometry.gc`'s polynomial on the angle's low 16 bits
  (ftrc, as the SH-4 backend converts), `cos` as sin of 16384 + the angle, and
  this file's quaternion and matrix functions. A GOAL call leaves the
  context's vector registers alone, so the checks after it read the values
  the C loop holds. The first 256 calls also run the GOAL function from the
  same bytes: 256 of 256 particles match byte for byte.
- After a particle's callback or relaunch call the translation returns to the
  C loop for the rest of that particle instead of finishing it emulated.

Logic 76.5 to 68.4 ms. The level suite checks that the orbiter never
differed and, when its scene has orbiters, was compared at least 64 times
(2762 to 2764; the suite's own scene has none, Sandover's run compares 256).

Then three smaller ones, about 4 ms of draw:

- **No `__unordsf2`.** On the SH-4 GCC lowers `isfinite` and a negated float
  comparison such as `!(fabsf(x) <= 4e6f)` to a soft-float library call, and
  `sqrtf`'s errno check after `fsqrt` to another. The model and instance draws
  made them for every vertex and joint matrix (`render_frustum.h`'s
  `dc_float_finite` and `dc_float_within` test the bits instead), and the port
  builds with `-fno-math-errno` (`fsqrt` is correctly rounded, so no value
  changes). The profiler's 32-byte buckets had put half of it under
  `__umoddi3`, the function before it.
- **The sprite draw** resolves the particle system's three arrays once a frame
  rather than three times a slot, and turns each sprite with the SH-4's `fsca`
  instead of libm's `sinf` and `cosf`. A frame before and after differs only in
  the sky's sparkles.

Sandover: **102.5 ms a frame (9.8 fps): 68.1 ms of logic and 34.3 ms of
draw.**

### Collide-cache method 32 in C (Flycast, 2026-11-27)

Collision unpacks each collide fragment it visits with method 32, about 66
times a frame in Sandover: vu0_buffer's vertices, less the fragment's offset
from 2^27, each transformed by the instance's matrix when there is one, go to
the scratchpad as an int and a float vector. `collide_cache.cpp` now does it
in C with the translation's operations in its order (acc = vf18 * vf0.w,
then + vf15 * x, + vf16 * y, + vf17 * z, each one binary32 operation; vf0.w is
a value, so x * 1 is not folded), writing what the translation writes: groups
of 4 vertices with a matrix and 8 without, at least one, and leaving vi1 where
its vlqi leave it. The first 256 calls also run the translation: 256 of 256
match byte for byte, vi1 included. Its 16-byte copies are word accesses (a
16-byte `memcpy` is a library call under `-fno-builtin`). Logic 68.1 to 66.5
ms; Sandover **100.8 ms a frame**. The rest of its 3.4% is the vertices
themselves (about 200 a call).

### The runtime's type and symbol checks on one span (Flycast, 2026-11-27)

Counted over the measured frames only (the level load's method sets
otherwise dominate the counts), the runtime makes about 9,800 checked type and
symbol lookups a frame: `type_fields` 2,600 (from `dc_goal_type_of`,
`dc_goal_is_subtype`, process-heap `validate` and `inspect`), symbol values
850, and so on. Each of `type_fields`'s three reads and `dc_goal_symbol_value`'s
three was a separate bounds-checked `dc_goal_resolve`. Now both test their
largest span (a type's tag through 126 methods; a symbol's header word through
its hash in the info table) once against the arena's allocated part and read
plainly; where that test fails they take the checked reads as before, so
results and errors are unchanged. Logic 66.5 to 63.7 ms; Sandover **97.8 ms a
frame (10.2 fps)**. (The host module check's five failures, cases 42-44 and
54-55, are there before this change too.)

### Lane loops unrolled (Flycast, 2026-11-27)

The C replacements and the model draw wrote VU0's four lanes as small `for`
loops over stack arrays, and at -O2 GCC neither unrolled them nor kept the
lanes in registers: every lane was a load, an operation and a store. The
quaternion functions are now straight-line scalars, and the other lane loops
(the joint transform, the orbiter, the box test, the particle block loop,
collide-cache method 32, and the model draw's skinning and vertex loops)
carry `#pragma GCC unroll`. The operations and their order are unchanged, and
every comparison still matches (quaternions, joint transform, orbiter, box
test, particle loop and method 32: 0 mismatches). Logic 63.7 to 57.5 ms,
draw 34.1 to 31.5 ms: Sandover **88.9 ms a frame (11.2 fps)**.

The same holds for ExecutionContext's accessors in `mips2c_private.h`: once
inlined their lane mask is a constant, but each stayed a 4-trip loop testing
it. The level library (`DC_MIPS2C_LEVEL`) now unrolls them (`M2C_LANES`), so
the tests fold away; the library is 31 KB smaller, and collide-probe-instance-
tie drops from 2.9% to 1.0% of the frame. The full library, built for size for
the Jak ELF, is unchanged. The clipper's attribute loops are unrolled too.
Logic 57.5 to 54.0 ms, draw 31.5 to 30.6 ms: Sandover **84.6 ms a frame
(11.8 fps)**. Unrolling the instance, ocean, sprite and terrain draws' small
loops as well changed nothing measurable (84.5 ms) and was dropped.

The method 27 walker's and method 29's lane loops (`collide_cache.cpp`) take
the same pragma: logic 54.0 to 53.3 ms (their comparisons still match).

### Library calls out of the hot paths (Flycast, 2026-11-27)

KOS builds with `-fno-builtin`, so a 4-byte `memcpy`, an 8-byte `memcmp` or a
`fabsf` is a call into the library. The hottest ones: the sprite draw read
each of its 2,048 slots' words with `memcpy` (now word moves from the arrays,
which are GOAL allocations and checked aligned once a frame); `read32`,
`write32`, `type_fields`, `dc_goal_symbol_value` and the process-heap
`validate` read words with `memcpy` (now `dc_goal_load_word` /
`dc_goal_store_word` in `goal_runtime.h`: one load or store when the address
is word-aligned, a byte copy otherwise); `dc_mips2c_jalr` compared the 8-byte
GOAL stub with `memcmp` on every call from translated code (now two word
compares when aligned); the model and instance draws' plane test called
`fabsf` (now `__builtin_fabsf`). Draw 30.6 to 29.4 ms, logic 53.3 to 52.8 ms:
Sandover **82.2 ms a frame (12.2 fps)**.

### The joint decompressor in C (Flycast, 2026-11-27)

`decomp-fixed` and `decomp-frame` (`engine/anim/joint.gc`) add each
animated actor's compressed joint data into its frame, once or twice a
request: about 2% of a Sandover frame in GOAL, plus the 64-bit shift and
modulus helpers their control words called. `res_native.c` now binds both
symbols to C with GOAL's operations in their order, each one binary32
operation ((* a b c) is (a*b)*c, the quaternion dot is ((a+b)+c)+d,
add-scaled-matrix! is dst + scale*src a float). They take a float among
integer arguments; GOAL passes those as GCC does (MIXED_STACK_ABI.md), so the C
functions have the GOAL prototypes. The first 256 calls of each also run the
GOAL function on the same frame: 256 of 256 match byte for byte for both.
`rebind`'s stub table grows from 4 to 8. Logic 52.7 to 49.5 ms: Sandover
**78.9 ms a frame (12.7 fps)**. The level suite checks the install, the
comparisons and that they never differed (2766 to 2770).

`sp-get-particle` is C too (`res_native.c`): the same scan of the group's
64-bit allocation words, the lowest set bit of the first nonzero one, the
group's count, and the slot marked valid; in GOAL each bit test was a call to
the 64-bit shift helper. Its first 256 calls predict the slot and run GOAL's
instead: 256 of 256 agree (about 40 calls a frame). And `dc_mips2c_jalr`'s
typed-callee test keeps each callee symbol's value cell once resolved (a cell
does not move) instead of resolving it on every call. Logic 49.5 to 48.8 ms:
Sandover **78.2 ms a frame**. Suite: 2771 checks.

`sp-init-fields!` stays in GOAL: it draws from `rand-vu`, which mixes in
`pc-rand`, so a C version could not be compared call for call without saving
and restoring both generators.

`vector-vector-distance` and `vector-length` are C as well (about 255 and 200
calls a frame), with the backend's lane order: ((1*x2 + 1*y2) + 1*z2), its
square root, times (0+1). A float-returning GOAL function leaves its result
in FR0 and its bits in R0:R1 (sign extended) for mips2c's jalr, so
`rebind_float`'s stub calls the C function and then copies FR0 the same way.
The first 256 calls of each also run GOAL's: 256 of 256 bit-identical. And
the Jak player's heartbeat (`jak_beat`, a diagnostic on every process step)
keeps each process's type and name strings, looked up once per process, type
and name string, and writes them into the heartbeat only when the process
changes: the lookups and byte copies were about 1% of the frame. Logic 48.8 to
47.8 ms: Sandover **77.1 ms a frame (13.0 fps)**. Suite: 2772 checks.

Fix: the C `sp-orbiter`'s sin converted the angle with C's float-to-int
(`ftrc`, which saturates a large positive angle to 0x7fffffff); GOAL's
`dc-sh4-float-to-int` gives 0x80000000 for any angle not below 2^31 (and for a
NaN). It now converts as GOAL does. The comparisons never met such an angle.

### The backend zeroes each stack slot once (2026-11-28)

`lower_sh4_ir.py` zeroes every vector virtual register (and the reviewed
zero locals) in the prologue; with stack slot reuse several of them share a
slot, and each got its own zero stores (`vector-cross!` zeroed each quad slot
three times before reading any). Each slot is now zeroed once. The stack
holds the same zeros. GOAL code: 3,631,642 to 3,598,362 bytes (33 KB of the
arena back); Sandover logic 48.1 to 47.9 ms with GAME.CGO rebuilt (its level
code was staged before this change). All suites pass; the port's Python tests
fail only the five they failed before (test_arena_game, test_jak_art,
test_arena_jak_player's boot tail, test_engine_entry_rules' reviewed
reasons, test_skin_models' long names). The rest of that function's 268
instructions are the backend's design: every virtual register lives in a
stack slot, and each VU0 lane op is a load, an operation and a store.

### Process-heap type checks remembered; a direct path for C slots (2026-11-28)

The process-heap `validate` (each heap open and allocation, about 260 a
frame, `inspect` included) checked the process's type against `process` with
`dc_goal_type_of` and a parent-chain `dc_goal_is_subtype` every time: without
those checks Sandover's logic is 1.4 ms shorter. A tag that has passed them
against this `process` type is now remembered (16 entries) and passes again
while no type is defined: `dc_goal_define_type` and `dc_goal_new_type` count
`dc_goal_type_generation`, which every entry carries. A tag not remembered
takes the checks as before, so a refusal is refused the same way. And a
translated file's C version of a function can be a slot's `direct` path in
`dc_run`, run from the arguments without the 1.2 KB context cleared for it
(`__pc-upload-collide-frag`, 66 calls a frame); the current-process check
`dc_run` makes still runs first. Logic 47.9 to 46.5 ms: Sandover **75.8 ms
a frame (13.2 fps)**.

The thread-stack `inspect` (about 110 a frame) remembers its two type checks
(the thread type and the installed cpu-thread type) the same way; its schema
and the thread's own type are still checked every call, as the host
thread-stack check's corrupted-schema case requires (4,216 of 4,216 pass).
Logic 46.5 to 46.2 ms: Sandover **75.5 ms a frame**.

`vector-cross!` is C as well (about 255 calls a frame, from its IR: each lane
a product less a product, w = a.x b.x - b.x a.x; 256 of 256 compared calls
match). Logic 46.2 to 46.1 ms. `rebind` refuses `vector-float*!`,
`string=` and `name=`: their symbols' values are not code entries registered
under those names (the kernel's functions are not), so they stay in GOAL.
Suite: 2773 checks.

Also measured and left: the store queue taking 64-bit `fmov` stores (six
writes a vertex instead of eight) changes nothing in Flycast, whose cost is
per 32-byte vertex.

Tried and dropped: `sin` and `cos` in C (exact, about 350 and 330 calls a
frame, but no time saved: the GOAL polynomial is short); re-stripping the
geometry offline (a greedy strip order gets Sandover's models only from 3 to
2.1 vertices a triangle, and every level's data would be staged again).

Tried and dropped: a `__mem-move` that claims destination lines with
`movca.l` and prefetches the source (logic 53.3 to 54.1 ms: Flycast does not
model the SH-4's cache, so those instructions only cost); skinning with `ftrv`
(Sandover's characters change joint on about half of their weighted vertices
in triangle order, so XMTRX would be reloaded nearly as often as it is used).

Tried and dropped: sending guard-band triangles as strips when the next
triangle holds the last two vertices (culling is off in every header, so the
pixels are the same). As exported, 16% of model triangles and 31% of instance
triangles continue a strip, and the draw did not get faster (34.1 against
34.4 ms). Without the guard-band vertex writes at all the draw is 28.1 ms, so
submission is about 6 ms; re-stripping the geometry offline is what could
recover part of that.

### Fixed names looked up by literal (2026-11-28)

The bridge looks up a few fixed names by string literal hundreds of times a
frame (`*kernel-context*` at eight sites, `cpu-thread`, the process states
`running`, `waiting-to-run`, `suspended`, `dead`). `dc_goal_find`'s cache
compares the caller's text with the slot's name on every hit, because its key
may be a reused buffer. `dc_goal_find_literal` / `dc_goal_intern_literal`
remember a literal's slot by the literal's address and check only that the
slot's name string object is the one it had (a rebound or rolled-back slot
takes the full lookup). Logic 46.0 to 45.4 ms: Sandover **74.7 ms a frame**.
`dc_run` also loads the scratchpad symbol directly instead of with `memcpy`.

### Post-increment and pre-decrement slot accesses (2026-11-28)

`lower_sh4_ir.py` moved a vector's four lanes, and a far slot's words, with an
`ADD #4,R8` between each load or store. Loads now use `FMOV.S @R8+` /
`MOV.L @R8+` and stores `FMOV.S`/`MOV.L` to `@-R8` from the slot's end (the
emitter's operand table already knows both forms as read-write). GOAL code:
3,598,362 to 3,528,406 bytes (70 KB more arena); Sandover's time is the same
within noise (logic 45.3 ms). All suites pass; the port's Python tests fail
only the five they failed before.

### Where the night left Sandover (2026-11-28)

**74.7 ms a frame (13.4 fps): 45.4 ms of logic and 29.4 ms of draw**, from
114.3 ms on 2026-11-27 (Spider Cave's continue point: 82.5 ms before the
literal lookups). Every C
replacement's comparison counter is 0 in both levels: joint transform, box
test, quaternions, orbiter, particle loop, method 27, 29 and 32, the joint
decompressor, sp-get-particle, vector distance, length and cross.

Every level's start continue point, frames 400-560 (2026-11-28, with 320
spawned fibers, below; all with every C replacement's comparison counter at
0 and no import refused; Snow draws to frame 541 in the window):

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 24.0 | 15.0 | 39.0 |
| jungle-start | 66.4 | 53.7 | 120.3 |
| misty-start | 40.8 | 42.9 | 83.7 |
| firecanyon-start | 18.0 | 22.5 | 40.5 |
| village2-start | 41.1 | 41.1 | 82.3 |
| sunken-start | 60.9 | 49.6 | 110.5 |
| swamp-start | 32.3 | 22.9 | 55.3 |
| rolling-start | 22.6 | 18.5 | 41.1 |
| ogre-start | 27.1 | 26.1 | 53.2 |
| village3-start | 50.0 | 41.7 | 91.9 |
| snow-start | 46.7 | 40.4 | 87.9 |
| robocave-start | 77.2 | 45.4 | 122.7 |
| lavatube-start | 24.4 | 24.4 | 48.8 |
| citadel-start | 61.2 | 30.2 | 91.5 |
| finalboss-start | 19.1 | 19.9 | 39.0 |

Robot Cave's camera probes the collide cache's node tree each frame; the
translated `collide-probe-node` (a MIPS2C function, 11.5% of the camera's
time) now runs as C through `dc_run`'s direct path, with the same float
operations in the same order and the same memory writes. Its first 256 calls
also run the translation from the same memory and compare the output list and
the probe stack (`dc_probe_node_native`; 0 mismatches, and a level-suite
check). Robot Cave 116.1 -> 115.3 ms; Sandover 74.3 -> 74.1 ms.

The bridge's fiber registry (200 slots) was searched end to end on every
thread resume and trans/post hook: the searches now stop at the highest slot
ever filled and scan down to the first match, which is the match the forward
search kept (the registry refuses a second fiber for a thread). The timing
table's row for a process name is remembered by name. Robot Cave 115.3 ->
114.3 ms; Sandover 74.1 -> 73.6 ms.

art-group's `lookup-art` (method 10) runs in C (res_native.c): the scan of a
group's elements by type and by `name=` or, past the group's name, by
`string-charp=`, with the GOAL method's reads in its order. About 3 calls a
frame in Sandover (ambient actors and spooled animations), each a scan of a
group with string compares: with `name=`, `string=` and `string-charp=` about
5% of the frame's samples. The first 256 calls also run the GOAL method and
compare (`dc_art_native`; 0 mismatches, and level-suite checks). Sandover
73.6 -> 72.9 ms.

`vector-matrix*!` (about 190 calls a frame) and `mem-copy!` run in C too
(res_native.c): the matrix product as the vector unit's multiply-accumulate,
each step one binary32 operation with fused multiply-add turned off, and the
ascending byte copy as a memmove where it cannot read a byte it wrote. Their
first 256 calls also run GOAL's and compare (0 mismatches). Sandover 72.9 ->
72.6 ms.

`lower_sh4_ir.py` zero-fills only the vf slots some path can read before
writing them (definite assignment run with the others unassigned; a write
that keeps lanes already lists its destination as a read). It zeroed every
vf slot on entry, 4 stores each, though most functions load or compute their
vectors first. `vector.dcsh` 34,316 -> 33,304 bytes; Sandover logic 43.7 ->
43.4 ms (72.4 ms a frame).

The backend also remembers which slot R4..R7 (words) and FR0..FR3 (float
lanes) hold after a 128-bit load or store, and a following vector op or
128-bit move that reads that slot uses them without loading it again; any
other op, a branch target, or a store to the slot forgets it. GOAL code
5,838,285 -> 5,822,193 bytes; Sandover's time is the same (72.4 ms): most
vector sequences go through swizzles and blends, whose permuted stores leave
neither register set holding the result.

### Actors that never ran: the spawned-fiber table (2026-11-28)

A process spawned by GOAL gets its native fiber when its thread is first
resumed (`import_spawned`, goal_bridge.c), from a table of 192. In Robot Cave
every slot held a live process and 24,461 imports in a run were refused, so
about 44 actors a frame never ran; Jungle refused 13,599, Sunken 24,400 and
Citadel 9,013 (Sandover none). A sweep for dead processes' fibers freed one,
so the table was simply too small. It is now 320 in the level ELF (the registry
330; 43 KB of bss; the arena ELFs keep 192, as GAME.CGO's last objects need
that memory there), and `dc_goal_spawned_full` counts refusals: none in any of the 15
levels. Those levels' logic now includes the actors: Robot Cave 67.4 -> 77.2
ms, Jungle 61.0 -> 66.4 ms, Sunken 59.7 -> 60.9, Citadel 56.9 -> 61.2, and
Snow 57.4 -> 87.9 ms a frame. The KOS heap's low water falls from 83.6 KB to
74.7 KB in Robot Cave (61.6 KB in Citadel).

Next by size, and what each would take:

- The draw (about 29 ms) is mostly the PowerVR's per-vertex cost in Flycast:
  with no guard-band vertices sent at all it is 6 ms shorter, while fewer
  stores per vertex change nothing. Fewer vertices is the lever: strips need
  the geometry re-ordered when the levels are staged (a greedy order reaches
  2.1 vertices a triangle on Sandover's models, from 3).
  Measured the same night, and not yet explained: skipping the model draw's
  guard-band emission loop takes 3 ms off the draw, but keeping the loop and
  skipping only the hand-off (`pref`) takes 0.5 ms; a 4 KB cache of prepared
  model vertices (word copies, the tint and UV made once a vertex) and 64-bit
  stores into the store queue both change nothing; instances writing their
  vertices to RAM instead of the store queue change nothing either. The
  model draw is about 14 ms of the 29 (the `mdrw` stage).
- GOAL code (about 16% of the frame) is spread over hundreds of functions;
  the backend keeps every virtual register in a stack slot, so a cross product
  is 268 instructions. A register allocator in `lower_sh4_ir.py` would speed
  all of it, and would be checked by rebuilding every GOAL object.
- The particle system: done the next day (below), in place.
- The bridge's per-process work (`thread_resume`, `reset_and_call`,
  `current_process`, the process-span table's `state` check with its owner
  hook, the diagnostic heartbeat): a few percent, in pieces of 0.1-0.3 ms
  each. Running translated functions without clearing their context hangs the
  game (they read registers they did not write), so `dc_run`'s clear stays.

### Particles in place, and the original's particle falloff (2026-11-28)

**Sandover 72.4 -> 58.7 ms a frame (31.3 ms logic, 27.3 ms draw).**

`sp-process-block` copied each block of up to 16 particles (144-byte CPU
records and 48-byte vectors) to the scratchpad, ran the 2d or 3d loop there and
copied back; the adgif records it also copied were never read. Its
replacement (res_native.c, `dc-native-sp-process-block`) calls the same loop
on the particle arrays directly, with the same `paused?` argument. The only
code that could see the difference is a particle callback that reads another
particle of its own block mid-block, which none of Jak 1's callbacks do.
Frame 500 is pixel-identical. 72.4 -> 69.8 ms.

The PC port's `*pc-settings*` has a `ps2-parts?` field: with it #f (the PC
default) particle launchers spawn at full density at any distance and their
visibility spheres are 8 times larger. The Dreamcast build sets it to #t at
the start of each frame, if it is still #f, which is the PS2 game's falloff
(`dc_res_native_ps2_particles`, level_draw.c; the field is at offset 276 by
the compiled inspect method). Distant launchers emit less, as on the PS2.
Frames 420 and 460 differ only in where the sky's star particles are; frame
540 is identical. 69.8 -> 58.7 ms. `dc_ps2_particles=0` restores the PC default.

Every level's start continue point, frames 400-560 (every C replacement's
comparison counter 0, no spawned fiber refused; Snow draws to frame 543):

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 22.2 | 14.9 | 37.1 |
| jungle-start | 64.7 | 53.6 | 118.3 |
| misty-start | 39.5 | 42.9 | 82.4 |
| firecanyon-start | 17.2 | 22.5 | 39.7 |
| village2-start | 41.1 | 41.1 | 82.3 |
| sunken-start | 58.9 | 49.2 | 108.1 |
| swamp-start | 31.9 | 22.9 | 54.9 |
| rolling-start | 22.6 | 18.5 | 41.1 |
| ogre-start | 26.3 | 26.1 | 52.5 |
| village3-start | 41.8 | 40.6 | 82.4 |
| snow-start | 37.7 | 27.3 | 64.6 |
| robocave-start | 76.7 | 45.4 | 122.0 |
| lavatube-start | 23.5 | 24.3 | 47.8 |
| citadel-start | 60.1 | 30.0 | 90.1 |
| finalboss-start | 18.7 | 19.9 | 38.6 |

### Bridge checks remembered, terrain through the guard band (2026-11-28)

**Sandover 58.7 -> 55.4 ms a frame (29.4 ms logic, 25.9 ms draw).**

Five changes, none of which changes what the game computes:

- `chain_ok` (pp_scope.c) and the process-heap `validate` (goal_process_heap.c)
  remember their last passing result. A hit needs the same kernel-context cell,
  the same tag and PID words for every process in the chain (or the same
  process, byte count, type cell and tag for the heap check), and the same code
  cache generation; length, base, cur and top are still checked every call.
- Terrain faces (`dc_render_base_draw_fast`, render_base.c) with all three
  corners inside the guard band and in front of the near plane go straight to
  the store queues, as instances and models already do. Faces wholly outside
  one plane are culled; only the rest go through the clipper (about 560 sent
  whole, 167 culled, 2 clipped a frame in Sandover).
- The thread-stack `inspect` reads the thread and process fields from one
  copy of each instead of seven separate lookups.
- In the level build only, `jak_beat` records the ring entry and returns,
  skipping the name lookups and status words that only the arena Jak checks read.
- `find_model` (level_models.c) remembers each actor's model by geometry,
  name pointer and the name's first word, verified with one `strncmp`, and
  forgets everything when the model count changes.

Frames 420, 460 and 540 match the previous commit except for the sky's star
particles and scattered single edge pixels.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 21.2 | 14.1 | 35.4 |
| jungle-start | 61.9 | 49.2 | 111.4 |
| misty-start | 36.8 | 40.7 | 77.5 |
| firecanyon-start | 16.5 | 22.5 | 39.0 |
| village2-start | 38.6 | 38.3 | 76.9 |
| sunken-start | 55.2 | 39.5 | 94.7 |
| swamp-start | 30.2 | 22.5 | 52.6 |
| rolling-start | 21.2 | 17.3 | 38.6 |
| ogre-start | 21.9 | 22.9 | 44.8 |
| village3-start | 38.9 | 33.1 | 72.1 |
| snow-start | 33.5 | 30.3 | 60.6 |
| robocave-start | 72.4 | 43.8 | 116.2 |
| lavatube-start | 22.3 | 22.9 | 45.3 |
| citadel-start | 55.5 | 28.3 | 84.0 |
| finalboss-start | 18.1 | 19.8 | 37.9 |

### Character models as strips (2026-11-29)

**Sandover 55.4 -> 54.3 ms a frame (29.4 ms logic, 24.9 ms draw).**

`make_skin_models.py` now lays each batch's triangles out in strips (a greedy
walk over shared edges): a triangle that continues a strip starts with the last
two indices of the triangle before. The triangles are the same, and every model
is drawn with culling off, so the rotation does not matter; an older runtime
draws the new bundle as before. `--restrip` rewrites a staged bundle in place
(all 20 under build/level-disc: 1.53-1.68 vertices a triangle instead of 3).
`dc_level_models_draw` sends a run of such triangles that lies inside the guard
band as one PVR strip; any other triangle takes the old path. Frames 420, 460
and 540 are identical to the previous commit.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 21.2 | 12.9 | 34.1 |
| jungle-start | 61.9 | 46.3 | 108.5 |
| misty-start | 36.9 | 37.1 | 73.9 |
| firecanyon-start | 16.6 | 21.4 | 38.0 |
| village2-start | 38.6 | 37.1 | 75.7 |
| sunken-start | 54.8 | 37.4 | 92.2 |
| swamp-start | 30.0 | 21.5 | 51.5 |
| rolling-start | 21.3 | 16.3 | 37.6 |
| ogre-start | 21.9 | 21.8 | 43.7 |
| village3-start | 39.0 | 31.8 | 70.8 |
| snow-start | 35.8 | 23.0 | 58.8 |
| robocave-start | 71.5 | 42.3 | 113.8 |
| lavatube-start | 22.3 | 21.8 | 44.1 |
| citadel-start | 55.5 | 27.0 | 82.6 |
| finalboss-start | 18.1 | 18.3 | 36.4 |

### collide-probe-instance-tie in C (2026-11-29)

**Sandover 54.3 -> 53.7 ms a frame (28.7 ms logic, 24.9 ms draw); camera-slave 3.8 -> 3.1 ms.**

The camera's and Jak's collision probe of the scenery instances
(`collide-probe-instance-tie`, collide_probe.cpp) runs as C through dc_run's
direct path, as `collide-probe-node` already did: the same walk of the probe
tree on `*collide-probe-stack*`, the same box test, and for each instance its
matrix through `*collide-work*`'s and its collide mesh's spheres against the
work's box, every sum one binary32 multiply or multiply-add in the
translation's order. Its first 256 calls also run the translation and compare
the list and the stack (`dc_probe_tie_native`: 256 checked, 0 mismatches in
every level). The check borrows collide-probe-node's copies: a first version
with its own 13 KB of buffers left the KOS heap too little room and Sandover's
models stalled loading.

Tried and dropped: skinning through XMTRX (one `ftrv` a joint, the matrix
reloaded when the joint changes) was 0.5 ms slower than the `fipr` rows; and
scenery strips (winding kept for single-sided materials) took Sandover's
instances from 7.8 to 8.3 ms.

`level_trip.py --gdi-folder` runs from another boot GDI folder, so the level
check can run from copies while the next change builds.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 19.3 | 12.8 | 32.1 |
| jungle-start | 61.2 | 46.3 | 107.9 |
| misty-start | 36.1 | 37.1 | 73.2 |
| firecanyon-start | 16.3 | 21.4 | 37.7 |
| village2-start | 37.5 | 37.1 | 74.6 |
| sunken-start | 55.0 | 37.4 | 92.4 |
| swamp-start | 29.3 | 21.4 | 50.7 |
| rolling-start | 20.7 | 16.3 | 37.0 |
| ogre-start | 21.9 | 21.8 | 43.7 |
| village3-start | 38.6 | 31.8 | 70.4 |
| snow-start | 37.0 | 29.0 | 65.5 |
| robocave-start | 71.3 | 42.3 | 113.5 |
| lavatube-start | 22.1 | 21.8 | 44.0 |
| citadel-start | 54.3 | 27.0 | 81.4 |
| finalboss-start | 17.7 | 18.4 | 36.2 |

### The original's actor LOD distances (2026-11-29)

**Sandover 53.7 -> 52.6 ms; Jungle 107.9 -> 97.0, Misty 73.2 -> 64.5, Snow
65.5 -> 45.7, Robot Cave 113.5 -> 102.1, Beach 32.1 -> 30.7 ms.**

The PC port's `*pc-settings*` `ps2-lod-dist?` (#f by default) makes
`dma-add-process-drawable` (drawable.gc) draw every actor at its first LOD at
any distance, its bones made each frame. The level ELF sets it to #t each frame
it still reads #f, beside ps2-parts? (res_native.c; offset 296, five symbols
after ps2-parts?, and only where the two floats after it hold reset-ps2's 1.0):
the original's choice, a lower LOD by distance and an actor past its last LOD's
distance not drawn, its `draw-bones` skipped. The model pass now draws only the
actors the original drew this frame (draw-status `was-drawn`, bit 3; Sandover
skips about 36 of 39 drawables a frame, keeping Jak, Daxter and the sage), and
a lower LOD the bundle lacks is drawn with the model's first LOD. The KOS heap's
low water rises from about 66 KB to 111 KB in most levels (fewer models loaded).
Frames 420, 460 and 540 differ from the previous commit only in the sky's star
particles and a few pixels at Daxter. `dc_ps2_lod = 0` and
`dc_level_models_was_drawn = 0` restore the PC behaviour.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.9 | 12.8 | 30.7 |
| jungle-start | 51.6 | 45.4 | 97.0 |
| misty-start | 31.7 | 32.9 | 64.5 |
| firecanyon-start | 16.3 | 21.4 | 37.7 |
| village2-start | 34.1 | 36.8 | 71.0 |
| sunken-start | 54.7 | 36.4 | 91.1 |
| swamp-start | 25.0 | 21.4 | 46.4 |
| rolling-start | 18.6 | 16.1 | 34.7 |
| ogre-start | 21.9 | 21.8 | 43.7 |
| village3-start | 37.9 | 31.2 | 69.2 |
| snow-start | 29.8 | 15.9 | 45.7 |
| robocave-start | 60.2 | 41.9 | 102.1 |
| lavatube-start | 22.1 | 21.8 | 44.0 |
| citadel-start | 52.9 | 25.1 | 78.1 |
| finalboss-start | 17.8 | 18.3 | 36.0 |

### Collision cache fills without dc_run contexts (2026-11-29)

**Sandover 52.6 -> 52.0 ms; Robot Cave 102.1 -> 99.9, Jungle 97.0 -> 95.9,
Village 2 71.0 -> 70.0 ms.**

Every collision fragment the cache unpacks costs four mips2c calls
(`pc-upload-collide-frag`, collide-cache methods 32, 27 or 26, and 29 from
method 27 through its type), about 66 a Sandover frame and many more where
the camera collides (Robot Cave's `camera-slave` is 9 ms a frame, 70% of it
here). Methods 32, 26, 27 and 29 already ran their work in C once their first
calls had matched the translation, but each call still went through dc_run,
which clears a 1.2 KB ExecutionContext, and method 27 reached method 29 through
`dc_mips2c_jalr` and a second dc_run. Each now has a direct entry
(`dc_mips2c_direct`) used after those checks: the same C path from the
arguments. Method 27's runs method 29's transform itself only when the type's
slot holds this library's method 29 stub; a full cache, another method or
method 32 with a nonzero a3 takes the execute. dc_run fell from 2.6% to 1.8%
of a Robot Cave frame. Every level's checks: 0 mismatches. Snow's run is the
noisy one (its timed frames end anywhere from 510 to 560; past runs 45.7 to
87.9 ms).

Tried and dropped: outcodes per scratchpad vertex in `m27_walk` (no gain; its
time is the 64-byte triangle copy), and a cache of method 32's output (98% of
calls repeat a fragment, but 4 to 64 calls apart: about 100 KB, more than the
KOS heap has).

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.5 | 12.8 | 30.3 |
| jungle-start | 50.5 | 45.3 | 95.9 |
| misty-start | 31.3 | 32.9 | 64.2 |
| firecanyon-start | 15.6 | 21.5 | 37.1 |
| village2-start | 33.1 | 36.8 | 70.0 |
| sunken-start | 55.1 | 36.7 | 91.8 |
| swamp-start | 24.3 | 21.4 | 45.7 |
| rolling-start | 18.2 | 16.1 | 34.3 |
| ogre-start | 21.5 | 21.8 | 43.3 |
| village3-start | 37.3 | 31.2 | 68.5 |
| snow-start | 36.3 | 22.2 | 59.2 |
| robocave-start | 58.0 | 41.9 | 99.9 |
| lavatube-start | 21.1 | 21.8 | 42.9 |
| citadel-start | 52.0 | 25.2 | 77.2 |
| finalboss-start | 17.3 | 18.3 | 35.7 |

### Model joints from inner products (2026-11-29)

**Sandover 52.0 -> 51.2 ms (draw 24.5 -> 23.7); draw about 0.7 ms lower in
every level.**

`joints()` (level_models.c) built each joint's view rows as S = bind-pose x
bone transform and then V = B S, 84 scalar multiply-adds a joint, about 5
skins a Sandover frame of up to 255 joints each. B (bind bt) = bind (bt B'): T
= bt B' is twelve `fipr`s of a bone row with a view row, and each V entry one
`fipr` of a bind-pose row with a column of T; the camera's offset is folded in
once. 24 inner products, and `dc_level_models_draw` fell from 9.8% to 7.9% of
the frame. The sums run in another order (last-bit differences); frames 420,
460 and 540 differ from the earlier captures only in the star particles and
edge pixels the scenery shows too.

Tried and dropped: `skin()` with its sums in registers and a rigid-vertex path
(slower: GCC still loads each coefficient through an address add, and the
unsigned third weight converted through binary64), walking the kept models
backward in alternate lists (no change), a memo of res-lump lookups for the
camera master (78% of its lookups are at changing times on timed tags).

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.5 | 12.1 | 29.6 |
| jungle-start | 50.7 | 44.3 | 94.9 |
| misty-start | 31.2 | 32.0 | 63.3 |
| firecanyon-start | 15.7 | 20.8 | 36.4 |
| village2-start | 33.1 | 36.1 | 69.2 |
| sunken-start | 53.6 | 35.3 | 88.9 |
| swamp-start | 24.2 | 20.7 | 45.0 |
| rolling-start | 18.2 | 15.4 | 33.6 |
| ogre-start | 21.6 | 21.1 | 42.7 |
| village3-start | 37.4 | 30.5 | 67.9 |
| snow-start | 35.5 | 26.6 | 61.3 |
| robocave-start | 58.1 | 41.2 | 99.3 |
| lavatube-start | 21.1 | 21.1 | 42.3 |
| citadel-start | 52.0 | 24.4 | 76.4 |
| finalboss-start | 13.8 | 17.2 | 31.0 |

### Terrain and scenery copies without library calls (2026-11-29)

**Sandover 51.2 -> 48.3 ms (draw 23.7 -> 22.5); Robot Cave 99.3 -> 94.0,
Sunken 88.9 -> 85.1, Rolling Hills 33.6 -> 31.6, Snow 44.6 ms.**

The level ELF builds with `-fno-builtin`, so a `memcpy` GCC would inline
becomes a library call. The profile's "leaf from" rows are time inside
`memcpy`/`memmove` charged to their caller, and the terrain pass had 1.7% of
the frame there: `dc_render_base_draw_fast` copied each vertex's x, y and z
into the store queue with three 4-byte `memcpy` calls (`__builtin_memcpy`
still called it, the destination being the queue), and
`dc_render_draw_window_prepare` copied every window vertex's position with
one each frame. They are now word stores through a union and word loads (the
window's 24-byte records are malloc'd, so word aligned; the fast path checks
the base and otherwise takes `dc_render_base_draw`). The terrain's u, v and
colour words are read as words instead of through `read32`'s four byte loads,
a call each. In the instance pass, the clipper path's whole-triangle copy is
three struct assignments, and for DCI3 geometries that fit the vertex cache
the `ftrv` transform and the cache entry are one loop, the view position
staying in registers (the same operations). Frames 420, 460 and 540 differ
from the earlier captures only in the star particles and edge pixels.

Tried and dropped: a memo of the bridge's fiber registry searches
(`thread_resume`, `reset_and_call`; 0.4 ms) failed the Jak disc suite: a
reused thread address can be registered twice and the newest wins, and fibers
are initialised in place without the registry seeing it.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.5 | 12.1 | 29.7 |
| jungle-start | 50.5 | 42.7 | 93.3 |
| misty-start | 31.2 | 31.6 | 62.9 |
| firecanyon-start | 15.6 | 20.7 | 36.4 |
| village2-start | 33.1 | 34.8 | 67.9 |
| sunken-start | 53.6 | 31.4 | 85.1 |
| swamp-start | 24.2 | 20.6 | 44.9 |
| rolling-start | 16.4 | 15.2 | 31.6 |
| ogre-start | 21.5 | 19.1 | 40.7 |
| village3-start | 37.3 | 29.1 | 66.4 |
| snow-start | 29.6 | 14.9 | 44.6 |
| robocave-start | 58.0 | 36.0 | 94.0 |
| lavatube-start | 21.1 | 20.1 | 41.3 |
| citadel-start | 52.1 | 24.3 | 76.3 |
| finalboss-start | 13.8 | 17.2 | 31.0 |

### Collision cache copies inline (2026-11-29)

**Sandover 48.3 -> 48.1 ms.**

The same `-fno-builtin` library calls in the collision cache: method 32's
fragment and instance reads (`m32_f`, `m32_w`, `m32_h`) were `__builtin_memcpy`s
of unknown alignment, which the SH-4 cannot do as one load, so GCC called
`memcpy` for each; they now say the MIPS loads' alignment. The direct entries
of methods 26, 27, 29 and 32 use builtins for their small copies too.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.4 | 12.1 | 29.6 |
| jungle-start | 50.3 | 42.9 | 93.1 |
| misty-start | 31.2 | 31.7 | 62.9 |
| firecanyon-start | 15.6 | 20.7 | 36.3 |
| village2-start | 33.0 | 34.8 | 67.7 |
| sunken-start | 53.6 | 31.4 | 85.0 |
| swamp-start | 24.1 | 20.6 | 44.8 |
| rolling-start | 16.4 | 15.2 | 31.5 |
| ogre-start | 21.4 | 19.1 | 40.6 |
| village3-start | 37.4 | 29.2 | 66.6 |
| snow-start | 36.0 | 26.4 | 60.4 |
| robocave-start | 57.8 | 36.0 | 93.8 |
| lavatube-start | 21.1 | 20.1 | 41.2 |
| citadel-start | 51.8 | 24.3 | 76.1 |
| finalboss-start | 13.7 | 17.2 | 30.9 |

### Draw-node box walk in C, model plane tests (2026-11-30)

**Sandover 48.1 -> 47.8 ms; Jungle 93.1 -> 92.0, Robot Cave 93.8 -> 93.5 ms.**

- `(method collide-with-box draw-node)` (draw-node.gc) runs in C
  (res_native.c, installed beside the box test): every node of a run whose
  bounding sphere passes `collide-cache-using-box-test` (already C) has its
  child walked here when the child is a draw-node, or the child type's own
  method 11 called as GOAL calls it (collide fragments and instance ties,
  which fill the collide-list). The first 256 top-level calls also run the
  GOAL method on the same list, the type's slot holding it for the call, and
  compare the item count and words (`dc_node_native`: 0 mismatches in every
  level). The GOAL walk was 0.6% of a Sandover frame, now 0.2%.
- `outside_planes` (level_models.c) writes its four plane tests out instead
  of a loop with a switch, and `mat`'s finite check is one pass of masks over
  the sixteen words: the model pass's share of samples fell about 1%.

The Jungle row is a rerun of that level alone (its first run could not
recreate the output folder).

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.4 | 12.1 | 29.4 |
| jungle-start | 49.9 | 42.0 | 92.0 |
| misty-start | 30.8 | 31.7 | 62.5 |
| firecanyon-start | 15.5 | 20.6 | 36.2 |
| village2-start | 32.8 | 34.7 | 67.5 |
| sunken-start | 53.4 | 31.3 | 84.7 |
| swamp-start | 23.9 | 20.6 | 44.5 |
| rolling-start | 16.3 | 15.1 | 31.3 |
| ogre-start | 21.3 | 19.1 | 40.3 |
| village3-start | 37.1 | 29.2 | 66.3 |
| snow-start | 33.8 | 20.7 | 54.6 |
| robocave-start | 57.5 | 36.0 | 93.5 |
| lavatube-start | 21.0 | 20.1 | 41.1 |
| citadel-start | 51.5 | 24.2 | 75.7 |
| finalboss-start | 13.6 | 17.2 | 30.8 |

### Scenery bounds test inline (2026-11-30)

**Sandover 47.8 -> 47.5 ms; Jungle 92.0 -> 91.5, Village 2 67.5 -> 66.6 ms.**

The instance pass called `dc_instance_to_view` (another file) for every
geometry's bounding sphere in every list, and `clearly_outside` for every
vertex outside the guard band, as calls: 0.66% and 0.57% of a Sandover frame.
The view transform is written inline (the same arithmetic) and
`clearly_outside` is always inlined.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.3 | 12.1 | 29.4 |
| jungle-start | 50.0 | 41.4 | 91.5 |
| misty-start | 30.9 | 31.3 | 62.2 |
| firecanyon-start | 15.8 | 20.0 | 35.7 |
| village2-start | 32.8 | 33.7 | 66.6 |
| sunken-start | 53.5 | 31.0 | 84.5 |
| swamp-start | 24.0 | 20.3 | 44.3 |
| rolling-start | 16.3 | 14.9 | 31.2 |
| ogre-start | 21.3 | 18.6 | 39.9 |
| village3-start | 37.2 | 28.9 | 66.1 |
| snow-start | 34.4 | 23.3 | 60.6 |
| robocave-start | 57.6 | 35.4 | 92.9 |
| lavatube-start | 21.1 | 19.6 | 40.7 |
| citadel-start | 51.6 | 23.6 | 75.2 |
| finalboss-start | 13.6 | 17.0 | 30.6 |

### Model vertices inline (2026-11-30)

**Sandover 47.5 -> 46.5 ms (draw 22.0 -> 21.1); Jungle 91.5 -> 88.8, Misty
62.2 -> 59.7, Firecanyon 35.7 -> 33.8, Beach 29.4 -> 28.1 ms.**

`dc_level_models_draw` called `project` for each vertex a triangle first
needs, and `project` called `skin`: two calls a vertex, each saving and
reloading registers around the loop's state. Both are now always inlined, as
is the frame walk's `rd`. The walk also remembers whether a node's type
descends from process-drawable (keyed by the type and
`dc_goal_type_generation`, so any new type asks again; the node's tag is
still read and checked each frame).

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.3 | 10.8 | 28.1 |
| jungle-start | 50.0 | 38.8 | 88.8 |
| misty-start | 30.9 | 28.8 | 59.7 |
| firecanyon-start | 15.5 | 18.3 | 33.8 |
| village2-start | 32.8 | 32.3 | 65.1 |
| sunken-start | 53.2 | 30.2 | 83.5 |
| swamp-start | 24.0 | 18.8 | 42.8 |
| rolling-start | 16.2 | 13.7 | 29.9 |
| ogre-start | 21.2 | 17.5 | 38.8 |
| village3-start | 37.2 | 27.6 | 64.8 |
| snow-start | 34.8 | 18.4 | 54.0 |
| robocave-start | 57.6 | 33.7 | 91.3 |
| lavatube-start | 21.0 | 18.4 | 39.4 |
| citadel-start | 51.6 | 21.6 | 73.2 |
| finalboss-start | 13.6 | 14.9 | 28.5 |

### Camera rows remembered, terrain plane test inline (2026-11-30)

**Sandover 46.5 -> 46.4 ms.**

`dc_instance_view` computed the camera's rows with four libm calls each time
a pass asked (instances, models, ocean, sprites, each list): it now keeps the
last answer by the yaw, pitch and distance bits, the same rows. The terrain
pass's `base_outside` (three calls a face that is not wholly inside) is
always inlined.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.3 | 10.8 | 28.2 |
| jungle-start | 50.0 | 38.6 | 88.6 |
| misty-start | 30.9 | 28.7 | 59.6 |
| firecanyon-start | 15.6 | 18.2 | 33.9 |
| village2-start | 32.8 | 32.3 | 65.1 |
| sunken-start | 55.0 | 29.5 | 84.5 |
| swamp-start | 24.0 | 18.9 | 42.9 |
| rolling-start | 16.2 | 13.7 | 29.9 |
| ogre-start | 21.3 | 17.5 | 38.8 |
| village3-start | 37.1 | 26.5 | 63.6 |
| snow-start | 31.4 | 13.4 | 44.7 |
| robocave-start | 57.6 | 33.5 | 91.1 |
| lavatube-start | 21.0 | 18.4 | 39.4 |
| citadel-start | 51.6 | 21.7 | 73.3 |
| finalboss-start | 13.6 | 14.9 | 28.5 |

### Ocean and sprites without per-element calls (2026-11-30)

**Sandover 46.4 -> 46.3 ms.**

The ocean's triangle loop took the next sector as `(s+1)%SECTORS`, a library
divide a triangle (SECTORS is no power of two); it is a compare now. The
ocean's vertices and each world sprite used `dc_instance_to_view` (another
file) as a call; the same arithmetic is inline.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.3 | 10.8 | 28.1 |
| jungle-start | 50.1 | 38.6 | 88.6 |
| misty-start | 30.9 | 28.7 | 59.6 |
| firecanyon-start | 15.6 | 18.2 | 33.8 |
| village2-start | 32.8 | 32.3 | 65.2 |
| sunken-start | 53.9 | 29.4 | 83.3 |
| swamp-start | 24.0 | 18.8 | 42.8 |
| rolling-start | 16.3 | 13.7 | 30.0 |
| ogre-start | 21.2 | 17.5 | 38.7 |
| village3-start | 37.2 | 26.4 | 63.7 |
| snow-start | 34.9 | 18.4 | 53.7 |
| robocave-start | 57.6 | 33.6 | 91.1 |
| lavatube-start | 21.0 | 18.4 | 39.4 |
| citadel-start | 51.6 | 21.7 | 73.4 |
| finalboss-start | 13.6 | 14.9 | 28.6 |

### Model centre and scale in the joint rows (2026-11-30)

**Sandover 46.3 -> 46.2 ms.**

`skin` rebuilt each vertex's position as centre + raw x scale before its joint
rows. `joints()` now folds the model's centre and scale into each joint's rows
once (V p = (V scale) raw + (V centre + V3)), and `skin` reads the raw int16
steps. Tried and dropped again: rigid vertices (63% of Sandover's) through
`ftrv` with the joint loaded into XMTRX only when it changes (one in five):
slower, 20.8 -> 21.0 ms draw. Measured on the way: all 4,935 model triangles
a Sandover frame go out whole (none clipped or culled by a plane), and
skipping the store-queue commits does not make the pass faster: its time is
the CPU's, not the TA's.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.3 | 10.6 | 28.0 |
| jungle-start | 50.1 | 38.1 | 88.1 |
| misty-start | 30.9 | 28.4 | 59.3 |
| firecanyon-start | 15.5 | 18.1 | 33.7 |
| village2-start | 32.8 | 32.2 | 65.0 |
| sunken-start | 53.9 | 29.3 | 83.2 |
| swamp-start | 24.0 | 18.7 | 42.7 |
| rolling-start | 16.3 | 13.6 | 29.9 |
| ogre-start | 21.3 | 17.4 | 38.7 |
| village3-start | 37.2 | 26.2 | 63.4 |
| snow-start | 34.8 | 18.2 | 52.9 |
| robocave-start | 57.6 | 33.3 | 90.9 |
| lavatube-start | 21.1 | 18.3 | 39.3 |
| citadel-start | 51.6 | 21.6 | 73.2 |
| finalboss-start | 13.7 | 14.7 | 28.3 |

### 128-pixel VQ scenery textures, Sandover (2026-11-30)

**Art, not speed: Sandover's 35 square 128-pixel source maps are drawn at 128
pixels instead of 64, in 72 KB less VRAM (716,416 -> 644,736 bytes of
textures), at the same 46.2 ms.**

The PVR's VQ format (TEXTURES.md: a 2,048-byte codebook of 2x2 ARGB1555
blocks and a byte a block, decoded by the hardware) was proven on the
textured target in October but never reached the levels: every level fit
VRAM at the 64-pixel cap. A 128-pixel VQ map is 6,144 bytes, less than a
64-pixel ARGB1555 map's 8,192, so the cap can double where the source has the
pixels. The DRM2 manifest gains texture format 4 (square VQ ARGB1555, 8 to
128 pixels, payload `(2048 + w*w/4 + 31) & ~31`), accepted as an opaque or
masked base map by `render_package.c`, uploaded as it is by `render_gpu.c` and
compiled with `PVR_TXRFMT_VQ_ENABLE` by `render_base.c`; terrain and scenery
share these headers. `prepare_render_sectors.py` bakes a base map at
`VQ_TEXTURE_SIZE` and compresses it (`vq_texture.encode`, `build/vq-encode.exe`,
alpha patterns exact) only when it comes out square at that size; every other
map stays as it was, and the default (0) leaves packages byte-identical
(66 render-sector, package, GPU and VQ tests pass). `stage_level.py --vq 128`
and `make_level_render_assets.py --vq 128` turn it on. Blended (ARGB4444) and
rectangular maps stay at 64; the VQ profile has no mipmaps.

Sandover's render data was restaged with the current tools for this (the
previous disc copy came from an older crop that they no longer reproduce;
the plain restage runs the same 46.2 ms). Its trip passes 7,240 of 7,240
checks with VQ; frame 540 shows the grass fields' detail where the 64-pixel
maps were a blur. Other levels are still staged without VQ.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.4 | 10.6 | 28.0 |
| jungle-start | 50.0 | 38.1 | 88.1 |
| misty-start | 30.9 | 28.4 | 59.4 |
| firecanyon-start | 15.5 | 18.1 | 33.7 |
| village2-start | 32.8 | 32.2 | 65.0 |
| sunken-start | 54.0 | 29.3 | 83.3 |
| swamp-start | 24.0 | 18.7 | 42.7 |
| rolling-start | 16.3 | 13.6 | 29.9 |
| ogre-start | 21.3 | 17.4 | 38.7 |
| village3-start | 37.2 | 26.2 | 63.4 |
| snow-start | 31.4 | 13.1 | 44.4 |
| robocave-start | 57.5 | 33.3 | 90.8 |
| lavatube-start | 21.1 | 18.3 | 39.3 |
| citadel-start | 51.6 | 21.5 | 73.1 |
| finalboss-start | 13.6 | 14.7 | 28.3 |

### 128-pixel VQ textures in every level (2026-12-01)

Every staged level but Geyser Rock (which has no instance package in its work
folder) was restaged with step 5 alone and `--vq 128` (its last cell size,
from its report), its previous disc render files kept in
`build/disc-backup/<FOLDER>`. Texture VRAM, before and after (bytes; VQ maps
at 128 pixels):

| level | before | after | VQ maps |
|---|---|---|---|
| BEACH | 502,016 | 430,336 | 35 |
| CITADEL | 683,392 | 564,608 | 58 |
| DARKCAVE | 315,392 | 258,048 | 28 |
| FINALBOS | 178,688 | 145,920 | 16 |
| FIRECANY | 241,920 | 200,960 | 20 |
| JUNGLE | 566,272 | 506,880 | 29 |
| LAVATUBE | 319,872 | 272,768 | 23 |
| MAINCAVE | 416,896 | 349,312 | 33 |
| MISTY | 459,648 | 383,872 | 37 |
| OGRE | 295,552 | 250,496 | 22 |
| ROBOCAVE | 472,320 | 388,352 | 41 |
| ROLLING | 383,104 | 325,760 | 28 |
| SNOW | 535,808 | 464,128 | 35 |
| SUNKEN | 428,544 | 350,720 | 38 |
| SUNKENB | 414,080 | 336,256 | 38 |
| SWAMP | 392,576 | 341,376 | 25 |
| VILLAGE1 | 713,216 | 644,736 | 35 |
| VILLAGE2 | 770,304 | 694,528 | 37 |
| VILLAGE3 | 577,920 | 530,816 | 23 |

622 maps now draw at the PS2's own 128 pixels (lossy VQ colour, no
mipmaps), each level 33 to 119 KB lighter in VRAM, which was never the tight
memory (3 to 4 MB stay free after textures; the KOS heap is the tight one).
Every level's checks: 0 mismatches, frames the same or a little faster.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.4 | 10.6 | 28.0 |
| jungle-start | 50.0 | 38.1 | 88.1 |
| misty-start | 30.9 | 28.4 | 59.4 |
| firecanyon-start | 15.5 | 18.1 | 33.7 |
| village2-start | 32.8 | 32.2 | 65.0 |
| sunken-start | 54.0 | 29.3 | 83.3 |
| swamp-start | 24.0 | 18.7 | 42.7 |
| rolling-start | 16.3 | 13.6 | 29.9 |
| ogre-start | 21.3 | 17.4 | 38.7 |
| village3-start | 37.2 | 26.2 | 63.4 |
| snow-start | 31.4 | 13.1 | 44.4 |
| robocave-start | 57.5 | 33.3 | 90.8 |
| lavatube-start | 21.1 | 18.3 | 39.3 |
| citadel-start | 51.6 | 21.5 | 73.1 |
| finalboss-start | 13.6 | 14.7 | 28.3 |

### VQ to 256 pixels and rectangles; no VRAM cache for collision (2026-12-01)

**779 maps across the 19 levels now draw past the 64-pixel cap, in 860 KB
less texture VRAM than before VQ; frames unchanged.**

The levels hold only 33 square sources of 256 pixels but 300 rectangular
ones of 128 or more (256 by 128, 128 by 64...), which the square-only VQ
left at 64. A codebook vector is four consecutive twiddled pixels, a 2x2
block in any power-of-two layout, so `vq_texture.py`, the DRM2 checks in
`prepare_render_sectors.py`, `render_package.c` and `render_gpu.c` now take
power-of-two sides of 8 to 256, square or not (payload
`(2048 + w*h/4 + 31) & ~31`: a 256 by 128 map is 10,240 bytes), and a map is
VQ whenever its source has more pixels on a side than the raw cap keeps.
Restaged with `--vq 256` (Sandover's fence posts show their grain). Every
level's checks: 0 mismatches.

| level | before VQ | VQ 256 | VQ maps |
|---|---|---|---|
| BEACH | 502,016 | 502,016 | 46 |
| CITADEL | 683,392 | 640,384 | 61 |
| DARKCAVE | 315,392 | 248,832 | 34 |
| FINALBOS | 178,688 | 140,800 | 18 |
| FIRECANY | 241,920 | 232,704 | 25 |
| JUNGLE | 566,272 | 495,104 | 52 |
| LAVATUBE | 319,872 | 271,744 | 36 |
| MAINCAVE | 416,896 | 340,096 | 41 |
| MISTY | 459,648 | 437,120 | 40 |
| OGRE | 295,552 | 305,792 | 29 |
| ROBOCAVE | 472,320 | 366,848 | 49 |
| ROLLING | 383,104 | 364,160 | 35 |
| SNOW | 535,808 | 481,536 | 45 |
| SUNKEN | 428,544 | 342,528 | 43 |
| SUNKENB | 414,080 | 327,040 | 44 |
| SWAMP | 392,576 | 380,288 | 34 |
| VILLAGE2 | 770,304 | 722,176 | 51 |
| VILLAGE3 | 577,920 | 580,992 | 38 |
| VILLAGE1 | 713,216 | 629,376 | 58 |
| total | 8,667,520 | 7,809,536 | 779 |

Tried and dropped: method 32's fragment vertices cached in VRAM (128 slots,
about 540 KB, where the KOS heap had no room): 95% of calls hit and the
first 256 hits matched, but Robot Cave went from 90.8 to 93.3 ms and Sandover
from 46.2 to 46.6: Flycast reads VRAM from the SH-4 through its slower
memory handlers, so copying a cached fragment cost more than unpacking it.
VRAM stays for the PVR's own data.

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.3 | 10.7 | 28.0 |
| jungle-start | 50.0 | 38.1 | 88.1 |
| misty-start | 30.8 | 28.4 | 59.3 |
| firecanyon-start | 15.6 | 18.1 | 33.8 |
| village2-start | 32.8 | 32.2 | 65.0 |
| sunken-start | 53.8 | 29.3 | 83.1 |
| swamp-start | 24.1 | 18.7 | 42.7 |
| rolling-start | 16.3 | 13.6 | 29.9 |
| ogre-start | 21.3 | 17.4 | 38.7 |
| village3-start | 37.2 | 26.2 | 63.4 |
| snow-start | 34.6 | 18.3 | 53.0 |
| robocave-start | 57.5 | 33.3 | 90.9 |
| lavatube-start | 21.1 | 18.3 | 39.3 |
| citadel-start | 51.6 | 21.5 | 73.1 |
| finalboss-start | 13.6 | 14.7 | 28.3 |

### Mipmapped VQ textures (2026-12-01)

Square VQ base maps now carry their mipmaps (`DRM2` texture format 5,
`prepare_render_sectors.py` with `--vq`): every level from 8 pixels to the
texture's own size is baked from the source, and all levels share one
2,048-byte codebook, encoded together (`vq_texture.encode_mipmapped`; the 1x1,
2x2 and 4x4 levels come from averaging 2x2 blocks of the 8x8 level, with
alpha by majority). The index bytes follow the codebook after 6 pad bytes,
1x1 level first, as the PVR reads them. `render_package.c` checks the size
from the PVR's mipmap offsets, and `render_base.c` turns on
`PVR_MIPMAP_ENABLE` for format 5. Rectangular VQ maps (format 4) and
uncompressed maps stay without mipmaps. The PVR now samples a distant or
slanted surface from the matching smaller level instead of skipping across
the 256-pixel map (Sandover's capture renders correctly; shimmer in motion
is not compared yet).

Texture data by level (`report.json` `texture_bytes`, 256-pixel VQ before
and with mipmaps); the codebooks stay the same size, so the levels add a
third of the index bytes:

| level | VQ bytes | with mipmaps | change |
|---|---|---|---|
| BEACH | 532,288 | 576,192 | +43,904 |
| CITADEL | 743,040 | 844,672 | +101,632 |
| DARKCAVE | 248,832 | 283,232 | +34,400 |
| FINALBOSS | 196,160 | 218,176 | +22,016 |
| FIRECANYON | 275,840 | 319,744 | +43,904 |
| JUNGLE | 585,920 | 639,456 | +53,536 |
| LAVATUBE | 271,744 | 311,584 | +39,840 |
| MAINCAVE | 351,360 | 389,888 | +38,528 |
| MISTY | 484,480 | 546,272 | +61,792 |
| OGRE | 318,080 | 371,552 | +53,472 |
| ROBOCAVE | 412,032 | 465,696 | +53,664 |
| ROLLING | 456,384 | 508,544 | +52,160 |
| SNOW | 549,696 | 606,016 | +56,320 |
| SUNKEN | 411,712 | 459,872 | +48,160 |
| SUNKENB | 396,992 | 445,152 | +48,160 |
| SWAMP | 408,064 | 451,968 | +43,904 |
| VILLAGE2 | 804,672 | 854,112 | +49,440 |
| VILLAGE3 | 609,664 | 664,512 | +54,848 |
| VILLAGE1 | 678,016 | 723,360 | +45,344 |
| total | 8,734,976 | 9,680,000 | +945,024 |

The frame times are unchanged (Sandover 46.2 ms; Snowy Mountain's run
varies between 42 and 53 ms from one run to the next):

| continue point | logic ms | draw ms | frame ms |
|---|---|---|---|
| beach-start | 17.4 | 10.6 | 28.0 |
| jungle-start | 50.0 | 38.1 | 88.1 |
| misty-start | 30.9 | 28.4 | 59.3 |
| firecanyon-start | 15.5 | 18.1 | 33.7 |
| village2-start | 32.8 | 32.2 | 65.0 |
| sunken-start | 53.8 | 29.3 | 83.1 |
| swamp-start | 24.0 | 18.7 | 42.7 |
| rolling-start | 16.3 | 13.6 | 29.9 |
| ogre-start | 21.3 | 17.4 | 38.7 |
| village3-start | 37.2 | 26.3 | 63.4 |
| snow-start | 28.9 | 13.0 | 42.0 |
| robocave-start | 57.5 | 33.3 | 90.9 |
| lavatube-start | 21.1 | 18.3 | 39.3 |
| citadel-start | 51.6 | 21.5 | 73.1 |
| finalboss-start | 13.6 | 14.7 | 28.3 |

The Jak ELF's C heap (`arena_jak_memory.h`) takes 32 KiB of the arena's
13 MiB instead of 16 KiB: with the new texture checks, GAME.CGO object 285
again came up a few hundred bytes short (out of memory) while the arena had
room to spare.

### Free memory by level; a main-RAM collision cache tried and dropped (2026-12-01)

Measured at frame 512 of each continue point (a scratch probe, since removed):

| level | free VRAM MB | renderer slab: largest free block KB | collision fragments | their unpacked KB | unpacks a frame |
|---|---|---|---|---|---|
| Sandover | 2.18 | 517 | 39 | 60 | 59 |
| beach-start | 2.26 | 885 | 37 | 54 | 41 |
| jungle-start | 1.99 | 828 | 96 | 153 | 95 |
| misty-start | 2.13 | 920 | 159 | 238 | 46 |
| firecanyon-start | 2.38 | 1146 | 31 | 51 | 52 |
| village2-start | 2.09 | 605 | 60 | 95 | 90 |
| sunken-start | 2.38 | 811 | 83 | 180 | 90 |
| swamp-start | 2.38 | 1005 | 90 | 159 | 67 |
| rolling-start | 2.38 | 918 | 32 | 50 | 39 |
| ogre-start | 2.36 | 1075 | 39 | 58 | 49 |
| village3-start | 2.13 | 422 | 27 | 48 | 55 |
| snow-start | 1.97 | 848 | 374 | 626 | 84 |
| robocave-start | 2.34 | 395 | 209 | 434 | 171 |
| lavatube-start | 2.38 | 1109 | 31 | 56 | 79 |
| citadel-start | 1.72 | 641 | 50 | 60 | 82 |
| finalboss-start | 2.38 | 883 | 46 | 63 | 45 |

Free VRAM averages 2.22 MB (1.72 to 2.38). The renderer's files route
`malloc` to its slab (`arena_slab.h`), so the third column is the slab, not
the C heap; the C heap has about 110 KB free at its lowest.

Method 32's unpacked fragments, cached: a 128 KB ring from the renderer's
slab while a level is open, emptied whenever a level object loads, every
entry checked against the fragment's header, upload source and instance
matrix, and `__pc-upload-collide-frag` deferred so a hit skips it too. It was
correct (Sandover 33,247 hits and 58 misses, Robot Cave 97,757 and 698; the
first 256 hits of each matched a fresh unpack) but no faster: Sandover 46.2 ms
either way, Robot Cave 90.9 without and 91.0 with it (92.5 with the upload
not deferred). In Flycast, copying a cached fragment costs about what
unpacking it does. Not measured on a console.

### Robot Cave's missing actors: borrowed code and a larger process ledger (2026-12-02)

A Robot Cave profile put 35% of the display process (about 5 ms a frame) in
dead-pool-heap's `gap-size` and `find-gap-by-size`: about 26 spawns a frame
walked 258 records of `*nk-dead-pool*` and found no gap (14,352 of 14,756
calls failed). The 984 KiB actor heap was full, for two reasons:

- **Code from Spider Cave's DGO.** The robot cave's crushers, trapdoors, flame
  pots, elevators, driller lurkers and webs are `maincave-obs`,
  `driller-lurker` and `spiderwebs` objects; the original has Spider Cave
  resident beside it. Without them `birth!` made each a `viewer` stand-in (72
  of them, 245 KB). `BORROWED` in `stage_level.py` now compiles those three
  and `cavecrystal-light` (the trapdoors connect to its control) into ROB.
- **The process ledger.** A row per live process (`process_spans.c`); the
  level's table had 256 and Robot Cave holds 366. Each actor born past the
  last row stayed `'ready` with its 16 KiB init heap, never shrunk: 28 of
  them, two power cells among them (fuel-cell-56, -57), spider eggs, launchers
  and the camera-start. The table has 512 rows; the KERNEL.CGO and GAME.CGO
  results share one 32 KiB buffer, which pays for them (each native install
  loads a module, which needs 256 KiB of C heap in 32 KiB pieces at boot, so
  the boot's C heap has no room for more static data).

`find-gap-by-size` is also in C now (`res_native.c`; the first 256 calls are
compared with the GOAL method), and an `init-entity` wrapper counts births,
actors left `'ready` and viewers (`dc_actor_births`), with the ledger's most
rows and refusals in `dc_goal_span_rows`.

With every actor born, the level ELF's 320 spawned fibers (one per running
process's main thread, 336 bytes each) left Robot Cave short again: 17,285
imports refused (`dc_goal_spawned_full`), their processes not running. There
are 384 now (and 394 registry slots); the C heap's lowest point is 108,784
bytes (was 120,256).

Robot Cave: 480 inits, none left `'ready`, no viewers, 481 spawns and none
failed, 366 ledger rows, no refused fibers; the frame is 98.0 ms (was 90.8),
the crushers, trapdoors, spiders and the two power cells now running.

Every continue point, frame 560 (the probe in the play ELF; Robot Cave after
its borrowed objects, Sandover through `--gdi`):

| level | actor inits | left 'ready | viewers | spawns (none failed) | most ledger rows | frame ms |
|---|---|---|---|---|---|---|
| Sandover | 296 | 0 | 0 | 300 | 166 | 46.5 |
| beach-start | 190 | 0 | 0 | 190 | 153 | 28.1 |
| jungle-start | 338 | 0 | 0 | 342 | 228 | 88.4 |
| misty-start | 302 | 0 | 0 | 303 | 189 | 59.7 |
| firecanyon-start | 140 | 0 | 0 | 140 | 152 | 32.1 |
| village2-start | 271 | 0 | 0 | 273 | 159 | 65.3 |
| sunken-start | 334 | 0 | 0 | 369 | 255 | 83.7 |
| swamp-start | 244 | 0 | 0 | 247 | 161 | 42.8 |
| rolling-start | 199 | 0 | 0 | 199 | 152 | 30.0 |
| ogre-start | 203 | 0 | 0 | 205 | 153 | 38.9 |
| village3-start | 286 | 0 | 2 | 301 | 186 | 63.9 |
| snow-start | 901 | 0 | 0 | 973 | 230 | 53.5 |
| robocave-start | 480 | 0 | 0 | 481 | 366 | 98.0 |
| lavatube-start | 170 | 0 | 0 | 172 | 156 | 39.4 |
| citadel-start | 326 | 0 | 0 | 341 | 225 | 73.8 |
| finalboss-start | 149 | 0 | 0 | 149 | 152 | 28.4 |

Village3's two viewers are `lavaspoutdrip`, which has art in VI3.DGO and no
code anywhere in the original: the retail game makes the same stand-ins.
Sunken came within one row of the old 256.

### Hashed fiber lookups and the foreground collide walk in C (2026-12-02)

Finding the fiber for a thread or process searched all 384 slots from the
top. A 1024-entry hash per key kind (`goal_bridge.c`, `fiber_by_key`) now
holds the slot plus a 7-bit tag of the key, so a probe rejects most other
keys without touching the fiber; a hit is still checked against the fiber's
own field, and a miss falls back to the old search. Robot Cave: 124,627 hits,
500 misses. The table is rebuilt from the live fibers at three-quarters full.

The per-process time rows (now 255) also charge each hook (`reset_and_call`)
to the process it runs for, so Robot Cave's `target` shows its true ~16.7 ms;
the display (12.7 ms) and `camera-slave` (8.5 ms) are next.

`fill-from-foreground` (collide-cache methods 22 and 24) is in C
(`res_native.c`, `dc_ffg_native`): the first 256 calls are compared with the
GOAL methods, and a full check of Jungle's 2,181 calls found no mismatch.

Boot memory: every module link copies the 256 KiB symbol table through a
scratch buffer from the C heap, and the larger static data left boot check
398 (fixture forms) without the room. The GAME.CGO result (32 KiB) is now
taken from the heap when the boot needs it and freed before the level
reserves, and the copy goes in 8 KiB pieces (was 32 KiB), which a loaded level
no longer leaves room for (check 437).

Tried and dropped: skipping whole collide fragments in the mips2c method 27
(44-58% skipped, no mismatch in 4,096 compared) saved no time.

Every continue point, frame 560 (play ELF), against the last section:

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 27.6 | 28.1 | 120,024 |
| jungle-start | 86.1 | 88.4 | 102,232 |
| misty-start | 57.9 | 59.7 | 119,400 |
| firecanyon-start | 31.8 | 32.1 | 99,048 |
| village2-start | 63.9 | 65.3 | 99,040 |
| sunken-start | 80.3 | 83.7 | 118,920 |
| swamp-start | 41.9 | 42.8 | 98,928 |
| rolling-start | 29.5 | 30.0 | 99,032 |
| ogre-start | 38.2 | 38.9 | 120,024 |
| village3-start | 62.5 | 63.9 | 98,456 |
| snow-start | 48.9 | 53.5 | 105,792 |
| robocave-start | 93.4 | 98.0 | 120,024 |
| lavatube-start | 39.0 | 39.4 | 120,024 |
| citadel-start | 71.4 | 73.8 | 95,592 |
| finalboss-start | 28.1 | 28.4 | 117,624 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### Frustum test, lights and matrix*! in C (2026-12-02)

Three more GOAL functions run in C (`res_native.c`). Each one compares its
first 256 calls with the GOAL function:

- `sphere-in-view-frustum?` (`dc_frustum_native`): every drawn
  process-drawable tests its sphere against `*math-camera*`'s four planes.
- `vu-lights<-light-group!` (`dc_lights_native`): the first direction's w is
  the address of a static vector, as GOAL stores it, so the C version learns
  that word from GOAL's first call.
- `matrix*!` (`dc_mmul_native`).

Each sum is rounded as the VU code rounds it, with no fused multiply-add. A
Snow run that checked every call found no mismatch: 82,380 frustum, 18,355
lights and 60,932 matrix calls. Robot Cave's display process went from 12.7
to 11.8 ms.

Snow's median rose from 48.9 to 55.6 ms, but not because these functions are
slower. Its first 42 timed frames are faster (41-42 ms, was 45-46). The faster
run then reaches a heavier stretch of 55-58 ms: it drew 132 frames in the
window, against 88 for the last build, which never reached that stretch.

Tried and dropped:

- **Triangle strips for instances:** 62% of triangles continued a strip, so
  41% fewer vertices were written. Flycast charges almost nothing for those
  writes, so the draw was no faster.
- **Per-vertex outcodes in mips2c method 27:** slower.
- **Keeping unpacked collide fragments across queries:** 64 slots would hit
  63%, but they need about 135 KiB, more than the free heap.

Every continue point, frame 560 (play ELF), against the last section:

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 27.4 | 27.6 | 117,248 |
| jungle-start | 85.7 | 86.1 | 99,400 |
| misty-start | 57.5 | 57.9 | 116,608 |
| firecanyon-start | 31.7 | 31.8 | 117,248 |
| village2-start | 63.7 | 63.9 | 117,248 |
| sunken-start | 79.9 | 80.3 | 116,112 |
| swamp-start | 41.7 | 41.9 | 117,248 |
| rolling-start | 29.3 | 29.5 | 117,248 |
| ogre-start | 38.2 | 38.2 | 117,248 |
| village3-start | 62.1 | 62.5 | 117,248 |
| snow-start | 55.6 | 48.9 | 102,984 |
| robocave-start | 92.4 | 93.4 | 117,248 |
| lavatube-start | 39.0 | 39.0 | 117,248 |
| citadel-start | 70.9 | 71.4 | 117,248 |
| finalboss-start | 28.0 | 28.1 | 114,824 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### Ray-sphere in C, cheaper instance culling, no process lookup for collision calls (2026-12-03)

Robot Cave, frame 560: 92.4 to 88.8 ms (logic 57.3 to 55.6 ms).

- **`pc-port-raw-ray-sphere-implementation` in C** (`res_native.c`): the
  collision ray and moving-sphere tests call it for every sphere they try. It
  does the same binary32 steps in the same order as the VU code, and reads
  the sign of the y lane the way the GOAL moves from a vector register do. A
  Robot Cave run that checked every call found 0 mismatches in 85,645 calls.
  The first 256 calls in every run still compare against GOAL.
- **The instance pass only computes screen area for single-sided materials.**
  For a double-sided triangle, the area only dropped zero-area triangles,
  which cover no pixel anyway. Robot Cave's instance pass: 15.0 to 13.3 ms.
- **Guard-band tests take one compare per bound** (instances and models).
  The values are finite there, so `!(x < lo) && !(x > hi)` is enough. No
  measured gain on its own.
- **Translated functions skip the current-process lookup unless they use
  s6.** `build_mips2c.py` marks every table entry whose C++ names s6.
  `dc_run` fills s6 only for those: in the level table, calc-animation,
  cspace<-parented-transformq-joint!, particle-adgif and
  sp-launch-particles-var. The collision translations never read it.

Measured and left alone:

- **Clearing the 1,208-byte ExecutionContext on each `dc_run` call:** about
  190 instructions per call. The desktop trampoline does not clear it, but
  collide-edge-grab reads vector registers it never writes, so the clear stays
  for determinism.
- **Model draw order and a branch-free area test:** no gain.
- **Porting dma-add-process-drawable:** too big for its roughly 1.6 ms.

Every continue point, frame 560 (play ELF), against the last section. C heap
low water is 640 bytes lower throughout because the new code and counters
take that much:

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 27.0 | 27.4 | 116,608 |
| jungle-start | 82.7 | 85.7 | 98,760 |
| misty-start | 56.0 | 57.5 | 115,968 |
| firecanyon-start | 30.2 | 31.7 | 116,608 |
| village2-start | 60.9 | 63.7 | 116,608 |
| sunken-start | 76.8 | 79.9 | 115,472 |
| swamp-start | 40.2 | 41.7 | 116,608 |
| rolling-start | 28.4 | 29.3 | 116,608 |
| ogre-start | 36.8 | 38.2 | 116,608 |
| village3-start | 60.3 | 62.1 | 116,608 |
| snow-start | 55.4 | 55.6 | 102,360 |
| robocave-start | 88.8 | 92.4 | 116,608 |
| lavatube-start | 37.3 | 39.0 | 116,608 |
| citadel-start | 68.9 | 70.9 | 116,608 |
| finalboss-start | 27.4 | 28.0 | 114,184 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### Collision fragments skipped whole when their box misses (2026-12-03)

Robot Cave, frame 560: 88.8 to 88.4 ms. Jak's own process (target) is 15.1
to 14.5 ms.

Methods 26 and 27 of collide-cache walk every triangle of an unpacked
fragment against the query box. In Robot Cave, 70% of method 27's walks and
most of method 26's add no triangle. Unpacking now records the box of the
vertices it writes:

- for method 27, `m29_transform`'s box of the transformed vertices;
- for method 26, `m32_frag`'s box of the integer vertices it writes when it
  has no matrix.

A triangle's extent lies inside its fragment's box, so when that box misses
the query box on any axis, every triangle would fail `m27_out`. The walk is
then skipped and the count is left as it was. A Robot Cave run that checked
every skip against the walk found no difference: 7,916 skips for method 27
and 22,600 for method 26. The first 256 skips of each method in every run
are still checked (`dc_m27_skip`, `dc_m26_skip`; the level check reads
their mismatch counts).

Tried and dropped: model vertices laid out as `pvr_vertex_t` words, with u,
v and the tint worked out when a vertex is projected. Many projected
vertices are never sent, so the model draw slowed from 12.1 to 12.8 ms, and
the C heap low water fell 37 KB.

Measured: translated functions that still take `dc_run`'s
ExecutionContext path run about 200 times a frame in Robot Cave. The most
frequent are moving-sphere-triangle-intersect, collide-do-primitives,
particle-adgif and sp-launch-particles-var. At about 0.25 ms, clearing the
context on those calls is not worth the risk to collide-edge-grab.

Every continue point, frame 560 (play ELF), against the last section. Snow's
drop is the timing-window effect described two sections up, in reverse:
this run's window happened not to reach the heavy stretch.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 26.7 | 27.0 | 115,944 |
| jungle-start | 82.8 | 82.7 | 98,080 |
| misty-start | 55.5 | 56.0 | 115,304 |
| firecanyon-start | 30.0 | 30.2 | 115,944 |
| village2-start | 60.2 | 60.9 | 115,944 |
| sunken-start | 76.5 | 76.8 | 114,792 |
| swamp-start | 39.8 | 40.2 | 115,944 |
| rolling-start | 28.2 | 28.4 | 115,944 |
| ogre-start | 36.7 | 36.8 | 115,944 |
| village3-start | 60.2 | 60.3 | 115,944 |
| snow-start | 39.3 | 55.4 | 101,688 |
| robocave-start | 88.4 | 88.8 | 115,944 |
| lavatube-start | 36.6 | 37.3 | 115,944 |
| citadel-start | 68.6 | 68.9 | 115,944 |
| finalboss-start | 27.2 | 27.4 | 113,528 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### Instance triangles to the store queue with 64-bit moves (2026-12-03)

The instance pass now writes each triangle's three vertices to the store
queue with `fmov.d`: `fschg` switches the FPU to 64-bit moves, then each
32-byte vertex is four 64-bit loads from the vertex cache and four 64-bit
stores, written from the end down, then a `pref` sends it. The third
vertex's first word is then overwritten with the end-of-strip command. That
is half the moves of the 32-bit copy. To make each vertex one block copy, a
cache entry now holds the whole `pvr_vertex_t` as the PVR takes it: the
first word is `PVR_CMD_VERTEX` and the last is 0, and the per-vertex culling
state moved to `vertex_flag[]`. The fused vertex loop for quantised models
tests z with one compare each way (`!(z<near) && z<4e6`): NaN still fails,
and a z of exactly 4e6 now takes the clipper path, which draws it the same.

Robot Cave instance drawing went from 13.3 to 12.1 ms. In frame-500
screenshots against the last commit, instance geometry is pixel-identical;
only particles and Jak's animation differ.

Every continue point, frame 560 (play ELF), against the last section. Snow
moved in its timing window again (39.3 to 41.6 ms); its heavy stretch sits
at the window's edge.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 26.7 | 26.7 | 115,968 |
| jungle-start | 81.8 | 82.8 | 98,136 |
| misty-start | 54.9 | 55.5 | 115,328 |
| firecanyon-start | 29.4 | 30.0 | 115,968 |
| village2-start | 58.8 | 60.2 | 115,968 |
| sunken-start | 75.6 | 76.5 | 114,840 |
| swamp-start | 39.2 | 39.8 | 115,968 |
| rolling-start | 27.9 | 28.2 | 115,968 |
| ogre-start | 36.2 | 36.7 | 115,968 |
| village3-start | 60.0 | 60.2 | 115,968 |
| snow-start | 41.6 | 39.3 | 101,728 |
| robocave-start | 87.1 | 88.4 | 115,968 |
| lavatube-start | 36.0 | 36.6 | 115,968 |
| citadel-start | 68.1 | 68.6 | 115,968 |
| finalboss-start | 27.1 | 27.2 | 113,560 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### Terrain fast path unrolled per face (2026-12-03)

`dc_render_base_draw_fast` runs two three-vertex loops per face: one projects
and tests, the other copies to the store queue. Rolled, GCC kept the
per-vertex screen positions in stack arrays and their pointers in stack
slots, reloading and storing them every vertex. Unrolled
(`GCC unroll 3`), they stay in registers; the arrays start zeroed only so
GCC can see they are set. The z test is one compare each way, as in the
instance pass: NaN still fails, and a z of exactly 4e6 takes the clipper
path. Robot Cave's draw went from 31.9 to 30.7 ms. A frame-500 screenshot
matches the last commit's except about 1,900 pixels of particles, as
between earlier builds. The C heap low water is 192 bytes lower (code size).

Tried and dropped: storing the instance and model vertices with
`fmov.s @-Rn` instead of an address add before each float store. With the
asm kept (it first went without `volatile`, so GCC deleted it, the instance
cache was never written and the scenery vanished: 1.8 ms that was no
drawing), neither path changed its time.

Every continue point, frame 560 (play ELF), against the last section.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 26.6 | 26.7 | 115,776 |
| jungle-start | 81.5 | 81.8 | 97,944 |
| misty-start | 54.8 | 54.9 | 115,136 |
| firecanyon-start | 29.3 | 29.4 | 115,776 |
| village2-start | 58.6 | 58.8 | 115,776 |
| sunken-start | 76.2 | 75.6 | 114,648 |
| swamp-start | 39.2 | 39.2 | 115,776 |
| rolling-start | 27.8 | 27.9 | 115,776 |
| ogre-start | 35.7 | 36.2 | 115,776 |
| village3-start | 59.1 | 60.0 | 115,776 |
| snow-start | 39.1 | 41.6 | 101,544 |
| robocave-start | 85.9 | 87.1 | 115,776 |
| lavatube-start | 35.8 | 36.0 | 115,776 |
| citadel-start | 68.3 | 68.1 | 115,776 |
| finalboss-start | 27.1 | 27.1 | 113,368 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### mips2c jalr: word load and a cache of recent entries (2026-12-03)

`dc_mips2c_jalr`, which every translated call to another translated
function goes through, read the target word with `memcpy` (a library call
under `-fno-builtin`) and then scanned every entry of `dc_entries` for it.
It now loads the word directly when the address is aligned and looks the
entry up in a 16-slot table of recent hits first. The slot is always checked
against `dc_entries`, so a stale or colliding slot falls back to the scan.
Robot Cave logic went from 55.2 to 54.5 ms. The frame-500 screenshot
differs from the last commit's only in the particle area (2,990 pixels,
normal noise). Snow's drop is larger than the change explains. It is
probably run-to-run variation at that continue point. The C heap low water
is about 100 bytes lower (code and the table).

Every continue point, frame 560 (play ELF), against the last section.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 26.4 | 26.6 | 115,672 |
| jungle-start | 80.0 | 81.5 | 97,880 |
| misty-start | 54.4 | 54.8 | 115,048 |
| firecanyon-start | 28.9 | 29.3 | 115,672 |
| village2-start | 57.9 | 58.6 | 115,672 |
| sunken-start | 73.5 | 76.2 | 113,008 |
| swamp-start | 39.0 | 39.2 | 115,672 |
| rolling-start | 27.6 | 27.8 | 115,672 |
| ogre-start | 35.4 | 35.7 | 115,672 |
| village3-start | 58.2 | 59.1 | 115,672 |
| snow-start | 30.2 | 39.1 | 110,072 |
| robocave-start | 85.1 | 85.9 | 115,672 |
| lavatube-start | 35.4 | 35.8 | 115,672 |
| citadel-start | 67.2 | 68.3 | 115,672 |
| finalboss-start | 26.9 | 27.1 | 113,272 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### Collision walk by vertex outcodes (2026-12-03)

`m27_walk` (methods 26 and 27 of collide-cache) loaded three 16-byte vertices
for each triangle, then worked out the triangle's min and max on each axis
against the query box. Each vertex now gets a 6-bit outcode as it enters the
strip: one bit for below the box and one for above it, on each of x, y and z.
A triangle's min on an axis is above the box exactly when all three vertices
are, and likewise for its max below, so the old test is the same as
`(oA & oB & oC) != 0`. The strip carries three codes instead of copying
vertices. Robot Cave logic went from 54.5 to 54.1 ms. The frame-500
screenshot differs from the last commit's only in the particle area (3,756
pixels). The walk's first calls are still compared against the translation
(`dc_m27_checked`, `dc_m26_checked`).

Every continue point, frame 560 (play ELF), against the last section.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 26.3 | 26.4 | 115,328 |
| jungle-start | 79.6 | 80.0 | 97,520 |
| misty-start | 54.4 | 54.4 | 114,688 |
| firecanyon-start | 28.6 | 28.9 | 115,328 |
| village2-start | 57.7 | 57.9 | 115,328 |
| sunken-start | 73.4 | 73.5 | 112,664 |
| swamp-start | 38.7 | 39.0 | 115,328 |
| rolling-start | 27.5 | 27.6 | 115,328 |
| ogre-start | 35.2 | 35.4 | 115,328 |
| village3-start | 57.9 | 58.2 | 115,328 |
| snow-start | 30.2 | 30.2 | 109,704 |
| robocave-start | 84.8 | 85.1 | 115,328 |
| lavatube-start | 34.7 | 35.4 | 115,328 |
| citadel-start | 67.1 | 67.2 | 115,328 |
| finalboss-start | 26.8 | 26.9 | 112,920 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass. The C heap low water is about 350 bytes lower (code
size).

### Fragment unpack without a matrix: post-increment loads, pre-decrement stores (2026-12-03)

`m32_frag` (method 32 of collide-cache) spends almost all its time on
fragments without an instance matrix. Its loop worked out each address as a
base plus an offset, two instructions before every float load and store,
because SH-4's `fmov` has no displacement form. That path now has a loop of
its own: loads post-increment through `vu0_buffer`, and the four float lanes
are stored with `fmov.s @-Rn` from the vertex's end in one `volatile` asm
block. The operations and their order are unchanged. The first 256 calls of
a run are still compared byte for byte with the translation
(`dc_m32_native`). Robot Cave logic went from 54.1 to 53.1 ms. The frame-500
screenshot differs from the last commit's only in the particle area (3,651
pixels).

Every continue point, frame 560 (play ELF), against the last section.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 26.2 | 26.3 | 115,840 |
| jungle-start | 78.9 | 79.6 | 98,032 |
| misty-start | 54.2 | 54.4 | 115,200 |
| firecanyon-start | 28.5 | 28.6 | 115,840 |
| village2-start | 57.3 | 57.7 | 115,840 |
| sunken-start | 73.0 | 73.4 | 113,176 |
| swamp-start | 38.4 | 38.7 | 115,840 |
| rolling-start | 27.4 | 27.5 | 115,840 |
| ogre-start | 35.0 | 35.2 | 115,840 |
| village3-start | 57.7 | 57.9 | 115,840 |
| snow-start | 29.9 | 30.2 | 110,208 |
| robocave-start | 83.8 | 84.8 | 115,840 |
| lavatube-start | 34.7 | 34.7 | 115,840 |
| citadel-start | 66.7 | 67.1 | 115,840 |
| finalboss-start | 26.6 | 26.8 | 113,416 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### Frame pacing in the play ELF; the game clock steps by whole blanks (2026-12-03)

The play ELF ran each frame as fast as it could, and the game took its time
step from the real clock: `display-frame-start` counts
`floor(elapsed / *ticks-per-frame*) + 1` frames, capped at 4. On the PS2,
`syncv` holds every frame to a vertical blank, and the timer is reset just
after one, so that count is right. Here `syncv` returns at once. A 35 ms frame
counted as 3 (50 ms of game time), and the step changed from frame to frame
with the work, so motion was uneven and mid-weight levels ran fast.

`dc_level_pace` (level_draw.c) now runs after every draw. It holds the frame
to a target number of blanks: 2 (30 a second), 3 (20) or 4 (15). It waits on
a vblank-interrupt count with `thd_pass`; `vid_waitvbl` could return before
the interrupt counted the blank, so the loop's next call waited a whole extra
frame. The target rises after two frames in a row whose work alone missed
it, and falls after 64 frames whose work would have made the blank before.
GOAL's `__read-ee-timer` (`dc_goal_clock_pace`, goal_bridge.c) then steps
once a frame by the blanks the frame took, 16.5 ms each, so
`display-frame-start` counts exactly that many. The audio stream keeps the
real clock. The wait is outside the timing's GOAL frame and is not sampled by
the profile (`dc_level_pace_metrics`: frames, target, raises, falls,
overruns, frames ending at 1 to 5+ blanks, wait).

Where each level settles at frames 400 to 560 (Flycast):

| level | work ms | target | rate |
|---|---|---|---|
| beach-start | 27 | 2 | 30 a second |
| lavatube-start | 35 | 3 | 20 a second |
| robocave-start | 84 | 4 | 15 a second (most frames take 5 or 6 blanks; the game runs at about 0.75 speed) |

A level whose work is past 4 blanks (67 ms) still runs slow, as it did
before: jungle, sunken, citadel and Robot Cave. The frame-500 screenshot in
Robot Cave matches the last commit apart from particles (3,367 pixels).
Levels whose time step changed reach a different moment by frame 560, so
their frame times move. Snow's has moved before between runs: 39.1, then
30.2, now 40.0.

Every continue point, frame 560 (play ELF), against the last section.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 27.0 | 26.2 | 115,056 |
| jungle-start | 79.2 | 78.9 | 97,216 |
| misty-start | 54.3 | 54.2 | 114,400 |
| firecanyon-start | 29.1 | 28.5 | 115,056 |
| village2-start | 57.4 | 57.3 | 115,056 |
| sunken-start | 72.5 | 73.0 | 112,256 |
| swamp-start | 38.4 | 38.4 | 115,056 |
| rolling-start | 27.6 | 27.4 | 115,056 |
| ogre-start | 35.0 | 35.0 | 115,056 |
| village3-start | 57.6 | 57.7 | 115,056 |
| snow-start | 40.0 | 29.9 | 109,440 |
| robocave-start | 83.8 | 83.8 | 115,056 |
| lavatube-start | 34.7 | 34.7 | 115,056 |
| citadel-start | 66.5 | 66.7 | 115,056 |
| finalboss-start | 27.1 | 26.6 | 112,624 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### Distant actors' joints at half rate (2026-12-03)

The play build (only) wraps `do-joint-math!` (process-drawable method 17)
with a native method (`dc-native-do-joint-math!`, res_native.c). When an
actor called it last frame, was drawn last frame (draw-control status bit
3), and its origin is more than 40 m from the camera, this frame's call is
skipped and the bones from last frame are drawn again. The actor's logic,
position and collision still run every frame, and a skipped actor always
recomputes on the next frame, so nothing is ever two frames stale. The
level build's checks still see the original method.

Robot Cave, frames 400 to 560: 8,183 of 34,636 calls skipped (24%);
display 11.8 to 10.9 ms, frame 83.8 to 83.0 ms. The frame-500 screenshot
matches the last commit apart from particles (3,171 pixels). The 2 KB table
of last-frame calls is static, so the C heap low water drops by about 2.9 KB.
Counters: `dc_anim_lod` (calls, skipped, installed).

Every continue point, frame 560 (play ELF), against the last section.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 26.8 | 27.0 | 112,192 |
| jungle-start | 78.8 | 79.2 | 102,304 |
| misty-start | 53.5 | 54.3 | 111,568 |
| firecanyon-start | 29.1 | 29.1 | 112,192 |
| village2-start | 57.3 | 57.4 | 112,192 |
| sunken-start | 72.5 | 72.5 | 111,320 |
| swamp-start | 38.3 | 38.4 | 112,192 |
| rolling-start | 27.4 | 27.6 | 112,192 |
| ogre-start | 35.0 | 35.0 | 112,192 |
| village3-start | 57.5 | 57.6 | 112,192 |
| snow-start | 38.8 | 40.0 | 106,600 |
| robocave-start | 83.0 | 83.8 | 112,192 |
| lavatube-start | 34.6 | 34.7 | 112,192 |
| citadel-start | 66.3 | 66.5 | 112,192 |
| finalboss-start | 27.2 | 27.1 | 109,792 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass.

### VMU saves and the retail boot message (2026-12-03)

AI-assisted. The memory-card calls (`mc-run`, `mc-save`, `mc-load`,
`mc-check-result`, `mc-get-slot-info` and the format/create stubs) are now
natives in `vmu_save.c` that save to the VMU in the first controller.
These calls run on a worker thread, and the game polls them as it polls the PS2 card.

- **File:** each slot is a VMU file `JAKDAXTER_1` to `_4`. It has a VMS
  header, an orb icon, and the description "Jak and Daxter - save N".
- **Payload:** magic `JKDC`, a version, a save count and a 64-byte summary
  (for the slot list), then the 64 KB save image packed with a small LZ
  coder. A fresh beach save packs from 65,536 to 2,094 bytes. That makes a
  3,072-byte file of 6 blocks, so four slots fit in 24 of the VMU's 200
  blocks.
- **Errors:** a load checks the card checksum. A bad or missing file gives
  the game's own read-error or no-save result, and a full card gives
  no-space.

Fixes found while testing a save and restore in Flycast (save at frame 300,
restore at 550, run to 900):

- **Saves never ran.** A process spawned from C on `*kernel-dram-stack*`
  stayed waiting-to-run, because `import_spawned` (`goal_bridge.c`) only
  accepted the process stacks. It now accepts the kernel stack as well.
- **game-save allocation.** A game-save is 247 KB on PS2, more than the
  Dreamcast's 192 KB spool heap, so `new` caps it at 64 KB (the save itself
  is 7,024 bytes).
- **`*kernel-boot-message*` was never set.** The PC kernel sets it to
  `'play`, but the Dreamcast build left it unset, so the game took its
  demo-disc branches: a pause menu with no save or load, a reset to
  `demo-start`, and the demo crates, sage and muse. The play ELF now sets it
  to `'play`.
- **Restore went to the title.** Retail restores reset to "title-start"
  before the save's continue point, and the title level is not on the disc.
  A wrapper on `game-info initialize!` passes the save's own continue point
  instead.

The restored game respawns Jak at the saved continue point, with no stall.
The VMU file was checked offline: it unpacks and its checksum matches.
Counters: `dc_vmu_stats` (scans, saves, loads, last result, raw, packed,
file bytes, ms).

Every continue point, frame 560 (play ELF), against the last section. The
frames are 0.1 to 0.7 ms slower. The checks are 7,242 of 7,242; the two new
ones are the VMU install and the boot message. The C heap low water is
200 bytes lower, for the VMU state.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 27.0 | 26.8 | 111,992 |
| jungle-start | 78.9 | 78.8 | 102,056 |
| misty-start | 53.5 | 53.5 | 111,320 |
| firecanyon-start | 29.2 | 29.1 | 111,992 |
| village2-start | 57.5 | 57.3 | 111,992 |
| sunken-start | 72.9 | 72.5 | 111,120 |
| swamp-start | 38.5 | 38.3 | 111,992 |
| rolling-start | 27.6 | 27.4 | 111,992 |
| ogre-start | 35.1 | 35.0 | 111,992 |
| village3-start | 57.9 | 57.5 | 111,992 |
| snow-start | 39.0 | 38.8 | 106,384 |
| robocave-start | 83.7 | 83.0 | 111,992 |
| lavatube-start | 34.8 | 34.6 | 111,992 |
| citadel-start | 67.0 | 66.3 | 111,992 |
| finalboss-start | 27.2 | 27.2 | 109,592 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass. The engine plan that follows from here is in
`DC_ENGINE_PLAN.md`.

### Lean runtime for the play build (2026-12-04)

AI-assisted. The first engine-plan step (A in `DC_ENGINE_PLAN.md`) measured
where Robot Cave's logic time actually goes, by CPU location rather than by
process (frames 400 to 560):

| where | share of the frame | ms |
|---|---|---|
| C translations of PS2 assembly (collision, joints) | 22% | 18 |
| runtime checks and bridges | 17% | 14 |
| compiled GOAL | 14% | 12 |

The runtime under the game's processes re-checked its own state on every
process switch and bridge call. That is what the test ELFs need, since they
feed it bad input on purpose; the game never does. The play ELF now links
`play_*.o` copies of six runtime files built with `DC_LEAN_RUNTIME`:

- **Fiber resume** (`goal_fiber.c`): a suspended fiber whose init passed is
  resumed straight away; storage, ownership, receipt and bridge checks ran at
  init and are not repeated.
- **Stack image** (`goal_thread_stack.c`): backup and restore trust the view
  that open checked; the image bounds are still checked.
- **Span table and scope stack** (`process_spans.c`, `pp_scope.c`): checked
  when registered, then trusted.
- **Kernel context and current process** (`goal_bridge.c`): the
  `*kernel-context*` cell is looked up once and read in place, and the bound
  process is returned without re-opening its heap.
- **Symbol cache** (`goal_runtime.c`): a hit returns the slot without
  comparing the string again.

Robot Cave's logic went 53.0 → 48.6 → 44.9 → 43.4 ms over these steps, and
its frame from 83.7 to 74.0 ms. The checks are 7,242 of 7,242. The C heap low
water is 576 bytes lower; the cause was not traced.

Every continue point, frame 560 (play ELF), against the last section:

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 24.8 | 27.0 | 111,416 |
| jungle-start | 73.5 | 78.9 | 101,456 |
| misty-start | 47.5 | 53.5 | 110,744 |
| firecanyon-start | 28.1 | 29.2 | 111,416 |
| village2-start | 51.8 | 57.5 | 111,416 |
| sunken-start | 63.7 | 72.9 | 108,672 |
| swamp-start | 35.1 | 38.5 | 111,416 |
| rolling-start | 25.2 | 27.6 | 111,416 |
| ogre-start | 29.1 | 35.1 | 111,416 |
| village3-start | 50.7 | 57.9 | 111,416 |
| snow-start | 36.6 | 39.0 | 105,816 |
| robocave-start | 74.0 | 83.7 | 111,416 |
| lavatube-start | 30.8 | 34.8 | 111,416 |
| citadel-start | 56.3 | 67.0 | 111,416 |
| finalboss-start | 26.1 | 27.2 | 109,016 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level suites pass. The test ELFs keep every check.

### Collision fragments: unpack skipped when the box misses, upload fused (2026-12-04)

AI-assisted. First step of the native collision core (A2 in
`DC_ENGINE_PLAN.md`). `fill-from-background` uploads each fragment near a
query (`__pc-upload-collide-frag`), unpacks it to the scratchpad (method 32)
and imports it (method 26, 27 or 28). Robot Cave does this about 178 times a
frame, for 20 to 60 distinct fragments.

- **Skipped unpacks.** A fragment without an instance matrix keeps a box of
  its own vertices from its first unpack (128 entries by address, emptied
  whenever a level object is linked: `dc_goal_link_generation` in
  `goal_art.c`). On a later unpack the upload and the unpack wait; method 26
  skips the fragment when that box misses its query box, as it already did
  after unpacking. Any other entry point in `collide_cache.cpp` first does
  what is waiting, so methods 27 and 28 see what the translation leaves. In
  Robot Cave about a quarter of the unpacks (26,537 of 100,133) are now
  never done. A run that walked every skipped fragment found no difference
  (30,390 skips); the first 256 skips of every run are still walked and
  compared.
- **Upload and unpack in one pass.** A fragment without a matrix is unpacked
  straight from its packed 16-bit vertices, without going through
  `vu0_buffer`: the same words (0x4d000000 plus each value, and 1.0) and the
  same operations as `m32_frag`. The vertices past vertex-count that round
  out the last group of eight still come from `vu0_buffer`, which is no
  longer written, so they can differ from the translation's; no triangle
  uses them. The first 256 calls of every run also do the two steps and
  compare every byte (`dc_m32_fused`; a new level-suite check, now 2,780).

Robot Cave: 74.0 to 72.0 ms a frame; the unpack went from 5.3% of the frame
to 3.0%. Jungle's C heap low water is 4.9 KB lower (the box table is 4 KB of
static data); the other levels' rose by about 3 KB.

Every continue point, frame 560 (play ELF), against the last section:

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 24.6 | 24.8 | 114,408 |
| jungle-start | 73.6 | 73.5 | 96,584 |
| misty-start | 47.0 | 47.5 | 113,720 |
| firecanyon-start | 27.9 | 28.1 | 114,408 |
| village2-start | 51.4 | 51.8 | 114,408 |
| sunken-start | 62.9 | 63.7 | 111,608 |
| swamp-start | 34.6 | 35.1 | 114,408 |
| rolling-start | 25.1 | 25.2 | 114,408 |
| ogre-start | 29.0 | 29.1 | 114,408 |
| village3-start | 50.2 | 50.7 | 114,408 |
| snow-start | 36.0 | 36.6 | 108,776 |
| robocave-start | 72.0 | 74.0 | 114,408 |
| lavatube-start | 30.6 | 30.8 | 114,408 |
| citadel-start | 56.3 | 56.3 | 114,408 |
| finalboss-start | 26.0 | 26.1 | 111,944 |

All fifteen: no mismatches, nothing missing; kernel (90 and 532), arena, jak
and level (2,780) suites pass. Robot Cave's play checks are 7,242 of 7,242.
The frame-500 shot differs from earlier runs only in the particle area, by
about as much as earlier runs differ from each other.

### Collision against one triangle list in C, sphere pre-test without copies (2026-12-04)

AI-assisted. Second step of the native collision core (A2 in
`DC_ENGINE_PLAN.md`).

- **`(method 9 collide-cache-prim)` in C.** This is the moving-sphere query
  against one prim's triangles. The C loop calls
  `moving-sphere-triangle-intersect` for each triangle through
  `dc_mips2c_run`, so it gets that function's own C pre-test. It keeps the
  nearest hit, and with flag 1 applies the translation's two facing tests in
  the same float order. It writes the same 84 bytes of result (the triangle,
  the point, the normal and the triangle's word 12). It also saves the
  1.2 KB context clear and the translation's stack work on every call. The
  first 64 calls of every run also run the translation and compare the result
  and all 84 bytes (`dc_m9_native`; a new level-suite check, now 2,781).
  A Snow run that compared all 12,259 calls found no difference.
- **Sphere pre-test without `memcpy`.** `msti_rejects` in `mips2c_dc.cpp`
  reads the sphere, the move and the vertices through aligned `may_alias`
  float pointers, not word copies.

Robot Cave: 72.0 to 70.9 ms a frame. Jungle's heap low water went back up by
6.8 KB; the other levels lost about 1 KB to the larger code.

Snow takes a different path now: 7,067 checks to frame 535, where it used to
reach 7,158 checks at frame 548. Its draw grew from 12.8 to 17.6 ms because
the camera ends in a heavier view. This is the pacing, not the collision: the
game clock steps in whole blanks, so shorter frames change the simulation. A
build that ran both versions on every call and gave the game the C results
took the old path again. Snow's 39.2 below is therefore a different scene
from the 36.0 it replaces (its logic went from 23.4 to 22.0 ms).

Every continue point, frame 560 (play ELF), against the last section:

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 24.4 | 24.6 | 113,384 |
| jungle-start | 70.3 | 73.6 | 103,432 |
| misty-start | 46.5 | 47.0 | 112,696 |
| firecanyon-start | 27.4 | 27.9 | 113,384 |
| village2-start | 49.0 | 51.4 | 113,384 |
| sunken-start | 61.6 | 62.9 | 110,584 |
| swamp-start | 34.2 | 34.6 | 113,384 |
| rolling-start | 24.7 | 25.1 | 113,384 |
| ogre-start | 28.5 | 29.0 | 113,384 |
| village3-start | 48.8 | 50.2 | 113,384 |
| snow-start | 39.2 | 36.0 | 107,752 |
| robocave-start | 70.9 | 72.0 | 113,384 |
| lavatube-start | 30.1 | 30.6 | 113,384 |
| citadel-start | 54.6 | 56.3 | 113,384 |
| finalboss-start | 25.6 | 26.0 | 110,920 |

All fifteen: no mismatches, nothing missing. The kernel (90 and 532), arena,
jak and level (2,781) suites pass. Robot Cave's play checks are 7,242 of
7,242.

### Scenery wholly inside the guard band skips its tests (2026-12-04)

AI-assisted. First step of the draw work (B1 in `DC_ENGINE_PLAN.md`).

Robot Cave's instance pass checks 21,641 scenery triangles a frame and sends
12,988 of them, nearly all punch-through. It took 12.2 ms. The profile split
that about evenly between the vertex loop and the triangle loop. The vertex
loop projects each vertex, tests the near plane and the guard band, and
stores a flag. The triangle loop ANDs three flags before sending each
triangle.

- **Whole geometries.** A geometry whose bounding sphere is past the near
  plane and inside the guard band's four planes has every vertex inside.
  Each plane is tested with its normalised distance. The radius uses the
  instance matrix's Frobenius norm, which bounds any stretch including shear,
  plus 1% and 0.01 for rounding. Such a geometry fills its vertex-cache
  entries without the tests and sends every triangle as the all-inside case.
  It keeps the same arithmetic and the back-face test for single-sided
  materials. Any other geometry takes the old path.
- **Check.** The first 256 such geometries of every run are also run through
  the original per-vertex test (`dc_instance_whole`: geometries, checked,
  failures; a new level-suite check, now 2,782). Robot Cave: 134,385
  geometries took the path, 256 were checked, none failed. The frame-500 shot
  differs from the last build only in the particle area, by as much as
  earlier builds differ from each other.

Robot Cave: the instance pass went from 12.2 to 9.1 ms with the same 12,988
triangles sent; the draw from 30.7 to 27.6 ms; the frame from 70.9 to
67.6 ms. Every level kept the same check count as the last section, so none
took a different path.

Skinned models are now the largest part of the draw, about 12 ms in Robot
Cave with the sprites. That time is spread over the skinning, the joints and
the emission, with no single hot block.

Every continue point, frame 560 (play ELF), against the last section:

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach-start | 24.4 | 24.4 | 112,360 |
| jungle-start | 68.4 | 70.3 | 102,392 |
| misty-start | 45.0 | 46.5 | 111,672 |
| firecanyon-start | 25.2 | 27.4 | 112,360 |
| village2-start | 46.2 | 49.0 | 112,360 |
| sunken-start | 60.1 | 61.6 | 109,912 |
| swamp-start | 31.6 | 34.2 | 112,360 |
| rolling-start | 23.9 | 24.7 | 112,360 |
| ogre-start | 27.7 | 28.5 | 112,360 |
| village3-start | 46.7 | 48.8 | 112,360 |
| snow-start | 38.9 | 39.2 | 106,728 |
| robocave-start | 67.6 | 70.9 | 112,360 |
| lavatube-start | 28.7 | 30.1 | 112,360 |
| citadel-start | 53.3 | 54.6 | 112,360 |
| finalboss-start | 25.7 | 25.6 | 109,896 |

All fifteen: no mismatches, nothing missing. The kernel (90 and 532), arena,
jak and level (2,782) suites pass. Robot Cave's play checks are 7,242 of
7,242.

### Skinned models: measured, two ideas dropped (2026-12-05)

AI-assisted. Robot Cave, frames 400 to 560, after the scenery change above.
Per frame, about 5 models are drawn in 7.3 model-list draws, 6,400 vertices
are skinned for 6,658 triangles, and the model pass takes 9.35 ms (timed from
after the joints). Five of the eight models loaded have their geometry in
VRAM (no KOS heap room), but they cost the same per vertex as the rest (0.88
against 1.05 us). Only 0.8% of the model vertices are lod0 standing in for a
lower LOD the game asked for, so bundling lod1 and lod2 would not help Robot
Cave. By source line the pass is about a quarter vertex emission, a third
skinning, a seventh the guard-band tests and a seventh the triangle loop.

Tried and dropped:

- **A whole model inside the guard band, skinned in one pass.** A skinned
  vertex is a weighted mean of its joints' transforms, so if every joint's
  ball (V's constant, and the raw vertex reach through |A^T n| for each
  plane) is inside the near plane and the guard band, every vertex is too.
  Such a model was skinned in one straight loop and its strips sent without
  flags. It was exact (256 checked, none outside), but only 1,232 of 4,092
  draws qualified (a list must use every vertex), and the frame did not get
  faster.
- **Rigid models through XMTRX.** 47% of the draws are models whose every
  vertex follows one joint (the cave pool, crates, platforms). With that
  joint loaded into XMTRX, each vertex is one `ftrv` (256 checked against
  `skin`, none off). The model pass went from 9.35 to 9.24 ms: the skinning
  arithmetic is cheap in Flycast; the per-vertex and per-triangle overhead
  around it is the cost.

Robot Cave's frame is now about 40 ms of logic and 27 of draw, so the logic
side (A1 and A2) is the larger lever.

### Sphere-against-triangle test in C (2026-12-05)

`moving-sphere-triangle-intersect` (collide_func.cpp) now has a C entry
(`direct`), so the triangles that pass `dc_run`'s box test (about 320 a frame
in Robot Cave) no longer each clear a 1.2 KB ExecutionContext. The C version
is the translation's float operations in its order for the lanes that reach a
result: the box test's x, y and z (and its w, which becomes the hit point's w),
and y of the three edge sums, which is all the 64-bit sign tests read. An edge
or corner hit still calls `collide-do-primitives` through its generic entry,
as the translation's jalr does (the float result's bits zero-extended). The
first 256 calls also run the translation and compare the result and the
32 bytes written (`dc_msti_native`; a new level-suite check, now 2,783).

A first version kept every lane in 4-wide loops; at this file's `-Os` it was
slower than the translation (1.14% of samples against 0.78%). Scalars for the
needed lanes only: 0.35%. Robot Cave logic 40.1 to 39.5 ms. Frame-500 shot:
1,496 pixels differ, all in the particle area (normal noise).

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 24.4 | 24.4 | 110,312 |
| jungle | 67.6 | 68.4 | 100,344 |
| misty | 45.0 | 45.0 | 109,624 |
| firecanyon | 25.1 | 25.2 | 110,312 |
| village2 | 46.0 | 46.2 | 110,312 |
| sunken | 59.0 | 60.1 | 107,832 |
| swamp | 31.6 | 31.6 | 110,312 |
| rolling | 23.8 | 23.9 | 110,312 |
| ogre | 27.4 | 27.7 | 110,312 |
| village3 | 46.5 | 46.7 | 110,312 |
| snow | 38.7 | 38.9 | 104,680 |
| robocave | 67.2 | 67.6 | 110,312 |
| lavatube | 28.7 | 28.7 | 110,312 |
| citadel | 53.4 | 53.3 | 110,312 |
| finalboss | 25.6 | 25.7 | 107,848 |

The typical heap low water is 2,048 bytes lower (112,360 before): the larger
code. Still going through `dc_run`'s full context in Robot Cave, per frame:
collide-do-primitives about 98 calls, particle-adgif 76, sp-launch-particles-var
62, sp-process-block-2d 31, collide-cache method 28 13.

### The rest of dc_run's callers: measured, dropped (2026-12-05)

Two exact changes, neither measurable in Robot Cave (logic 39.5 ms with each):

- **collide-do-primitives in C** (its six callees called as the jalr calls
  them; 256 calls compared, no mismatch). Its own time went from about 0.32% to
  0.14% of samples, and dc_run from 2.85% to 2.66%: about 0.15 ms, inside the
  run-to-run noise.
- **dc_run split** so that calls ending in a C version or a rejection (about
  2,000 a frame) skip the context path's 1.4 KB frame and register saves. The
  samples moved (dc_run 1.46%, the cspace path 1.13%, the context path 0.19%)
  but their sum and the frame did not: dc_run's cost is its number of calls
  (in Flycast, block entries), not its frame.

The other translated functions still taking the full context in Robot Cave
(particle-adgif 76 calls a frame, sp-launch-particles-var 62,
sp-process-block-2d 31, method 28 13) are each fewer calls than
collide-do-primitives, so were not tried. Fewer calls, not cheaper ones, is
what would move dc_run: for example m9_native calling the sphere-triangle test
without going through dc_run.

### Compiler: frame-slot loads forwarded (2026-12-05)

First step on the compiler (A1). The backend keeps every value in an 8-byte
frame slot, so a value stored and read again a few instructions later costs a
load each time (frame loads are 15% of the compiled drawable code, stores 17%).
Two passes in `sh4_backend.py`, run on the finished word list before the
existing dead-write and copy passes:

- `forward_slot_loads`: along straight-line code, remember which register holds
  which frame slot (from the last load or store of it). A later load of that
  slot into the same register is deleted; into another register it becomes a
  register move. The record is cleared at every branch target, after every
  call or jump (once its delay slot is done), at any instruction the pass does
  not know, at any write to a frame base, and at any store through a frame
  base, r8 (far-slot addresses) or GBR other than a frame-slot `MOV.L`. A
  function with a relative branch the emitter did not record is left alone.
- `drop_unread_slot_stores`: a frame-slot store to a slot no instruction ever
  reads is deleted. It skips any function that reads a frame base another way,
  copies a base (other than the prologue's) or adds to one.

`DC_SH4_NO_SLOT_FORWARD=1` turns both off. Drawable module: code 25,216 to
24,620 bytes, frame loads 1,927 to 1,572, stores 2,181 to 2,168 (the second
pass finds little). Robot Cave logic 39.5 to 39.4 ms, frame 67.2 to 67.0.
Frame-500 shot against a build with the passes off: 1,513 pixels differ, all
in the torch flame and drip particles (normal noise; two runs of the same
build give identical shots).

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 24.2 | 24.4 | 110,312 |
| jungle | 67.1 | 67.6 | 100,360 |
| misty | 44.7 | 45.0 | 109,624 |
| firecanyon | 25.0 | 25.1 | 110,312 |
| village2 | 45.9 | 46.0 | 110,312 |
| sunken | 58.5 | 59.0 | 107,528 |
| swamp | 31.4 | 31.6 | 110,312 |
| rolling | 23.7 | 23.8 | 110,312 |
| ogre | 27.3 | 27.4 | 110,312 |
| village3 | 46.3 | 46.5 | 110,312 |
| snow | 38.5 | 38.7 | 104,680 |
| robocave | 67.0 | 67.2 | 110,312 |
| lavatube | 28.5 | 28.7 | 110,312 |
| citadel | 53.0 | 53.4 | 110,312 |
| finalboss | 25.4 | 25.6 | 107,848 |

Every level a little faster (0.1 to 0.5 ms), as expected from a change to all
compiled code. A peephole pass like this one tops out at a few percent: what
would move compiled GOAL (18% of Robot Cave samples) is a register allocator
that keeps values in registers across operations instead of in frame slots.

### Compiler: 32-bit values kept apart, float-to-object calls fixed (2026-12-06)

Second allocator step. Frame-slot colouring now builds three groups of slots,
floats, values that only ever hold 32 bits (`low_word`/`narrow`), then the
rest, so a 32-bit value no longer shares a slot with a full 64-bit one. Those
slots can then become residents in R10 to R13, and most 32-bit values now do.
`DC_SH4_NO_THIN_APART=1` turns it off.

The first run with it froze snow and citadel in a state that looked faster
(38 to 16 and 53 to 22 ms) because only `display` and `subtitle` still ran: a
cutscene's process-mask setting never cleared. Bisecting by function and a
symbolic compare of both builds traced it to an older bug the change only
exposed. A call through a function value used the argument types of the call
site, so `(add-setting! 'process-mask 'set 0.0 mask)` passed 0.0 in an FR,
while the compiled `add-setting!` (declared `object` parameters) read its
fourth argument from an integer position, which was whatever the caller's
frame held. The call now follows the callee's declared type: a float argument
to an `object` parameter goes as its bits in an integer position, as on PS2.
58 call sites change, nearly all `add-setting!`/`set-setting!` with a float.

All checks pass (kernel 90 and 532, arena, jak, level, Robot Cave 7242/7242,
15 levels). Snow runs 213 process names and citadel 159, as before. Frame-500
shot against the last commit: 1,644 pixels differ, all in the particle area.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 24.0 | 24.2 | 110,312 |
| jungle | 67.0 | 67.1 | 100,360 |
| misty | 44.3 | 44.7 | 109,624 |
| firecanyon | 24.9 | 25.0 | 110,312 |
| village2 | 45.4 | 45.9 | 110,312 |
| sunken | 58.2 | 58.5 | 107,840 |
| swamp | 31.1 | 31.4 | 110,312 |
| rolling | 23.5 | 23.7 | 110,312 |
| ogre | 27.1 | 27.3 | 110,312 |
| village3 | 46.1 | 46.3 | 110,312 |
| snow | 38.3 | 38.5 | 104,680 |
| robocave | 66.5 | 67.0 | 110,312 |
| lavatube | 28.3 | 28.5 | 110,312 |
| citadel | 52.6 | 53.0 | 110,312 |
| finalboss | 25.3 | 25.4 | 107,848 |

Robot Cave logic 39.4 to 39.0 ms. Most remaining frame traffic is full 64-bit
values (moves, call arguments, branches); the four resident registers are not
the limit (only 845 of 10,395 estimated gain was refused for lack of one).

### Compiler: 4-byte slots, dead slot stores, copies share slots (2026-12-07)

Third allocator step, three changes:

- A frame slot whose values all hold 32 bits (floats, `low_word`/`narrow`)
  takes 4 bytes instead of 8, so twice as many hot values fit within
  MOV.L @(disp,R14)'s 60-byte reach. `DC_SH4_NO_SMALL_SLOTS=1` turns it off.
- `drop_overwritten_slot_stores` (sh4_backend.py) deletes a slot store that a
  later store to the same slot replaces on a straight path before any read.
  `DC_SH4_NO_SLOT_DSE=1` turns it off.
- A move's destination no longer interferes with its source, so a value and
  its copy may share a slot. `DC_SH4_NO_MOVE_COALESCE=1` turns it off.

The drawable module's code went from 24,980 to 23,516 bytes, and
`dma-add-process-drawable` from 6,520 to 6,012. A symbolic compare of every
module with the first two changes on and off found only stack offsets and
leftover r0 values differing.

A fourth change, treating pointer-typed values (structures, pointers,
functions) as 32-bit, is in the code but opt-in (`DC_SH4_POINTER_NARROW=1`).
With it on, no level booted. The likely cause: a value handed straight to the
next op in registers keeps whatever its high register held, and pointer
values never make that zero. It is being fixed separately.

All checks pass (kernel 90 and 532, arena, jak, level, Robot Cave 7242/7242,
15 levels). Snow runs 213 process names and citadel 159, as before. Frame-500
shot against the last commit: 1,602 pixels differ, all in the particle area.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 23.8 | 24.0 | 110,576 |
| jungle | 66.8 | 67.0 | 100,648 |
| misty | 44.2 | 44.3 | 109,920 |
| firecanyon | 24.8 | 24.9 | 110,576 |
| village2 | 45.3 | 45.4 | 110,576 |
| sunken | 57.9 | 58.2 | 108,160 |
| swamp | 31.0 | 31.1 | 110,576 |
| rolling | 23.4 | 23.5 | 110,576 |
| ogre | 27.0 | 27.1 | 110,576 |
| village3 | 45.9 | 46.1 | 110,576 |
| snow | 38.1 | 38.3 | 104,960 |
| robocave | 66.1 | 66.5 | 110,576 |
| lavatube | 28.2 | 28.3 | 110,576 |
| citadel | 52.0 | 52.6 | 110,576 |
| finalboss | 25.2 | 25.3 | 108,144 |

Robot Cave logic 39.0 to 38.5 ms.

### Compiler: pointer-typed values kept 32-bit (2026-12-07)

The fourth change from the last section is now on by default
(`DC_SH4_NO_POINTER_NARROW=1` turns it off). A value typed as a structure,
pointer, function or array keeps only its low word in its slot, and its high
word is a constant zero. Three bugs had stopped every level from booting:

- A pointer handed to the next op in registers, or reused straight after its
  store, kept whatever its high register held. Now that register is set to 0.
- res-lump's `get-property-value` takes a `type` out of a 128-bit tag with
  SHL 32 then SHR 32, which needs the high word. Values touched by shifts, or
  moved in from a 128-bit or float register, are no longer narrowed.
- `bsp-camera-asm` reads bsp-node leaf indices that are negative and compares
  them signed against 0. Values from signed loads or signed ordered compares,
  and anything joined to them by moves, are no longer narrowed.

Found by a hash bisect over function names, done in a throwaway copy of the
compiler.

All checks pass (kernel 90 and 532, arena, jak, level, Robot Cave 7242/7242,
15 levels). Snow runs 213 process names and citadel 159, as before. Frame-500
shot against the last commit: 1,617 pixels differ, all in the particle area.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 23.4 | 23.8 | 110,632 |
| jungle | 66.1 | 66.8 | 100,672 |
| misty | 43.4 | 44.2 | 109,944 |
| firecanyon | 24.6 | 24.8 | 110,632 |
| village2 | 44.8 | 45.3 | 110,632 |
| sunken | 56.9 | 57.9 | 107,816 |
| swamp | 30.6 | 31.0 | 110,632 |
| rolling | 23.0 | 23.4 | 110,632 |
| ogre | 26.7 | 27.0 | 110,632 |
| village3 | 45.4 | 45.9 | 110,632 |
| snow | 37.4 | 38.1 | 105,000 |
| robocave | 65.0 | 66.1 | 110,632 |
| lavatube | 27.9 | 28.2 | 110,632 |
| citadel | 51.5 | 52.0 | 110,632 |
| finalboss | 25.0 | 25.2 | 108,168 |

Robot Cave logic 38.5 to 37.4 ms.

### Compiler: calls end R1 to R3, quadword access by displacement (2026-12-08)

Two small changes to the SH4 output:

- Dead-write removal now treats `JSR @R0` (a GOAL call) as the end of R1 to
  R3: the callee reads only R4 to R7 and the stack, so a write to R1 to R3
  that only a call follows is dropped. Helper calls (`JSR @R1` to `@R3`) take
  operands in R0 to R2 and are not counted. `DC_SH4_NO_CALL_KILLS=1` turns it
  off.
- 128-bit loads and stores at offsets 0 to 48 (a multiple of 4) now use
  `MOV.L @(disp,Rn)` straight off the base register, instead of building
  the address in R2 and stepping it. `DC_SH4_NO_QUAD_DISP=1` turns it off.

Across 13 GAME.CGO modules the static instruction count is 2.7% lower
(`mov #0` 16,929 to 15,626, `add` 34,374 to 29,182). Flycast barely charges
for straight-line instructions, so the timing hardly moves (Robot Cave logic
37.4 to 37.5 ms, noise). It is kept for real hardware.

All checks pass (kernel 90 and 532, arena, jak, level, Robot Cave 7242/7242,
15 levels). Snow runs 211 process names and citadel 159. Frame-500 shot
against the last commit: 1,710 pixels differ, all in the particle area.
Snow's drop from 37.4 to 31.8 ms is not explained by this change; treat it
as run-to-run variation until it repeats.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 23.4 | 23.4 | 111,208 |
| jungle | 66.0 | 66.1 | 101,232 |
| misty | 43.7 | 43.4 | 110,520 |
| firecanyon | 24.6 | 24.6 | 111,208 |
| village2 | 44.8 | 44.8 | 111,208 |
| sunken | 57.2 | 56.9 | 110,272 |
| swamp | 30.5 | 30.6 | 111,208 |
| rolling | 23.0 | 23.0 | 111,208 |
| ogre | 26.7 | 26.7 | 111,208 |
| village3 | 45.4 | 45.4 | 111,208 |
| snow | 31.8 | 37.4 | 105,576 |
| robocave | 65.0 | 65.0 | 111,208 |
| lavatube | 27.9 | 27.9 | 111,208 |
| citadel | 51.2 | 51.5 | 111,208 |
| finalboss | 25.0 | 25.0 | 108,744 |

The C heap low water rose by 576 bytes on every level (smaller code).

### Collision: method 27 unpacks and transforms in one pass (2026-12-08)

When method 27 (the triangle import that walks the transformed vertices)
finds its fragment's unpack still deferred (`m32_defer`), it now does the
unpack and method 29's transform together: each vertex's floats go to +16
for the triangle copies and, through *collide-work*'s matrix, to the words
at +4096, in one pass. The integer words at +0 (only method 26 reads them)
are not written. The first 256 such calls run the two steps too and compare
what the walk reads; `dc_m27_fuse` counts calls, checked calls and
mismatches, and a new check in the level suite (now 2784) wants none.

The first try also skipped the deferred upload into vu0_buffer. Every check
passed, but lavatube's frame went from 27.9 to 49.1 ms (camera-slave 1.8 to
11.6 ms, draw up too): later fragments' padding vertices read vu0_buffer,
so the collision changed. The upload is kept now.

All checks pass (kernel 90 and 532, arena, jak, level 2784, Robot Cave
7242/7242, 15 levels). Snow runs 211 process names and citadel 159.
Frame-500 shot against the last commit: no pixel differs. Robot Cave:
23,637 fused calls, 256 checked, no mismatch; logic 37.5 to 37.3 ms.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 23.4 | 23.4 | 110,120 |
| jungle | 65.8 | 66.0 | 100,144 |
| misty | 43.6 | 43.7 | 109,432 |
| firecanyon | 24.5 | 24.6 | 110,120 |
| village2 | 44.7 | 44.8 | 110,120 |
| sunken | 57.2 | 57.2 | 109,528 |
| swamp | 30.6 | 30.5 | 110,120 |
| rolling | 23.0 | 23.0 | 110,120 |
| ogre | 26.7 | 26.7 | 110,120 |
| village3 | 45.2 | 45.4 | 110,120 |
| snow | 32.0 | 31.8 | 104,488 |
| robocave | 64.8 | 65.0 | 110,120 |
| lavatube | 27.6 | 27.9 | 110,120 |
| citadel | 51.3 | 51.2 | 110,120 |
| finalboss | 24.9 | 25.0 | 107,656 |

The C heap low water is about 1 KB lower on every level (the new code).

### Display: draw-bones skipped when nothing reads it (2026-12-08)

`draw-bones` now goes through a native stub. It calls the original GOAL
function only for models whose ripple control is live or whose death timer is
running (39,732 calls in the robocave run, 400 sent to GOAL). For everything
else the merc, generic and shadow DMA it built was never read by the Dreamcast
renderer, so the call returns at once. Display process 9.7 -> 9.3 ms in
robocave; logic 37.3 -> 36.9 ms. Level suite 2786/2786 (two new checks),
robocave 7243/7243, snow 213 names, citadel 159. Frame-500 shot against the
last commit: 1,646 pixels differ, all in the particle area.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 23.2 | 23.4 | 109,480 |
| jungle | 65.8 | 65.8 | 99,512 |
| misty | 43.4 | 43.6 | 108,792 |
| firecanyon | 24.4 | 24.5 | 109,480 |
| village2 | 44.4 | 44.7 | 109,480 |
| sunken | 56.8 | 57.2 | 106,672 |
| swamp | 30.2 | 30.6 | 109,480 |
| rolling | 22.9 | 23.0 | 109,480 |
| ogre | 26.6 | 26.7 | 109,480 |
| village3 | 45.1 | 45.2 | 109,480 |
| snow | 37.2 | 32.0 | 103,848 |
| robocave | 64.4 | 64.8 | 109,480 |
| lavatube | 27.5 | 27.6 | 109,480 |
| citadel | 51.1 | 51.3 | 109,480 |
| finalboss | 24.8 | 24.9 | 107,016 |

Snow is back in the 37 ms band it showed before the last commit (37.4); the
32.0 reading was the outlier. The C heap is 640 bytes lower (the new stubs).

### Display: dma-add-process-drawable in C (2026-12-08)

`dma-add-process-drawable` (drawable.gc) now runs in C (res_native.c): the
was-drawn and needs-clip bits, the view test, the camera-distance LOD, the
level's closest object and texture mask, the secondary-interpolation step,
draw-bones, the matrix-engine push and lod-set!. The time-of-day light group it
built into the scratchpad's vu-lights is skipped, because only the PS2
renderers' merc setup reads it. The title effect, the debug lights and the PC
LOD settings (ps2-lod-dist? #f) still run the GOAL function.

The first 512 calls run dry on a copy of the draw-control, then run the GOAL
function, and the two are compared field by field. The first version failed
358 of the 512 because it read `.max.w.vf vf29 vf0 vf0` as a write mask. It is
a broadcast, so the camera distance's z square is times one. After the fix: 0
mismatches, 108,132 calls in the robocave run, none sent to GOAL.

The level ELF grew by about 2 KB, which left no free 8 KiB block in the KOS
heap at check 437. The module loader's rollback snapshot now takes 4 KiB pieces
(goal_module.c).

Robocave: display process 9.3 -> 7.7 ms, logic 36.9 -> 35.2 ms, frame 64.4 ->
62.8 ms. Level suite 2788/2788, robocave 7244/7244, snow 213 names, citadel
159. Frame-500 shot against the last commit: 1,655 pixels differ, all in the
particle area.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 22.9 | 23.2 | 110,464 |
| jungle | 65.0 | 65.8 | 100,560 |
| misty | 42.7 | 43.4 | 109,840 |
| firecanyon | 24.4 | 24.4 | 110,464 |
| village2 | 44.0 | 44.4 | 110,464 |
| sunken | 56.4 | 56.8 | 108,064 |
| swamp | 29.7 | 30.2 | 110,464 |
| rolling | 22.5 | 22.9 | 110,464 |
| ogre | 26.5 | 26.6 | 110,464 |
| village3 | 44.9 | 45.1 | 110,464 |
| snow | 37.0 | 37.2 | 104,800 |
| robocave | 62.8 | 64.4 | 110,464 |
| lavatube | 27.5 | 27.5 | 110,464 |
| citadel | 48.9 | 51.1 | 110,464 |
| finalboss | 24.7 | 24.8 | 108,072 |

### Display: ocean wave heights only with an ocean map (2026-12-08)

AI-assisted. draw-ocean still ran the mips2c `ocean-interp-wave` every frame
in levels with no ocean. Its output, *ocean-heights*, is read by
ocean-get-height only while *ocean-map* is set, and update-ocean sets
*ocean-map* just before draw-ocean in the same frame. The port's ocean draw
(level_ocean.c) does not read the heights. mips2c slots can now be skipped
while a symbol is #f (`dc_mips2c_skip_unless`), and ocean-interp-wave is
skipped while *ocean-map* is #f: 409 calls in the robocave run. The display
process dropped from 7.7 to 7.55 ms. The frame times below are within run to
run noise of the last commit's. Level suite 2789/2789, robocave 7245/7245, snow
213 names, citadel 159. The frame-500 shot is identical to the last commit's.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 23.0 | 22.9 | 109,904 |
| jungle | 65.2 | 65.0 | 100,032 |
| misty | 42.9 | 42.7 | 109,280 |
| firecanyon | 24.2 | 24.4 | 109,904 |
| village2 | 44.1 | 44.0 | 109,904 |
| sunken | 56.8 | 56.4 | 107,528 |
| swamp | 29.8 | 29.7 | 109,904 |
| rolling | 22.3 | 22.5 | 109,904 |
| ogre | 26.3 | 26.5 | 109,904 |
| village3 | 44.5 | 44.9 | 109,904 |
| snow | 36.9 | 37.0 | 104,336 |
| robocave | 62.9 | 62.8 | 109,904 |
| lavatube | 27.3 | 27.5 | 109,904 |
| citadel | 48.9 | 48.9 | 109,904 |
| finalboss | 24.5 | 24.7 | 107,488 |

### Collision: ray-cylinder-intersect in C; typed callees accept C stubs (2026-12-08)

ray-cylinder-intersect now runs in C (res_native.c, rebound with a float-return stub).
The first 256 calls are checked against the GOAL version: robocave had 47,517 calls, 256 checked, 0 mismatches.
mips2c typed callees now accept a rebound native's stub, so the mips2c code calling it skips the slow path.
Level suite 2790/2790, robocave 7246/7246. The frame-500 shot diff is 1,642 pixels in the particle area.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 22.9 | 23.0 | 108,688 |
| jungle | 64.5 | 65.2 | 98,816 |
| misty | 42.9 | 42.9 | 108,080 |
| firecanyon | 24.1 | 24.2 | 108,688 |
| village2 | 44.0 | 44.1 | 108,688 |
| sunken | 56.4 | 56.8 | 107,840 |
| swamp | 29.8 | 29.8 | 108,688 |
| rolling | 22.2 | 22.3 | 108,688 |
| ogre | 26.2 | 26.3 | 108,688 |
| village3 | 44.1 | 44.5 | 108,688 |
| snow | 30.9 | 36.9 | 103,120 |
| robocave | 62.6 | 62.9 | 108,688 |
| lavatube | 27.2 | 27.3 | 108,688 |
| citadel | 48.5 | 48.9 | 108,688 |
| finalboss | 24.3 | 24.5 | 106,272 |

### Collision: collide-shape-prim-mesh method 12 and collide-do-primitives in C (2026-12-08)

AI-assisted. Jungle's target process spent about 7% of the samples in
`(method 12 collide-shape-prim-mesh)`. It is called about 6 times a frame,
and each call walks a whole mesh's triangles with emulated 128-bit ops.

- **Method 12** (collide_cache.cpp, `direct`). It calls the mesh's method 14
  as the jalr does, then runs the triangle box test and the pat mask in C.
  It makes the translation's stores in its order, including those to the
  slot past the count, and stops without storing when the cache is full.
  The first 256 calls also run the translation. Each comparison covers the
  two counts, the triangles added and the prim entry (`dc_m12_native`).
  Jungle: 3,192 calls, 256 checked, 0 mismatches. Target process 11.06 to
  10.45 ms.
- **collide-do-primitives** (collide_func.cpp, `direct`). This was tried on
  12-05 and dropped as too small to measure in Robot Cave. Jungle makes 45
  calls a frame. Its three sphere and three cylinder calls now go straight
  to their C versions, without a 1.2 KB context each time. 25,393 calls,
  256 checked, 0 mismatches (`dc_cdp_native`). Target process 10.45 to
  10.17 ms.
- **Module snapshot in 2 KiB pieces** (goal_module.c). The level ELF grew
  again, and level check 438 then found no free 4 KiB block for the symbol
  table snapshot.

Two new level-suite checks (now 2,792). Robot Cave 7246/7246. The frame-500
shot differs by 1,634 pixels, all in the particle area.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 22.9 | 22.9 | 112,328 |
| jungle | 63.6 | 64.5 | 102,416 |
| misty | 42.7 | 42.9 | 111,672 |
| firecanyon | 24.1 | 24.1 | 112,328 |
| village2 | 43.9 | 44.0 | 112,328 |
| sunken | 56.3 | 56.4 | 111,432 |
| swamp | 29.8 | 29.8 | 112,328 |
| rolling | 22.1 | 22.2 | 112,328 |
| ogre | 26.1 | 26.2 | 112,328 |
| village3 | 43.7 | 44.1 | 112,328 |
| snow | 30.9 | 30.9 | 106,304 |
| robocave | 62.2 | 62.6 | 112,328 |
| lavatube | 27.2 | 27.2 | 112,328 |
| citadel | 48.4 | 48.5 | 112,328 |
| finalboss | 24.2 | 24.3 | 109,928 |

### Models: strips sent as runs; Jak's joints shared by two lists; draw-only profile (2026-12-08)

- **Strip runs** (level_models.c). When a triangle's three vertices are all
  inside the guard band, the loop now looks ahead for the triangles that
  continue the same strip. It sends them as one strip and ends it once, not
  one strip per triangle. Untinted models use a plain emit with no colour
  work. Jungle model draw went from 20.2 to 19.8 ms.
- **Jak last in OP, first in PT.** Jak and Daxter are drawn in both lists.
  The kept-model loop is rotated so Jak's model is drawn last in the opaque
  list and first in the punch-through list, so its projected vertices are
  still in cache. Robot Cave model draw went from 12.0 to 11.6 ms.
- **`--focus +`** (level_draw.c, level_trip.py) profiles the draw alone.
- **Dropped:** replacing fipr in the vertex transform was slower.

Robot Cave 7246/7246, level suite 2,792/2,792. The frame-500 shot is identical
(0 pixels).

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 22.3 | 22.9 | 112,392 |
| jungle | 62.8 | 63.6 | 102,480 |
| misty | 42.3 | 42.7 | 111,736 |
| firecanyon | 23.5 | 24.1 | 112,392 |
| village2 | 43.4 | 43.9 | 112,392 |
| sunken | 55.7 | 56.3 | 111,496 |
| swamp | 29.3 | 29.8 | 112,392 |
| rolling | 21.6 | 22.1 | 112,392 |
| ogre | 25.6 | 26.1 | 112,392 |
| village3 | 43.3 | 43.7 | 112,392 |
| snow | 30.4 | 30.9 | 106,368 |
| robocave | 61.9 | 62.2 | 112,392 |
| lavatube | 26.6 | 27.2 | 112,392 |
| citadel | 47.9 | 48.4 | 112,392 |
| finalboss | 23.9 | 24.2 | 109,992 |

### Paths and turning: curve-evaluate!, matrix-axis-sin-cos!, quaternion-zxy! in C; one scratch buffer for checks (2026-12-08)

- **Three natives** (res_native.c), found from a Sunken fish profile, where
  they took about 6%, 4.5% and 5% of the actor time:
  - `curve-evaluate!` (B-spline paths): knot clamp, span search and the
    VU weighted sum, in GOAL's order.
  - `matrix-axis-sin-cos!`: rotation about an axis, with the VU signs.
  - `quaternion-zxy!`: the sin/cos polynomials with GOAL's constants.
  Each checks its first 256 calls against GOAL. Calls and mismatches over a
  Sunken run: curve 56,337 / 0, axis 22,617 / 0, quaternion 22,159 / 0.
  Fish actors went from 3.29 to 2.61 ms.
- **One scratch buffer for checks.** The decomp and sprite checks used
  their own static buffers. They now share `dc_check_scratch`, with a
  taken flag so only one check uses it at a time.
- **Snow 30.4 to 32.0 ms is a different play path, not slower code.** The
  game clock moves by the vblanks each frame took, so near 33 ms a small
  timing change sends Snow down another path. On this one the camera rolls
  for 27 frames, which are cleared, not drawn (534 drawn, was 561). All
  native calls matched GOAL bit for bit. The curve native alone also changes
  the path, and the old files still give 30.4 ms with 561 drawn.

Robot Cave 7249/7249, level suite 2,795/2,795. The frame-500 shot differs
only in particles (1,530 pixels, torch smoke and drips).

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 22.4 | 22.3 | 110,832 |
| jungle | 63.0 | 62.8 | 100,904 |
| misty | 42.1 | 42.3 | 110,176 |
| firecanyon | 23.5 | 23.5 | 110,832 |
| village2 | 43.5 | 43.4 | 110,832 |
| sunken | 54.8 | 55.7 | 108,112 |
| swamp | 29.2 | 29.3 | 110,832 |
| rolling | 21.6 | 21.6 | 110,832 |
| ogre | 25.6 | 25.6 | 110,832 |
| village3 | 43.4 | 43.3 | 110,832 |
| snow | 32.0 | 30.4 | 105,216 |
| robocave | 61.7 | 61.9 | 110,832 |
| lavatube | 26.6 | 26.6 | 110,832 |
| citadel | 47.8 | 47.9 | 110,832 |
| finalboss | 23.9 | 23.9 | 108,400 |

### Joints and triangles skip the mips2c dispatch (2026-12-09)

- **cspace<-parented-transformq-joint! bound to C** (res_native.c). Every
  joint of every animated actor went through `dc_run`: slot checks, a local
  copy of the 80-byte result, then a copy into the bone. The symbol now points
  at a C stub that writes the bone directly. `rebind_any` accepts a symbol
  that holds a mips2c entry. The first 256 calls still go through `dc_run`,
  which compares them with the translation. The parent's three scale
  reciprocals are only divided when the parent's flag uses them. Sunken
  `display` went from 7.40 to 7.01 ms; 245,630 calls, 0 mismatches.
- **Method 9's triangle box test in its loop** (collide_cache.cpp). Each
  cached triangle went through `dc_run` just to be rejected by
  moving-sphere-triangle-intersect's opening box test. The same test, with
  the same float operations, now runs in the loop, and the sphere's end is
  worked out once. Over a Sunken run: 144,819 rejects; the first 256 also
  asked `dc_run`, 0 mismatches. `target` went from 6.01 to 5.97 ms.
- **Dropped** (camera-slave, collide-cache method 27):
  - Skipping the w lane of the vertex transform for an affine matrix was
    slower.
  - Rejecting a fragment before the transform, from its packed-word box,
    was correct but caught only 2,355 of 7,758 misses and cost more than
    it saved.

Robot Cave 7250/7250, level suite 2,797/2,797 (two new checks). The
frame-500 shot matches the last one (1,530 particle pixels). Snow took another
camera-roll path (26 frames cleared, 535 drawn), so its median covers other
frames. This is the timing chaos described in the section before.

| level | frame ms | was | C heap low water |
|---|---|---|---|
| beach | 22.1 | 22.4 | 110,440 |
| jungle | 62.2 | 63.0 | 100,480 |
| misty | 41.7 | 42.1 | 109,752 |
| firecanyon | 23.3 | 23.5 | 110,440 |
| village2 | 42.9 | 43.5 | 110,440 |
| sunken | 54.0 | 54.8 | 107,624 |
| swamp | 29.0 | 29.2 | 110,440 |
| rolling | 21.3 | 21.6 | 110,440 |
| ogre | 25.3 | 25.6 | 110,440 |
| village3 | 42.9 | 43.4 | 110,440 |
| snow | 37.8 | 32.0 | 104,808 |
| robocave | 60.8 | 61.7 | 110,440 |
| lavatube | 26.4 | 26.6 | 110,440 |
| citadel | 47.0 | 47.8 | 110,440 |
| finalboss | 23.7 | 23.9 | 107,976 |

### vector-orient-by-quat! runs in C (AI-assisted)

geometry.gc's vector-orient-by-quat! is now C (res_native.c, vorient_native), bound by name with the same
12-byte rebind as the other natives. It builds the rotation rows the way the VU code does (the same
outer products as cspace<-parented-transformq-joint!), then the accumulator starts as <0,0,0,1> times
the vector's w (`.mul.w.vf acc vf0 vf6` broadcasts w) and adds each row times x, y, z. The first 256
calls also run GOAL's function and compare all 16 bytes: Citadel had 12800 calls, 256 checked,
0 mismatches. Kernel CHECKs: installed, and no mismatch (level suite 2799).

It was 7.1% of the citb-arm processes' samples in Citadel; the frame gains are small:

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 22.1 | 22.0 | ogre | 25.3 | 25.5 |
| jungle | 62.2 | 61.8 | village3 | 42.9 | 42.8 |
| misty | 41.7 | 41.8 | snow | 37.8 | 24.8 (chaos path back to the short one) |
| firecanyon | 23.3 | 23.3 | robocave | 60.8 | 61.1 |
| village2 | 42.9 | 42.9 | lavatube | 26.4 | 26.4 |
| sunken | 54.0 | 54.3 | citadel | 47.0 | 46.9 |
| swamp | 29.0 | 29.1 | finalboss | 23.7 | 23.7 |
| rolling | 21.3 | 21.3 | | | |

Robocave's frame-500 shot against md1: 1532 px, bbox 160,102-482,238 (particles).

### Background faces: one compare a guard-band bound (AI-assisted)

render_base.c's fast face loop tested each projected vertex with `px>=-1024&&px<=1664...`; on the
SH-4, GCC makes each `>=`/`<=` two compares and two branches. It now tests `!(px< -1024)` etc., one
compare each, as the instance and model passes do. These differ only for a NaN px or py, and any NaN
there makes the face's area NaN, so `area==area` sends such a face to the clipper path, as before.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 22.0 | 22.1 | ogre | 25.5 | 25.2 |
| jungle | 61.8 | 61.9 | village3 | 42.8 | 43.1 |
| misty | 41.8 | 41.7 | snow | 24.8 | 37.9 (chaos path) |
| firecanyon | 23.3 | 23.3 | robocave | 61.1 | 60.8 (draw 27.1 to 26.8) |
| village2 | 42.9 | 42.8 | lavatube | 26.4 | 26.4 |
| sunken | 54.3 | 53.9 | citadel | 46.9 | 47.0 |
| swamp | 29.1 | 28.9 | finalboss | 23.7 | 23.7 |
| rolling | 21.3 | 21.3 | | | |

Robocave's frame-500 shot against md1: 1530 px, bbox 160,102-476,238 (particles).

### Process stack images copied 8 bytes a move (AI-assisted)

goal_thread_stack.c copies each suspended process's stack image in on resume and out on suspend.
On the SH-4 these copies now use fmov.d pair moves (fschg; 8 loads then 8 stores per 64-byte block)
when both pointers share their offset mod 8, and an unrolled 8-word mov.l loop otherwise; the tail
under one block still goes through memcpy. Pair moves halve the load/store count on real hardware,
not just in Flycast. Citadel: 44,000,576 bytes on the fast paths, 2,156,324 on memcpy;
logic 28.2 ms. Robocave logic went from 34.0 to 33.5 ms.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 22.1 | 22.0 | ogre | 25.2 | 25.2 |
| jungle | 61.9 | 62.0 | village3 | 43.1 | 42.9 |
| misty | 41.7 | 41.6 | snow | 37.9 | 37.3 (chaos path) |
| firecanyon | 23.3 | 23.2 | robocave | 60.8 | 60.3 |
| village2 | 42.8 | 42.7 | lavatube | 26.4 | 26.3 |
| sunken | 53.9 | 53.8 | citadel | 47.0 | 46.6 |
| swamp | 28.9 | 28.9 | finalboss | 23.7 | 23.7 |
| rolling | 21.3 | 21.2 | | | |

Robocave's frame-500 shot against md1: 1466 px, bbox 160,102-476,238 (particles).

### Instance cache entries by pre-decrement; Jak projected once a frame (AI-assisted)

instance_pass.c writes each inside vertex's 32-byte cache entry with eight pre-decrement stores
from one pointer (cache_put, SH-4 inline asm); GCC had built each float field's address with a
move and an add, since fmov has no displacement form: about 9 fewer instructions a vertex.
level_models.c clears a model's vertex flags only when its joints are newly loaded, so Jak, drawn
last in the opaque list and first in punch-through, keeps the first list's projected vertices.
Both are small in Flycast (Robocave draw 26.9 to 26.7 ms); they save issue slots on the SH-4.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 22.0 | 21.9 | ogre | 25.2 | 25.2 |
| jungle | 62.0 | 61.7 | village3 | 42.9 | 42.7 |
| misty | 41.6 | 41.5 | snow | 37.3 | 37.4 |
| firecanyon | 23.2 | 23.1 | robocave | 60.3 | 60.4 |
| village2 | 42.7 | 42.5 | lavatube | 26.3 | 26.2 |
| sunken | 53.8 | 53.7 | citadel | 46.6 | 46.5 |
| swamp | 28.9 | 28.8 | finalboss | 23.7 | 23.6 |
| rolling | 21.2 | 21.2 | | | |

Robocave's frame-500 shot against md1: 1466 px, bbox 160,102-476,238 (particles).

### Model skin by post-increment asm, strips by pre-decrement stores, lower LODs bundled (AI-assisted)

level_models.c skins each vertex with one FIPR a matrix row, loading each row by post-increment
fmov and keeping the position and sums in fixed FP registers (SH-4 inline asm, C fallback kept).
Strip vertices go to the store queue through one helper of eight pre-decrement stores and a pref.
The guard-band test in project() is branch-free. stage_level.py now bundles each heavy model's
-lod1/-lod2 exports (400+ triangles, heaviest first, 80 models at most) so the game's own LOD
choice finds them; make_skin_models.py borrows lod0's skin for lower LODs exported without one.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 21.9 | 21.6 | ogre | 25.2 | 24.7 |
| jungle | 61.7 | 59.6 | village3 | 42.7 | 42.1 |
| misty | 41.5 | 41.0 | snow | 37.4 | 35.6 (chaos path) |
| firecanyon | 23.1 | 22.8 | robocave | 60.4 | 59.9 |
| village2 | 42.5 | 42.4 | lavatube | 26.2 | 25.8 |
| sunken | 53.7 | 53.3 | citadel | 46.5 | 45.9 |
| swamp | 28.8 | 28.5 | finalboss | 23.6 | 23.0 |
| rolling | 21.2 | 20.9 | | | |

Robocave's frame-500 shot against md1: 1466 px, bbox 160,102-476,238 (particles).

### Collision outcodes once a vertex, models skinned in one pass, opaque batches merged into punch-through (AI-assisted)

collide_cache.cpp's method 26/27 transforms now compute each vertex's six-plane outcode once into
a table, and the triangle walk ORs/ANDs table entries instead of re-testing positions per
triangle (the execute path keeps the old walk). level_models.c skins every vertex of a drawn model
in one pass before its triangle loop (nearly all were used), sends each strip in a single loop,
and when a model has punch-through batches, its opaque batches whose texture is fully opaque join
the punch-through list so the model is skinned once.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 21.6 | 20.6 | ogre | 24.7 | 23.7 |
| jungle | 59.6 | 57.4 | village3 | 42.1 | 40.8 |
| misty | 41.0 | 39.5 | snow | 35.6 | 41.2 (chaos path, 533 drawn) |
| firecanyon | 22.8 | 21.8 | robocave | 59.9 | 58.3 |
| village2 | 42.4 | 41.5 | lavatube | 25.8 | 24.9 |
| sunken | 53.3 | 52.6 | citadel | 45.9 | 44.4 |
| swamp | 28.5 | 27.4 | finalboss | 23.0 | 21.4 |
| rolling | 20.9 | 19.9 | | | |

Robocave's frame-500 shot against md1: 1853 px, bbox 159,98-476,238 (sparkles and torch smoke only).

### Model vertices with the same skin skinned once (AI-assisted)

46% of Jungle's model vertices (24,551 of 52,880) repeat another vertex's position, joints and
weights, differing only in UV or colour. make_skin_models.py now orders each model's vertices so
equal skins sit together and marks each follower in the vertex's spare byte (bit 0 of `same`);
`--group` does the same to built bundles in place (the staged ones were regrouped). level_models.c
copies a follower's projected position and flags from the vertex before instead of skinning it,
and refuses a bundle whose follower differs from its leader. Old bundles (byte 0) draw as before.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 20.6 | 19.8 | ogre | 23.7 | 22.9 |
| jungle | 57.4 | 55.0 | village3 | 40.8 | 39.0 |
| misty | 39.5 | 37.9 | snow | 41.2 | 38.9 (chaos path) |
| firecanyon | 21.8 | 21.1 | robocave | 58.3 | 56.9 |
| village2 | 41.5 | 40.8 | lavatube | 24.9 | 24.1 |
| sunken | 52.6 | 51.8 | citadel | 44.4 | 43.6 |
| swamp | 27.4 | 26.6 | finalboss | 21.4 | 19.7 |
| rolling | 19.9 | 19.1 | | | |

Robocave's frame-500 shot against md1: 1804 px, bbox 160,99-476,240 (particles).

### Model strip continuations marked at build time (AI-assisted)

Model batches are triangle lists, but most consecutive triangles continue a strip: the next one
reuses the last two indices. make_skin_models.py now sets bit 15 of a triangle's third index when
the next triangle in the same batch continues it (`mark_continuations`, also applied by `--group`
and the restripper; the staged bundles were re-marked: 36,014 of Jungle's 51,118 triangles).
level_models.c checks every mark at load (the next triangle must be in the batch and share the two
indices) and, while marks continue and the new vertex is inside the guard band, sends just the new
vertex instead of re-testing the shared edge. Unmarked bundles draw as before.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 19.8 | 19.4 | ogre | 22.9 | 22.6 |
| jungle | 55.0 | 54.2 | village3 | 39.0 | 38.9 |
| misty | 37.9 | 37.3 | snow | 38.9 | 28.9 (chaos path) |
| firecanyon | 21.1 | 20.7 | robocave | 56.9 | 56.3 |
| village2 | 40.8 | 40.5 | lavatube | 24.1 | 23.7 |
| sunken | 51.8 | 51.1 | citadel | 43.6 | 43.1 |
| swamp | 26.6 | 26.4 | finalboss | 19.7 | 19.3 |
| rolling | 19.1 | 18.8 | | | |

Robocave's frame-500 shot against md1: 1604 px, bbox 160,98-476,238 (particles).

### Wholly-inside scenery triangles: store-queue toggle in a register, one loop per sidedness (AI-assisted)

instance_pass.c's wholly-inside triangle loop kept the direct-render state (its address goes to
pvr_dr_init) and the single-sided flag on the stack, a load and a store every triangle. The loop now
works on a register copy of the state and is split into a single-sided loop (the same area test and
counts) and a double-sided loop that only sends triangles. The same triangles in the same order.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 19.4 | 19.4 | ogre | 22.6 | 22.5 |
| jungle | 54.2 | 53.9 | village3 | 38.9 | 38.8 |
| misty | 37.3 | 36.9 | snow | 28.9 | 28.8 (chaos path) |
| firecanyon | 20.7 | 20.4 | robocave | 56.3 | 55.7 |
| village2 | 40.5 | 40.0 | lavatube | 23.7 | 23.5 |
| sunken | 51.1 | 50.8 | citadel | 43.1 | 42.9 |
| swamp | 26.4 | 26.2 | finalboss | 19.3 | 19.3 |
| rolling | 18.8 | 18.6 | | | |

Robocave's frame-500 shot against md1: 1688 px, bbox 160,98-478,238 (particles).

### 2D particles updated lane by lane (AI-assisted)

sparticle.cpp's sp2d_run copied seven particle vectors into locals for the velocity, friction and
position step; that is more than the SH-4's FPU registers, so GCC spilled them to the stack and read
them back for every particle. The step now reads and writes the particle's own words lane by lane:
the same products and sums in the same order (the build uses -ffp-contract=off, so no FMAC either
way), and dc_sp2d's first-N comparison against the GOAL path still finds no mismatches. In Jungle
sp2d_run fell from 2.5% to 1.9% of the frame's samples.

Snow's row moved to its other path (the one a curve-only build also reached, see the Snow notes):
an A/B build of the old file gives 28.8 ms with 7048 checks, this one 37.9 ms with 7055 checks and
the same 28 cleared frames. Sunken and Robocave kept their check counts; their 0.2-0.3 ms are code
layout, not the particle step.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 19.4 | 19.2 | ogre | 22.5 | 22.4 |
| jungle | 53.9 | 53.7 | village3 | 38.8 | 38.5 |
| misty | 36.9 | 36.9 | snow | 28.8 | 37.9 (chaos path) |
| firecanyon | 20.4 | 20.3 | robocave | 55.7 | 55.9 |
| village2 | 40.0 | 40.0 | lavatube | 23.5 | 23.4 |
| sunken | 50.8 | 51.1 | citadel | 42.9 | 42.9 |
| swamp | 26.2 | 26.0 | finalboss | 19.3 | 19.2 |
| rolling | 18.6 | 18.7 | | | |

Robocave's frame-500 shot against md1: 1804 px, bbox 160,99-476,240 (particles).

### Joint bones: the parent matrix product as post-increment rows (AI-assisted)

res_native.c's cspace<-parented-transformq-joint! (every joint of every animated actor, about 527
calls a frame in Robocave) copied the parent bone's matrix into locals alongside the rotation, more
than the FPU's sixteen registers, and GCC built each matrix address with a move and an add. The
four output rows are now an SH-4 asm block each: sixteen post-increment loads, the same binary32
multiplies and adds per lane in the same order, four pre-decrement stores (the translation row adds
p[12+i] directly, as GCC had folded its times-one). The function went from 1416 to 776 bytes;
dc_cspace_native checked 256 calls with 0 mismatches. Robocave's display process 7.11 -> 6.88 ms.

| level | was | now | level | was | now |
|---|---|---|---|---|---|
| beach | 19.2 | 19.1 | ogre | 22.4 | 22.4 |
| jungle | 53.7 | 53.6 | village3 | 38.5 | 38.7 |
| misty | 36.9 | 36.6 | snow | 37.9 | 38.3 (same path, 7055 checks) |
| firecanyon | 20.3 | 20.2 | robocave | 55.9 | 55.7 |
| village2 | 40.0 | 39.9 | lavatube | 23.4 | 23.4 |
| sunken | 51.1 | 50.8 | citadel | 42.9 | 42.7 |
| swamp | 26.0 | 25.9 | finalboss | 19.2 | 19.2 |
| rolling | 18.7 | 18.6 | | | |

Robocave's frame-500 shot against md1: 1804 px, bbox 160,99-476,240 (particles).

### Joint decompressor: control nibbles walked, quaternion in registers (AI-assisted)

The per-joint loop in `decomp()` now reads one 32-bit control word per eight
joints and shifts out four bits at a time, and the quaternion blend keeps the
four previous components and the four new ones in FPU registers instead of
going through memory. The arithmetic order is unchanged. `dc_decomp_native`
checked 256/256 calls with 0 mismatches in both Robocave runs. Robocave's
display process went from 6.88 to 6.46 ms. An asm loop for `add_scaled` was
also tried and was slower (6.63 ms), so it stays in C.

| Level | was | now |
|---|---|---|
| beach | 19.1 | 18.9 |
| jungle | 53.6 | 53.2 |
| misty | 36.6 | 36.3 |
| firecanyon | 20.2 | 20.1 |
| village2 | 39.9 | 39.7 |
| sunken | 50.8 | 50.4 |
| swamp | 25.9 | 25.9 |
| rolling | 18.6 | 18.4 |
| ogre | 22.4 | 22.3 |
| village3 | 38.7 | 38.6 |
| snow | 38.3 | 30.1 (same 7055 checks; timing path) |
| robocave | 55.7 | 55.1 |
| lavatube | 23.4 | 23.3 |
| citadel | 42.7 | 42.6 |
| finalboss | 19.2 | 19.1 |

Robocave frame-500 shot vs md1: 1688 px, particles only.

### atan and atan0 in C (AI-assisted)

`atan` and `atan0` (trigonometry.gc) are rebound to C: the series written out
in the GOAL source's order, one binary32 operation a step, and atan's
quadrant picks as the GOAL code makes them. Sunken's 28 fish call atan every
frame; so do the cameras and vector-x-angle/vector-y-angle. In Sunken, 66149
atan and 3890 atan0 calls; 256 of each compared with the GOAL functions, 0
mismatches. Sunken's logic went from 29.5 to 29.0 ms. The rebind_float stub
table grew from 6 to 8 entries.

| Level | was | now |
|---|---|---|
| beach | 18.9 | 18.9 |
| jungle | 53.2 | 53.2 |
| misty | 36.3 | 36.3 |
| firecanyon | 20.1 | 20.1 |
| village2 | 39.7 | 39.7 |
| sunken | 50.4 | 50.0 |
| swamp | 25.9 | 25.8 |
| rolling | 18.4 | 18.4 |
| ogre | 22.3 | 22.2 |
| village3 | 38.6 | 38.4 |
| snow | 30.1 | 30.0 (7055 checks) |
| robocave | 55.1 | 55.2 |
| lavatube | 23.3 | 23.3 |
| citadel | 42.6 | 42.4 |
| finalboss | 19.1 | 19.1 |

Robocave frame-500 shot vs md1: 1604 px, particles only.

### Terrain view transform without its zero terms (AI-assisted)

`dc_render_draw_window_prepare` moved every terrain vertex into view space
with a full 3x4 product, but m[1], m[3] and m[7] are always zero. GCC keeps
`0*y` and `+0` (they can change a zero's sign), so they are dropped by hand:
four float operations a vertex fewer, and the camera target read once into
locals. Only the sign of an exact-zero coordinate can differ, which neither
projection nor the culling tests see. The prepare stage went from 1.0 to
0.8 ms in Sunken; the Robocave frame-500 shot is the same 1604 px (particles
only, bbox 160,98-476,238) as before the change.

| Level | was | now |
|---|---|---|
| beach | 18.9 | 18.9 |
| jungle | 53.2 | 53.2 |
| misty | 36.3 | 36.3 |
| firecanyon | 20.1 | 20.1 |
| village2 | 39.7 | 39.7 |
| sunken | 50.0 | 49.9 |
| swamp | 25.8 | 25.9 |
| rolling | 18.4 | 18.4 |
| ogre | 22.2 | 22.2 |
| village3 | 38.4 | 38.4 |
| snow | 30.0 | 30.0 (7055 checks) |
| robocave | 55.2 | 55.1 |
| lavatube | 23.3 | 23.3 |
| citadel | 42.4 | 42.4 |
| finalboss | 19.1 | 19.1 |

### instance-sphere-box-intersect? in C (AI-assisted)

The collision broad-phase test for TIE instances against a box now runs as C,
doing the same int-to-float conversions, multiplies and adds in the same order
as the port's lowering of the GOAL VU code. Jungle: 23127 calls, the first 256
compared against the GOAL original, 0 mismatches. Jak's process (target)
9.48 -> 9.00 ms. Robocave frame-500 shot differs only in particles (1764 px).

| Level | was | now |
|---|---|---|
| jungle | 53.2 | 52.7 |
| sunken | 49.9 | 48.9 |
| robocave | 55.1 | 55.1 |
| citadel | 42.4 | 42.3 |
| finalboss | 19.1 | 18.5 |
| snow | 30.0 | 37.7 (timing sent Jak down Snow's slower path; 7055/7055 checks) |

### ropebridge do-integration in C (AI-assisted)

The rope bridge spring step (run once per 60 Hz tick, so three times a frame at
20 fps) now runs as C with the same binary32 operations in the same order as
the port's lowering of the GOAL VU code. Jungle: 2156 calls, the first 64 run
against the GOAL method on the same points with every byte compared, 0
mismatches. ropebridge-1 1.50 -> 1.10 ms. Robocave frame-500 shot differs only
in particles (1789 px).

| Level | was | now |
|---|---|---|
| jungle | 52.7 | 52.3 |
| robocave | 55.1 | 54.9 |
| citadel | 42.3 | 42.1 |
| sunken | 48.9 | 48.9 |

### collide-mesh populate-cache! in C (AI-assisted)

The collision mesh triangle cache fill now runs as C with the same lane-by-lane
binary32 operations as the port's lowering of the GOAL VU code (vertex
transform, outer-product normal, 1/sqrt, compare-and-select bbox, ftoi). The
first 256 calls run both and compare a hash of every output byte: Jungle 881
calls 0 mismatches, Sunken 69 of 69 checked, 0 mismatches. The ropebridge check
now borrows dc_check_scratch instead of its own 3.4 KB (Jungle KOS heap low
water 101528 -> 103576).

| Level | was | now |
|---|---|---|
| jungle | 52.3 | 51.9 |
| sunken | 48.9 | 49.8 (different path: other sunkenfisha spawns and a plat-62 appear; target 5.0 -> 5.5 ms of extra collision) |
| robocave | 54.9 | 55.2 |
| snow | 37.5 | 29.9 (back on the faster path) |

### Scenery trade-off: earlier LOD and a size-aware cutoff (AI-assisted)

Visual trade-offs were allowed on 2026-12-11 to reach 20 fps. Scenery (TIE
instances) now switches to its lower LODs at a third of the package's LOD
distances (LOD_BIAS 2 -> 3), and an instance is skipped when every LOD-0
geometry's bounding sphere lies wholly past 35 m horizontally from the target
(SIZED_DISTANCE_M); cells still load to 45 m. A plain 35 m origin cutoff was
tried and rejected: it removed a large rock beside Robocave's bridge (11832 px).
25 m sized also removed it. Robocave frame-500 shot vs md1: 2721 px (particles
alone ~1565), no object missing by eye.

| Level | was | now |
|---|---|---|
| jungle | 51.9 | 48.5 |
| sunken | 49.8 | 48.5 |
| robocave | 55.2 | 53.1 |
| misty | 36.4 | 34.4 |
| citadel | 42.3 | 40.9 |
| snow | 29.9 | 37.2 (slow path again) |

### Flat one-colour water merged; scenery LOD 4; actor LOD sooner (AI-assisted)

- make_skin_models.py --flatten (run by stage_level.py after each bundle):
  a model with one batch, one vertex colour, one skin, one height and a
  one-colour texture is a flat grid whose texture coordinates cannot show;
  its full cells are merged into rectangles. Exact in look (Robocave shot vs
  the build before: 1 pixel). Spider Cave's main pool (texture solid black)
  1946 -> 86 triangles; Sunken's five water pieces, four Spider Cave entrance
  pools and the final boss's dark eco pool too.
- Trade-off: scenery LOD_BIAS 3 -> 4 (Robocave -0.7 ms, no visible change at
  frame 500).
- Trade-off: actors other than Jak take their next LOD at a third of the
  original's LOD distances (ACTOR_LOD_BIAS, level_models.c), when the bundle
  has it. A bias of 4 swapped the pool to its 2-triangle LOD, a black
  rectangle: rejected.

| Level | was | now |
|---|---|---|
| jungle | 48.5 | 47.7 |
| sunken | 48.5 | 49.4 (timing path) |
| robocave | 53.1 | 50.8 |
| snow | 37.2 | 27.9 |

## Terrain projected once a vertex (exact)

Terrain prepare now projects each shared vertex to screen once (px, py, 1/z,
z 0 when behind the near plane or outside the guard band) instead of every
triangle corner redoing the divide. The clip and plane-cull paths recompute the
view position with the same expressions (`dc_render_draw_window_view`), so the
results are bit-identical: an in-build check compared 990,669 faces old vs new
with 0 mismatches. Robocave draw 18.2 -> 17.7 ms (PT 13.7 -> 12.7).

Also fixed the arena builds' missing `sized_distance` initializers.

| Level | was | now |
|---|---|---|
| jungle | 47.7 | 47.5 |
| sunken | 49.4 | 48.5 |
| robocave | 50.8 | 48.3 |
| snow | 27.9 | 36.8 (timing path) |

Robocave's 48.3 run took the fast logic path (30.7 ms); on the usual
path (~32.7) it is ~50.3.

## Pause menu runs; HUD and menu text draw (AI-assisted)

Start in a level used to crash (BAD_MODULE), at HEAD as well. There were two
causes:

- **The actor heap was full.** See MEMORY_BUDGET.md: the play ELF's actor heap
  is now 64 KiB larger.
- **The menu process never ran.** The progress process runs on its own stack
  (`*progress-stack*`, #x3800 bytes). The fiber import only accepted the
  scratchpad stack or the kernel stack, so the menu sat in waiting-to-run with
  no state. `import_spawned` (goal_bridge.c) now accepts that block.

Text is drawn by the original `draw-string` (mips2c, built for SH-4). level_hud.c
records its GS packets and draws the glyphs on the PVR, in the translucent list,
with the game's font. The font textures come from the decompiler's texture
export:

    python make_font_textures.py TEXTURE_PNGS --out build/level-disc/GEYSER/FONTS.DSK

In Robot Cave with the menu open, the counters, level name, options and
completion text draw. Still missing: the menu frame (screen-space particles),
the 3D icons and the background dim. A Robot Cave run with Start pressed at
frame 300 (`level_trip.py --press 300:8`) drew up to 74 glyphs a frame, at
0.42 ms of draw time.

Module loads of stub-only objects (no data, no relocations, at most 8
functions) now journal the symbols they set, instead of copying the whole
256 KB symbol table for rollback. That copy no longer fits in the KOS heap at
boot check 438 once .bss grows.

| Level | was | now |
|---|---|---|
| jungle | 47.5 | 47.6 |
| sunken | 48.5 | 48.9 |
| robocave | 48.3 (fast logic path) | 50.8 (usual path, logic 33.2) |
| snow | 36.8 | 27.8 (timing path) |

## HUD and menu sprites draw (AI-assisted)

The pause menu's frame, button badges, level dots and selector, and the HUD's
counters, are screen-space particles: group 1 of `*sp-particle-system-2d*`.
level_sprites.c now draws them, where it used to skip them, with the
original's HUD matrix (sprite.gc `sprite-add-matrix-data` mode 1). It follows
OpenGOAL's sprite3_3d.vert, rendermode 2:

- **Centre:** Q = 1/(60 f0), with f0 = -1.9996 perspective[0].x. The centre is
  (x/60, -(py/px) y/60) plus the hvdf offset: (2048, 2048) for matrix 0, else
  `*sprite-hvdf-data*` entry `matrix`.
- **Size:** each scale is max(s Q, min-scale).
- **Alpha:** alpha is scaled by min(area, 1).
- **Screen:** GS pixels map to the screen as the text's do. Depth starts at
  2048, under the text (4096) and over the scene.

The 40 m spawn cull now passes screen-space launch groups
(`sparticle-launch-group` flags bit 2) straight to the original.

SPRITES.DSK gains the Hud page (the menu frame halves at half size, 64x256 and
128x256) and four icons from common, for 61 textures and 403 KB of VRAM:

    python make_sprite_textures.py GAME.CGO build/decomp-tex/jak1/textures --out build/level-disc/GEYSER/SPRITES.DSK --page 2 --page 1032 --page-max 1032:256 --extra 463:powercell-icon --extra 463:egg-icon --extra 463:buzzerfly-icon --extra 463:checkpoint

Module loads used to fail with OUT_OF_MEMORY when the KOS heap had no room
for the 256 KB symbol-table rollback snapshot. That margin broke boot whenever
the ELF grew about 1.5 KB. A non-temporary load now falls back to the arena:
the temporary region is widened over 256 KB just under it for the load, which
needs at least as much again free. The play ELF's boot takes this path once,
for the vf fixture (`dc_goal_arena_snapshots` = 1).

Still missing: the 3D icons (dma-add-process-drawable-hud) and the background
dim.

## HUD 3D icons and the screen fade (AI-assisted)

HUD and progress-menu icons (orbs, scout flies, the power cell) are manipys
whose draw-control's dma-add-func is `dma-add-process-drawable-hud`. Its
`draw-bones-hud` computes the bones with the identity matrix as the camera
(bone-calc flag bncfl01), so the joints are already camera space: the root sits
at the icon's screen offset (hud.gc draw-icons: x - 256, y - screen-sy) at a
depth such as 0.5 m (progress.gc). Merc then projects with the math camera
(merc.gc low memory, merc2.vert):

    GS x = 2048 + X px pfog0 / w,  GS y = 2048 + Y py pfog0 / w,  w = Z p2w (+ p3w, zero)

level_models.c recognises those draw-controls, keeps them out of the world
culls and LOD swaps, and skins them through view rows built from those values,
so the file's own projection (320 + 390 x / z, 260 - 390 y / z) lands them where
the GS mapping of the HUD sprites (x 1.25, y 480/224 about 1936) would. Their
depth is 0.25 Z view units, in front of everything but scenery nearer than
about 0.12 (the near plane is 0.05). Only the walk's was-drawn and hidden
tests apply. Robocave with the menu open (`--press 300:8 --shot 400`): 518 icon
draws, the orb and scout-fly icons in place beside the square and triangle
badges.

Every level's MODELS.DSK gained `fuelcell-naked-lod0`
(`make_skin_models.py GLB --append BUNDLE`, which drops the last lower LOD
past the runtime's 80-model cap; Citadel lost `citb-arm-b-lod1`).
stage_level.py's COMMON list names it for future stagings. The decompiler's
export of that model is one quad (`fuel-cell-inside`) with every position at
zero, so it draws nothing yet. The cell itself is the `hud-powercell`
particle, drawn additively, which comes out pale over bright fog.

The fade: settings.gc writes the PCRTC merge alpha, alp = 255 (1 - a) with
a = bg-a-force, else bg-a, over bg-r/g/b. On the PS2 that blends the whole output
(HUD and text included) towards that colour: the blackouts of loads, deaths and
warps. `dc_level_fade_draw` (level_hud.c) draws a full-screen quad of that
colour at alpha a in the translucent list, deeper in front than any text or
sprite. Robocave's start fades for 19 frames.

Still missing from the menu: the power cell's inner quad (a decompiler export
problem). VMU save/load: see the next section.

## Saving and loading from the pause menu (AI-assisted)

The pause menu's Save Game and Load Game pages now work through the VMU
backend (vmu_save.c). Tested on the play ELF (vmm3): open the menu, save to
slot 1, change state, load slot 1, with 14338/14338 checks. The totals page
reads /100 cells, /2000 orbs and /112 flies.

Menu text. The pages asked for text ids missing from the retail
0COMMON.TXT and printed "UNKNOWN ID". make_game_text.py rebuilds the retail
file from its 629 lines, byte-identical (the script checks the round trip
before it writes), then adds 229 en-US lines that the PC menus use and
rewords 11 memory-card lines to say VMU. 29488 bytes become 38512. The
output goes on the disc as TEXT/0COMMON.TXT and is never committed: it is
built from the retail file.

Game counts. The totals came from `*game-counts*`, which is set by
GAMECNT.DGO, and the port never loaded that file, so the totals were
garbage. stage_common_art.py copies GAMECNT.DGO to the disc, and
load_common_art (level_player.c) loads it and calls the relocate method of
game-count-info (method 7), which sets `*game-counts*`.

VMU worker stack. With the stack cut from 16 KB to 8 KB, a scan, a save and
a load together used at most 2,280 bytes (dc_vmu_stack measures this). A save
or load borrows about 20 KB of KOS heap for a moment: vmufs's internals
(about 7.7 KB), the 3 KB file and the worker. KOS low water over the vmm3
run went from 83.9 K to 91.7 K at frame 810.

Read-ahead wait bound. The full dc text in the level suite (jak-dc-level.elf)
hung at display frame 29 every time. Retail text, the rewording alone, the
added lines alone and each half of the rewording all passed, and the full
text passed on a build with one extra probe. So the hang depended on layout,
not on the text. A RAM dump at the hang showed the read-ahead slot for
'/cd/GEYSER/sectors/-81_66.drx' still READING with nothing held: requested 4,
staged 2, taken 2, waited 6100. The reader thread had stopped after claiming
the slot (somewhere in fs_open, fs_total, mallinfo or memalign), and
dc_level_prefetch_take waited on it forever. The root cause is not found.

dc_level_prefetch_take now waits at most TAKE_WAIT_MS = 500 ms for a read in
progress. After that it counts `abandoned` and returns 0, and the draw opens
the file itself (the same path as a miss). The slot stays the reader's, so a
late read is staged and later dropped as stale. With the bound the suite
passed, but the layout moved and the stall did not recur (waited 0,
abandoned 0). A temporary 3 s sleep after claiming a slot exercised the bound:
PASS 2800, abandoned 1, waited 55. On real hardware a 500 ms hitch beats a
frozen game, but if the stall is in the KOS CD or malloc path, other callers
may still be exposed.

Gate (final_run65, play and level ELFs with the dc text on the disc):
kernel 90/532, arena, jak and level PASS (2800). Robocave checks 7258/7258;
its shot diff against rc63 is the same timing-noise box as rc64's.

| level | frame ms (run63) | frame ms (run65) | low water (run65) |
|---|---|---|---|
| beach | 19.1 | 19.1 | 111312 |
| jungle | 47.5 | 47.6 | 102152 |
| misty | 34.6 | 34.6 | 110688 |
| firecanyon | 19.2 | 19.2 | 111312 |
| village2 | 36.8 | 36.8 | 111312 |
| sunken | 48.8 | 49.0 | 111096 |
| swamp | 24.2 | 24.2 | 111312 |
| rolling | 18.4 | 18.4 | 111312 |
| ogre | 21.1 | 21.1 | 111312 |
| village3 | 39.6 | 39.4 | 111312 |
| snow | 29.8 | 27.0 | 105008 |
| robocave | 48.8 | 50.8 | 111312 |
| lavatube | 21.8 | 21.9 | 111312 |
| citadel | 41.2 | 41.1 | 111312 |
| finalboss | 18.5 | 18.5 | 108904 |

Low water is about 770 bytes lower everywhere: the GAMECNT data and the
larger text file.
Robocave's 2 ms (logic 31.3 to 33.4 ms) is not a cost of this code. The
committed HEAD ELF takes 48.8 ms with neither new disc file and 50.8 ms with
either one: retail text plus GAMECNT.DGO, which that ELF never opens, or the
dc text without GAMECNT. Both change the disc's file layout, hence CD read
timing, hence which frames the game clock takes (as in Snow). The shot
against rc63 differs in the same way. Real hardware has its own CD timing, so
this row says nothing about the console. Still, Robocave sits at 19.7 fps in
Flycast, just under the 20 fps target, and has little margin.

## A lean process switch and one matrix per skin set (AI-assisted)

Play ELF, frames 400 to 560, median ms in Flycast:

| level | before: logic / draw / frame | after: logic / draw / frame |
|---|---|---|
| Robocave | 31.0 / 17.6 / 48.5 | 27.1 / 15.7 / 42.8 |
| Sunken | 28.3 / 20.5 / 48.8 | 23.5 / 18.9 / 42.4 |
| Jungle | 25.2 / 22.6 / 47.8 | 22.6 / 21.3 / 43.9 |

"Before" is the previous commit plus the fix to the timing code below, so the
fix is not counted as a gain. Robocave alone is weak evidence: the previous
commit gives 48.8 or 50.8 ms there depending on which files are on the disc
(the game clock counts vblanks taken, and the run settles on one of two paths).
The three levels moving together, and the logic and draw parts each moving in
all three, are what the claim rests on. None of this is measured on a console.

**Timing code.** `process_row`'s table of remembered names was 256 entries and
missed often in levels with many processes, about 0.5 ms a frame charged to the
game. It has 1024 entries and a multiplicative hash. A normal run does not pay
for it either way.

**Process switch** (`DC_LEAN_RUNTIME`, the play ELF only; the test ELFs keep
every check). About 11% of a Robocave frame was spent between processes: symbol
lookups by name, span checks, context binding and one-word memcpys that
`-fno-builtin` leaves as calls. The lean build caches the status symbols,
repeats a fiber's ownership check only when a process span changed
(`dc_goal_span_epoch`), sets up trans and post hooks without a whole fiber init,
and remembers validated post-hook entries until the code registry or the stack
changes.

**Skinning.** `make_skin_models.py` orders a model's vertices by joints and
weights (Jak: 1839 distinct vertices, 258 sets; the water models: one set) and
marks a vertex whose set is the one before's (`same` = 2). `skin_all` loads one
matrix a set, a joint's own or a blend of two or three, with the projection
folded in per joint, and each vertex is one `ftrv` in place of three to nine
`fipr`. A model wholly inside the guard band sends its strips with no test but
the continuation bit. The matrices take 4 KB more than the rows did. The order
costs nothing in the data cache by a simulation of the SH-4's 16 KB
direct-mapped cache (skin and strip passes: -5% to +7% misses a model, Jak even).

- Bundles must be made again: `make_skin_models.py --group MODELS.DSK...` in
  place, or staging. An old bundle still loads and draws, slower. The same
  triangles, strips and textures were checked in all 20 bundles.
- One matrix a set alone gained nothing in Jungle: the rope bridges have two
  vertices a set. Folding the projection per joint and tightening the loops did.
- The first build of `skin_all` drew garbage 0.4 ms faster: GCC removed the
  store of the projected vertices, an `asm` whose only output was its own
  pointer. It is `volatile` now. The screenshot caught it; all 7258 checks had
  passed.
- A tighter off-screen test for models is not worth writing: none of the models
  skinned in Jungle, Sunken or Robocave was wholly outside the view, and 2.1% of
  Citadel's vertices were.

**Memory.** The low water in Robocave went from 111 KB to 103 KB free and Snow,
the lowest of the 15 levels, from 105 KB to 97 KB: 6 KB of that is static data
(4 KB of matrices, the timing table, the hook memo).

**Checked.** All suites pass; all 15 levels run with no mismatches, each no
slower than the previous commit's run. Frame 500 of Sunken, Robocave and Jungle
was compared by eye with the older renderer: the same scene and models, with
only creatures, particles and a slight camera shift between them.

## The renderers' arithmetic once a vertex (AI-assisted)

Play ELF, frames 400 to 560, median ms in Flycast, against the section above:

| level | before: logic / draw / frame | after: logic / draw / frame |
|---|---|---|
| Robocave | 27.1 / 15.7 / 42.8 | 27.1 / 14.2 / 41.3 |
| Sunken | 23.5 / 18.9 / 42.4 | 24.5 / 14.6 / 39.2 |
| Jungle | 22.6 / 21.3 / 43.9 | 22.7 / 18.1 / 40.8 |

All of it is drawing. Logic is unchanged code; Sunken's extra ms is its timing
path (its other builds here gave 23.5). Not measured on a console. No change
uses heap.

**Terrain: planes once a vertex** (render_draw_window.c, render_base.c).
Two thirds of the terrain pass in Sunken was the outside-the-view test, made
again for every corner of every face. Prepare now makes it once a vertex and
leaves the answer where it wrote a zero 1/z: the sign bit and the planes. A
face is then decided by an AND and an OR of three words. An earlier note ruled
this out for wanting a byte of heap a vertex; it wants none. Terrain 6.2 to
2.9 ms in Sunken.

**The viewport folded into the matrix** (terrain prepare, wholly inside
instances; the models had it already). 320+390x/z is (390x+320z)/z, so a vertex
is one `ftrv`, a divide and two products. The same numbers before the divide
are the plane tests: X, 640z-X, Y and 480z-Y below zero. Prepare 3.6 (with the
old test moved into it) to 1.2 ms.

**No model vertex skinned twice.** A vertex outside the guard band was skinned
again for its plane test, and again for each triangle that went to the
clipper. Its first result is kept, and the view position taken back out of it.
Jungle's rope bridge is most of that: 1.5 ms.

**Store-queue addresses that only go up** (instances, models, sprites). Bit 5
picks the queue and the TA takes any address in its 8 MB, so a vertex needs one
add and not a toggle, an or, an add and a move. The double-sided instance
triangle is one asm loop, 43 instructions for 61, with `fschg` once around it
(KOS saves and resets FPSCR at an interrupt). About 0.6 to 0.9 ms with the fold.

**Sprites**: two half axes on the screen instead of four corners turned and
projected, and a sprite off the screen or with no alpha is not sent: 0.7 ms in
Jungle.

**Tried and dropped:** `-fbuiltin` for the play-only objects: +0.2, -0.4 and
+0.1 ms for 2 KB. Changing a flag in the Makefile does not rebuild an object:
the first try timed the old ELF again.

**Tests.** `test_skin_models` had been left failing by the section above (new
`group_order` arguments), and `test_instance_palette` crashed: the ctypes copy
of `dc_instance_cells` in `test_instance_cells.py` lacked its pack fields. Run
the tests from `ports/dreamcast`, with `tests` on `PYTHONPATH`.

## Two threads in KOS's /cd driver: the hang and its lock (AI-assisted)

The section above's build hung in the Village 2 warp, at draw frame 161, the
same way every time; the build before it did not. The gate's summary did not
say so: it counted levels without a counter mismatch, and a stalled level has
none. final2.sh now fails unless every level is done with all its checks, and
`level_trip.py --stall-ram` writes RAM at a stall.

RAM dumps 100 s apart had the main thread in fs_iso9660's find_object, looking
for sectors/21_-95.drx. It had asked for directory sector 45021 and was reading
45038, at an odd offset, where a field of length 0 never let its loop move on.
Both sectors in memory matched the disc. The cause: `bread_cache` returns a
slot's number after letting go of its lock, and find_object, iso_read and
iso_readdir go through that slot afterwards. An open or read on another thread
(here the read-ahead) moves the slots. So a search can miss a file, or never
end, and a small read can return another file's bytes. It is a race: the
drawing change only moved its timing. It is KOS 2.2.1's code, not Flycast's, so
a console has it too. The read-ahead that never came back (Read-ahead wait
bound, above) fits the same fault, but no dump of that one shows it.

`cd_lock.c` makes the driver's open, read, readdir and stat whole, one thread
at a time, by replacing them in the /cd handler before main. KOS is not
changed. `dc_cd_lock` counts collisions (`--dump dc_cd_lock 12`): that warp
had 3 in 8956 calls.

Stress: a thread reopening and rereading three files without a pause during the
Village 2 warp. With the lock 120352 rereads, 136 collisions, no failed open,
no wrong byte, 7258/7258. The same build without it had not finished in 900 s.

Also here: two batch limits in the section above were twice what 8 MB of
store-queue address holds at 64 bytes a vertex (32768 triangles, 131056
vertices now). No level's batch is known to come near either.

Gate on this build (final_run68): kernel 90/532, arena, Jak and level PASS, all
15 levels done with no mismatch. Median frame ms, 400 to 560: beach 16.1,
jungle 41.0, misty 27.6, firecanyon 16.2, village2 30.2, sunken 39.2, swamp
20.4, rolling 15.3, ogre 17.2, village3 25.7, snow 25.4, robocave 41.3,
lavatube 18.7, citadel 31.5, finalboss 15.2. Lowest heap 96624 bytes (snow).
Village 3 was 34.2 before the section above: terrain 8.6 to 1.24 ms, with the
same triangles. The lock costs no measurable frame time.

Seen, not changed here: one logic frame of 51 s, first written down as the
Village 2 warp's. It is the boot's, Jak's art; the warp's is 14.5 s (next
section).

## Loading: one disc command for many sectors (AI-assisted)

Play ELF in Flycast, the frames a load stops the game for:

| load | before | after |
|---|---|---|
| boot into Geyser Rock (2 logic frames) | 51.0 + 7.9 s | 2.3 + 0.9 s |
| first models drawn after it (1 draw) | 2.4 s | 0.3 s |
| warp to Village 2 (1 logic frame) | 14.5 s | 2.5 s |
| Village 2's next long frame | 3.4 s | 0.7 s |

A log of every disc command had the boot at 4083 commands and 68 s, 3770 of
them for one sector, each 16.6 ms whatever its length: KOS sees a command end
at a vertical blank when the drive's interrupt has not said so before. After:
260 commands, 5.0 s.

- **Read-ahead** (cd_lock.c, `--wrap=cdrom_read_sectors_ex`). KOS sends one
  command a sector for any read that is small or not 32-byte aligned, so for
  all of stdio. A short command that goes on where an earlier one ended now
  reads up to 16 sectors of the file. The 32 KB is the KOS heap's, 16 or 8 KB
  when it is short (none under 48 KB free besides), and goes back when its
  last sector is used, the file is closed, or 100 ms pass without a use.
  Without that last rule a file left open held it for good. A model that finds
  no room in the heap has the window freed before its geometry goes to VRAM.
- **Art files read once** (goal_art.c). Validation read each pointer word back
  from the disc: 2761 sectors for JAKART.DGO's 989. The data is now loaded
  where it will stay and validated there; a refused file gives the memory back.
- **Method installs** (goal_runtime.c). Each scanned the 16384 symbols twice
  with checked reads, a third of the CPU time in a level load. Two plain loads
  now pass over a symbol that holds no type, and the types found are written
  without a second scan.

Read-ahead sizes, boot's two frames before the method change: 8 sectors 6.1 s,
16 4.5 s, 32 4.5 s.

The price is a lower heap while a load reads: low water 65000 bytes in Jungle
and 65536 in Sunken, about 80000 in most levels, from about 100000. Village 2,
Citadel and Snow load the same models with as many in VRAM as before.

Gate (final_run70): kernel 90/532, arena, Jak and level PASS, all 15 levels done
with no mismatch, frame times as in the section above (Sunken 38.2, Snow 26.1).
Frame 500 in Village 2 is pixel for pixel the old one; Jungle's differs in its
stars.

Checked on the emulated console: a thread making 716 random runs of small reads
(6.6 MB) against direct reads during the Village 2 warp, no wrong byte.
`test_jak_art` had not compiled since `read_words` was added; it does again and
passes. `test_arena_jak_player`'s boot-tail check fails with the old loader too.

How much of this a console gains is not known: its BIOS may end a command at
the drive's interrupt, not the blank. It still sends a fifteenth of the
commands, and no longer goes back over the art files.
