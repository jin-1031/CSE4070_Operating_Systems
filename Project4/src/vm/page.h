#ifndef VM_PAGE_H
#define VM_PAGE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <hash.h>
#include <list.h>
#include "filesys/off_t.h"
struct file;
struct frame;
struct thread;
enum vm_backing { VM_EXEC, VM_ZERO, VM_MMAP };
/* Backing survives eviction; frame/slot describe current location. */
struct vm_page {
  struct hash_elem elem;
  void *upage;
  struct thread *owner;
  enum vm_backing backing;
  bool writable, private_copy, stack, busy;
  struct file *file;
  off_t offset;
  size_t read_bytes;
  struct frame *frame;
  size_t slot;
};
struct vm_mapping {
  struct list_elem elem;
  int id;
  struct file *file;
  void *base;
  size_t pages;
};
struct vm_space {
  struct hash pages;
  struct list mappings;
  int next_mapid;
  void *stack_bottom;
};
bool vm_space_init (void);
void vm_space_destroy (void);
bool vm_add_page (void *, bool, enum vm_backing, struct file *, off_t, size_t);
struct vm_page *vm_lookup (const void *);
struct vm_page *vm_pin (const void *, bool, const void *);
bool vm_fault (const void *, bool, const void *);
bool vm_setup_stack (void **);
bool vm_page_read (struct vm_page *, void *);
bool vm_page_write (struct vm_page *, void *, bool);
int vm_mmap (int, void *);
void vm_munmap (int);
#endif
