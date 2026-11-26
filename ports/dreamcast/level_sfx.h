/* Sound effects from the game's SFX banks on AICA channels (AI-assisted), ISC. */
#ifndef DC_LEVEL_SFX_H
#define DC_LEVEL_SFX_H
#include <stdint.h>
/* --dump dc_level_sfx 68 */
typedef struct {
  uint32_t channels,banks_loaded,spu_bytes,missing,load_errors,plays,unknown,started;
  uint32_t tones,no_channel,voice_full,sound_full,ear_updates,active_sounds,active_voices,looping_voices;  /* the last three: now */
  uint32_t releases;  /* voices keyed off into their release */
} dc_level_sfx_counts;
extern volatile dc_level_sfx_counts dc_level_sfx;
/* After snd_stream_init: reserve the effect channels. */
void dc_level_sfx_init(void);
/* One sound RPC command (sound-command number, its bytes); 1 if it was an
 * effect's, 0 for the caller to handle (dialogue, unknown ids). */
int dc_level_sfx_command(uint16_t command,unsigned char *cmd,uint32_t bytes);
/* Run grains to now (240 Hz ticks); from the sound feed thread. */
void dc_level_sfx_tick(void);
void dc_level_sfx_summary(dc_level_sfx_counts *out);
#endif
