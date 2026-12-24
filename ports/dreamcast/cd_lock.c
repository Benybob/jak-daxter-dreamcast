/* One lock around the /cd driver's cached calls (AI-assisted), ISC.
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
 * Linked in, it installs itself before main, after KOS has mounted /cd.
 * --dump dc_cd_lock 12 */
#include <kos.h>
#include <kos/fs.h>
#include <kos/nmmgr.h>
#include <string.h>

volatile struct {uint32_t installed,calls,contended;} dc_cd_lock;
static mutex_t lock=MUTEX_INITIALIZER;
static vfs_handler_t disc;  /* the driver's own entries */

static void take(void){
 const int waited=mutex_trylock(&lock);
 if(waited)mutex_lock(&lock);
 ++dc_cd_lock.calls;if(waited)++dc_cd_lock.contended;
}
static void *cd_open(vfs_handler_t *vfs,const char *name,int mode){
 void *r;take();r=disc.open(vfs,name,mode);mutex_unlock(&lock);return r;
}
static ssize_t cd_read(void *file,void *to,size_t bytes){
 ssize_t r;take();r=disc.read(file,to,bytes);mutex_unlock(&lock);return r;
}
static dirent_t *cd_readdir(void *file){
 dirent_t *r;take();r=disc.readdir(file);mutex_unlock(&lock);return r;
}
static int cd_stat(vfs_handler_t *vfs,const char *path,struct stat *st,int flag){
 int r;take();r=disc.stat(vfs,path,st,flag);mutex_unlock(&lock);return r;
}
static __attribute__((constructor)) void install(void){
 vfs_handler_t *vfs=(vfs_handler_t *)(void *)nmmgr_lookup("/cd");
 if(!vfs||dc_cd_lock.installed||!vfs->open||!vfs->read||!vfs->readdir||!vfs->stat)return;
 disc=*vfs;
 vfs->open=cd_open;vfs->read=cd_read;vfs->readdir=cd_readdir;vfs->stat=cd_stat;
 dc_cd_lock.installed=1;
}
