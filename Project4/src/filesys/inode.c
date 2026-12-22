#include "filesys/cache.h"
#include "filesys/inode.h"
#include <list.h>
#include <debug.h>
#include <round.h>
#include <string.h>
#include "filesys/filesys.h"
#include "filesys/free-map.h"
#include "threads/malloc.h"
#include "threads/synch.h"

/* Identifies an inode. */
#define INODE_MAGIC 0x494e4f44

#define INODE_DIRECTORY 1u
#define DIRECT_CNT 123
#define PTR_CNT (BLOCK_SECTOR_SIZE / sizeof (block_sector_t))
#define DOUBLE_BASE (DIRECT_CNT + PTR_CNT)
#define MAX_BLOCKS (DOUBLE_BASE + PTR_CNT * PTR_CNT)
#define INVALID_SECTOR ((block_sector_t) -1)

struct inode_disk
  {
    off_t length;
    uint32_t magic;
    uint32_t flags;                     /* Persistent inode type flags. */
    block_sector_t direct[DIRECT_CNT];
    block_sector_t indirect;
    block_sector_t doubly_indirect;
  };

static size_t
bytes_to_sectors (off_t size)
{
  return DIV_ROUND_UP (size, BLOCK_SECTOR_SIZE);
}

static bool
valid_length (off_t length)
{
  return length >= 0 && (size_t) length <= MAX_BLOCKS * BLOCK_SECTOR_SIZE
         && bytes_to_sectors (length) <= block_size (fs_device);
}

/* In-memory inode. */
struct inode 
  {
    struct list_elem elem;              /* Element in inode list. */
    block_sector_t sector;              /* Sector number of disk location. */
    struct lock directory;              /* Entry operations across all handles. */
    struct lock guard;                  /* Mapping admission only. */
    struct condition turn;
    unsigned next, serving, readers;
    bool writer;
    int open_cnt;                       /* Number of openers. */
    bool removed;                       /* True if deleted, false otherwise. */
    int deny_write_cnt;                 /* 0: writes ok, >0: deny writes. */
  };

/* FIFO admission groups adjacent readers.  New arrivals cannot bypass
   a waiting extender, and a stream of extenders cannot starve readers. */
static struct lock open_lock;

static void
mapping_enter (struct inode *inode, bool exclusive)
{
  unsigned ticket;
  lock_acquire (&inode->guard);
  ticket = inode->next++;
  while (ticket != inode->serving || inode->writer
         || (exclusive && inode->readers != 0))
    cond_wait (&inode->turn, &inode->guard);
  inode->serving++;
  if (exclusive)
    inode->writer = true;
  else
    {
      inode->readers++;
      cond_broadcast (&inode->turn, &inode->guard);
    }
  lock_release (&inode->guard);
}

static void
mapping_leave (struct inode *inode)
{
  lock_acquire (&inode->guard);
  if (inode->writer)
    inode->writer = false;
  else
    {
      ASSERT (inode->readers > 0);
      inode->readers--;
    }
  if (inode->readers == 0)
    cond_broadcast (&inode->turn, &inode->guard);
  lock_release (&inode->guard);
}

void
inode_dir_lock (struct inode *inode)
{
  lock_acquire (&inode->directory);
}

void
inode_dir_unlock (struct inode *inode)
{
  lock_release (&inode->directory);
}

/* A slot survives eviction.  Copy only a single word before following a
   pointer or allocating another sector, never a pinned parent buffer. */
struct slot
  {
    block_sector_t sector;
    size_t offset;
  };

#define FIELD(S, F) ((struct slot) { (S), offsetof (struct inode_disk, F) })
#define INDEX(S, I) ((struct slot) { (S), (I) * sizeof (block_sector_t) })

static uint32_t
get_word (struct slot slot)
{
  uint32_t value;
  cache_read (slot.sector, slot.offset, &value, sizeof value);
  return value;
}

static void
put_word (struct slot slot, uint32_t value)
{
  cache_write (slot.sector, slot.offset, &value, sizeof value);
}

static bool
valid_pointer (block_sector_t sector)
{
  return sector > ROOT_DIR_SECTOR && sector < block_size (fs_device);
}

