/* Sound effects: the game's SFX banks played on AICA channels (AI-assisted), ISC.
 *
 * The IOP side of Jak 1's sound, as OpenGOAL's overlord (game/overlord/jak1
 * srpc.cpp, common/ssound.cpp) and 989snd (sfxgrain.cpp, vagvoice.cpp) do it:
 *  - load-bank reads /cd/SFX/<NAME>.DSB (make_sound_bank.py): its tables into
 *    the KOS heap and its AICA ADPCM samples into sound RAM;
 *  - play finds the name in the loaded banks, works out volume from the
 *    distance between the ear and the sound's trans and its falloff
 *    (CalculateFalloffVolume) and pan from the camera's angle
 *    (CalculateAngle), and starts the sound's grains: each TONE keys an AICA
 *    channel after its delay, RAND_PLAY picks one of the runs after it
 *    (Jak 1's banks have no other grain);
 *  - set-ear-trans moves the ear and updates every playing sound's volume
 *    and pan; set-param, stop, pause, continue, master volume and falloff
 *    curves as the overlord.
 * Grains run at 989snd's 240 Hz tick, on the dialogue feed thread
 * (dc_level_sfx_tick from level_sound.c). The RPC handler runs on the game's
 * thread; both hold the sound lock.
 */
#include "level_sfx.h"
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/aica_comm.h>
#include <dc/sound/sfxmgr.h>
#include <dc/spu.h>
#include <math.h>
#include <zlib.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {BANKS=4,SOUNDS=48,VOICES=24,VOICES_PER_SOUND=6,TICK_HZ=240,LOAD_CHUNK=4096};
enum {GROUPS=8,ENV_TICKS=4};
enum {RELEASING=0xffffffffu};  /* channel_owner of a voice keyed off after its sound stopped */
typedef struct {int8_t vol,group;int16_t pan;uint16_t first,grains;int8_t limit;uint8_t pad0;uint16_t flags,pad;uint32_t falloff;} __attribute__((packed)) dsb_sound;
typedef struct {uint8_t type;int8_t vol;int16_t pan;int32_t delay;int8_t note,fine;uint16_t sample;int8_t pb_low,pb_high;uint16_t env;} __attribute__((packed)) dsb_grain;
typedef struct {uint32_t on_at,on_n,rel_at,rel_n;} dsb_env;
typedef struct {uint32_t at,length,loop,divisor;} dsb_sample;  /* divisor: make_sound_bank.fit */
/* The whole .DSB is in sound RAM: tables and samples. Main RAM keeps a CRC
 * of each sound's name (1,844 bytes for common, not its 33,824 bytes of
 * tables, which the boot's KOS heap did not have); a played sound keeps its
 * record, and grains and samples are read over G2 as they are reached. */
typedef struct bank_s {
  char name[16];uint32_t sounds,spu,spu_bytes,sound_at,grain_at,sample_at,aica_at,envs,env_at;uint32_t *hash;
} bank;
typedef struct {int32_t x,y,z;} vec3w;
typedef struct {
  uint32_t id;const bank *b;uint32_t index;dsb_sound d;int active,paused;
  uint32_t next,stop_at;int32_t countdown,skip_after,skip;      /* grain cursor; RAND_PLAY's run */
  uint16_t mask;int16_t pm,bend,fo_min,fo_max;int8_t fo_curve;int32_t volume;vec3w trans;uint8_t group;
  int32_t vol,pan;                                               /* the overlord's, 0..0x400 and degrees */
  int chn[VOICES_PER_SOUND];uint32_t ends[VOICES_PER_SOUND];int8_t tone_vol[VOICES_PER_SOUND];int16_t tone_pan[VOICES_PER_SOUND];
} sound;

static void read_record(const bank *b,uint32_t at,uint32_t index,void *out){spu_memread(out,b->spu+at+16u*index,16);}
static mutex_t lock=MUTEX_INITIALIZER;
static bank banks[BANKS];
static sound sounds[SOUNDS];
static int channels[VOICES],channel_count;
static uint32_t channel_owner[VOICES];  /* 1 + the sound slot keying it, 0 free, or RELEASING */
/* Each channel's envelope (adsr_table.py's tables in sound RAM): the SPU2
 * ADSR is not in KOS's AICA driver, so the level is read every four ticks
 * and sent as volume; vol is the voice's volume before it. */
