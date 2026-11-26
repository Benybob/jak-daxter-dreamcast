/* Music from the game's own banks: 989snd's MIDI and AME players on AICA channels (AI-assisted), ISC.
 *
 * What the IOP does for Jak 1's music (game/overlord/jak1 srpc.cpp, ssound.cpp;
 * game/sound/989snd midi_handler.cpp, ame_handler.cpp, vagvoice.cpp), with
 * music_seq.py as the reference model:
 *  - load-music (loader 1) reads /cd/MUS/<NAME>.DMB (make_music_bank.py), the
 *    whole file into sound RAM; unload-music (22) frees it;
 *  - while a bank is loaded, the music is not paused and it is not playing,
 *    it starts (RPC_Player's sound 666) and fades in over 64 vblanks;
 *  - the sequencer runs at 989snd's 240 Hz tick with MidiHandler's integer
 *    tick error, running status, controllers 7 and 10, and the 0x75 AME
 *    system message (segments, registers, mute groups, macros); register 0 is
 *    the flava (set-flava, 17), as RPC_Player sets it every frame;
 *  - a note keys every tone of the channel's program that maps it:
 *    MakeVolumeB's volume and pan, AdjustVolToGroup's music master
 *    ((gMusicVol * fade >> 16) * tweak >> 7) squared, and sceSdNote2Pitch;
 *  - the SPU2 ADSR is not in KOS's AICA driver, so each voice's envelope is
 *    a table (adsr_table.py) read every four ticks and applied as volume; a
 *    key-off moves to the release table at the voice's level.
 * MIDI is read from sound RAM through a small line cache; tones, samples and
 * envelopes are read as they are keyed. Runs on the sound feed thread
 * (dc_level_music_tick); commands come on the game's thread; both lock.
 */
#include "level_music.h"
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/aica_comm.h>
#include <dc/sound/sfxmgr.h>
#include <dc/spu.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {VOICES=24,TRACKS=8,SEGMENTS=16,LINES=16,LINE=32,TICK_HZ=240,MICS_PER_TICK=1000000/TICK_HZ,ENV_TICKS=4,
      LOAD_CHUNK=4096,HEADER=80,EVENTS_PER_TICK=4096,CATCH_UP=TICK_HZ};
enum {E_MAGIC=1,E_RANGE,E_STATUS,E_AME,E_TEMPO,E_SEGMENT,E_EVENTS,E_PROGRAM,E_SYSTEM};
typedef struct {uint8_t tones;int8_t vol;int16_t pan;uint16_t first,pad;} dmb_prog;
typedef struct {int8_t vol,note,fine,low,high,pb_low,pb_high,priority;int16_t pan;uint16_t sample,env,flags;} dmb_tone;
typedef struct {uint32_t at,length,loop,divisor;} dmb_sample;
typedef struct {uint32_t on_at,on_n,rel_at,rel_n;} dmb_env;
typedef struct {uint32_t start,tempo;int32_t ppq;uint32_t handle;} dmb_seg;
typedef struct {
  char magic[4];uint32_t word1;int32_t pan;uint32_t tweak;
  uint32_t progs,prog_at,tones,tone_at,samples,sample_at,envs,env_at,segs,seg_at;
  uint32_t midi_at,midi_bytes,aica_at,aica_bytes,pad[2];
} dmb_header;

typedef struct {
  int used,fresh,complete,seg,get_delta;uint8_t status;
  uint32_t start,ptr,tempo;int32_t ppq,repeats,tickerror,tickdelta,ppt,countdown;
  uint8_t mute[16],chanvol[16],prog[16];int16_t chanpan[16];
} track;
typedef struct {
  int chn,used,released,track;uint8_t channel,note;
  uint32_t on_at,on_n,rel_at,rel_n,pos,age,end_tick;
  int16_t left,right;int vol255,pan255;uint16_t level;int sent_vol;
} voice;

