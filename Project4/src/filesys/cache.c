#include "filesys/cache.h"
#include <debug.h>
#include <string.h>
#include "filesys/filesys.h"
#include "threads/synch.h"
#include "devices/timer.h"
#include "threads/thread.h"
#include "filesys/inode.h"

#define CACHE_SIZE 64

/* The table lock protects tags, transitions, pins and the clock.
   A pin stabilizes a tag while waiting for the entry's data lock.
   Never take a second pin or call the filesystem with an entry held. */
struct cache_entry
  {
    block_sector_t sector, incoming;
    unsigned pins;
    bool valid, accessed, loading;
    struct lock lock;
    bool dirty;
    uint8_t data[BLOCK_SECTOR_SIZE];
  };

static struct cache_entry entries[CACHE_SIZE];
static unsigned hand;
static struct lock table;
static struct condition changed;

void
cache_init (void)
{
  unsigned i;
  lock_init (&table);
  cond_init (&changed);
  for (i = 0; i < CACHE_SIZE; i++)
    lock_init (&entries[i].lock);
}

/* Both names stay reserved until the outgoing write and incoming read
   finish.  In particular a miss for the old tag must not read stale data. */
static struct cache_entry *
cache_lookup (block_sector_t sector)
{
  unsigned i;
  for (i = 0; i < CACHE_SIZE; i++)
    {
      struct cache_entry *e = &entries[i];
      if ((e->valid && e->sector == sector)
          || (e->loading && e->incoming == sector))
        return e;
    }
  return NULL;
}

static struct cache_entry *
cache_select_victim (void)
{
  unsigned i;
  for (i = 0; i < CACHE_SIZE; i++)
    if (!entries[i].valid && !entries[i].loading)
      return &entries[i];

  for (i = 0; i < 2 * CACHE_SIZE; i++)
    {
      struct cache_entry *e = &entries[hand];
      hand = (hand + 1) % CACHE_SIZE;
      if (e->pins != 0)
        continue;
      if (!e->accessed)
        return e;
      e->accessed = false;
    }
  return NULL;
}

static void
cache_flush_entry (struct cache_entry *e)
{
  if (e->dirty)
    {
      block_write (fs_device, e->sector, e->data);
      e->dirty = false;
    }
}

/* Returns a pinned, locked entry.  OVERWRITE promises to replace every
   byte before releasing the data lock, even on a cold miss.  PREFETCH
   skips resident and in-flight requests and never waits for a free slot. */
static struct cache_entry *
cache_acquire (block_sector_t sector, bool overwrite, bool prefetch)
{
  struct cache_entry *e;
  lock_acquire (&table);
  for (;;)
    {
      e = cache_lookup (sector);
      if (prefetch && e != NULL)
        {
          lock_release (&table);
          return NULL;
        }
      if (e != NULL)
        {
          if (!e->loading)
            {
              e->pins++;
              e->accessed = true;
              lock_release (&table);
              lock_acquire (&e->lock);
              return e;
            }
        }
      else if ((e = cache_select_victim ()) != NULL)
        break;
      if (prefetch)
        {
          lock_release (&table);
          return NULL;
        }
      cond_wait (&changed, &table);
    }

  e->pins = 1;
  e->incoming = sector;
  e->loading = true;
  lock_release (&table);

  lock_acquire (&e->lock);
  cache_flush_entry (e);
  if (!overwrite)
    block_read (fs_device, sector, e->data);

  lock_acquire (&table);
  e->sector = sector;
  e->valid = e->accessed = true;
  e->loading = false;
  cond_broadcast (&changed, &table);
  lock_release (&table);
  return e;
}

static void
cache_release (struct cache_entry *e, bool dirty)
{
  if (dirty)
    e->dirty = true;
  lock_release (&e->lock);
  lock_acquire (&table);
  ASSERT (e->pins > 0);
  if (--e->pins == 0)
    cond_broadcast (&changed, &table);
  lock_release (&table);
}

void
cache_read (block_sector_t sector, size_t offset, void *dst, size_t size)
{
  struct cache_entry *e;
  ASSERT (offset < BLOCK_SECTOR_SIZE && size <= BLOCK_SECTOR_SIZE - offset);
  e = cache_acquire (sector, false, false);
  memcpy (dst, e->data + offset, size);
  cache_release (e, false);
}