typedef struct {const struct bank_s *b;uint32_t on_at,on_n,rel_at,rel_n,pos,end;uint16_t level;uint8_t released;int vol,pan,sent;} voice_env;
static voice_env envs[VOICES];
static uint32_t ticks;uint64_t tick_base_us;
static vec3w ear,cam;static int32_t cam_angle;
static int32_t master[GROUPS]={0x400,0x400,0x400,0x400,0x400,0x400,0x400,0x400};
static struct {int32_t a,b,c,d;} curves[16];
static struct {int16_t left,right;} pan_table[361];
unsigned char dc_level_load_chunk[LOAD_CHUNK] __attribute__((aligned(32)));  /* music loads through it too */
#define chunk dc_level_load_chunk
volatile dc_level_sfx_counts dc_level_sfx;

static const uint16_t sqrt_table[256]={
#include "level_sfx_sqrt.inc"
};
static const uint8_t atan_table[257]={
#include "level_sfx_atan.inc"
};

/* -------- the overlord's arithmetic (common/ssound.cpp) -------- */
static int32_t angle_of(const vec3w *t){
  int32_t dx=cam.x-t->x,dz=cam.z-t->z,lx=dx<0?-dx:dx,lz=dz<0?-dz:dz,a;
  if(!lx && !lz)return 0;
  if(lz>=lx){a=atan_table[((int64_t)lx<<8)/lz];
    if(dz>=0){if(dx<0)a=360-a;} else if(dx>=0)a=180-a; else a+=180;}
  else {a=atan_table[((int64_t)lz<<8)/lx];
    if(dx>=0)a=dz>=0?90-a:a+90; else a=dz>=0?a+270:270-a;}
  return (a-cam_angle+720)%360;
}
static int32_t falloff_volume(const vec3w *p,int32_t volume,int32_t curve,int32_t fo_min,int32_t fo_max){
  int32_t xd,yd,zd,min=fo_min<<8,max=fo_max<<8,v=0;
  if(curve==0)return volume;
  xd=abs(ear.x-p->x);yd=abs(ear.y-p->y);zd=abs(ear.z-p->z);
  if(xd<=max && yd<=max && zd<=max){
    uint32_t d2;int32_t steps=0;
    while(max>0x7fff){max>>=1;min>>=1;xd>>=1;yd>>=1;zd>>=1;}
    d2=(uint32_t)(xd*xd)+(uint32_t)(yd*yd)+(uint32_t)(zd*zd);
    if(d2){while(!(d2&0xc0000000u)){++steps;d2<<=2;}steps=sqrt_table[d2>>24]>>(steps&31);}
    v=volume;
    if(min<steps){
      uint32_t diff=(uint32_t)(steps-min);
      if(steps<max){
        steps=max-min;
        while(diff>0xffff){steps>>=1;diff>>=1;}
        diff=(diff<<16)/(uint32_t)steps;
        if(diff!=0x10000){
          int64_t n=((int64_t)diff*diff)>>16;
          n=((int64_t)curves[curve].d*0x10000+(int64_t)curves[curve].c*diff+(int64_t)curves[curve].b*n+
             (int64_t)curves[curve].a*((n*diff)>>16))>>12;
          if(n<0)n=0;else if(n>0x10000)n=0x10000;
          v=(int32_t)((n*volume)>>16);
        }
      } else v=0;
    }
  }
  if(curve==11 && v<0x180)v=0x180;
  return v;
}
static void set_curve(int32_t c,int32_t falloff,int32_t ease){
  if(c<0||c>=16)return;
  curves[c].a=ease*2;curves[c].b=falloff-3*ease;curves[c].c=ease-falloff-0x1000;curves[c].d=0x1000;
}
static void build_pan_table(void){
  int i;
  for(i=0;i<91;++i){
    int16_t front=(int16_t)((i*0x33ff)/0x5a+0xc00),rear_right=(int16_t)((i*-0x2800)/0x5a+0x3400),
            rear_left=(int16_t)((i*-0xbff)/0x5a+0x3fff);
    pan_table[90-i].left=0x3fff;pan_table[180-i].left=front;pan_table[270-i].left=rear_right;pan_table[360-i].left=rear_left;
    pan_table[i].right=front;pan_table[90+i].right=0x3fff;pan_table[180+i].right=rear_left;pan_table[270+i].right=rear_right;
  }
}

