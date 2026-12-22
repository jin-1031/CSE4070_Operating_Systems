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
#include "threads/synch.h"
#include "threads/palloc.h"
#ifdef VM
#include "vm/page.h"
#include "vm/frame.h"
#endif

static struct lock filesys_lock;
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
	lock_init (&filesys_lock);
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

void syscall_filesys_lock (void) { lock_acquire (&filesys_lock); }
void syscall_filesys_unlock (void) { lock_release (&filesys_lock); }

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
#endif
      start += PGSIZE - pg_ofs ((void *) start);
    }
}

/* Copy strings before taking the filesystem lock. Only one user page is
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

static int
transfer (int fd, void *buffer, unsigned size, bool read)
{
  struct file *file = NULL;
  unsigned done = 0;
  check_buffer (buffer, size, read);
  if (fd >= 2 && fd < 128) file = thread_current ()->fd_table[fd];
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
          syscall_filesys_lock ();
          n = read ? file_read (file, at, count) : file_write (file, at, count);
          syscall_filesys_unlock ();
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
          char *file = copy_string ((const char *) get_arg (f, 1));
          unsigned initial_size = (unsigned) get_arg (f, 2);


          lock_acquire (&filesys_lock);
          f->eax = filesys_create (file, initial_size);
          lock_release (&filesys_lock);
          palloc_free_page (file);
          break;
        }

      case SYS_REMOVE:
        {
          char *file = copy_string ((const char *) get_arg (f, 1));


          lock_acquire (&filesys_lock);
          f->eax = filesys_remove (file);
          lock_release (&filesys_lock);
          palloc_free_page (file);
          break;
        }

      case SYS_OPEN:
        {
          char *file_name = copy_string ((const char *) get_arg (f, 1));
          struct file *file;
          int fd;


          lock_acquire (&filesys_lock);
          file = filesys_open (file_name);
          lock_release (&filesys_lock);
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
              lock_acquire (&filesys_lock);
              file_close (file);
              lock_release (&filesys_lock);
              f->eax = -1;
            }

          break;
        }

      case SYS_FILESIZE:
        {
          int fd = get_arg (f, 1);

          if (fd < 2 || fd >= 128 ||
              thread_current ()->fd_table[fd] == NULL)
            {
              f->eax = -1;
              break;
            }

          lock_acquire (&filesys_lock);
          f->eax = file_length (thread_current ()->fd_table[fd]);
          lock_release (&filesys_lock);
          break;
        }

      case SYS_SEEK:
        {
          int fd = get_arg (f, 1);
          unsigned position = (unsigned) get_arg (f, 2);

          if (fd >= 2 && fd < 128 &&
              thread_current ()->fd_table[fd] != NULL)
            {
              lock_acquire (&filesys_lock);
              file_seek (thread_current ()->fd_table[fd], position);
              lock_release (&filesys_lock);
            }

          break;
        }

      case SYS_TELL:
        {
          int fd = get_arg (f, 1);

          if (fd < 2 || fd >= 128 ||
              thread_current ()->fd_table[fd] == NULL)
            {
              f->eax = -1;
              break;
            }

          lock_acquire (&filesys_lock);
          f->eax = file_tell (thread_current ()->fd_table[fd]);
          lock_release (&filesys_lock);
          break;
        }

      case SYS_CLOSE:
        {
          int fd = get_arg (f, 1);

          if (fd >= 2 && fd < 128 &&
              thread_current ()->fd_table[fd] != NULL)
            {
              lock_acquire (&filesys_lock);
              file_close (thread_current ()->fd_table[fd]);
              lock_release (&filesys_lock);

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
          f->eax = vm_mmap (fd, addr);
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
