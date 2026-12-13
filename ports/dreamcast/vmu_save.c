/* VMU saves for the play ELF (AI-assisted).
 *
 * The game's memory-card calls (kernel-defs.gc mc-*: the C kernel's
 * kmemcard.cpp) save to the first VMU found. The original auto-save process
 * (game-save.gc) is unchanged: it queues a save or load with mc-save/mc-load,
 * calls mc-run each frame and polls mc-check-result, and reads the card's
 * four save slots with mc-get-slot-info.
 *
 * A PS2 save slot is 64 KB (kmemcard.h BANK_SIZE) and the desktop port keeps
 * two banks of each of the four slots, 528 KB in all; a VMU holds 200 blocks
 * of 512 bytes. So each slot is one VMU file, JAKDAXTER_1 to _4, holding the
 * 64 KB packed with a small LZ coder (a save is mostly zeros), the slot's 64
 * bytes of summary (cells, orbs, flies, percent, time) and the desktop port's
 * checksum of the 64 KB, behind the VMS header and icon the Dreamcast's
 * memory-card manager shows. Card work runs on a KOS thread, so the game
 * keeps drawing while the VMU is written; mc-check-result answers busy until
 * it is done, as the PS2 card did.
 *
 * The card is looked for each frame (mc-run); when it changes, its slots are
 * read again, and until then mc-get-slot-info says the slot is not known yet
 * (the original "examining" state). A save overwrites the slot's file in
 * place: the VMU has no room for a second copy of each slot. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "goal_runtime.h"
#include "goal_module.h"
#ifdef __DREAMCAST__
#include <kos/thread.h>
#include <arch/timer.h>
#include <dc/maple.h>
#include <dc/vmufs.h>
#include <dc/vmu_pkg.h>
#endif

enum {
  MC_BUSY=0,MC_OK=1,MC_INTERNAL_ERROR=4,MC_READ_ERROR=6,MC_NO_CARD=9,MC_NO_SAVE=13,MC_NO_SPACE=14,
  BANK=65536,SLOTS=4,SUMMARY=64,PAYLOAD_HDR=32,VMS_HDR=128,ICON=512,
  OP_NONE=0,OP_SCAN,OP_SAVE,OP_LOAD
};
#define PAYLOAD_MAGIC 0x43444b4au  /* "JKDC" */
#define MEM_CARD_MAGIC 0x12345678u

/* dc_vmu_stats: scans, saves, loads, last result, raw bytes, packed bytes,
 * file bytes, last card operation in ms. */
volatile uint32_t dc_vmu_stats[8];
/* A test's way to save or load (play ELF frames): [0] save at this frame, [1]
 * load at this frame, [2] the slot (0 to 3); auto-save-command is called as
 * the progress menu calls it. [3] is the frames seen. */
volatile uint32_t dc_vmu_test[4];
/* Calls: mc-run, get-slot-info, save, load, check-result; test commands asked, sent; spare. */
volatile uint32_t dc_vmu_calls[8];

static dc_goal_runtime *vmu_rt;
static volatile int op,worker_busy,result=MC_OK;
static int op_slot;static uint32_t op_data,op_summary;
static struct {int known,present[SLOTS],last;uint32_t count[SLOTS],handle;uint8_t summary[SLOTS][SUMMARY];} card;
#ifdef __DREAMCAST__
static maple_device_t *card_dev;
#endif

/* kmemcard.cpp mc_checksum, over the 64 KB. */
static uint32_t mc_checksum(const uint8_t *data,uint32_t size){
  uint32_t r=0,i,w;
  for(i=0;i+4<=size;i+=4){memcpy(&w,data+i,4);r=r<<1^(uint32_t)((int32_t)r>>31)^w^MEM_CARD_MAGIC;}
  return r^0xedd1e666u;
}

/* LZ coder: a flag byte for each 8 tokens (bit set: match). A literal is one
 * byte; a match is two, offset-1 in 12 bits and length-3 in 4, and length
 * nibble 15 adds a byte (lengths 3 to 273, offsets 1 to 4096). With out NULL
 * it only counts. */
