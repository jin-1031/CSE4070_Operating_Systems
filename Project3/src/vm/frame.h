#ifndef VM_FRAME_H
#define VM_FRAME_H
#include <stdbool.h>
struct vm_page;
void frame_init (void);
void *frame_get (struct vm_page *);
void frame_unpin (struct vm_page *);
void frame_remove (struct vm_page *, bool);
#endif