static mutex_t lock=MUTEX_INITIALIZER;
static int channels[VOICES],channel_count;
static voice voices[VOICES];
static track tracks[TRACKS];
static dmb_header head;static dmb_seg segs[SEGMENTS];
static uint32_t spu,spu_bytes;static char loaded[9];
static int playing,paused,sound_type,error;
static int32_t m_vol,repeats,flava,music_vol=0x400,fade,fade_dir,tweak=0x80;
static int32_t reg[16],macro[16],group_basis[16];static uint32_t group_at[16];static uint8_t group_n[16];
static uint32_t ticks,age;static uint64_t tick_base_us;
static uint32_t line_tag[LINES];static uint8_t line_data[LINES][LINE] __attribute__((aligned(32)));
static struct {int16_t left,right;} pan_table[181];
extern unsigned char dc_level_load_chunk[];  /* level_sfx.c's: loads are on the game's thread, one at a time */
#define chunk dc_level_load_chunk
volatile dc_level_music_counts dc_level_music;

static void fail(int code,uint32_t where){if(!error){error=code;dc_level_music.last_error=(uint32_t)code|where<<8;++dc_level_music.seq_errors;}}

/* -------- sound RAM -------- */
static uint8_t mbyte(uint32_t at){
  uint32_t tag=at&~(uint32_t)(LINE-1),i=(at/LINE)&(LINES-1);
  if(at<head.midi_at || at>=head.midi_at+head.midi_bytes){fail(E_RANGE,at);return 0xf7;}
  if(line_tag[i]!=tag){spu_memread(line_data[i],spu+tag,LINE);line_tag[i]=tag;}
  return line_data[i][at&(LINE-1)];
}
static uint16_t env_entry(uint32_t at){uint32_t w;spu_memread(&w,spu+(at&~3u),4);return (uint16_t)(at&2?w>>16:w);}
static void record(uint32_t at,void *out,uint32_t bytes){spu_memread(out,spu+at,bytes);}

/* -------- AICA -------- */
static void aica_channel(int chn,uint32_t cmd,uint32_t base,uint32_t length,uint32_t freq,int vol,int pan){
  AICA_CMDSTR_CHANNEL(tmp,c,ch);
  c->cmd=AICA_CMD_CHAN;c->timestamp=0;c->size=AICA_CMDSTR_CHANNEL_SIZE;c->cmd_id=(uint32_t)chn;
  ch->cmd=cmd;ch->base=base;ch->type=AICA_SM_ADPCM;ch->length=length;ch->loop=0;
  ch->loopstart=0;ch->loopend=length;ch->freq=freq;ch->vol=(uint32_t)vol;ch->pan=(uint32_t)pan;
  snd_sh4_to_aica(tmp,c->size);
}
static void stop_voice(voice *v){
  if(!v->used)return;
  aica_channel(v->chn,AICA_CH_CMD_STOP,0,0,44100,0,0);
  v->used=0;
}
static void stop_all(void){int i;for(i=0;i<channel_count;++i)stop_voice(&voices[i]);}

/* -------- volume (vagvoice.cpp MakeVolumeB, AdjustVolToGroup) -------- */
static void build_pan_table(void){
  int i;  /* 989snd's table from 0 to 180, as level_sfx.c's */
  for(i=0;i<91;++i){int16_t front=(int16_t)((i*0x33ff)/0x5a+0xc00);
    pan_table[90-i].left=0x3fff;pan_table[180-i].left=front;pan_table[i].right=front;pan_table[90+i].right=0x3fff;}
}
static void make_volume(voice *v,int velvol,int pan,const dmb_prog *pr,const dmb_tone *t){
  int32_t vol=m_vol*258,total,l,r;
  vol=vol*velvol/0x7f;vol=vol*pr->vol/0x7f;vol=vol*t->vol/0x7f;
  v->left=v->right=0;
  if(vol<=0)return;
  total=pan+t->pan+pr->pan;
  while(total>=360)total-=360;
  while(total<0)total+=360;
  total=total>=270?total-270:total+90;
  if(total<180){l=pan_table[total].left*vol/0x3fff;r=pan_table[total].right*vol/0x3fff;}
  else {r=pan_table[total-180].left*vol/0x3fff;l=pan_table[total-180].right*vol/0x3fff;}
  v->left=(int16_t)l;v->right=(int16_t)r;
}
static int32_t master(void){return ((music_vol*fade)>>16)*tweak>>7;}
static int32_t to_group(int32_t v){
  int sign=v<0?-1:1;
  if(v>=0x7fff)v=0x7ffe;
  v=v*master()/0x400;
  if(v<0)v=-v;
  return (int32_t)((int64_t)v*v/0x7ffe)*sign;
}
static void voice_level(voice *v){
  int32_t l=to_group(v->left),r=to_group(v->right);
  if(l<0)l=-l;
  if(r<0)r=-r;
  v->vol255=(l>r?l:r)>>7;if(v->vol255>255)v->vol255=255;
  v->pan255=l+r?(int)(r*255/(l+r)):128;
}
static int out_vol(const voice *v){return paused?0:(int)((v->vol255*(int32_t)v->level)>>15);}
static void send_vol(voice *v,int force){
  int vol=out_vol(v);
  if(!force && vol==v->sent_vol)return;
  v->sent_vol=vol;
  aica_channel(v->chn,AICA_CH_CMD_UPDATE|AICA_CH_UPDATE_SET_VOL|AICA_CH_UPDATE_SET_PAN,0,0,0,vol,v->pan255);
}

