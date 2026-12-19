/*
 *	Architecture dependent types (aarch64 version)
 *	Copyright (C) 2007-2008 Carl Ritson <cgr@kent.ac.uk>
 *	Copyright (C) 2024 Amazon Q Developer (aarch64 adaptation)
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

#ifndef AARCH64_CCSP_TYPES_H
#define AARCH64_CCSP_TYPES_H

#if defined(HAVE_CONFIG_H)
#include <config.h>
#endif

/* aarch64 doesn't have regparm attribute */
#define REGPARM

/* Result type of the scheduler and of the kernel functions that end by
 * entering it.  They do not return on this architecture; an architecture
 * that cannot switch to a process from inside the kernel (WebAssembly)
 * makes them return which process continues. */
#define K_DISPATCH_T void

#if defined(__GNUC__) && !defined(__aarch64__) && !defined(__x86_64__)
#define _PACK_STRUCT __attribute__ ((packed))
#else
#define _PACK_STRUCT
#endif

typedef int Time;
typedef struct _cputime_t { 
	unsigned long long counter; 
} _PACK_STRUCT cputime_t;

#undef _PACK_STRUCT

#endif /* !AARCH64_CCSP_TYPES_H */