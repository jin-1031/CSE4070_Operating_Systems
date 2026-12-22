#include "userprog/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>

#include "devices/input.h"
#include "devices/shutdown.h"
#include "lib/kernel/stdio.h"
#include "threads/interrupt.h"
#include "threads/thread.h"

static void syscall_handler (struct intr_frame *);

void
syscall_init (void)
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

static void
syscall_handler (struct intr_frame *f)
{
  int *stack = (int *) f->esp;
  int syscall_number = stack[0];

  switch (syscall_number)
    {
      case SYS_HALT:
        {
          shutdown_power_off ();
          break;
        }

      case SYS_EXIT:
        {
          int status = stack[1];

          printf ("%s: exit(%d)\n", thread_name (), status);
          thread_exit ();
          break;
        }

      case SYS_READ:
        {
          int fd = stack[1];
          char *buffer = (char *) stack[2];
          unsigned size = (unsigned) stack[3];

          if (fd == 0)
            {
              unsigned i;

              for (i = 0; i < size; i++)
                buffer[i] = input_getc ();

              f->eax = size;
            }
          else
            {
              f->eax = -1;
            }

          break;
        }

      case SYS_WRITE:
        {
          int fd = stack[1];
          const char *buffer = (const char *) stack[2];
          unsigned size = (unsigned) stack[3];

          if (fd == 1)
            {
              putbuf (buffer, size);
              f->eax = size;
            }
          else
            {
              f->eax = -1;
            }

          break;
        }

      default:
        {
          thread_exit ();
          break;
        }
    }
}