/* -------- voices -------- */
static voice *take_voice(void){
  int i;voice *best=NULL;
  for(i=0;i<channel_count;++i)if(!voices[i].used)return &voices[i];
  for(i=0;i<channel_count;++i)if(voices[i].released && (!best || voices[i].level<best->level))best=&voices[i];
  if(!best)for(i=0;i<channel_count;++i)if(!best || voices[i].age<best->age)best=&voices[i];
  ++dc_level_music.steals;stop_voice(best);
  return best;
}
static uint32_t frequency(const dmb_tone *t,int note){
  /* sceSdNote2Pitch: the centre fine raises the pitch; 48 kHz for these
   * banks' tones (centre note < 0), 44.1 kHz for a PS1 note */
  int32_t centre=t->note<0?-t->note:t->note,base=t->note>=0?44100:48000;
  int32_t steps=(note<<7)-(centre<<7)+t->fine;
  return (uint32_t)(base*powf(2.f,(float)steps/(12.f*128.f))+.5f);
}
static void key_tone(int ti,track *tr,int ch,int note,int vel,const dmb_prog *pr,const dmb_tone *t){
  dmb_sample s;dmb_env e;voice *v;uint32_t freq,aica_freq;int pan;
  if(t->sample>=head.samples || t->env>=head.envs){fail(E_PROGRAM,(uint32_t)t->sample);return;}
  record(head.sample_at+16u*t->sample,&s,16);record(head.env_at+16u*t->env,&e,16);
  if(!s.length || !s.divisor)return;
  v=take_voice();
  memset(v,0,sizeof *v);v->chn=channels[v-voices];v->used=1;v->track=ti;v->channel=(uint8_t)ch;v->note=(uint8_t)note;
  v->on_at=e.on_at;v->on_n=e.on_n;v->rel_at=e.rel_at;v->rel_n=e.rel_n;v->age=++age;
  pan=tr->chanpan[ch];if(pan>=360)pan-=360;     /* + m_pan, 0: RPC_Player sets it every frame */
  make_volume(v,vel*tr->chanvol[ch]/0x7f,pan,pr,t);voice_level(v);
  v->pos=e.on_n>1;v->level=e.on_n?env_entry(e.on_at+2u*v->pos):0;  /* entry 0 is the level at key-on, 0 */
  freq=frequency(t,note);
  v->end_tick=ticks+(uint32_t)((uint64_t)s.length*s.divisor*TICK_HZ/(freq?freq:1))+1u;
  aica_freq=freq/s.divisor;
  if(aica_freq<173)aica_freq=173;
  if(aica_freq>88200)aica_freq=88200;
  v->sent_vol=out_vol(v);
  aica_channel(v->chn,AICA_CH_CMD_START,spu+head.aica_at+s.at,s.length,aica_freq,v->sent_vol,v->pan255);
  ++dc_level_music.tones;
}
static void note_on(int ti,int ch,int note,int vel){
  track *tr=&tracks[ti];dmb_prog pr;dmb_tone t;uint32_t k;
  if(tr->prog[ch]>=head.progs){fail(E_PROGRAM,tr->prog[ch]);return;}
  record(head.prog_at+8u*tr->prog[ch],&pr,8);
  ++dc_level_music.notes;
  for(k=0;k<pr.tones && pr.first+k<head.tones;++k){
    record(head.tone_at+16u*(pr.first+k),&t,16);
    if(note>=t.low && note<=t.high)key_tone(ti,tr,ch,note,vel,&pr,&t);
  }
}
static void key_off(voice *v){
  uint32_t lo=0,hi=v->rel_n;
  if(v->released)return;
  v->released=1;++dc_level_music.released;
  /* the release is autonomous: continue it from the first entry at or below this level */
  while(lo<hi){uint32_t mid=(lo+hi)/2;if(env_entry(v->rel_at+2u*mid)<=v->level)hi=mid;else lo=mid+1;}
  v->pos=lo;
  if(lo<v->rel_n)v->level=env_entry(v->rel_at+2u*lo);else v->level=0;
}
static void note_off(int ti,int ch,int note){
  int i;
  for(i=0;i<channel_count;++i){voice *v=&voices[i];
    if(v->used && v->track==ti && v->channel==ch && v->note==note)key_off(v);}
}
static void stop_track(int ti){
  int i;
  tracks[ti].complete=1;
  for(i=0;i<channel_count;++i)if(voices[i].used && voices[i].track==ti)stop_voice(&voices[i]);  /* ~MidiHandler */
}
/* Every four ticks: each voice's envelope, its sample's end, the fade. */
static void run_voices(void){
  int i;
  for(i=0;i<channel_count;++i){voice *v=&voices[i];uint32_t n,at;
    if(!v->used)continue;
    if((int32_t)(ticks-v->end_tick)>=0){stop_voice(v);++dc_level_music.ended;continue;}
    ++v->pos;
    n=v->released?v->rel_n:v->on_n;at=v->released?v->rel_at:v->on_at;
    if(v->pos<n)v->level=env_entry(at+2u*v->pos);
    if(v->released && v->pos>=n && !v->level){stop_voice(v);++dc_level_music.ended;continue;}
    send_vol(v,0);
  }
}
static void set_fade(int32_t f){
  int i;fade=f;
  for(i=0;i<channel_count;++i)if(voices[i].used){voice_level(&voices[i]);send_vol(&voices[i],0);}
  dc_level_music.volume=(uint32_t)master();
}

