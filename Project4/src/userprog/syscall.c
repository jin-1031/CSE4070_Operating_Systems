#include "userprog/syscall.h"
#include <stdio.h>
#include <string.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "threads/vaddr.h"
#include "lib/kernel/stdio.h"
#include "devices/input.h"
#include "devices/shutdown.h"
#include "userprog/process.h"
#include "userprog/pagedir.h"
#include "filesys/filesys.h"
#include "filesys/file.h"
#include "filesys/directory.h"
#include "filesys/inode.h"
#include "threads/synch.h"
#include "threads/palloc.h"
#ifdef VM
#include "vm/page.h"
#include "vm/frame.h"
#endif

static void syscall_handler (struct intr_frame *);
static void check_address (const void *) UNUSED;
static void check_buffer (const void *, unsigned, bool);
static char *copy_string (const char *);
static int transfer (int, void *, unsigned, bool);
static int get_arg (struct intr_frame *, int);
static void exit_process (int);

void
syscall_init (void)
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void
exit_process (int status)
{
  thread_current ()->exit_status = status;
  printf ("%s: exit(%d)\n", thread_name (), status);
  thread_exit ();
}

static void
check_address (const void *addr)
{
#ifdef VM
  struct vm_page *p = vm_pin (addr, false, thread_current ()->user_esp);
  if (p == NULL) exit_process (-1);
  frame_unpin (p);
#else
  if (addr == NULL ||
      !is_user_vaddr (addr) ||
      pagedir_get_page (thread_current ()->pagedir, addr) == NULL)
    exit_process (-1);
#endif
}

static void
check_buffer (const void *buffer, unsigned size, bool write UNUSED)
{
  uintptr_t start = (uintptr_t) buffer, end;
  if (size == 0) return;
  if (start < PGSIZE || start >= (uintptr_t) PHYS_BASE
      || size > (uintptr_t) PHYS_BASE - start) exit_process (-1);
  end = start + size;
  while (start < end)
    {
#ifdef VM
      struct vm_page *p = vm_pin ((void *) start, write, thread_current ()->user_esp);
      if (p == NULL) exit_process (-1);
      frame_unpin (p);
#else
      check_address ((void *) start);
      if (write && !pagedir_is_writable (thread_current ()->pagedir,
                                         (void *) start))
        exit_process (-1);
#endif
      start += PGSIZE - pg_ofs ((void *) start);
    }
}

/* Copy strings before entering the filesystem. Only one user page is
   pinned at a time; the kernel copy remains stable across eviction. */
static char *
copy_string (const char *user)
{
  char *copy = palloc_get_page (0);
  size_t i = 0;
  if (copy == NULL) exit_process (-1);
  while (i < PGSIZE)
    {
      size_t j, count = PGSIZE - pg_ofs (user + i);
#ifdef VM
      struct vm_page *p = vm_pin (user + i, false, thread_current ()->user_esp);
      if (p == NULL) { palloc_free_page (copy); exit_process (-1); }
#else
      if (user + i == NULL || !is_user_vaddr (user + i)
          || pagedir_get_page (thread_current ()->pagedir, user + i) == NULL)
        { palloc_free_page (copy); exit_process (-1); }
#endif
      if (count > PGSIZE - i) count = PGSIZE - i;
      for (j = 0; j < count; j++)
        {
          copy[i+j] = user[i+j];
          if (copy[i+j] == '\0') break;
        }
#ifdef VM
      frame_unpin (p);
#endif
      if (j < count) return copy;
      i += count;
    }
  palloc_free_page (copy); exit_process (-1);
  NOT_REACHED ();
}

/* Each process owns its handles; the descriptor type never changes. */
static struct file *
descriptor (int fd)
{
  return fd >= 2 && fd < 128 ? thread_current ()->fd_table[fd] : NULL;
}

/* Copy a checked directory name after leaving the filesystem, pinning one page at
   a time when VM is enabled. */
