/* Music from the game's own banks: 989snd's MIDI and AME players on AICA channels (AI-assisted), ISC. */
#ifndef DC_LEVEL_MUSIC_H
#define DC_LEVEL_MUSIC_H
#include <stdint.h>
/* --dump dc_level_music 96 */
typedef struct {
  uint32_t channels,loads,load_errors,missing,spu_bytes,starts,notes,tones;
  uint32_t steals,released,ended,seq_errors,segments,flava,voices,peak_voices;
  uint32_t ticks,last_error,volume,paused;char bank[16];  /* voices: now; last_error: status or AME op | where << 8 */
} dc_level_music_counts;
extern volatile dc_level_music_counts dc_level_music;
/* After snd_stream_init and the effects': reserve the music channels. */
void dc_level_music_init(void);
/* One sound RPC command; 1 if it was music's alone, 0 for the others to see too. */
int dc_level_music_command(int loader,uint16_t command,unsigned char *cmd,uint32_t bytes);
/* Run the sequencer to now (240 Hz ticks); from the sound feed thread. */
void dc_level_music_tick(void);
#endif