static uint32_t lz_pack(const uint8_t *in,uint32_t n,uint8_t *out,uint16_t *head){
  uint32_t i=0,o=0,flag_at=0,bit=8;
  memset(head,0,4096*sizeof *head);
  while(i<n){
    uint32_t len=0,off=0;
    if(bit==8){flag_at=o++;if(out)out[flag_at]=0;bit=0;}
    if(i+3<=n){
      const uint32_t h=((uint32_t)in[i]<<4^(uint32_t)in[i+1]<<2^in[i+2]^(uint32_t)in[i+1]<<9)&4095u;
      const uint32_t c=head[h];
      head[h]=(uint16_t)i;
      if(c<i && i-c<=4096u){
        const uint32_t max=n-i<273u?n-i:273u;
        while(len<max && in[c+len]==in[i+len])++len;
        off=i-c;
      }
    }
    if(len>=3){
      const uint32_t e=len-3;
      if(out){out[flag_at]|=(uint8_t)(1u<<bit);out[o]=(uint8_t)(off-1);out[o+1]=(uint8_t)((off-1)>>8<<4|(e<15?e:15));}
      o+=2;
      if(e>=15){if(out)out[o]=(uint8_t)(e-15);++o;}
      {uint32_t k;for(k=1;k<len && i+k+3<=n;++k)
         head[((uint32_t)in[i+k]<<4^(uint32_t)in[i+k+1]<<2^in[i+k+2]^(uint32_t)in[i+k+1]<<9)&4095u]=(uint16_t)(i+k);}
      i+=len;
    }else{if(out)out[o]=in[i];++o;++i;}
    ++bit;
  }
  return o;
}
static int lz_unpack(const uint8_t *in,uint32_t n,uint8_t *out,uint32_t cap){
  uint32_t i=0,o=0,flags=0,bit=8;
  while(i<n && o<cap){
    if(bit==8){flags=in[i++];bit=0;if(i>=n)break;}
    if(flags>>bit&1u){
      uint32_t off,len,k;
      if(i+2>n)return -1;
      off=((uint32_t)(in[i+1]>>4)<<8|in[i])+1u;len=(in[i+1]&15u)+3u;i+=2;
      if(len==18u){if(i>=n)return -1;len+=in[i++];}
      if(off>o || o+len>cap)return -1;
      for(k=0;k<len;++k,++o)out[o]=out[o-off];
    }else out[o++]=in[i++];
    ++bit;
  }
  return (int)o;
}

#ifdef __DREAMCAST__
static void slot_name(char *name,int slot){memcpy(name,"JAKDAXTER_1",12);name[10]=(char)('1'+slot);}
/* The payload of a VMU file: after the VMS header and its icons. */
static const uint8_t *payload_of(const uint8_t *file,int size,int *left){
  uint16_t icons;int at;
  if(size<VMS_HDR)return NULL;
  memcpy(&icons,file+0x40,2);at=VMS_HDR+ICON*(int)icons;
  if(at+PAYLOAD_HDR+SUMMARY>size)return NULL;
  *left=size-at;return file+at;
}
static void scan(maple_device_t *dev){
  int s;
  card.last=-1;
  for(s=0;s<SLOTS;++s){
    char name[12];void *buf=NULL;int size=0,left=0;const uint8_t *p;uint32_t w[2];
    card.present[s]=0;card.count[s]=0;memset(card.summary[s],0,SUMMARY);
    slot_name(name,s);
    if(!dev || vmufs_read(dev,name,&buf,&size)<0 || !buf)continue;
    if((p=payload_of(buf,size,&left))){
      memcpy(w,p,8);
      if(w[0]==PAYLOAD_MAGIC && w[1]==1u){
        card.present[s]=1;memcpy(&card.count[s],p+8,4);memcpy(card.summary[s],p+PAYLOAD_HDR,SUMMARY);
        if(card.last<0 || card.count[s]>card.count[card.last])card.last=s;
      }
    }
    free(buf);
  }
}
/* The icon: an orange eco orb, ringed, on clear (4 bits a pixel, left pixel
 * in the high nibble). */