static void
copy_name_out (char *out, const char *name)
{
  size_t left = strlen (name) + 1;
  while (left > 0)
    {
      size_t n = PGSIZE - pg_ofs (out);
#ifdef VM
      struct vm_page *p = vm_pin (out, true, thread_current ()->user_esp);
      if (p == NULL)
        exit_process (-1);
#endif
      if (n > left)
        n = left;
      memcpy (out, name, n);
#ifdef VM
      frame_unpin (p);
#endif
      out += n;
      name += n;
      left -= n;
    }
}

static int
transfer (int fd, void *buffer, unsigned size, bool read)
{
  struct file *file = NULL;
  unsigned done = 0;
  check_buffer (buffer, size, read);
  file = descriptor (fd);
  if (file != NULL && file_get_dir (file) != NULL) return -1;
  if (file == NULL && !((read && fd == 0) || (!read && fd == 1))) return -1;
  while (done < size)
    {
      uint8_t *at = (uint8_t *) buffer + done;
      unsigned count = PGSIZE - pg_ofs (at);
      int n;
#ifdef VM
      struct vm_page *p = vm_pin (at, read, thread_current ()->user_esp);
      if (p == NULL) exit_process (-1);
#endif
      if (count > size - done) count = size - done;
      if (file != NULL)
        {
          filesys_enter ();
          n = read ? file_read (file, at, count) : file_write (file, at, count);
          filesys_leave ();
        }
      else if (read)
        {
          unsigned i;
          for (i = 0; i < count; i++) at[i] = input_getc ();
          n = count;
        }
      else { putbuf ((const char *) at, count); n = count; }
#ifdef VM
      frame_unpin (p);
#endif
      if (n < 0) return done ? (int) done : -1;
      done += n;
      if ((unsigned) n < count) break;
    }
  return done;
}

static int
get_arg (struct intr_frame *f, int index)
{
  const uint8_t *addr =
    (const uint8_t *) f->esp + index * sizeof (int);
  int value;

  size_t done = 0;
  while (done < sizeof value)
    {
      size_t count = PGSIZE - pg_ofs (addr + done);
#ifdef VM
      struct vm_page *p = vm_pin (addr + done, false, thread_current ()->user_esp);
      if (p == NULL) exit_process (-1);
#else
      check_address (addr + done);
#endif
      if (count > sizeof value - done) count = sizeof value - done;
      memcpy ((uint8_t *) &value + done, addr + done, count);
#ifdef VM
      frame_unpin (p);
#endif
      done += count;
    }

  return value;
}

