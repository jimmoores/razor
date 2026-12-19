/*
 *	Architecture dependent types (WebAssembly version)
 *	Copyright (C) 2007-2008 Carl Ritson <cgr@kent.ac.uk>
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

#ifndef WASM32_CCSP_TYPES_H
#define WASM32_CCSP_TYPES_H

#if defined(HAVE_CONFIG_H)
#include <config.h>
#endif

#include <ukcthreads_types.h>
#include <ccsp_wasm.h>

/* there are no registers to pass parameters in */
#define REGPARM

/*
 * Result type of the scheduler and of every kernel function that ends by
 * entering it.  Nothing can jump to a process here, so these functions
 * return "which process continues, and where" to their caller instead
 * (see ccsp_wasm.h).
 */
#define K_DISPATCH_T ccsp_kdisp_t

/*
 * occam time: microseconds, modulo 2^32.  It is unsigned so that the
 * differences the kernel computes (ccsp_timer.h) wrap around instead of
 * overflowing: with a signed type the compiler turns the "is t1 after t2"
 * test into a plain comparison, which is wrong for every pair of times on
 * either side of the sign change.
 */
typedef unsigned int Time;
typedef struct _cputime_t { 
	unsigned long long counter; 
} cputime_t;

#endif /* !WASM32_CCSP_TYPES_H */