static void make_icon(uint8_t *icon,uint16_t *pal){
  int x,y;
  pal[0]=0x0000;pal[1]=0xffff;pal[2]=0xff80;pal[3]=0xffc4;pal[4]=0xf840;
  for(y=0;y<32;++y)for(x=0;x<32;++x){
    const int dx=2*x-31,dy=2*y-31,d=dx*dx+dy*dy;int c=0;
    if(d<=26*26)c=(dx+8)*(dx+8)+(dy+8)*(dy+8)<=9*9?3:(d>=22*22?4:2);
    else if(d<=29*29)c=1;
    if(x&1)icon[y*16+x/2]|=(uint8_t)c;else icon[y*16+x/2]=(uint8_t)(c<<4);
  }
}
static int save_slot(maple_device_t *dev){
  const uint8_t *raw=dc_goal_resolve(vmu_rt,op_data,BANK),*summary=dc_goal_resolve(vmu_rt,op_summary,SUMMARY);
  uint16_t *head;uint8_t *payload=NULL,*file=NULL,icon[ICON];uint32_t packed,w[8];int file_size=0,need,have,r=MC_INTERNAL_ERROR;
  char name[12];vmu_pkg_t pkg;vmu_dir_t *dir=NULL;int dirs=0,i;
  if(!raw || !summary)return MC_INTERNAL_ERROR;
  if(!(head=malloc(4096*sizeof *head)))return MC_INTERNAL_ERROR;
  packed=lz_pack(raw,BANK,NULL,head);
  if((payload=malloc(PAYLOAD_HDR+SUMMARY+packed))){
    w[0]=PAYLOAD_MAGIC;w[1]=1;w[2]=card.count[op_slot]+1u;w[3]=BANK;w[4]=packed;w[5]=mc_checksum(raw,BANK);w[6]=w[7]=0;
    memcpy(payload,w,PAYLOAD_HDR);memcpy(payload+PAYLOAD_HDR,summary,SUMMARY);
    lz_pack(raw,BANK,payload+PAYLOAD_HDR+SUMMARY,head);
  }
  free(head);
  if(!payload)return MC_INTERNAL_ERROR;
  memset(&pkg,0,sizeof pkg);memset(icon,0,sizeof icon);
  strcpy(pkg.desc_short,"JAK AND DAXTER");
  strcpy(pkg.desc_long,"Jak and Daxter - save 1");
  pkg.desc_long[22]=(char)('1'+op_slot);
  strcpy(pkg.app_id,"JAKDC");
  pkg.icon_cnt=1;pkg.icon_anim_speed=0;pkg.eyecatch_type=0;
  make_icon(icon,pkg.icon_pal);pkg.icon_data=icon;
  pkg.data_len=(int)(PAYLOAD_HDR+SUMMARY+packed);pkg.data=payload;
  if(vmu_pkg_build(&pkg,&file,&file_size)<0 || !file){free(payload);return MC_INTERNAL_ERROR;}
  free(payload);
  slot_name(name,op_slot);
  need=(file_size+511)/512;have=vmufs_free_blocks(dev);
  if(vmufs_readdir(dev,&dir,&dirs)>=0 && dir){
    for(i=0;i<dirs;++i)if(dir[i].filetype && !memcmp(dir[i].filename,name,11) && (dir[i].filename[11]==0 || dir[i].filename[11]==' '))have+=dir[i].filesize;
    free(dir);
  }
  dc_vmu_stats[4]=BANK;dc_vmu_stats[5]=packed;dc_vmu_stats[6]=(uint32_t)file_size;
  if(have<need)r=MC_NO_SPACE;
  else if(vmufs_write(dev,name,file,file_size,VMUFS_OVERWRITE)>=0){
    r=MC_OK;card.present[op_slot]=1;++card.count[op_slot];memcpy(card.summary[op_slot],summary,SUMMARY);card.last=op_slot;
  }
  free(file);
  return r;
}
static int load_slot(maple_device_t *dev){
  uint8_t *dest=dc_goal_resolve(vmu_rt,op_data,BANK);void *buf=NULL;int size=0,left=0,got,r=MC_READ_ERROR;
  const uint8_t *p;uint32_t w[8];char name[12];
  if(!dest)return MC_INTERNAL_ERROR;
  slot_name(name,op_slot);
  if(vmufs_read(dev,name,&buf,&size)<0 || !buf)return MC_NO_SAVE;
  if((p=payload_of(buf,size,&left))){
    memcpy(w,p,PAYLOAD_HDR);
    if(w[0]==PAYLOAD_MAGIC && w[1]==1u && w[3]==BANK && (int)(PAYLOAD_HDR+SUMMARY+w[4])<=left){
      memset(dest,0,BANK);
      got=lz_unpack(p+PAYLOAD_HDR+SUMMARY,w[4],dest,BANK);
      dc_vmu_stats[4]=(uint32_t)got;dc_vmu_stats[5]=w[4];dc_vmu_stats[6]=(uint32_t)size;
      if(got==BANK && mc_checksum(dest,BANK)==w[5]){r=MC_OK;card.last=op_slot;}
    }
  }
  free(buf);
  return r;
}
/* The worker's stack use: the free part is filled at the start and scanned at
 * the end. dc_vmu_stack: most bytes used by any card operation, stack size. */