/* -------- 989snd's voice volume (vagvoice.cpp MakeVolume) to AICA -------- */
static void voice_level(const sound *s,int8_t tone_vol,int16_t tone_pan,int *vol255,int *pan255){
  /* the block sound: (app * sfx vol) >> 10, then 127 * that * tone vol, scaled to 16 bits */
  int32_t cur=((s->vol*s->d.vol)>>10),v,p,l,r;
  if(cur<0)cur=0;else if(cur>127)cur=127;
  v=127*258;v=v*cur/0x7f;v=v*(tone_vol<0?0:tone_vol)/0x7f;
  p=(s->pan+tone_pan)%360;if(p<0)p+=360;
  p=p>=270?p-270:p+90;
  if(p<180){l=pan_table[p].left*v/0x3fff;r=pan_table[p].right*v/0x3fff;}
  else {r=pan_table[p-180].left*v/0x3fff;l=pan_table[p-180].right*v/0x3fff;}
  if(l<0)l=-l;
  if(r<0)r=-r;
  {int g=s->d.group;int32_t m=master[g>=0 && g<GROUPS?g:0];  /* AdjustVolToGroup: the SFX's VolGroup, squared */
   if(l>0x7ffe)l=0x7ffe;
   if(r>0x7ffe)r=0x7ffe;
   l=l*m/0x400;r=r*m/0x400;l=(int32_t)((int64_t)l*l/0x7ffe);r=(int32_t)((int64_t)r*r/0x7ffe);}
  *vol255=(l>r?l:r)>>7;if(*vol255>255)*vol255=255;
  *pan255=l+r?(int)(r*255/(l+r)):128;
}
static uint32_t frequency(const dsb_grain *g,const sound *s){
  /* sceSdNote2Pitch: 0x1000 is the sample's own rate, 48 kHz (44.1 kHz for a
   * PS1 note, centre note >= 0); block sounds start at note 60 */
  int32_t centre=g->note<0?-g->note:g->note,steps,base=g->note>=0?44100:48000;
  int32_t pb=s->bend>=0?g->pb_high*((int32_t)s->bend<<7)/0x7fff:g->pb_low*((int32_t)s->bend<<7)/0x8000;
  steps=(60<<7)+s->pm+pb-(centre<<7)+g->fine;  /* the centre fine raises the pitch */
  return (uint32_t)(base*powf(2.f,(float)steps/(12.f*128.f))+.5f);
}

static void aica_channel(int chn,uint32_t cmd,uint32_t base,uint32_t length,int loop,uint32_t loop_start,uint32_t freq,int vol,int pan){
  AICA_CMDSTR_CHANNEL(tmp,c,ch);
  c->cmd=AICA_CMD_CHAN;c->timestamp=0;c->size=AICA_CMDSTR_CHANNEL_SIZE;c->cmd_id=(uint32_t)chn;
  ch->cmd=cmd;ch->base=base;ch->type=AICA_SM_ADPCM;ch->length=length;ch->loop=loop;
  ch->loopstart=loop?loop_start:0;ch->loopend=length;ch->freq=freq;ch->vol=(uint32_t)vol;ch->pan=(uint32_t)pan;
  snd_sh4_to_aica(tmp,c->size);
}
static int slot_of(int chn){int i;for(i=0;i<channel_count;++i)if(channels[i]==chn)return i;return -1;}
static uint16_t env_entry(const bank *b,uint32_t at){uint32_t w;spu_memread(&w,b->spu+(at&~3u),4);return (uint16_t)(at&2?w>>16:w);}
static int env_vol(const voice_env *v){return (int)((v->vol*(int32_t)v->level)>>15);}
static void stop_channel(int i){
  aica_channel(channels[i],AICA_CH_CMD_STOP,0,0,0,0,44100,0,0);
  channel_owner[i]=0;envs[i].b=NULL;
}
/* A voice stops at once: its sample ended, or its bank goes. */
static void release(sound *s,int k){
  int i,chn=s->chn[k];
  if(chn<0)return;
  if((i=slot_of(chn))>=0)stop_channel(i);
  s->chn[k]=-1;
}
/* KeyOff: the voice leaves its sound and plays its release from the entry
 * at its level (BlockSoundHandler::Stop); one with no release stops. */