/* -------- MidiHandler -------- */
static int start_track(int seg){
  int i,k;track *t=NULL;
  if(seg<0 || seg>=(int)head.segs || seg>=SEGMENTS){fail(E_SEGMENT,(uint32_t)seg);return 0;}
  for(i=0;i<TRACKS;++i)if(tracks[i].used && tracks[i].seg==seg)return 1;
  for(i=0;i<TRACKS && !t;++i)if(!tracks[i].used)t=&tracks[i];
  if(!t){fail(E_SEGMENT,(uint32_t)seg|0x80u);return 0;}
  memset(t,0,sizeof *t);
  t->used=1;t->fresh=1;t->seg=seg;t->get_delta=1;t->repeats=repeats;
  t->start=t->ptr=segs[seg].start;t->tempo=segs[seg].tempo;t->ppq=segs[seg].ppq;
  for(k=0;k<16;++k)t->chanvol[k]=0x7f;
  ++dc_level_music.segments;
  return 1;
}
static uint32_t vlq(track *t){
  uint32_t out=0;uint8_t b;int n=0;
  do{b=mbyte(t->ptr++);out=(out<<7)|(b&0x7f);}while((b&0x80) && ++n<4);
  return out;
}
static void new_delta(track *t){
  uint32_t delta=vlq(t);int32_t q;int64_t td;
  q=t->ppq?(int32_t)(t->tempo/(uint32_t)t->ppq):0;
  if(q<=0){fail(E_TEMPO,t->ptr);t->complete=1;return;}
  t->ppt=100*MICS_PER_TICK/q;
  td=100*(int64_t)delta+t->tickerror;
  if(td<0 || td<t->ppt/2){t->tickerror=(int32_t)td;td=0;}
  t->tickdelta=(int32_t)td;
  if(td){
    t->countdown=(int32_t)(((td/100)*(int64_t)t->tempo/t->ppq-1+MICS_PER_TICK)/MICS_PER_TICK);
    t->tickerror=(int32_t)(td-(int64_t)t->ppt*t->countdown);
  }
}

