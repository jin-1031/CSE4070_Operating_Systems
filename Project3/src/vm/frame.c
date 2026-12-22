#include "vm/frame.h"
#include "vm/page.h"
#include "vm/swap.h"
#include <debug.h>
#include <list.h>
#include "threads/init.h"
#include "threads/interrupt.h"
#include "threads/malloc.h"
#include "threads/palloc.h"
#include "threads/synch.h"
#include "threads/thread.h"
#include "threads/vaddr.h"
#include "userprog/pagedir.h"

struct frame {
  struct list_elem elem;
  void *kaddr;
  struct vm_page *page;
  unsigned pins;
};
static struct list frames;
static struct list_elem *hand;
static struct lock table_lock;
static struct condition changed;

void frame_init (void) {
  list_init (&frames); hand = list_end (&frames);
  lock_init (&table_lock); cond_init (&changed);
}
static void unlink_frame (struct frame *f) {
  if (hand == &f->elem) hand = list_next (hand);
  list_remove (&f->elem);
}
static bool dirty (struct frame *f) {
  uint32_t *pd = f->page->owner->pagedir;
  return pagedir_is_dirty (pd, f->page->upage)
         || pagedir_is_dirty (pd, f->kaddr);
}
static void clear_alias (struct frame *f) {
  uint32_t *pd = f->page->owner->pagedir;
  pagedir_set_dirty (pd, f->kaddr, false);
  pagedir_set_accessed (pd, f->kaddr, false);
}
/* A reserved victim stays pinned and its page stays busy while I/O runs.
   No filesystem/swap I/O runs under table_lock. */
static struct frame *try_free_frame (void) {
  struct frame *fresh = malloc (sizeof *fresh);
  void *kaddr;
  if (fresh == NULL) return NULL;
  kaddr = palloc_get_page (PAL_USER);
  if (kaddr != NULL) {
    fresh->kaddr = kaddr; fresh->page = NULL; fresh->pins = 1;
    lock_acquire (&table_lock);
    list_push_back (&frames, &fresh->elem);
    lock_release (&table_lock);
    return fresh;
  }
  free (fresh);
  return NULL;
}
static struct frame *allocate_frame (void) {
  size_t failures = 0;
  for (;;) {
    struct frame *f = try_free_frame ();
    struct vm_page *p;
    size_t count, scanned;
    bool was_dirty = false;
    enum intr_level old;
    if (f != NULL) return f;
    lock_acquire (&table_lock);
    count = list_size (&frames);
    if (count == 0 || failures >= count) {
      /* Exit may have returned the last tracked frame since our first
         allocator attempt. Retry once instead of reporting a false OOM. */
      lock_release (&table_lock); return try_free_frame ();
    }
    for (scanned = 0; scanned < count * 2; scanned++) {
      struct frame *candidate;
      uint32_t *pd;
      if (hand == list_end (&frames)) hand = list_begin (&frames);
      candidate = list_entry (hand, struct frame, elem);
      hand = list_next (hand);
      if (candidate->pins || candidate->page == NULL || candidate->page->busy)
        continue;
      p = candidate->page; pd = p->owner->pagedir;
      old = intr_disable ();
      if (pagedir_is_accessed (pd, p->upage)
          || pagedir_is_accessed (pd, candidate->kaddr)) {
        pagedir_set_accessed (pd, p->upage, false);
        pagedir_set_accessed (pd, candidate->kaddr, false);
      } else {
        f = candidate; was_dirty = dirty (f);
        p->busy = true; f->pins = 1;
        pagedir_clear_page (pd, p->upage);
      }
      intr_set_level (old);
      if (f != NULL) break;
    }
    if (f == NULL) {
      cond_wait (&changed, &table_lock);
      lock_release (&table_lock); continue;
    }
    p = f->page;
    lock_release (&table_lock);
    if (!vm_page_write (p, f->kaddr, was_dirty)) {
      lock_acquire (&table_lock);
      ASSERT (pagedir_set_page (p->owner->pagedir, p->upage,
                               f->kaddr, p->writable));
      pagedir_set_dirty (p->owner->pagedir, p->upage, was_dirty);
      f->pins = 0; p->busy = false;
      cond_broadcast (&changed, &table_lock);
      lock_release (&table_lock); failures++; continue;
    }
    lock_acquire (&table_lock);
    p->frame = NULL; p->busy = false; f->page = NULL;
    cond_broadcast (&changed, &table_lock);
    lock_release (&table_lock);
    return f;
  }
}

/* Return a pinned mapping. Page busy serializes claims, eviction and exit. */
void *frame_get (struct vm_page *p) {
  struct frame *f;
  size_t old_slot;
  bool ok;
  lock_acquire (&table_lock);
  while (p->busy) cond_wait (&changed, &table_lock);
  if (p->frame != NULL) {
    p->frame->pins++;
    lock_release (&table_lock); return p->frame->kaddr;
  }
  p->busy = true;
  lock_release (&table_lock);
  f = allocate_frame ();
  if (f == NULL) {
    lock_acquire (&table_lock); p->busy = false;
    cond_broadcast (&changed, &table_lock);
    lock_release (&table_lock); return NULL;
  }
  lock_acquire (&table_lock); f->page = p; p->frame = f;
  lock_release (&table_lock);
  old_slot = p->slot;
  ok = vm_page_read (p, f->kaddr);
  if (ok) ok = pagedir_set_page (p->owner->pagedir, p->upage,
                                 f->kaddr, p->writable);
  if (ok) {
    clear_alias (f);
    pagedir_set_dirty (p->owner->pagedir, p->upage, false);
    pagedir_set_accessed (p->owner->pagedir, p->upage, false);
    swap_free (old_slot); p->slot = SWAP_NONE;
  }
  lock_acquire (&table_lock);
  if (!ok) {
    unlink_frame (f); p->frame = NULL;
    palloc_free_page (f->kaddr); free (f);
  }
  p->busy = false; cond_broadcast (&changed, &table_lock);
  lock_release (&table_lock);
  return ok ? f->kaddr : NULL;
}
void frame_unpin (struct vm_page *p) {
  lock_acquire (&table_lock);
  ASSERT (p->frame != NULL && p->frame->pins > 0);
  p->frame->pins--;
  cond_broadcast (&changed, &table_lock);
  lock_release (&table_lock);
}
void frame_remove (struct vm_page *p, bool writeback) {
  struct frame *f;
  bool was_dirty;
  lock_acquire (&table_lock);
  while (p->busy || (p->frame != NULL && p->frame->pins))
    cond_wait (&changed, &table_lock);
  f = p->frame;
  if (f == NULL) { lock_release (&table_lock); return; }
  p->busy = true; f->pins = 1;
  was_dirty = dirty (f);
  pagedir_clear_page (p->owner->pagedir, p->upage);
  lock_release (&table_lock);
  if (writeback) {
    bool ok = vm_page_write (p, f->kaddr, was_dirty);
    ASSERT (ok);
  }
  lock_acquire (&table_lock);
  unlink_frame (f); p->frame = NULL;
  palloc_free_page (f->kaddr); free (f);
  p->busy = false; cond_broadcast (&changed, &table_lock);
  lock_release (&table_lock);
}