static void key_off(sound *s,int k){
  int i,chn=s->chn[k];voice_env *v;uint32_t lo=0,hi;
  if(chn<0 || (i=slot_of(chn))<0)return;
  v=&envs[i];hi=v->rel_n;
  if(hi<2 || !v->level || s->paused || !v->b){release(s,k);return;}
  while(lo<hi){uint32_t mid=(lo+hi)/2;if(env_entry(v->b,v->rel_at+2u*mid)<=v->level)hi=mid;else lo=mid+1;}
  if(lo>=v->rel_n){release(s,k);return;}
  v->released=1;v->pos=lo;v->level=env_entry(v->b,v->rel_at+2u*lo);v->end=s->ends[k];
  channel_owner[i]=RELEASING;s->chn[k]=-1;++dc_level_sfx.releases;
}
static void stop_sound(sound *s,int at_once){
  int k;for(k=0;k<VOICES_PER_SOUND;++k)if(at_once)release(s,k);else key_off(s,k);
  s->active=0;s->id=0;
}
static int take_channel(uint32_t slot){
  int i,best=-1;
  for(i=0;i<channel_count;++i)if(!channel_owner[i]){channel_owner[i]=slot+1u;return i;}
  for(i=0;i<channel_count;++i)if(channel_owner[i]==RELEASING && (best<0 || envs[i].level<envs[best].level))best=i;
  if(best>=0){stop_channel(best);channel_owner[best]=slot+1u;return best;}
  ++dc_level_sfx.no_channel;return -1;
}

/* A tone grain: one voice on a free channel. */
static void key_tone(sound *s,uint32_t slot,const dsb_grain *g){
  dsb_sample sample,*smp=&sample;int k,i,chn,vol,pan;voice_env *v;
  read_record(s->b,s->b->sample_at,g->sample,&sample);
  for(k=0;k<VOICES_PER_SOUND && s->chn[k]>=0;++k);
  if(k==VOICES_PER_SOUND){++dc_level_sfx.voice_full;return;}
  if((i=take_channel(slot))<0)return;
  chn=channels[i];v=&envs[i];
  s->chn[k]=chn;s->tone_vol[k]=g->vol;s->tone_pan[k]=g->pan;
  voice_level(s,g->vol,g->pan,&vol,&pan);
  memset(v,0,sizeof *v);v->b=s->b;v->level=0x7fff;
  if(g->env<s->b->envs){dsb_env e;read_record(s->b,s->b->env_at,g->env,&e);
    v->on_at=e.on_at;v->on_n=e.on_n;v->rel_at=e.rel_at;v->rel_n=e.rel_n;
    v->pos=e.on_n>1;if(e.on_n)v->level=env_entry(s->b,e.on_at+2u*v->pos);}  /* entry 0 is the level at key-on, 0 */
  v->vol=vol;v->pan=pan;v->sent=s->paused?0:env_vol(v);
  {uint32_t freq=frequency(g,s),loop=smp->loop!=0xffffffffu,div=smp->divisor?smp->divisor:1;
   aica_channel(chn,AICA_CH_CMD_START,s->b->spu+s->b->aica_at+smp->at,smp->length,(int)loop,loop?smp->loop:0,freq/div,v->sent,pan);
   s->ends[k]=loop?0xffffffffu:ticks+(uint32_t)((uint64_t)smp->length*div*TICK_HZ/(freq?freq:1))+1u;}
  ++dc_level_sfx.tones;
}
/* 989snd BlockSoundHandler::Tick: run the grains whose delay has passed. */
static int32_t grain_delay(const sound *s,uint32_t k){dsb_grain g;read_record(s->b,s->b->grain_at,s->d.first+k,&g);return g.delay;}
static void run_grains(sound *s,uint32_t slot){
  const dsb_sound *d=&s->d;dsb_grain grain,*g=&grain;
  while(s->active && s->countdown<=0 && s->next<d->grains){
    read_record(s->b,s->b->grain_at,d->first+s->next,&grain);
    ++s->next;
    if(g->type==1)key_tone(s,slot,g);
    else if(g->type==25 && g->pan>0){          /* RAND_PLAY: pan = options, sample = run length */
      int32_t options=g->pan,run=g->sample,pick=rand()%options;
      s->next+=(uint32_t)(pick*run);s->skip_after=run;s->skip=(options-1-pick)*run;
    }
    if(s->skip_after>0 && --s->skip_after==0){s->next+=(uint32_t)s->skip;s->skip=0;}
    if(s->next<d->grains)s->countdown+=grain_delay(s,s->next);
  }
}
static void update_voices(sound *s){
  int k,i,vol,pan;
  for(k=0;k<VOICES_PER_SOUND;++k)if(s->chn[k]>=0 && (i=slot_of(s->chn[k]))>=0){voice_env *v=&envs[i];
    voice_level(s,s->tone_vol[k],s->tone_pan[k],&vol,&pan);
    v->vol=vol;v->pan=pan;v->sent=s->paused?0:env_vol(v);
    aica_channel(s->chn[k],AICA_CH_CMD_UPDATE|AICA_CH_UPDATE_SET_VOL|AICA_CH_UPDATE_SET_PAN,0,0,0,0,0,v->sent,pan);
  }
}
/* Every four ticks: each voice's envelope; a release that has ended, or a
 * released voice's sample, stops it. */