void
cache_write (block_sector_t sector, size_t offset, const void *src, size_t size)
{
  struct cache_entry *e;
  ASSERT (offset < BLOCK_SECTOR_SIZE && size <= BLOCK_SECTOR_SIZE - offset);
  e = cache_acquire (sector, size == BLOCK_SECTOR_SIZE, false);
  memcpy (e->data + offset, src, size);
  cache_release (e, true);
}

void
cache_zero (block_sector_t sector)
{
  struct cache_entry *e = cache_acquire (sector, true, false);
  memset (e->data, 0, BLOCK_SECTOR_SIZE);
  cache_release (e, true);
}

/* The allocator still owns the sector.  Wait out outstanding I/O before
   discarding the dirty contents and making the sector reusable. */
void
cache_invalidate (block_sector_t sector)
{
  struct cache_entry *e;
  lock_acquire (&table);
  while ((e = cache_lookup (sector)) != NULL && e->pins != 0)
    cond_wait (&changed, &table);
  if (e != NULL)
    e->dirty = e->valid = e->accessed = false;
  lock_release (&table);
}

void
cache_flush_all (void)
{
  unsigned i;
  for (i = 0; i < CACHE_SIZE; i++)
    {
      struct cache_entry *e = &entries[i];
      lock_acquire (&table);
      if (!e->valid || e->loading)
        {
          lock_release (&table);
          continue;
        }
      e->pins++;
      lock_release (&table);
      lock_acquire (&e->lock);
      cache_flush_entry (e);
      cache_release (e, false);
    }
}

void
cache_terminate (void)
{
  cache_flush_all ();
}

/* Queue logical positions, not adjacent device sectors.  A reference
   keeps even an unlinked file's old mapping alive until the job ends. */
#define QUEUE_SIZE 32
struct request
  {
    struct inode *inode;
    off_t offset;
  };

static struct request queue[QUEUE_SIZE], active;
static unsigned head, count;
static struct lock jobs;
static struct condition pending;
static struct semaphore stopped;
static bool stopping;
static tid_t flusher;

void
cache_readahead (struct inode *inode, off_t offset)
{
  unsigned i;
  lock_acquire (&jobs);
  if (stopping || count == QUEUE_SIZE
      || (active.inode == inode && active.offset == offset))
    goto done;
  for (i = 0; i < count; i++)
    {
      struct request *r = &queue[(head + i) % QUEUE_SIZE];
      if (r->inode == inode && r->offset == offset)
        goto done;
    }
  queue[(head + count) % QUEUE_SIZE] =
    (struct request) { inode_reopen (inode), offset };
  count++;
  cond_signal (&pending, &jobs);
 done:
  lock_release (&jobs);
}

static void
read_worker (void *aux UNUSED)
{
  for (;;)
    {
      bool cancel;
      block_sector_t sector;
      lock_acquire (&jobs);
      while (!stopping && count == 0)
        cond_wait (&pending, &jobs);
      if (count == 0)
        {
          lock_release (&jobs);
          break;
        }
      active = queue[head];
      head = (head + 1) % QUEUE_SIZE;
      count--;
      cancel = stopping;
      lock_release (&jobs);

      if (!cancel && inode_next_sector (active.inode, active.offset, &sector))
        {
          struct cache_entry *e = cache_acquire (sector, false, true);
          if (e != NULL)
            cache_release (e, false);
        }
      /* Do not leave a stale identity in the deduplication slot after
         the last reference is released.  Close outside the queue lock. */
      struct inode *done = active.inode;
      lock_acquire (&jobs);
      active.inode = NULL;
      lock_release (&jobs);
      inode_close (done);
    }
  thread_current ()->exit_notify = &stopped;
}

static void
flush_worker (void *aux UNUSED)
{
  while (timer_sleep_interruptible (5 * TIMER_FREQ, &stopping))
    cache_flush_all ();
  thread_current ()->exit_notify = &stopped;
}

void
cache_start (void)
{
  lock_init (&jobs);
  cond_init (&pending);
  sema_init (&stopped, 0);
  flusher = thread_create ("write-behind", PRI_DEFAULT, flush_worker, NULL);
  if (flusher == TID_ERROR
      || thread_create ("read-ahead", PRI_DEFAULT, read_worker, NULL) == TID_ERROR)
    PANIC ("cannot start cache workers");
}

/* Wait without holding a lock used by either worker.  Canceled requests
   still have to release references before free_map_close. */
void
cache_stop (void)
{
  lock_acquire (&jobs);
  stopping = true;
  cond_signal (&pending, &jobs);
  lock_release (&jobs);
  timer_wake (flusher);
  sema_down (&stopped);
  sema_down (&stopped);
}