/* LIMIT can include reserved data beyond the unpublished EOF. */
static block_sector_t
byte_to_sector (block_sector_t disk, off_t pos, off_t limit)
{
  size_t n;
  block_sector_t sector;

  if (pos < 0 || pos >= limit)
    return INVALID_SECTOR;
  n = pos / BLOCK_SECTOR_SIZE;
  if (n >= MAX_BLOCKS)
    return INVALID_SECTOR;
  if (n < DIRECT_CNT)
    sector = get_word (FIELD (disk, direct[n]));
  else
    {
      if (n < DOUBLE_BASE)
        {
          sector = get_word (FIELD (disk, indirect));
          n -= DIRECT_CNT;
        }
      else
        {
          sector = get_word (FIELD (disk, doubly_indirect));
          n -= DOUBLE_BASE;
          if (!valid_pointer (sector))
            return INVALID_SECTOR;
          sector = get_word (INDEX (sector, n / PTR_CNT));
          n %= PTR_CNT;
        }
      if (!valid_pointer (sector))
        return INVALID_SECTOR;
      sector = get_word (INDEX (sector, n));
    }
  return valid_pointer (sector) ? sector : INVALID_SECTOR;
}

/* Link each zeroed allocation immediately so even a partially populated
   branch remains reachable by release_from on ENOSPC. */
static bool
reserve_branch (struct slot slot, unsigned level, size_t first, size_t count)
{
  block_sector_t sector = get_word (slot);
  size_t span = level == 1 ? 1 : PTR_CNT;
  size_t i;

  if (sector == 0)
    {
      if (!free_map_allocate (1, &sector))
        return false;
      cache_zero (sector);
      put_word (slot, sector);
    }
  if (level == 0)
    return true;
  for (i = first / span; i * span < count; i++)
    {
      size_t start = i * span;
      size_t begin = first > start ? first - start : 0;
      size_t end = count - start < span ? count - start : span;
      if (!reserve_branch (INDEX (sector, i), level - 1, begin, end))
        return false;
    }
  return true;
}

static void
release_branch (struct slot slot, unsigned level, size_t keep)
{
  block_sector_t sector = get_word (slot);
  if (sector == 0)
    return;
  ASSERT (valid_pointer (sector));
  if (level > 0)
    {
      size_t span = level == 1 ? 1 : PTR_CNT;
      size_t i;
      for (i = keep / span; i < PTR_CNT; i++)
        release_branch (INDEX (sector, i), level - 1,
                        keep > i * span ? keep - i * span : 0);
    }
  if (keep == 0)
    {
      put_word (slot, 0);
      free_map_release (sector, 1);
    }
}

static void
release_from (block_sector_t disk, size_t keep)
{
  size_t i;
  for (i = keep; i < DIRECT_CNT; i++)
    release_branch (FIELD (disk, direct[i]), 0, 0);
  if (keep < DOUBLE_BASE)
    release_branch (FIELD (disk, indirect), 1,
                    keep > DIRECT_CNT ? keep - DIRECT_CNT : 0);
  release_branch (FIELD (disk, doubly_indirect), 2,
                  keep > DOUBLE_BASE ? keep - DOUBLE_BASE : 0);
}

/* Allocate before modifying any file data.  Do not publish the length
   until the caller has also written the requested bytes. */
static bool
reserve_length (block_sector_t disk, off_t length)
{
  size_t old = bytes_to_sectors (get_word (FIELD (disk, length)));
  size_t count = bytes_to_sectors (length);
  size_t i;

  for (i = old; i < count && i < DIRECT_CNT; i++)
    if (!reserve_branch (FIELD (disk, direct[i]), 0, 0, 1))
      goto fail;
  if (count > DIRECT_CNT && old < DOUBLE_BASE
      && !reserve_branch (FIELD (disk, indirect), 1,
                          old > DIRECT_CNT ? old - DIRECT_CNT : 0,
                          count < DOUBLE_BASE ? count - DIRECT_CNT : PTR_CNT))
    goto fail;
  if (count > DOUBLE_BASE
      && !reserve_branch (FIELD (disk, doubly_indirect), 2,
                          old > DOUBLE_BASE ? old - DOUBLE_BASE : 0,
                          count - DOUBLE_BASE))
    goto fail;
  return true;

 fail:
  release_from (disk, old);
  return false;
}

/* List of open inodes, so that opening a single inode twice
   returns the same `struct inode'. */
static struct list open_inodes;

/* Initializes the inode module. */
void
inode_init (void) 
{
  lock_init (&open_lock);
  list_init (&open_inodes);
}