static void run_envelopes(void){
  int i;
  for(i=0;i<channel_count;++i){voice_env *v=&envs[i];uint32_t n,at;int vol;
    if(!channel_owner[i] || !v->b)continue;
    if(v->released && v->end<=ticks){stop_channel(i);continue;}
    n=v->released?v->rel_n:v->on_n;at=v->released?v->rel_at:v->on_at;
    if(!n)continue;
    if(v->pos+1u<n)v->level=env_entry(v->b,at+2u*++v->pos);
    else if(v->released){stop_channel(i);continue;}
    vol=channel_owner[i]!=RELEASING && sounds[channel_owner[i]-1u].paused?0:env_vol(v);
    if(vol!=v->sent){v->sent=vol;
      aica_channel(channels[i],AICA_CH_CMD_UPDATE|AICA_CH_UPDATE_SET_VOL|AICA_CH_UPDATE_SET_PAN,0,0,0,0,0,vol,v->pan);}
  }
}
static void locate(sound *s){
  s->vol=falloff_volume(&s->trans,s->volume,s->fo_curve,s->fo_min,s->fo_max);
  s->pan=angle_of(&s->trans);
}

void dc_level_sfx_tick(void){
  uint32_t now,i;int k;
  mutex_lock(&lock);
  now=(uint32_t)((timer_us_gettime64()-tick_base_us)*TICK_HZ/1000000u);
  while(ticks<now){
    ++ticks;
    for(i=0;i<SOUNDS;++i){sound *s=&sounds[i];int live=0;
      if(!s->active || s->paused)continue;
      --s->countdown;run_grains(s,i);
      for(k=0;k<VOICES_PER_SOUND;++k)if(s->chn[k]>=0){if(s->ends[k]<=ticks)release(s,k);else live=1;}
      if(!live && s->next>=s->d.grains){s->active=0;s->id=0;}
    }
    if(!(ticks%ENV_TICKS))run_envelopes();
  }
  {uint32_t sn=0,vn=0,ln=0;
   for(i=0;i<SOUNDS;++i)if(sounds[i].active){++sn;for(k=0;k<VOICES_PER_SOUND;++k)if(sounds[i].chn[k]>=0){++vn;if(sounds[i].ends[k]==0xffffffffu)++ln;}}
   dc_level_sfx.active_sounds=sn;dc_level_sfx.active_voices=vn;dc_level_sfx.looping_voices=ln;}
  mutex_unlock(&lock);
}

