#ifndef VM_SWAP_H
#define VM_SWAP_H
#include <stdbool.h>
#include <stddef.h>
#define SWAP_NONE ((size_t) -1)
void swap_init (void);
size_t swap_out (const void *);
void swap_read (size_t, void *);
void swap_free (size_t);
#endif