volatile uint32_t dc_vmu_stack[2];
static void stack_fill(void){
  kthread_t *t=thd_get_current();uint8_t *base=t->stack,*sp=(uint8_t *)__builtin_frame_address(0)-512;
  if(base && sp>base)memset(base,0xa5,(size_t)(sp-base));
}
static void stack_scan(void){
  kthread_t *t=thd_get_current();const uint8_t *base=t->stack,*q=base;uint32_t used;
  if(!base)return;
  while(q<base+t->stack_size && *q==0xa5)++q;
  used=(uint32_t)(base+t->stack_size-q);
  if(used>dc_vmu_stack[0])dc_vmu_stack[0]=used;
  dc_vmu_stack[1]=(uint32_t)t->stack_size;
}
static void *worker(void *unused){
  const uint64_t t0=timer_ms_gettime64();maple_device_t *dev=card_dev;int r=MC_OK;
  (void)unused;
  stack_fill();
  switch(op){
    case OP_SCAN:scan(dev);card.known=1;++dc_vmu_stats[0];break;
    case OP_SAVE:r=dev?save_slot(dev):MC_NO_CARD;++dc_vmu_stats[1];break;
    case OP_LOAD:r=dev?load_slot(dev):MC_NO_CARD;++dc_vmu_stats[2];break;
  }
  dc_vmu_stats[7]=(uint32_t)(timer_ms_gettime64()-t0);
  stack_scan();
  if(op!=OP_SCAN){result=r;dc_vmu_stats[3]=(uint32_t)r;}
  op=OP_NONE;worker_busy=0;
  return NULL;
}
/* 8 KB: a scan, save and load together used at most 2,280 bytes
 * (dc_vmu_stack), and the stack is part of the KOS heap a save borrows. */
static void start_worker(void){
  kthread_attr_t attr;
  memset(&attr,0,sizeof attr);attr.create_detached=true;attr.stack_size=8192;attr.label="vmu";
  worker_busy=1;
  if(!thd_create_ex(&attr,worker,NULL)){worker_busy=0;if(op!=OP_SCAN){result=MC_INTERNAL_ERROR;}op=OP_NONE;}
}
#endif

/* mc-run, each frame: look for the card; start queued card work. */
static uint64_t mc_run_native(void){
  ++dc_vmu_calls[0];
#ifdef __DREAMCAST__
  maple_device_t *dev;
  if(worker_busy)return 0;
  dev=maple_enum_type(0,MAPLE_FUNC_MEMCARD);
  if(dev!=card_dev || (dev && !card.known && op==OP_NONE)){
    card_dev=dev;card.known=0;
    card.handle=dev?0x564d5501u+(uint32_t)(dev->port*8+dev->unit):0;
    if(!dev){card.known=1;memset(card.present,0,sizeof card.present);card.last=-1;}
    else if(op==OP_NONE)op=OP_SCAN;
  }
  if(op!=OP_NONE)start_worker();
#endif
  return 0;
}
static uint64_t mc_ok_native(void){return MC_OK;}  /* format, unformat, create-file */
static uint64_t mc_save_native(uint64_t handle,uint64_t slot,uint64_t data,uint64_t summary){
  (void)handle;++dc_vmu_calls[2];
  if(op!=OP_NONE || worker_busy || slot>=SLOTS)return 0;
  op_slot=(int)slot;op_data=(uint32_t)data;op_summary=(uint32_t)summary;result=MC_BUSY;op=OP_SAVE;
  return 1;
}
static uint64_t mc_load_native(uint64_t handle,uint64_t slot,uint64_t data){
  (void)handle;++dc_vmu_calls[3];
  if(op!=OP_NONE || worker_busy || slot>=SLOTS)return 0;
  op_slot=(int)slot;op_data=(uint32_t)data;result=MC_BUSY;op=OP_LOAD;
  return 1;
}
static uint64_t mc_check_result_native(void){++dc_vmu_calls[4];return (uint64_t)(uint32_t)result;}
/* memcard-h.gc mc-slot-info: handle, known, formatted, inited, last-file,
 * mem-required, mem-actual, then 4 x (present, 64 bytes of summary). */
