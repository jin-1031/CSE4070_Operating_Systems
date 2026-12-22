#ifndef FILESYS_CACHE_H
#define FILESYS_CACHE_H

#include "devices/block.h"
#include "filesys/off_t.h"

struct inode;
void cache_start (void);
void cache_stop (void);
void cache_readahead (struct inode *, off_t);

void cache_init (void);
void cache_read (block_sector_t, size_t offset, void *, size_t);
void cache_write (block_sector_t, size_t offset, const void *, size_t);
void cache_zero (block_sector_t);
void cache_invalidate (block_sector_t);
void cache_flush_all (void);
void cache_terminate (void);

#endif
