#include "vm/swap.h"
#include <bitmap.h>
#include <debug.h>
#include "devices/block.h"
#include "threads/synch.h"
#include "threads/vaddr.h"
static struct block *device;
static struct bitmap *slots;
static struct lock swap_lock;
#define SECTORS (PGSIZE / BLOCK_SECTOR_SIZE)
void swap_init (void) {
  lock_init (&swap_lock);
  device = block_get_role (BLOCK_SWAP);
  if (device != NULL) slots = bitmap_create (block_size (device) / SECTORS);
}
size_t swap_out (const void *data) {
  size_t slot, i;
  if (slots == NULL) return SWAP_NONE;
  lock_acquire (&swap_lock);
  slot = bitmap_scan_and_flip (slots, 0, 1, false);
  lock_release (&swap_lock);
  if (slot == BITMAP_ERROR) return SWAP_NONE;
  for (i = 0; i < SECTORS; i++)
    block_write (device, slot * SECTORS + i,
                 (const uint8_t *) data + i * BLOCK_SECTOR_SIZE);
  return slot;
}
void swap_read (size_t slot, void *data) {
  size_t i;
  ASSERT (slots != NULL && slot != SWAP_NONE);
  /* The owning page keeps the slot reserved until its new mapping commits. */
  for (i = 0; i < SECTORS; i++)
    block_read (device, slot * SECTORS + i,
                (uint8_t *) data + i * BLOCK_SECTOR_SIZE);
}
void swap_free (size_t slot) {
  if (slot == SWAP_NONE) return;
  lock_acquire (&swap_lock);
  ASSERT (bitmap_test (slots, slot));
  bitmap_reset (slots, slot);
  lock_release (&swap_lock);
}
