/* Disc files read ahead on a thread for the level draw (AI-assisted), ISC.
 *
 * The terrain block cache reads a sector's .drx when the window first needs
 * it: 100-250 ms of disc commands in the frame that crosses into new ground.
 * The level draw asks for the files of a wider window here as Jak moves; a
 * KOS thread reads each whole into the KOS heap, and the renderer's fopen
 * (arena_slab.c) takes a staged file instead of going to the disc. A file not
 * staged in time is read as before. */
#include <kos.h>
#include <malloc.h>
#include <stdint.h>
#include <string.h>
#include "level_prefetch.h"
uint32_t dc_level_heap_free(void);  /* level_models.c */

enum {SLOTS=24,PATH_BYTES=64,BUDGET=160*1024,STALE_FRAMES=240};
/* How long the draw waits for a read in progress before it opens the file
 * itself (AI-assisted): in the level suite the reader once stopped after it
 * took a slot and the draw waited on it for good. */
enum {TAKE_WAIT_MS=500};
/* Staging is optional (a file not staged is read when it is opened), so it
 * leaves the KOS heap this much free, above the models' floor (96 KiB): it
 * held 148 KB with 41 KB free in Sandover, and models were refused. */
enum {HEAP_FLOOR=160*1024};
enum {EMPTY=0,QUEUED,READING,READY};
typedef struct {char path[PATH_BYTES];unsigned char *data;uint32_t bytes,stamp;int state;} slot;
static slot slots[SLOTS];
static mutex_t lock=MUTEX_INITIALIZER;
static kthread_t *reader;
static uint32_t staged_bytes,frame;
/* KOS heap the read-ahead holds: staged files and the one being read */
volatile uint32_t dc_level_prefetch_held;
volatile dc_level_prefetch_counts dc_level_prefetch;

static void drop(slot *s){
 if(s->data){free(s->data);staged_bytes-=s->bytes;dc_level_prefetch_held-=s->bytes;}
 memset(s,0,sizeof *s);
}
static void *read_ahead(void *unused){
 (void)unused;
 for(;;){
  slot *s=NULL;char path[PATH_BYTES];unsigned i;unsigned char *data=NULL;uint32_t bytes=0;int ok=0;file_t fd;
  mutex_lock(&lock);
  for(i=0;i<SLOTS;++i)if(slots[i].state==QUEUED){s=&slots[i];s->state=READING;memcpy(path,s->path,sizeof path);break;}
  mutex_unlock(&lock);
  if(!s){thd_sleep(10);continue;}
  fd=fs_open(path,O_RDONLY);
  if(fd>=0){
   size_t total=fs_total(fd);
   /* 32-byte aligned and whole sectors long: fs_iso9660 then reads the file's
    * full sectors as one DMA command, not a command a sector */
   uint32_t room;
   mutex_lock(&lock);room=staged_bytes<=BUDGET?BUDGET-staged_bytes:0u;mutex_unlock(&lock);
   if(total&&total<=room&&dc_level_heap_free()>=total+HEAP_FLOOR&&
      (data=memalign(32,(total+2047u)&~(size_t)2047u))){
    dc_level_prefetch_held+=(uint32_t)total;
    size_t done=0;
    while(done<total){ssize_t n=fs_read(fd,data+done,total-done);if(n<=0)break;done+=(size_t)n;}
    ok=done==total;bytes=(uint32_t)total;
   }
   fs_close(fd);
  }
  mutex_lock(&lock);
  /* the slot is still this request: only the reader leaves READING */
  if(ok&&staged_bytes+bytes<=BUDGET){s->data=data;s->bytes=bytes;staged_bytes+=bytes;s->state=READY;++dc_level_prefetch.staged;data=NULL;}
  else{memset(s,0,sizeof *s);++dc_level_prefetch.dropped;}
  mutex_unlock(&lock);
  if(data)dc_level_prefetch_held-=bytes?bytes:0u;
  free(data);
 }
 return NULL;
}
void dc_cd_ahead_frame(void) __attribute__((weak));  /* cd_lock.c */
void dc_level_prefetch_frame(void){
 unsigned i;
 if(dc_cd_ahead_frame)dc_cd_ahead_frame();
 mutex_lock(&lock);
 ++frame;
 for(i=0;i<SLOTS;++i)if(slots[i].state==READY&&frame-slots[i].stamp>STALE_FRAMES){drop(&slots[i]);++dc_level_prefetch.stale;}
 mutex_unlock(&lock);
}
void dc_level_prefetch_request(const char *path){
 unsigned i;slot *empty=NULL;
 if(!path||strlen(path)>=PATH_BYTES)return;
 if(!reader&&!(reader=thd_create(1,read_ahead,NULL)))return;
 mutex_lock(&lock);
 for(i=0;i<SLOTS;++i){
  if(slots[i].state!=EMPTY&&!strcmp(slots[i].path,path)){slots[i].stamp=frame;empty=NULL;break;}
  if(slots[i].state==EMPTY&&!empty)empty=&slots[i];
 }
 if(i==SLOTS&&empty){strcpy(empty->path,path);empty->stamp=frame;empty->state=QUEUED;++dc_level_prefetch.requested;}
 mutex_unlock(&lock);
}
int dc_level_prefetch_take(const char *path,unsigned char **data,uint32_t *bytes){
 unsigned i;uint64_t give_up=0;
 if(!reader||!path)return 0;
 for(;;){
  int wait=0;
  mutex_lock(&lock);
  for(i=0;i<SLOTS;++i)if(slots[i].state!=EMPTY&&!strcmp(slots[i].path,path)){
   if(slots[i].state==READY){
    *data=slots[i].data;*bytes=slots[i].bytes;staged_bytes-=slots[i].bytes;dc_level_prefetch_held-=slots[i].bytes;
    memset(&slots[i],0,sizeof slots[i]);++dc_level_prefetch.taken;
    mutex_unlock(&lock);return 1;
   }
   if(slots[i].state==QUEUED){memset(&slots[i],0,sizeof slots[i]);break;}  /* not begun: the caller reads it */
   wait=1;break;  /* being read now: one read, not two */
  }
  mutex_unlock(&lock);
  if(!wait){++dc_level_prefetch.missed;return 0;}
  /* The slot stays the reader's: a late read is staged and goes stale. */
  if(!give_up)give_up=timer_ms_gettime64()+TAKE_WAIT_MS;
  else if(timer_ms_gettime64()>=give_up){++dc_level_prefetch.abandoned;return 0;}
  ++dc_level_prefetch.waited;thd_sleep(1);
 }
}
void dc_level_prefetch_free(unsigned char *data){free(data);}
