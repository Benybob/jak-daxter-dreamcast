/* One lock around the /cd driver's cached calls, and a read-ahead under it
 * (AI-assisted), ISC.
 *
 * KOS 2.2.1's fs_iso9660 finds a sector in its cache and returns the slot's
 * number after letting go of the cache's lock; find_object, iso_read and
 * iso_readdir then go through that slot. Another thread's open or read moves
 * the slots (most recent last), and the first thread goes on in some other
 * sector. In the Village 2 warp the draw's directory search went from sector
 * 45021 into 45038 while the read-ahead opened a file, came to a field of
 * length 0 and never ended; a small read can copy another file's bytes. The
 * game reads the disc on several threads (level draw, read-ahead, dialogue,
 * music), so each of these calls is made whole here. The drive does one
 * command at a time in any case.
 *
 * The read-ahead: the driver sends the drive one command for every sector of
 * a read that is small or not 32-byte aligned, which is every stdio read (1 KB
 * at a time), and KOS sees a command end at the next vertical blank when the
 * drive's interrupt has not said so before: Jak's art took 2761 commands of
 * 16.6 ms. Here a short command that goes on where an earlier one ended reads
 * up to AHEAD sectors of the file at once (fewer when the heap is short), and
 * the next ones are copies. It never reads past the end of the file, and holds
 * its memory from the first such command until the last sector is used, the
 * file is closed or IDLE_MS pass without a use (dc_cd_ahead_frame).
 *
 * Linked in, it installs itself before main, after KOS has mounted /cd. The
 * ELF links with --wrap=cdrom_read_sectors_ex.
 * --dump dc_cd_lock 12, --dump dc_cd_ahead 28 */
#include <kos.h>
#include <kos/fs.h>
#include <kos/nmmgr.h>
#include <malloc.h>
#include <string.h>
#include <dc/cdrom.h>

volatile struct {uint32_t installed,calls,contended;} dc_cd_lock;
static mutex_t lock=MUTEX_INITIALIZER;
static vfs_handler_t disc;  /* the driver's own entries */

static void take(void){
 const int waited=mutex_trylock(&lock);
 if(waited)mutex_lock(&lock);
 ++dc_cd_lock.calls;if(waited)++dc_cd_lock.contended;
}
enum {SECTOR=2048,AHEAD=16,STREAMS=4};
/* What the KOS heap keeps free beside the window. */
enum {HEAP_FLOOR=48*1024,IDLE_MS=100};
uint32_t dc_level_heap_free(void) __attribute__((weak));  /* level_models.c */
volatile struct {uint32_t commands,sectors,fills,copied,refused,us,held;} dc_cd_ahead;  /* held: bytes now */
/* All of this is used with the lock held. */
static unsigned char *window;
static int window_sectors;           /* its size */
static int window_at,window_end;     /* the sectors in it not yet used */
static void *window_file,*reading;   /* whose they are; the file of the read in progress */
static int beyond;                   /* whole sectors of that file after the read in progress */
static uint64_t window_used;         /* when, in ms */
static int next_sector[STREAMS];     /* where recent commands ended */
static unsigned stream;
static void window_drop(void){free(window);dc_cd_ahead.held=0;window=NULL;window_file=NULL;window_at=window_end=0;}
int __real_cdrom_read_sectors_ex(void *to,int sector,int count,int mode);
/* Called once a frame (level_prefetch.c). Never waits for a read in progress. */
void dc_cd_ahead_frame(void){
 if(!dc_cd_ahead.held||mutex_trylock(&lock))return;
 if(window&&timer_ms_gettime64()-window_used>IDLE_MS)window_drop();
 mutex_unlock(&lock);
}
/* Gives the window back now, for an allocation that needs the room
 * (level_models.c); waits for a read in progress. */
