/* The level ELF's text: HUD counters and menus (AI-assisted), ISC.
 *
 * The original draw-string (mips2c, font.gc) lays a string out and writes it
 * to a DMA buffer as GS packets: per glyph an A+D TEX0 write that picks one of
 * the four font images (12 or 24 pixel, low or high nibble), then a 4-vertex
 * tri-strip of ST, RGBAQ and XYZF2. dc_level_hud_install puts a native in
 * front of it that writes a marker (1 to 4) into *font-work*'s four TEX0
 * templates, which every glyph packet copies, calls the original and records
 * the range of the buffer it wrote. dc_level_hud_draw reads those ranges back
 * and draws each strip with FONTS.DSK (make_font_textures.py), on top of the
 * frame. Layout, colours, shadows and justification are the original's.
 * --dump dc_level_hud_metrics 64 */
#ifndef DC_LEVEL_HUD_H
#define DC_LEVEL_HUD_H
#include <stdint.h>
#include "goal_runtime.h"
#include "goal_module.h"

typedef struct {
  uint32_t strings,dropped,frames,glyphs,last_glyphs,max_glyphs,bad_tags,no_font;
  uint32_t textures,texture_bytes,load_failures,draw_us;
  float min_x,min_y,max_x,max_y;  /* this frame's GS vertex range, 1/16 pixels removed */
  uint32_t ranges,last_before,last_after,last_buf;  /* recorded ranges; the last call's buffer base around it */
} dc_level_hud_metrics_t;
extern volatile dc_level_hud_metrics_t dc_level_hud_metrics;

/* Native draw-string in front of the original; 0 when it is not there. */
int dc_level_hud_install(dc_goal_runtime *rt,dc_goal_cache_sync sync);
/* FONTS.DSK into VRAM; 0 on a malformed file. */
int dc_level_hud_open(const char *path);
/* This frame's text, in the translucent list (it is open), over everything. */
int dc_level_hud_draw(dc_goal_runtime *rt);
/* The screen fade (settings.gc bg-a, the PS2's PCRTC merge) as a full-screen
 * quad over everything, in the translucent list; nothing when there is none. */
int dc_level_fade_draw(dc_goal_runtime *rt);
#endif