/* -------- banks -------- */
static void bank_name(char out[9],const unsigned char *name){
  int i;for(i=0;i<8 && name[i] && name[i]!=' ';++i)out[i]=(char)(name[i]>='a'&&name[i]<='z'?name[i]-32:name[i]);
  out[i]=0;
}
static void unload(bank *b){
  uint32_t i;
  for(i=0;i<SOUNDS;++i)if(sounds[i].active && sounds[i].b==b)stop_sound(&sounds[i],1);
  for(i=0;i<(uint32_t)channel_count;++i)if(channel_owner[i]==RELEASING && envs[i].b==b)stop_channel((int)i);
  if(b->spu)snd_mem_free(b->spu);
  free(b->hash);memset(b,0,sizeof *b);
}
static int load(const unsigned char *name){
  char stem[9],path[32];file_t fd;uint32_t head[12],at,left,bytes;bank *b=NULL;int i;
  bank_name(stem,name);
  for(i=0;i<BANKS;++i)if(banks[i].spu && !strncmp(banks[i].name,stem,16))return 1;
  for(i=0;i<BANKS && !b;++i)if(!banks[i].spu)b=&banks[i];
  if(!b){++dc_level_sfx.load_errors;return 0;}
  snprintf(path,sizeof path,"/cd/SFX/%s.DSB",stem);
  if((fd=fs_open(path,O_RDONLY))<0){++dc_level_sfx.missing;return 0;}
  bytes=(uint32_t)fs_total(fd);
  if(fs_read(fd,head,sizeof head)!=(ssize_t)sizeof head || memcmp(head,"DSB1",4) || !head[1] || head[1]>4096u ||
     head[9]<sizeof head || head[9]+head[4]!=bytes || fs_seek(fd,0,SEEK_SET)<0 ||
     !(b->hash=malloc(4u*head[1])) || !(b->spu=snd_mem_malloc(bytes))){
    fs_close(fd);if(b->hash)free(b->hash);memset(b,0,sizeof *b);++dc_level_sfx.load_errors;return 0;}
  for(at=0,left=bytes;left;){
    uint32_t n=left<LOAD_CHUNK?left:LOAD_CHUNK;
    if(fs_read(fd,chunk,n)!=(ssize_t)n)break;
    spu_memload(b->spu+at,chunk,(n+3u)&~3u);at+=n;left-=n;
  }
  fs_close(fd);
  memcpy(b->name,stem,sizeof stem);b->spu_bytes=bytes;b->sounds=head[1];
  b->sound_at=head[5];b->grain_at=head[6];b->sample_at=head[7];b->aica_at=head[9];
  b->envs=head[10];b->env_at=head[11];  /* 0 and 0 in a bank converted before envelopes */
  if(at!=bytes){unload(b);++dc_level_sfx.load_errors;return 0;}
  {uint32_t k;unsigned char n16[16];  /* the names, read back */
   for(k=0;k<b->sounds;++k){spu_memread(n16,b->spu+head[8]+16u*k,16);b->hash[k]=(uint32_t)crc32(0,n16,16);}}
  ++dc_level_sfx.banks_loaded;dc_level_sfx.spu_bytes+=bytes;
  return 1;
}
static int find(const unsigned char *name,const bank **out,uint32_t *index){
  uint32_t h=(uint32_t)crc32(0,name,16),k;int i;
  for(i=0;i<BANKS;++i)if(banks[i].spu)
    for(k=0;k<banks[i].sounds;++k)if(banks[i].hash[k]==h){*out=&banks[i];*index=k;return 1;}
  return 0;
}