static uint64_t mc_get_slot_info_native(uint64_t slot,uint64_t info){
  uint8_t *p=vmu_rt?dc_goal_resolve(vmu_rt,(uint32_t)info,28+68*SLOTS):NULL;
  int32_t h[7];int s;
  ++dc_vmu_calls[1];
  if(!p)return 0;
  memset(p,0,28+68*SLOTS);
  h[0]=slot==0 && card.known?(int32_t)card.handle:0;h[1]=slot!=0 || card.known;
  h[2]=h[3]=h[0]!=0;h[4]=h[0]?card.last:-1;h[5]=h[6]=BANK;
  memcpy(p,h,28);
  if(h[0])for(s=0;s<SLOTS;++s){int32_t present=card.present[s];memcpy(p+28+68*s,&present,4);memcpy(p+32+68*s,card.summary[s],SUMMARY);}
  return 0;
}

/* game-save's new, capped (AI-assisted): auto-save asks for a game-save of
 * SPOOL_HEAP_SIZE (247 KB) less its header in the reserved spool buffer, whose
 * heap is 192 KB here (level_str.c). A slot keeps only the first 64 KB (as the
 * desktop port's banks do), and save-game! writes far less, so the tags get
 * 64 KB less the header. */
typedef uint64_t (*goal_fn3)(uint64_t,uint64_t,uint64_t);
static goal_fn3 save_new_goal;
static uint64_t save_new_native(uint64_t allocation,uint64_t type,uint64_t bytes){
  if((int64_t)bytes>BANK-128)bytes=BANK-128;
  return save_new_goal(allocation,type,bytes);
}
static int install_save_new(dc_goal_runtime *rt,dc_goal_cache_sync sync){
  static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
  dc_goal_code_export function={"dc-native-game-save-new",code,12,NULL,0};
  dc_goal_module_result res;const uint32_t target=(uint32_t)(uintptr_t)save_new_native;
  uint32_t symbol=dc_goal_find(rt,"game-save"),type=symbol?dc_goal_symbol_value(rt,symbol):0,old,native;
  if(!type || !(old=dc_goal_get_method(rt,type,0)))return 0;
  save_new_goal=(goal_fn3)(uintptr_t)old;
  memcpy(code+8,&target,4);
  if(!dc_goal_load_module(rt,&function,1,sync,NULL,&res))return 0;
  symbol=dc_goal_find(rt,"dc-native-game-save-new");native=symbol?dc_goal_symbol_value(rt,symbol):0;
  return native && dc_goal_method_set(rt,type,0,native,0);
}

/* game-info initialize! (method 9), for a loaded save (AI-assisted). A full
 * reset first points the game at its boot continue ("title-start" on a
 * retail disc), and the load-state then waits, inside the frame, for that
 * level before the restart process sets the save's continue. This disc has
 * no title level. With a save to load and no override, the save's own
 * continue (its continue tag; "game-start" for a new-game save) is passed as
 * the override, which is where load-game! puts the game anyway. */