/* -------- AmeHandler::RunAME -------- */
static int ame_size(uint8_t op){
  switch(op){case 0x0:case 0x1:case 0x2:case 0x3:case 0xC:case 0xD:case 0xE:case 0x10:case 0x11:case 0x12:case 0x14:case 0x15:return 1;
  case 0x6:case 0x7:case 0x13:case 0x16:return 2;default:return 0;}
}
static void stop_segment(int seg){int i;for(i=0;i<TRACKS;++i)if(tracks[i].used && tracks[i].seg==seg)stop_track(i);}
static int ame_run(int ti,uint32_t *ps,int depth){
  uint32_t s=*ps;int skip=0,done=0,cont=1,excite=0;  /* GlobalExcite: 0 in Jak 1 */
  if(depth>4){fail(E_AME,s);return 0;}
  while(!done && !error){
    uint8_t op=mbyte(s++);
    if(op==0x4){if(skip==1)skip=2;}
    else if(op==0x5){if(skip==2)skip=0;}
    else if(op==0xB){uint8_t m=mbyte(s);macro[m&15]=(int32_t)(s+1);while(!error && mbyte(s)!=0xf7)++s;++s;}
    else if(op==0xF){
      if(skip){while(!error && mbyte(s)!=0x7f)++s;++s;if(skip==1)skip=0;}
      else {uint8_t g=mbyte(s)&15;group_basis[g]=mbyte(s+1);s+=2;group_at[g]=s;group_n[g]=0;
        while(!error && mbyte(s)!=0xf7){s+=3;++group_n[g];}
        ++s;}
    } else {
      int size=ame_size(op);int32_t a,b;
      if(!size){fail(E_AME,op|(s-1)<<8);break;}
      if(skip){if(skip==1)skip=0;}
      else {
        a=mbyte(s);b=size==2?mbyte(s+1):0;
        switch(op){
        case 0x0:if(excite<=a+1)skip=1;break;
        case 0x1:if(excite!=a+1)skip=1;break;
        case 0x2:if(excite>a+1)skip=1;break;
        case 0x3:stop_segment(a);break;
        case 0x6:if(reg[a&15]>b-1)skip=1;break;
        case 0x7:if(reg[a&15]<b+1)skip=1;break;
        case 0xC:{uint32_t m=(uint32_t)macro[a&15];if(!ame_run(ti,&m,depth+1)){cont=0;done=1;}}break;
        case 0xD:cont=0;done=1;start_track(reg[a&15]-1);break;
        case 0xE:start_track(reg[a&15]-1);break;
        case 0x10:{int g=a&15,k;int32_t comp=group_basis[g]==0?excite:reg[(group_basis[g]-1)&15];
          for(k=0;k<group_n[g];++k){uint32_t at=group_at[g]+3u*k;int ch=mbyte(at)&15;
            int lo=(int8_t)mbyte(at+1),hi=(int8_t)mbyte(at+2);
            tracks[ti].mute[ch]=comp<lo || comp>hi;}}break;
        case 0x11:cont=0;done=1;start_track(a);break;
        case 0x12:start_track(a);break;
        case 0x13:reg[a&15]=b;break;
        case 0x14:if(reg[a&15]<0x7f)++reg[a&15];break;
        case 0x15:if(reg[a&15]>0)--reg[a&15];break;
        case 0x16:if(reg[a&15]!=b)skip=1;break;
        }
      }
      s+=(uint32_t)size;
    }
    if(mbyte(s)==0xf7){++s;done=1;}
  }
  *ps=s;
  return cont && !error;
}