/* Initializes an inode with LENGTH bytes of data and
   writes the new inode to sector SECTOR on the file system
   device.
   Returns true if successful.
   Returns false if memory or disk allocation fails. */
static bool
create_inode (block_sector_t sector, off_t length, uint32_t flags)
{
  ASSERT (sizeof (struct inode_disk) == BLOCK_SECTOR_SIZE);
  if (!valid_length (length))
    return false;
  cache_zero (sector);
  put_word (FIELD (sector, magic), INODE_MAGIC);
  put_word (FIELD (sector, flags), flags);
  if (!reserve_length (sector, length))
    return false;
  put_word (FIELD (sector, length), length);
  return true;
}

bool
inode_create (block_sector_t sector, off_t length)
{
  return create_inode (sector, length, 0);
}

bool
inode_create_dir (block_sector_t sector, off_t length)
{
  return create_inode (sector, length, INODE_DIRECTORY);
}

bool
inode_is_dir (const struct inode *inode)
{
  return (get_word (FIELD (inode->sector, flags)) & INODE_DIRECTORY) != 0;
}

bool
inode_is_shared (const struct inode *inode)
{
  bool shared;
  lock_acquire (&open_lock);
  shared = inode->open_cnt > 1;
  lock_release (&open_lock);
  return shared;
}

/* Only for an unlinked new inode with no outstanding references. */
void
inode_discard_created (block_sector_t sector)
{
  ASSERT (valid_pointer (sector));
  ASSERT (get_word (FIELD (sector, magic)) == INODE_MAGIC);
  release_from (sector, 0);
  free_map_release (sector, 1);
}

/* Reads an inode from SECTOR
   and returns a `struct inode' that contains it.
   Returns a null pointer if memory allocation fails. */
struct inode *
inode_open (block_sector_t sector)
{
  struct list_elem *e;
  struct inode *inode;

  /* The registry holds only runtime state.  No cache I/O under open_lock. */
  lock_acquire (&open_lock);
  for (e = list_begin (&open_inodes); e != list_end (&open_inodes);
       e = list_next (e))
    {
      inode = list_entry (e, struct inode, elem);
      if (inode->sector == sector)
        {
          inode->open_cnt++;
          lock_release (&open_lock);
          return inode;
        }
    }

  inode = calloc (1, sizeof *inode);
  if (inode != NULL)
    {
      inode->sector = sector;
      inode->open_cnt = 1;
      lock_init (&inode->directory);
      lock_init (&inode->guard);
      cond_init (&inode->turn);
      list_push_front (&open_inodes, &inode->elem);
    }
  lock_release (&open_lock);
  return inode;
}

/* Reopens and returns INODE. */
struct inode *
inode_reopen (struct inode *inode)
{
  if (inode != NULL)
    {
      lock_acquire (&open_lock);
      inode->open_cnt++;
      lock_release (&open_lock);
    }
  return inode;
}

/* Returns INODE's inode number. */
block_sector_t
inode_get_inumber (const struct inode *inode)
{
  return inode->sector;
}

/* Detach the last reference before doing potentially blocking reclamation.
   Removed sectors cannot be looked up again until returned to the map. */
void
inode_close (struct inode *inode)
{
  if (inode == NULL)
    return;

  lock_acquire (&open_lock);
  ASSERT (inode->open_cnt > 0);
  if (--inode->open_cnt != 0)
    {
      lock_release (&open_lock);
      return;
    }
  list_remove (&inode->elem);
  lock_release (&open_lock);
  if (inode->removed)
    {
      release_from (inode->sector, 0);
      free_map_release (inode->sector, 1);
    }
  free (inode);
}

/* Marks INODE to be deleted when it is closed by the last caller who
   has it open. */
void
inode_remove (struct inode *inode) 
{
  ASSERT (inode != NULL);
  lock_acquire (&open_lock);
  inode->removed = true;
  lock_release (&open_lock);
}

/* Only called by the read-ahead worker with its own live reference. */
bool
inode_next_sector (struct inode *inode, off_t offset, block_sector_t *out)
{
  bool removed;
  lock_acquire (&open_lock);
  removed = inode->removed;
  lock_release (&open_lock);
  if (removed)
    return false;
  mapping_enter (inode, false);
  *out = byte_to_sector (inode->sector, offset, inode_length (inode));
  mapping_leave (inode);
  return *out != INVALID_SECTOR;
}

