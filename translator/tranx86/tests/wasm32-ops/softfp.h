/*
 *	softfp.h -- IEEE 754 single and double arithmetic on bit patterns
 *	Copyright (C) 2026 The Razor developers
 *
 *	This program is free software; you can redistribute it and/or modify
 *	it under the terms of the GNU General Public License as published by
 *	the Free Software Foundation; either version 2 of the License, or
 *	(at your option) any later version.
 *
 *	This program is distributed in the hope that it will be useful,
 *	but WITHOUT ANY WARRANTY; without even the implied warranty of
 *	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *	GNU General Public License for more details.
 *
 *	You should have received a copy of the GNU General Public License
 *	along with this program; if not, write to the Free Software
 *	Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#ifndef __SOFTFP_H
#define __SOFTFP_H

/*
 *	The reference the floating-point instructions are tested against.
 *	It is written with integer arithmetic only, so that it shares
 *	nothing with what it checks: neither the processor's floating
 *	point, nor the compiler's, nor the C library's.
 *
 *	A value is the bit pattern of a REAL32 (in the low half of the
 *	sf_u64) or of a REAL64.  The flags are those an x87 raises for the
 *	same operation rounded to that format, exceptions masked: tininess
 *	is detected after rounding and underflow needs an inexact result.
 */

typedef unsigned long long sf_u64;
typedef long long sf_i64;

/* formats */
#define SF_32		0
#define SF_64		1

/* rounding modes */
#define SF_NEAREST	0	/* ties to even */
#define SF_UP		1
#define SF_DOWN		2
#define SF_ZERO		3

/* exception flags, laid out as in the x87 status word */
#define SF_INVALID	0x01
#define SF_DIVZERO	0x04
#define SF_OVERFLOW	0x08
#define SF_UNDERFLOW	0x10
#define SF_INEXACT	0x20

/* arithmetic rounds to nearest; the result of an invalid operation is a quiet not-a-number */
extern sf_u64 sf_add (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags);
extern sf_u64 sf_sub (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags);
extern sf_u64 sf_mul (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags);
extern sf_u64 sf_div (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags);
extern sf_u64 sf_rem (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags);	/* the IEEE remainder */
extern sf_u64 sf_sqrt (int fmt, sf_u64 a, unsigned int *flags);

/* round to an integral value */
extern sf_u64 sf_rint (int fmt, sf_u64 a, int mode, unsigned int *flags);
/* change format */
extern sf_u64 sf_convert (int from, int to, sf_u64 a, int mode, unsigned int *flags);
/* integer to real */
extern sf_u64 sf_from_i64 (int fmt, sf_i64 v, int mode, unsigned int *flags);
/*
 *	real to integer, rounded in the given mode.  Returns 0 and the
 *	integer in *v, or says why there is none: 1 = above the INT64 range,
 *	-1 = below it, 2 = not a number.
 */
extern int sf_to_i64 (int fmt, sf_u64 a, int mode, sf_i64 *v);

/* -1: a < b, 0: equal, 1: a > b, 2: unordered */
extern int sf_compare (int fmt, sf_u64 a, sf_u64 b);

extern int sf_isnan (int fmt, sf_u64 a);
extern int sf_issnan (int fmt, sf_u64 a);
extern int sf_isinf (int fmt, sf_u64 a);

#endif	/* !__SOFTFP_H */