/* -------- commands (srpc.cpp) -------- */
static int32_t s32(const unsigned char *p){int32_t v;memcpy(&v,p,4);return v;}
static int16_t s16(const unsigned char *p){int16_t v;memcpy(&v,p,2);return v;}
static void read_parms(sound *s,const unsigned char *parms,const dsb_sound *d,int fresh){
  /* sound-play-parms: mask u16, pitch-mod, bend, fo-min, fo-max s16, fo-curve, priority s8,
   * volume s32, trans vector3w, group u8 */
  uint16_t mask=(uint16_t)s16(parms);
  if(fresh || mask&1)s->volume=s32(parms+12);
  if(fresh || mask&2)s->pm=s16(parms+2);
  if(fresh || mask&4)s->bend=s16(parms+4);
  if(fresh || mask&32){s->trans.x=s32(parms+16);s->trans.y=s32(parms+20);s->trans.z=s32(parms+24);}
  if(fresh){s->group=parms[28];s->mask=mask;}
  if(mask&0x40)s->fo_min=s16(parms+6);else if(fresh)s->fo_min=(int16_t)(d->falloff&0x3fff);
  if(mask&0x80)s->fo_max=s16(parms+8);else if(fresh)s->fo_max=(int16_t)((d->falloff>>14)&0x3fff);
  if(mask&0x100)s->fo_curve=(int8_t)parms[10];else if(fresh)s->fo_curve=(int8_t)(d->falloff>>28);
}
static sound *lookup(uint32_t id){
  uint32_t i;if(!id)return NULL;
  for(i=0;i<SOUNDS;++i)if(sounds[i].active && sounds[i].id==id)return &sounds[i];
  return NULL;
}
int dc_level_sfx_command(uint16_t command,unsigned char *cmd,uint32_t bytes){
  int handled=1;
  if(bytes<16)return 0;
  mutex_lock(&lock);
  switch(command){
  case 0:if(bytes>=32)load(cmd+16);break;                                        /* load-bank */
  case 2:{char stem[9];int i;bank_name(stem,cmd+16);                              /* unload-bank */
    for(i=0;i<BANKS;++i)if(banks[i].spu && !strcmp(banks[i].name,stem))unload(&banks[i]);}break;
  case 3:{uint32_t id=(uint32_t)s32(cmd+4),index,i;const bank *b;sound *s;       /* play */
    if(!id || bytes<64 || !memcmp(cmd+16,"spool-",6)){handled=0;break;}
    ++dc_level_sfx.plays;
    if(!find(cmd+16,&b,&index)){++dc_level_sfx.unknown;break;}
    if((s=lookup(id))){read_parms(s,cmd+32,&s->d,0);locate(s);update_voices(s);break;}
    for(i=0;i<SOUNDS && sounds[i].active;++i);
    if(i==SOUNDS){++dc_level_sfx.sound_full;break;}
    s=&sounds[i];memset(s,0,sizeof *s);
    {int k;for(k=0;k<VOICES_PER_SOUND;++k)s->chn[k]=-1;}
    s->b=b;s->index=index;read_record(b,b->sound_at,index,&s->d);read_parms(s,cmd+32,&s->d,1);locate(s);
    s->id=id;s->active=1;
    s->countdown=s->d.grains?grain_delay(s,0):0;
    run_grains(s,i);++dc_level_sfx.started;}break;
  case 4:{sound *s=lookup((uint32_t)s32(cmd+4));if(s && !s->paused){s->paused=1;update_voices(s);}else handled=s!=NULL;}break;
  case 5:{sound *s=lookup((uint32_t)s32(cmd+4));if(s)stop_sound(s,0);else handled=0;}break;
  case 6:{sound *s=lookup((uint32_t)s32(cmd+4));if(s && s->paused){s->paused=0;update_voices(s);}else handled=s!=NULL;}break;
  case 7:{sound *s=lookup((uint32_t)s32(cmd+4));                                 /* set-param */
    if(s && bytes>=40){read_parms(s,cmd+8,&s->d,0);locate(s);update_voices(s);}else handled=0;}break;
  case 8:{uint32_t group=cmd[4],g,i;int32_t v=s32(cmd+8);         /* set-master-volume */
    for(g=0;g<GROUPS;++g)if(group&(1u<<g))master[g]=v;
    for(i=0;i<SOUNDS;++i)if(sounds[i].active)update_voices(&sounds[i]);
    handled=0;}break; /* the dialogue sees it too */
  case 10:{uint32_t group=cmd[4],i;                               /* stop-group */
    for(i=0;i<SOUNDS;++i)if(sounds[i].active && group&sounds[i].group)stop_sound(&sounds[i],0);  /* KillSoundsInGroup: the play's group bits */
    handled=0;}break;
  case 13:set_curve(s32(cmd+4),s32(cmd+8),s32(cmd+12));break;                   /* set-falloff-curve */
  case 19:if(bytes>=32){uint32_t i;                                            /* set-ear-trans */
    ear.x=s32(cmd+4);ear.y=s32(cmd+8);ear.z=s32(cmd+12);cam.x=s32(cmd+16);cam.y=s32(cmd+20);cam.z=s32(cmd+24);
    cam_angle=s32(cmd+28);++dc_level_sfx.ear_updates;
    for(i=0;i<SOUNDS;++i)if(sounds[i].active){locate(&sounds[i]);update_voices(&sounds[i]);}}break;
  default:handled=0;
  }
  mutex_unlock(&lock);
  return handled;
}

/* At boot: channels for effects, beside the dialogue stream's. */
void dc_level_sfx_init(void){
  int i;
  if(channel_count)return;
  build_pan_table();
  for(i=0;i<16;++i)set_curve(i,0,0);
  for(i=0;i<VOICES;++i){int c=snd_sfx_chn_alloc();if(c<0)break;channels[channel_count++]=c;}
  dc_level_sfx.channels=(uint32_t)channel_count;
  tick_base_us=timer_us_gettime64();
}
void dc_level_sfx_summary(dc_level_sfx_counts *out){memcpy(out,(const void *)&dc_level_sfx,sizeof *out);}