/* -------- MidiHandler::Step -------- */
static void step(int ti){
  track *t=&tracks[ti];int events=0;
  if(t->get_delta){new_delta(t);t->get_delta=0;}
  else --t->countdown;
  while(!t->countdown && !t->complete && !error){
    uint8_t hi,ch,b0,b1;
    if(++events>EVENTS_PER_TICK){fail(E_EVENTS,t->ptr);break;}
    if(mbyte(t->ptr)&0x80)t->status=mbyte(t->ptr++);
    hi=t->status>>4;ch=t->status&15;b0=mbyte(t->ptr);b1=mbyte(t->ptr+1);
    switch(hi){
    case 0x8:note_off(ti,ch,b0);t->ptr+=2;break;
    case 0x9:if(!b1)note_off(ti,ch,b0);else if(!t->mute[ch])note_on(ti,ch,b0,b1);t->ptr+=2;break;
    case 0xB:if(b0==7)t->chanvol[ch]=b1;
      else if(b0==10)t->chanpan[ch]=(int16_t)(b1>=64?90*(b1-64)/63:90*b1/64+270);
      t->ptr+=2;break;
    case 0xC:t->prog[ch]=b0;t->ptr+=1;break;
    case 0xD:note_off(ti,ch,b0);t->ptr+=1;break;   /* 989snd keys off on channel pressure */
    case 0xE:t->ptr+=2;break;                      /* no bends in Jak 1's music */
    case 0xF:
      if(t->status==0xFF){
        if(b0==0x2f){t->ptr=t->start;if(--t->repeats==0)t->complete=1;if(t->repeats<0)t->repeats=0;}
        else {
          if(b0==0x51){t->tempo=(uint32_t)mbyte(t->ptr+2)<<16|(uint32_t)mbyte(t->ptr+3)<<8|mbyte(t->ptr+4);
            if(t->ppq && t->tempo/(uint32_t)t->ppq)t->ppt=100*MICS_PER_TICK/(int32_t)(t->tempo/(uint32_t)t->ppq);}
          t->ptr+=(uint32_t)b1+2u;
        }
      } else if(t->status==0xF0){
        if(b0!=0x75 || sound_type!=5){fail(E_SYSTEM,t->ptr);break;}
        ++t->ptr;
        if(!ame_run(ti,&t->ptr,0))t->complete=1;
      } else fail(E_STATUS,t->status|t->ptr<<8);
      break;
    default:fail(E_STATUS,t->status|t->ptr<<8);
    }
    if(!t->complete && !error)new_delta(t);
  }
}
static void run_tick(void){
  int i,live=0;
  reg[0]=flava;
  for(i=0;i<TRACKS;++i)tracks[i].fresh=0;
  for(i=0;i<TRACKS;++i){
    if(!tracks[i].used || tracks[i].fresh)continue;
    if(!tracks[i].complete)step(i);
    if(error){error=0;tracks[i].complete=1;}
    if(tracks[i].complete){stop_track(i);tracks[i].used=0;}
  }
  for(i=0;i<TRACKS;++i)live|=tracks[i].used;
  if(!live)playing=0;   /* RPC_Player starts it again */
}

/* -------- the overlord's side -------- */
static void stop_music(void){int i;stop_all();for(i=0;i<TRACKS;++i)tracks[i].used=0;playing=0;}
static void start_music(void){
  stop_music();
  memset(reg,0,sizeof reg);memset(macro,0,sizeof macro);memset(group_basis,0,sizeof group_basis);memset(group_n,0,sizeof group_n);
  playing=1;fade_dir=1;set_fade(0);
  m_vol=(int8_t)(head.word1>>8);if(m_vol>127)m_vol=127;if(m_vol<0)m_vol=0;   /* (0x400 * Vol) >> 10 */
  repeats=(int8_t)(head.word1>>16);sound_type=(int)(head.word1&0xff);
  if(!start_track(0)){playing=0;return;}
  ++dc_level_music.starts;
}
static void unload(void){
  stop_music();
  if(spu)snd_mem_free(spu);
  spu=0;spu_bytes=0;loaded[0]=0;dc_level_music.bank[0]=0;
}
static void bank_name(char out[9],const unsigned char *name){
  int i;for(i=0;i<8 && name[i] && name[i]!=' ';++i)out[i]=(char)(name[i]>='a'&&name[i]<='z'?name[i]-32:name[i]);
  out[i]=0;
}
static void load(const unsigned char *name){
  char stem[9],path[32];file_t fd;uint32_t at,left,bytes;
  bank_name(stem,name);
  unload();
  snprintf(path,sizeof path,"/cd/MUS/%s.DMB",stem);
  if((fd=fs_open(path,O_RDONLY))<0){++dc_level_music.missing;return;}
  bytes=(uint32_t)fs_total(fd);
  if(fs_read(fd,&head,HEADER)!=HEADER || memcmp(head.magic,"DMB1",4) || head.aica_at+head.aica_bytes!=bytes ||
     !head.segs || head.segs>SEGMENTS || ((head.word1&0xff)!=4 && (head.word1&0xff)!=5) ||
     fs_seek(fd,0,SEEK_SET)<0 || !(spu=snd_mem_malloc(bytes))){
    fs_close(fd);spu=0;++dc_level_music.load_errors;dc_level_music.last_error=E_MAGIC;return;}
  for(at=0,left=bytes;left;){
    uint32_t n=left<LOAD_CHUNK?left:LOAD_CHUNK;
    if(fs_read(fd,chunk,n)!=(ssize_t)n)break;
    spu_memload(spu+at,chunk,(n+3u)&~3u);at+=n;left-=n;
  }
  fs_close(fd);
  if(at!=bytes){unload();++dc_level_music.load_errors;return;}
  spu_bytes=bytes;memcpy(loaded,stem,sizeof stem);
  record(head.seg_at,segs,16u*head.segs);
  memset(line_tag,0xff,sizeof line_tag);
  tweak=(int32_t)head.tweak;
  ++dc_level_music.loads;dc_level_music.spu_bytes=bytes;
  memcpy((void *)dc_level_music.bank,stem,sizeof stem);
}

