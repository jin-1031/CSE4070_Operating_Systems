#ifndef THREADS_FIXED_POINT_H
#define THREADS_FIXED_POINT_H

#include <stdint.h>

/* Signed 17.14 storage; widen intermediates before multiplication/division.
   Division, rather than signed shifts, preserves truncation toward zero. */
typedef int32_t fixed_t;
#define FP_SCALE (1 << 14)

static inline fixed_t fp_from_int (int n)
{ return (int64_t) n * FP_SCALE; }

static inline int fp_to_int (fixed_t x)
{ return x / FP_SCALE; }

/* Accept a widened value so rounding 100*x need not fit fixed_t storage. */
static inline int fp_round (int64_t x)
{ return (x >= 0 ? x + FP_SCALE / 2 : x - FP_SCALE / 2) / FP_SCALE; }

static inline fixed_t fp_add (fixed_t x, fixed_t y)
{ return (int64_t) x + y; }

static inline fixed_t fp_sub (fixed_t x, fixed_t y)
{ return (int64_t) x - y; }

static inline fixed_t fp_mul (fixed_t x, fixed_t y)
{ return (int64_t) x * y / FP_SCALE; }

static inline fixed_t fp_div (fixed_t x, fixed_t y)
{ return (int64_t) x * FP_SCALE / y; }

#endif /* threads/fixed-point.h */