void dc_cd_ahead_release(void){
 if(!dc_cd_ahead.held)return;
 mutex_lock(&lock);window_drop();mutex_unlock(&lock);
}
static int command(void *to,int sector,int count,int mode){
 const uint64_t t=timer_us_gettime64();const int r=__real_cdrom_read_sectors_ex(to,sector,count,mode);
 dc_cd_ahead.us+=(uint32_t)(timer_us_gettime64()-t);++dc_cd_ahead.commands;dc_cd_ahead.sectors+=(uint32_t)count;
 return r;
}
int __wrap_cdrom_read_sectors_ex(void *to,int sector,int count,int mode){
 unsigned char *out=to;unsigned i;int r,all;
 if(!reading||mode!=CDROM_READ_DMA)return command(to,sector,count,mode);
 for(i=0;i<STREAMS&&next_sector[i]!=sector;++i){}
 if(window&&sector>=window_at&&sector<window_end){
  const int n=count<window_end-sector?count:window_end-sector;
  memcpy(out,window+(size_t)(sector-(window_end-window_sectors))*SECTOR,(size_t)n*SECTOR);
  dc_cd_ahead.copied+=(uint32_t)n;out+=(size_t)n*SECTOR;sector+=n;count-=n;window_at=sector;
  if(window_at==window_end)window_drop();
 }
 if(count&&i<STREAMS&&count<AHEAD&&beyond){
  int n=AHEAD;
  for(;!window&&n>=4&&n>count;n/=2)
   if((!dc_level_heap_free||dc_level_heap_free()>=(uint32_t)n*SECTOR+HEAP_FLOOR)&&(window=memalign(32,(size_t)n*SECTOR))){
    window_sectors=n;dc_cd_ahead.held=(uint32_t)n*SECTOR;}
  if(!window)++dc_cd_ahead.refused;
  all=count+beyond<window_sectors?count+beyond:window_sectors;
  if(window&&count<all){
   /* the last sector read ends the window, whatever the count */
   unsigned char *const at=window+(size_t)(window_sectors-all)*SECTOR;
   if(command(at,sector,all,mode)!=ERR_OK)window_drop();  /* and read as asked */
   else{
    ++dc_cd_ahead.fills;memcpy(out,at,(size_t)count*SECTOR);
    window_file=reading;window_end=sector+all;window_at=sector+=count;count=0;
   }
  }
 }
 if(window)window_used=timer_ms_gettime64();
 r=count?command(out,sector,count,mode):ERR_OK;
 if(i==STREAMS)i=stream++%STREAMS;
 next_sector[i]=sector+count;
 return r;
}
static void *cd_open(vfs_handler_t *vfs,const char *name,int mode){
 void *r;take();r=disc.open(vfs,name,mode);mutex_unlock(&lock);return r;
}
static ssize_t cd_read(void *file,void *to,size_t bytes){
 ssize_t r;take();
 {const size_t size=disc.total(file),after=(size_t)disc.tell(file)+bytes;
  const size_t last=(size+SECTOR-1u)/SECTOR,used=(after+SECTOR-1u)/SECTOR;
  beyond=last>used?(int)(last-used):0;}
 reading=file;r=disc.read(file,to,bytes);reading=NULL;mutex_unlock(&lock);return r;
}
static int cd_close(void *file){
 int r;take();if(window_file==file)window_drop();r=disc.close(file);mutex_unlock(&lock);return r;
}
static dirent_t *cd_readdir(void *file){
 dirent_t *r;take();r=disc.readdir(file);mutex_unlock(&lock);return r;
}
static int cd_stat(vfs_handler_t *vfs,const char *path,struct stat *st,int flag){
 int r;take();r=disc.stat(vfs,path,st,flag);mutex_unlock(&lock);return r;
}
static __attribute__((constructor)) void install(void){
 vfs_handler_t *vfs=(vfs_handler_t *)(void *)nmmgr_lookup("/cd");
 if(!vfs||dc_cd_lock.installed||!vfs->open||!vfs->read||!vfs->readdir||!vfs->stat||
    !vfs->close||!vfs->total||!vfs->tell)return;
 disc=*vfs;
 vfs->open=cd_open;vfs->close=cd_close;vfs->read=cd_read;vfs->readdir=cd_readdir;vfs->stat=cd_stat;
 dc_cd_lock.installed=1;
}