static int32_t s32(const unsigned char *p){int32_t v;memcpy(&v,p,4);return v;}
int dc_level_music_command(int loader,uint16_t command,unsigned char *cmd,uint32_t bytes){
  int handled=0;
  if(bytes<16)return 0;
  mutex_lock(&lock);
  if(loader && command==1 && bytes>=32){load(cmd+16);handled=1;}          /* load-music */
  else if(loader && command==22){unload();handled=1;}                     /* unload-music */
  else if(!loader)switch(command){
  case 17:flava=cmd[4];dc_level_music.flava=(uint32_t)flava;handled=1;break;   /* set-flava */
  case 8:if(cmd[4]&2){int i;music_vol=s32(cmd+8);                         /* set-master-volume */
      for(i=0;i<channel_count;++i)if(voices[i].used){voice_level(&voices[i]);send_vol(&voices[i],0);}
      dc_level_music.volume=(uint32_t)master();}break;
  case 9:if(cmd[4]&2 && !paused){int i;paused=1;for(i=0;i<channel_count;++i)if(voices[i].used)send_vol(&voices[i],1);}break;
  case 11:if(cmd[4]&2 && paused){int i;paused=0;
      for(i=0;i<channel_count;++i)if(voices[i].used)send_vol(&voices[i],1);}break;
  case 10:if(cmd[4]&2)stop_music();break;                                /* stop-group: KillSoundsInGroup */
  }
  dc_level_music.paused=(uint32_t)paused;
  mutex_unlock(&lock);
  return handled;
}

void dc_level_music_tick(void){
  uint32_t now,i,n=0;
  if(!channel_count)return;
  mutex_lock(&lock);
  now=(uint32_t)((timer_us_gettime64()-tick_base_us)*TICK_HZ/1000000u);
  if(paused || !spu){ticks=now;mutex_unlock(&lock);return;}
  if(!playing)start_music();
  if(now-ticks>CATCH_UP)ticks=now-CATCH_UP;
  while(ticks<now && spu){
    ++ticks;
    if(playing)run_tick();
    if(!(ticks%ENV_TICKS)){
      if(fade_dir>0){int32_t f=fade+0x10000/64;if(f>=0x10000){f=0x10000;fade_dir=0;}set_fade(f);}
      run_voices();
    }
  }
  for(i=0;i<(uint32_t)channel_count;++i)n+=voices[i].used;
  dc_level_music.voices=n;if(n>dc_level_music.peak_voices)dc_level_music.peak_voices=n;
  dc_level_music.ticks=ticks;
  mutex_unlock(&lock);
}

void dc_level_music_init(void){
  int i;
  if(channel_count)return;
  build_pan_table();
  for(i=0;i<VOICES;++i){int c=snd_sfx_chn_alloc();if(c<0)break;channels[channel_count]=c;voices[channel_count++].chn=c;}
  dc_level_music.channels=(uint32_t)channel_count;
  tick_base_us=timer_us_gettime64();
}