typedef uint64_t (*goal_fn4)(uint64_t,uint64_t,uint64_t,uint64_t);
static goal_fn4 init_goal;
static uint32_t init_game_symbol,init_override;
static uint64_t init_native(uint64_t info,uint64_t cause,uint64_t save,uint64_t override){
  dc_goal_runtime *rt=vmu_rt;
  if(rt && (uint32_t)cause==init_game_symbol && (uint32_t)save!=rt->s7 && save && (uint32_t)override==rt->s7 && init_override){
    const uint8_t *g=dc_goal_resolve(rt,(uint32_t)save,80);int32_t length=0,new_game=0;
    char *text=dc_goal_resolve(rt,init_override+4u,64);const char *name=NULL;
    if(g && text){
      memcpy(&length,g+8,4);memcpy(&new_game,g+44,4);
      if(new_game)name="game-start";
      else if(length>0 && length<BANK){
        uint32_t at=(uint32_t)save+76u,end=at+(uint32_t)length;
        while(at+16u<=end){
          const uint8_t *t=dc_goal_resolve(rt,at,16);int32_t count;uint16_t size,type;
          if(!t)break;
          memcpy(&count,t+8,4);memcpy(&size,t+12,2);memcpy(&type,t+14,2);
          if(type==200 && count>1 && count<64){const char *c=dc_goal_resolve(rt,at+16u,(uint32_t)count);if(c && !c[count-1])name=c;break;}
          if(count<0)break;
          at+=((uint32_t)size*(uint32_t)count+31u)&~15u;
        }
      }
      if(name && strlen(name)<64){strcpy(text,name);override=init_override;}
    }
  }
  return init_goal(info,cause,save,override);
}
static int install_init(dc_goal_runtime *rt,dc_goal_cache_sync sync){
  static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
  dc_goal_code_export function={"dc-native-game-info-initialize!",code,12,NULL,0};
  dc_goal_module_result res;const uint32_t target=(uint32_t)(uintptr_t)init_native;
  uint32_t symbol=dc_goal_find(rt,"game-info"),type=symbol?dc_goal_symbol_value(rt,symbol):0,old,native;
  if(!type || !(old=dc_goal_get_method(rt,type,9)))return 0;
  init_goal=(goal_fn4)(uintptr_t)old;init_game_symbol=dc_goal_intern(rt,"game");
  init_override=dc_goal_string(rt,"................................................................");
  if(!init_override)return 0;
  memcpy(code+8,&target,4);
  if(!dc_goal_load_module(rt,&function,1,sync,NULL,&res))return 0;
  symbol=dc_goal_find(rt,"dc-native-game-info-initialize!");native=symbol?dc_goal_symbol_value(rt,symbol):0;
  return native && dc_goal_method_set(rt,type,9,native,0);
}

int dc_vmu_install(dc_goal_runtime *rt,dc_goal_cache_sync sync){
  static const char *const names[]={"mc-run","mc-format","mc-unformat","mc-create-file","mc-save","mc-load",
                                    "mc-check-result","mc-get-slot-info"};
  const uint32_t fns[]={(uint32_t)(uintptr_t)mc_run_native,(uint32_t)(uintptr_t)mc_ok_native,
    (uint32_t)(uintptr_t)mc_ok_native,(uint32_t)(uintptr_t)mc_ok_native,(uint32_t)(uintptr_t)mc_save_native,
    (uint32_t)(uintptr_t)mc_load_native,(uint32_t)(uintptr_t)mc_check_result_native,
    (uint32_t)(uintptr_t)mc_get_slot_info_native};
  static const unsigned char stub[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
  unsigned char code[8][12];dc_goal_code_export functions[8];dc_goal_module_result res;unsigned i;
  if(!rt)return 0;
  vmu_rt=rt;card.last=-1;
  for(i=0;i<8;++i){memcpy(code[i],stub,12);memcpy(code[i]+8,&fns[i],4);functions[i]=(dc_goal_code_export){names[i],code[i],12,NULL,0};}
  return dc_goal_load_module(rt,functions,8,sync,NULL,&res) && install_save_new(rt,sync) && install_init(rt,sync);
}

/* The test hook: after the play loop's frame. */
void dc_vmu_frame(dc_goal_runtime *rt){
  typedef uint64_t (*fn4)(uint64_t,uint64_t,uint64_t,uint64_t);
  const uint32_t f=++dc_vmu_test[3];const char *mode=NULL;
  if(dc_vmu_test[0] && f==dc_vmu_test[0])mode="save";
  if(dc_vmu_test[1] && f==dc_vmu_test[1])mode="restore";
  if(mode){
    const uint32_t cmd=dc_goal_find(rt,"auto-save-command"),pool=dc_goal_find(rt,"*default-pool*");
    const uint32_t fn=cmd?dc_goal_symbol_value(rt,cmd):0,tree=pool?dc_goal_symbol_value(rt,pool):0;
    ++dc_vmu_calls[5];
    if(fn && tree)++dc_vmu_calls[6],((fn4)(uintptr_t)fn)(dc_goal_intern(rt,mode),0,dc_vmu_test[2],tree);
  }
}
