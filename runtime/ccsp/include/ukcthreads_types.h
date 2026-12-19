/*
 *	Type definitions
 *	Copyright (C) 1998 Jim Moores
 *	Modifications (C) 2007 Carl Ritson <cgr@kent.ac.uk>
 *	              (C) 2008 Adam Sampson <ats@offog.org>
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

#ifndef UKCTHREADS_TYPES_H
#define UKCTHREADS_TYPES_H

/* A word of a WebAssembly (wasm32) target is 32 bits whichever compiler reads
 * this: tools that run on the build machine are compiled against the
 * headers of the target's run-time system. */
#if (defined(TARGET_CPU_AARCH64) || defined(TARGET_CPU_X64) || defined(__aarch64__) || defined(__x86_64__)) && !defined(TARGET_CPU_WASM32)
typedef unsigned long 	word;
#else
typedef unsigned int 	word;
#endif
typedef unsigned char 	byte;

#if !((defined __cplusplus) || (defined __bool_true_false_are_defined))
#define true 	1
#define false 	0
typedef word	 	bool;
#endif

#ifndef TRUE
#define TRUE 	true
#endif
#ifndef FALSE
#define FALSE 	false
#endif

#define one_if_true(x) ((x) & true)
#define zero_if_false(x) ((x))

#endif /* UKCTHREADS_TYPES_H */