/* Reads up to SIZE bytes, stopping at EOF. */
off_t
inode_read_at (struct inode *inode, void *buffer_, off_t size, off_t offset)
{
  uint8_t *buffer = buffer_;
  off_t bytes_read = 0;
  off_t length;

  mapping_enter (inode, false);
  length = inode_length (inode);
  if (offset < 0 || offset >= length)
    size = 0;
  else if (size > length - offset)
    size = length - offset;
  while (size > 0)
    {
      block_sector_t sector = byte_to_sector (inode->sector, offset, length);
      int ofs = offset % BLOCK_SECTOR_SIZE;
      int chunk = BLOCK_SECTOR_SIZE - ofs;
      if (sector == INVALID_SECTOR)
        break;
      if (chunk > size)
        chunk = size;
      cache_read (sector, ofs, buffer + bytes_read, chunk);
      off_t next = offset - ofs + BLOCK_SECTOR_SIZE;
      if (next < length && inode->sector != FREE_MAP_SECTOR
          && !inode_is_dir (inode))
        cache_readahead (inode, next);
      size -= chunk;
      offset += chunk;
      bytes_read += chunk;
    }
  mapping_leave (inode);
  return bytes_read;
}

/* Every allocated sector starts zeroed and writes preserve bytes outside
   the requested range.  Since files never shrink, the unused tail of the
   old last sector also stays zero across seeks and reopens. */
off_t
inode_write_at (struct inode *inode, const void *buffer_, off_t size,
                off_t offset)
{
  const uint8_t *buffer = buffer_;
  off_t bytes_written = 0;
  off_t old, end;

  if (size <= 0 || offset < 0 || size > INT32_MAX - offset)
    return 0;
  end = offset + size;
  mapping_enter (inode, false);
  old = inode_length (inode);
  if (end > old)
    {
      mapping_leave (inode);
      mapping_enter (inode, true);
      old = inode_length (inode);  /* Another extender could have won. */
    }
  if (inode->deny_write_cnt)
    goto done;
  if (end > old)
    {
      /* The bitmap is preallocated.  Growing it would recurse into
         free_map_allocate while it is persisting a bitmap update. */
      if (inode->sector == FREE_MAP_SECTOR || !valid_length (end))
        goto done;
      if (bytes_to_sectors (end) > bytes_to_sectors (old)
          && !reserve_length (inode->sector, end))
        goto done;
    }

  while (size > 0)
    {
      block_sector_t sector = byte_to_sector (inode->sector, offset, end);
      int ofs = offset % BLOCK_SECTOR_SIZE;
      int chunk = BLOCK_SECTOR_SIZE - ofs;
      if (sector == INVALID_SECTOR)
        break;
      if (chunk > size)
        chunk = size;
      cache_write (sector, ofs, buffer + bytes_written, chunk);
      size -= chunk;
      offset += chunk;
      bytes_written += chunk;
    }

  if (end > old)
    {
      off_t length = bytes_written > 0 && offset > old ? offset : old;
      if (length < end)
        release_from (inode->sector, bytes_to_sectors (length));
      if (length > old)
        put_word (FIELD (inode->sector, length), length);
    }
 done:
  mapping_leave (inode);
  return bytes_written;
}

/* Disables writes to INODE.
   May be called at most once per inode opener. */
void
inode_deny_write (struct inode *inode) 
{
  mapping_enter (inode, true);
  lock_acquire (&open_lock);
  inode->deny_write_cnt++;
  ASSERT (inode->deny_write_cnt <= inode->open_cnt);
  lock_release (&open_lock);
  mapping_leave (inode);
}

/* Re-enables writes to INODE.
   Must be called once by each inode opener who has called
   inode_deny_write() on the inode, before closing the inode. */
void
inode_allow_write (struct inode *inode) 
{
  mapping_enter (inode, true);
  lock_acquire (&open_lock);
  ASSERT (inode->deny_write_cnt > 0);
  ASSERT (inode->deny_write_cnt <= inode->open_cnt);
  inode->deny_write_cnt--;
  lock_release (&open_lock);
  mapping_leave (inode);
}

/* The cache entry lock makes this one-word snapshot safe for filesize.
   Extenders publish it only after all new bytes are initialized. */
off_t
inode_length (const struct inode *inode)
{
  return get_word (FIELD (inode->sector, length));
}
