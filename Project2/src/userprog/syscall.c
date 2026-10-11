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

static struct lock filesys_lock;
static void syscall_handler (struct intr_frame *);
static void check_address (const void *);
static void check_buffer (const void *, unsigned);
static void check_string (const char *);
static int get_arg (struct intr_frame *, int);
static void exit_process (int);

void
syscall_init (void)
{
	lock_init (&filesys_lock);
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
  if (addr == NULL ||
      !is_user_vaddr (addr) ||
      pagedir_get_page (thread_current ()->pagedir, addr) == NULL)
    exit_process (-1);
}

static void
check_buffer (const void *buffer, unsigned size)
{
  const uint8_t *p = buffer;
  unsigned i;

  for (i = 0; i < size; i++)
    check_address (p + i);
}

static void
check_string (const char *str)
{
  for (;; str++)
    {
      check_address (str);

      if (*str == '\0')
        break;
    }
}

static int
get_arg (struct intr_frame *f, int index)
{
  const uint8_t *addr =
    (const uint8_t *) f->esp + index * sizeof (int);
  int value;

  check_buffer (addr, sizeof value);
  memcpy (&value, addr, sizeof value);

  return value;
}

static void
syscall_handler (struct intr_frame *f)
{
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
          const char *file = (const char *) get_arg (f, 1);
          unsigned initial_size = (unsigned) get_arg (f, 2);

          check_string (file);

          lock_acquire (&filesys_lock);
          f->eax = filesys_create (file, initial_size);
          lock_release (&filesys_lock);
          break;
        }

      case SYS_REMOVE:
        {
          const char *file = (const char *) get_arg (f, 1);

          check_string (file);

          lock_acquire (&filesys_lock);
          f->eax = filesys_remove (file);
          lock_release (&filesys_lock);
          break;
        }

      case SYS_OPEN:
        {
          const char *file_name = (const char *) get_arg (f, 1);
          struct file *file;
          int fd;

          check_string (file_name);

          lock_acquire (&filesys_lock);
          file = filesys_open (file_name);
          lock_release (&filesys_lock);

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
          const char *cmd_line =
            (const char *) get_arg (f, 1);

          check_string (cmd_line);
          f->eax = process_execute (cmd_line);
          break;
        }

      case SYS_WAIT:
        f->eax = process_wait ((tid_t) get_arg (f, 1));
        break;

      case SYS_READ:
        {
         int fd = get_arg (f, 1);
          char *buffer = (char *) get_arg (f, 2);
          unsigned size = (unsigned) get_arg (f, 3);

          check_buffer (buffer, size);

          if (fd == 0)
            {
              unsigned i;

              for (i = 0; i < size; i++)
                buffer[i] = input_getc ();

              f->eax = size;
            }
          else if (fd >= 2 && fd < 128 &&
                   thread_current ()->fd_table[fd] != NULL)
            {
              lock_acquire (&filesys_lock);
              f->eax = file_read (thread_current ()->fd_table[fd],
                                  buffer, size);
              lock_release (&filesys_lock);
            }
          else
            f->eax = -1;

          break;
	}

      case SYS_WRITE:
        {
         int fd = get_arg (f, 1);
          const char *buffer = (const char *) get_arg (f, 2);
          unsigned size = (unsigned) get_arg (f, 3);

          check_buffer (buffer, size);

          if (fd == 1)
            {
              putbuf (buffer, size);
              f->eax = size;
            }
          else if (fd >= 2 && fd < 128 &&
                   thread_current ()->fd_table[fd] != NULL)
            {
              lock_acquire (&filesys_lock);
              f->eax = file_write (thread_current ()->fd_table[fd],
                                   buffer, size);
              lock_release (&filesys_lock);
            }
          else
            f->eax = -1;

          break;
	}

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
