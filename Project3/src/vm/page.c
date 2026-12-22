#include "vm/page.h"
#include "vm/frame.h"
#include "vm/swap.h"
#include <debug.h>
#include <string.h>
#include "threads/malloc.h"
#include "threads/thread.h"
#include "threads/vaddr.h"
#include "filesys/file.h"
#include "userprog/syscall.h"
#define STACK_LIMIT (8 * 1024 * 1024)
static unsigned page_hash (const struct hash_elem *e, void *aux UNUSED) {
  return hash_int ((uintptr_t) hash_entry (e, struct vm_page, elem)->upage);
}
static bool page_less (const struct hash_elem *a, const struct hash_elem *b,
                       void *aux UNUSED) {
  return hash_entry (a, struct vm_page, elem)->upage
       < hash_entry (b, struct vm_page, elem)->upage;
}
bool vm_space_init (void) {
  struct vm_space *s = calloc (1, sizeof *s);
  if (s == NULL) return false;
  if (!hash_init (&s->pages, page_hash, page_less, NULL)) { free (s); return false; }
  list_init (&s->mappings); s->next_mapid = 1; s->stack_bottom = PHYS_BASE;
  thread_current ()->vm = s; return true;
}
struct vm_page *vm_lookup (const void *addr) {
  struct vm_space *s = thread_current ()->vm;
  struct vm_page key; struct hash_elem *e;
  if (s == NULL) return NULL;
  key.upage = pg_round_down (addr); e = hash_find (&s->pages, &key.elem);
  return e == NULL ? NULL : hash_entry (e, struct vm_page, elem);
}
bool vm_add_page (void *upage, bool writable, enum vm_backing kind,
                  struct file *file, off_t ofs, size_t bytes) {
  struct vm_page *p = calloc (1, sizeof *p);
  if (p == NULL) return false;
  p->upage = upage; p->writable = writable; p->backing = kind;
  p->file = file; p->offset = ofs; p->read_bytes = bytes;
  p->owner = thread_current (); p->slot = SWAP_NONE;
  if (hash_insert (&thread_current ()->vm->pages, &p->elem) != NULL) {
    free (p); return false;
  }
  return true;
}
static bool grow_stack (const void *addr, const void *esp) {
  struct vm_space *s = thread_current ()->vm;
  uintptr_t a = (uintptr_t) addr, sp = (uintptr_t) esp;
  uint8_t *page = pg_round_down (addr), *p;
  if (sp >= (uintptr_t) PHYS_BASE || sp < (uintptr_t) PHYS_BASE - STACK_LIMIT
      || a < (uintptr_t) PHYS_BASE - STACK_LIMIT || a >= (uintptr_t) PHYS_BASE
      || a + 32 < sp) return false;
  for (p = page; p < (uint8_t *) s->stack_bottom; p += PGSIZE)
    if (vm_lookup (p) != NULL) return false;
  for (p = page; p < (uint8_t *) s->stack_bottom; p += PGSIZE) {
    if (!vm_add_page (p, true, VM_ZERO, NULL, 0, 0)) return false;
    vm_lookup (p)->stack = true;
  }
  if (page < (uint8_t *) s->stack_bottom) s->stack_bottom = page;
  return vm_lookup (addr) != NULL;
}
struct vm_page *vm_pin (const void *addr, bool write, const void *esp) {
  struct vm_page *p;
  if ((uintptr_t) addr < PGSIZE || !is_user_vaddr (addr)
      || thread_current ()->vm == NULL) return NULL;
  p = vm_lookup (addr);
  if (p == NULL) {
    if (!grow_stack (addr, esp)) return NULL;
    p = vm_lookup (addr);
  }
  if (write && !p->writable) return NULL;
  return frame_get (p) == NULL ? NULL : p;
}
bool vm_fault (const void *addr, bool write, const void *esp) {
  struct vm_page *p = vm_pin (addr, write, esp);
  if (p == NULL) return false;
  frame_unpin (p); return true;
}
bool vm_setup_stack (void **esp) {
  void *page = (uint8_t *) PHYS_BASE - PGSIZE;
  struct vm_page *p;
  if (!vm_add_page (page, true, VM_ZERO, NULL, 0, 0)) return false;
  p = vm_lookup (page); p->stack = true;
  thread_current ()->vm->stack_bottom = page;
  if (frame_get (p) == NULL) return false;
  /* start_process unpins after writing arguments. */
  *esp = PHYS_BASE; return true;
}
bool vm_page_read (struct vm_page *p, void *data) {
  if (p->slot != SWAP_NONE) { swap_read (p->slot, data); return true; }
  if (p->read_bytes != 0) {
    off_t got;
    syscall_filesys_lock ();
    got = file_read_at (p->file, data, p->read_bytes, p->offset);
    syscall_filesys_unlock ();
    if (got != (off_t) p->read_bytes) return false;
  }
  memset ((uint8_t *) data + p->read_bytes, 0, PGSIZE - p->read_bytes);
  return true;
}
bool vm_page_write (struct vm_page *p, void *data, bool dirty) {
  if (p->backing == VM_MMAP) {
    off_t written;
    if (!dirty) return true;
    syscall_filesys_lock ();
    written = file_write_at (p->file, data, p->read_bytes, p->offset);
    syscall_filesys_unlock ();
    return written == (off_t) p->read_bytes;
  }
  if (p->backing == VM_EXEC && !dirty && !p->private_copy) return true;
  p->private_copy = true;
  p->slot = swap_out (data);
  return p->slot != SWAP_NONE;
}
static void destroy_page (struct hash_elem *e, void *aux UNUSED) {
  struct vm_page *p = hash_entry (e, struct vm_page, elem);
  frame_remove (p, p->backing == VM_MMAP);
  swap_free (p->slot); free (p);
}
int vm_mmap (int fd, void *addr) {
  struct vm_space *s = thread_current ()->vm;
  struct vm_mapping *m;
  struct file *file;
  off_t length;
  size_t pages, i;
  if (s == NULL || fd < 2 || fd >= 128 || pg_ofs (addr) != 0
      || (uintptr_t) addr < PGSIZE || !is_user_vaddr (addr)
      || thread_current ()->fd_table[fd] == NULL) return -1;
  syscall_filesys_lock ();
  file = file_reopen (thread_current ()->fd_table[fd]);
  length = file == NULL ? 0 : file_length (file);
  syscall_filesys_unlock ();
  if (length <= 0 || (uintptr_t) length > (uintptr_t) PHYS_BASE - (uintptr_t) addr)
    goto fail_file;
  pages = ((size_t) length + PGSIZE - 1) / PGSIZE;
  for (i = 0; i < pages; i++)
    if (vm_lookup ((uint8_t *) addr + i * PGSIZE) != NULL) goto fail_file;
  m = malloc (sizeof *m);
  if (m == NULL) goto fail_file;
  for (i = 0; i < pages; i++) {
    size_t bytes = (size_t) length - i * PGSIZE;
    if (bytes > PGSIZE) bytes = PGSIZE;
    if (!vm_add_page ((uint8_t *) addr + i * PGSIZE, true, VM_MMAP,
                      file, i * PGSIZE, bytes)) {
      while (i > 0) {
        struct vm_page *p = vm_lookup ((uint8_t *) addr + --i * PGSIZE);
        hash_delete (&s->pages, &p->elem); free (p);
      }
      free (m); goto fail_file;
    }
  }
  m->id = s->next_mapid++; m->file = file; m->base = addr; m->pages = pages;
  list_push_back (&s->mappings, &m->elem); return m->id;
fail_file:
  syscall_filesys_lock (); file_close (file); syscall_filesys_unlock ();
  return -1;
}
void vm_munmap (int id) {
  struct vm_space *s = thread_current ()->vm;
  struct list_elem *e;
  if (s == NULL) return;
  for (e = list_begin (&s->mappings); e != list_end (&s->mappings); e = list_next (e)) {
    struct vm_mapping *m = list_entry (e, struct vm_mapping, elem);
    size_t i;
    if (m->id != id) continue;
    for (i = 0; i < m->pages; i++) {
      struct vm_page *p = vm_lookup ((uint8_t *) m->base + i * PGSIZE);
      hash_delete (&s->pages, &p->elem); destroy_page (&p->elem, NULL);
    }
    list_remove (&m->elem);
    syscall_filesys_lock (); file_close (m->file); syscall_filesys_unlock ();
    free (m); return;
  }
}
void vm_space_destroy (void) {
  struct vm_space *s = thread_current ()->vm;
  if (s == NULL) return;
  while (!list_empty (&s->mappings))
    vm_munmap (list_entry (list_front (&s->mappings), struct vm_mapping, elem)->id);
  hash_destroy (&s->pages, destroy_page);
  free (s); thread_current ()->vm = NULL;
}
