#include "filesys/cache.h"
#include "filesys/filesys.h"
#include <debug.h>
#include <stdio.h>
#include <string.h>
#include "filesys/file.h"
#include "filesys/free-map.h"
#include "filesys/inode.h"
#include "filesys/directory.h"
#include "threads/thread.h"
#include "threads/interrupt.h"
#include "threads/synch.h"

static bool mounted, shutting_down;
static unsigned operations;
static struct semaphore drained;

/* Shutdown admission only.  On uniprocessor Pintos, interrupts need be
   off only for the counter update.  No lock spans a filesystem operation.
   Once power-off starts, new callers cannot enter the unmounted volume. */
void
filesys_enter (void)
{
  enum intr_level old = intr_disable ();
  while (shutting_down)
    thread_block ();
  operations++;
  intr_set_level (old);
}

void
filesys_leave (void)
{
  enum intr_level old = intr_disable ();
  ASSERT (operations > 0);
  if (--operations == 0 && shutting_down)
    sema_up (&drained);
  intr_set_level (old);
}

/* Partition that contains the file system. */
struct block *fs_device;

static void do_format (void);

/* Initializes the file system module.
   If FORMAT is true, reformats the file system. */
void
filesys_init (bool format) 
{
  fs_device = block_get_role (BLOCK_FILESYS);
  if (fs_device == NULL)
    PANIC ("No file system device found, can't initialize file system.");

  sema_init (&drained, 0);
  cache_init ();
  inode_init ();
  free_map_init ();

  if (format) 
    do_format ();

  free_map_open ();
  cache_start ();
  mounted = true;
}

/* Shuts down the file system module, writing any unwritten data
   to disk. */
void
filesys_done (void) 
{
  enum intr_level old = intr_disable ();
  /* Panic runs with interrupts disabled and cannot wait for disk IRQs. */
  if (!mounted || old == INTR_OFF)
    {
      intr_set_level (old);
      return;
    }
  if (shutting_down)
    thread_block ();  /* Only the shutdown owner returns to power off. */
  shutting_down = true;
  if (operations != 0)
    sema_down (&drained);
  intr_set_level (old);

  cache_stop ();
  free_map_close ();
  cache_terminate ();
}

/* Resolve all but the final component, retaining just one directory at
   a time.  A slash-only path names the root's "." entry. */
static struct dir *
resolve_parent (const char *path, char name[NAME_MAX + 1], bool *trailing)
{
  struct dir *dir;
  struct dir *cwd = thread_current ()->cwd;

  if (path == NULL || *path == '\0')
    return NULL;
  dir = *path == '/' || cwd == NULL ? dir_open_root () : dir_reopen (cwd);
  while (*path == '/')
    path++;
  if (*path == '\0')
    {
      strlcpy (name, ".", NAME_MAX + 1);
      *trailing = true;
      return dir;
    }

  while (dir != NULL)
    {
      struct inode *next;
      size_t len = 0;
      while (*path != '\0' && *path != '/')
        {
          if (len == NAME_MAX)
            goto fail;
          name[len++] = *path++;
        }
      name[len] = '\0';
      *trailing = *path == '/';
      while (*path == '/')
        path++;
      if (*path == '\0')
        return dir;
      if (!dir_lookup (dir, name, &next))
        goto fail;
      dir_close (dir);
      dir = dir_open (next);
    }
 fail:
  dir_close (dir);
  return NULL;
}

static struct inode *
resolve_inode (const char *path)
{
  char name[NAME_MAX + 1];
  bool trailing;
  struct dir *parent = resolve_parent (path, name, &trailing);
  struct inode *inode = NULL;

  if (parent != NULL && dir_lookup (parent, name, &inode)
      && trailing && !inode_is_dir (inode))
    {
      inode_close (inode);
      inode = NULL;
    }
  dir_close (parent);
  return inode;
}

static bool
create_entry (const char *path, off_t size, bool directory)
{
  char name[NAME_MAX + 1];
  bool trailing;
  struct dir *dir = resolve_parent (path, name, &trailing);
  block_sector_t sector;
  bool success = false;

  if (dir == NULL || size < 0 || (trailing && !directory)
      || !strcmp (name, ".") || !strcmp (name, "..")
      || !free_map_allocate (1, &sector))
    goto done;

  if (!(directory ? dir_create (sector, 2) : inode_create (sector, size)))
    free_map_release (sector, 1);
  else if ((!directory
            || dir_init_entries (sector, inode_get_inumber (dir_get_inode (dir))))
           && dir_add (dir, name, sector))
    success = true;
  else
    inode_discard_created (sector);

 done:
  dir_close (dir);
  return success;
}

bool
filesys_create (const char *path, off_t initial_size)
{
  return create_entry (path, initial_size, false);
}

bool
filesys_mkdir (const char *path)
{
  return create_entry (path, 0, true);
}

bool
filesys_chdir (const char *path)
{
  struct thread *t = thread_current ();
  struct dir *next = dir_open (resolve_inode (path));
  if (next == NULL)
    return false;
  dir_close (t->cwd);
  t->cwd = next;
  return true;
}

struct file *
filesys_open (const char *path)
{
  return file_open (resolve_inode (path));
}

bool
filesys_remove (const char *path)
{
  char name[NAME_MAX + 1];
  bool trailing;
  struct dir *dir = resolve_parent (path, name, &trailing);
  bool success = dir != NULL && dir_remove (dir, name, trailing);
  dir_close (dir);
  return success;
}

/* Formats the file system. */
static void
do_format (void)
{
  printf ("Formatting file system...");
  free_map_create ();
  if (!dir_create (ROOT_DIR_SECTOR, 16)
      || !dir_init_entries (ROOT_DIR_SECTOR, ROOT_DIR_SECTOR))
    PANIC ("root directory creation failed");
  free_map_close ();
  printf ("done.\n");
}