static void
syscall_handler (struct intr_frame *f)
{
#ifdef VM
  thread_current ()->user_esp = f->esp;
#endif
  int syscall_number = get_arg (f, 0);

  switch (syscall_number)
    {
      case SYS_HALT:
        shutdown_power_off ();
        break;

      case SYS_EXIT:
        exit_process (get_arg (f, 1));
        break;

      case SYS_CREATE:
        {
          unsigned initial_size = (unsigned) get_arg (f, 2);
          char *file = copy_string ((const char *) get_arg (f, 1));


          filesys_enter ();
          f->eax = filesys_create (file, initial_size);
          filesys_leave ();
          palloc_free_page (file);
          break;
        }

      case SYS_REMOVE:
        {
          char *file = copy_string ((const char *) get_arg (f, 1));


          filesys_enter ();
          f->eax = filesys_remove (file);
          filesys_leave ();
          palloc_free_page (file);
          break;
        }

      case SYS_OPEN:
        {
          char *file_name = copy_string ((const char *) get_arg (f, 1));
          struct file *file;
          int fd;


          filesys_enter ();
          file = filesys_open (file_name);
          filesys_leave ();
          palloc_free_page (file_name);

          if (file == NULL)
            {
              f->eax = -1;
              break;
            }

          for (fd = 2; fd < 128; fd++)
            {
              if (thread_current ()->fd_table[fd] == NULL)
                {
                  thread_current ()->fd_table[fd] = file;
                  f->eax = fd;
                  break;
                }
            }

          if (fd == 128)
            {
              filesys_enter ();
              file_close (file);
              filesys_leave ();
              f->eax = -1;
            }

          break;
        }

      case SYS_CHDIR:
      case SYS_MKDIR:
        {
          char *path = copy_string ((const char *) get_arg (f, 1));
          filesys_enter ();
          f->eax = syscall_number == SYS_CHDIR ? filesys_chdir (path)
                                                : filesys_mkdir (path);
          filesys_leave ();
          palloc_free_page (path);
          break;
        }

      case SYS_READDIR:
        {
          struct file *file = descriptor (get_arg (f, 1));
          char *out = (char *) get_arg (f, 2);
          char name[NAME_MAX + 1];
          bool found;

          if (file == NULL || file_get_dir (file) == NULL)
            {
              f->eax = false;
              break;
            }
          check_buffer (out, sizeof name, true);
          filesys_enter ();
          found = dir_readdir (file_get_dir (file), name);
          filesys_leave ();
          if (found)
            copy_name_out (out, name);
          f->eax = found;
          break;
        }

      case SYS_ISDIR:
      case SYS_INUMBER:
        {
          struct file *file = descriptor (get_arg (f, 1));
          if (syscall_number == SYS_ISDIR)
            f->eax = file != NULL && file_get_dir (file) != NULL;
          else
            f->eax = file == NULL ? (block_sector_t) -1
                                  : inode_get_inumber (file_get_inode (file));
          break;
        }

      case SYS_FILESIZE:
      case SYS_SEEK:
      case SYS_TELL:
        {
          int fd = get_arg (f, 1);
          struct file *file = descriptor (fd);
          unsigned position = syscall_number == SYS_SEEK ? get_arg (f, 2) : 0;
          if (file == NULL || file_get_dir (file) != NULL)
            {
              f->eax = -1;
              break;
            }
          filesys_enter ();
          if (syscall_number == SYS_SEEK)
            file_seek (file, position);
          else if (syscall_number == SYS_TELL)
            f->eax = file_tell (file);
          else
            f->eax = file_length (file);
          filesys_leave ();
          break;
        }

      case SYS_CLOSE:
        {
          int fd = get_arg (f, 1);

          if (fd >= 2 && fd < 128 &&
              thread_current ()->fd_table[fd] != NULL)
            {
              filesys_enter ();
              file_close (thread_current ()->fd_table[fd]);
              filesys_leave ();

              thread_current ()->fd_table[fd] = NULL;
            }

          break;
        }
      case SYS_EXEC:
        {
          char *cmd_line = copy_string ((const char *) get_arg (f, 1));

          f->eax = process_execute (cmd_line);
          palloc_free_page (cmd_line);
          break;
        }

      case SYS_WAIT:
        f->eax = process_wait ((tid_t) get_arg (f, 1));
        break;

      case SYS_READ:
        {
          int fd = get_arg (f, 1);
          void *buffer = (void *) get_arg (f, 2);
          unsigned size = get_arg (f, 3);
          f->eax = transfer (fd, buffer, size, true);
          break;
        }
      case SYS_WRITE:
        {
          int fd = get_arg (f, 1);
          void *buffer = (void *) get_arg (f, 2);
          unsigned size = get_arg (f, 3);
          f->eax = transfer (fd, buffer, size, false);
          break;
        }
#ifdef VM
      case SYS_MMAP:
        {
          int fd = get_arg (f, 1);
          void *addr = (void *) get_arg (f, 2);
          struct file *file = descriptor (fd);
          f->eax = file != NULL && file_get_dir (file) == NULL
                   ? vm_mmap (fd, addr) : -1;
          break;
        }
      case SYS_MUNMAP:
        vm_munmap (get_arg (f, 1));
        break;
#endif

      case SYS_FIBONACCI:
        {
          int n = get_arg (f, 1);
          int a = 0;
          int b = 1;
          int i;

          for (i = 0; i < n; i++)
            {
              int next = a + b;
              a = b;
              b = next;
            }

          f->eax = a;
          break;
        }

      case SYS_MAX_OF_FOUR_INT:
        {
          int max = get_arg (f, 1);
          int i;

          for (i = 2; i <= 4; i++)
            {
              int value = get_arg (f, i);

              if (value > max)
                max = value;
            }

          f->eax = max;
          break;
        }

      default:
        exit_process (-1);
        break;
    }
}
