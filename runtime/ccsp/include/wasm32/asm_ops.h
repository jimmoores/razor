/*
 *	WebAssembly (wasm32) "assembly" operations: there is no assembler,
 *	so these are the compiler's builtins
 *	Copyright (C) 2007 Carl Ritson <cgr@kent.ac.uk>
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

#include <inlining.h>

#ifndef WASM32_ASM_OPS_H
#define WASM32_ASM_OPS_H

/*{{{  barriers */
/* one thread of control and no instruction reordering that a program
 * could observe: every barrier is a barrier for the compiler only */
#define compiler_barrier()	__asm__ __volatile__ ( ""       : : : "memory" )
#define strong_memory_barrier()	compiler_barrier()
#define strong_read_barrier()	compiler_barrier()
#define strong_write_barrier()	compiler_barrier()
#define weak_memory_barrier() 	compiler_barrier()
#define weak_read_barrier() 	compiler_barrier()
#define weak_write_barrier() 	compiler_barrier()
/*}}}*/

/*{{{  static INLINE unsigned int bsf (unsigned int v)*/
/* bit-scan forward - find first set bit */
static INLINE unsigned int bsf (unsigned int v)
{
	if (v == 0) return 32;
	return __builtin_ctz (v);
}
/*}}}*/

/*{{{  static INLINE unsigned int bsr (unsigned int v)*/
/* bit-scan reverse - find last set bit */
static INLINE unsigned int bsr (unsigned int v)
{
	if (v == 0) return 32;
	return 31 - __builtin_clz (v);
}
/*}}}*/

/*{{{  static INLINE void cli (void)*/
/* clear interrupts enabled (for RMOX build) - there are none here */
static INLINE void cli (void) {
}
/*}}}*/

/*{{{  static INLINE void idle_cpu (void)*/
/* nothing to yield to: the scheduler returns to its host when it is idle */
static INLINE void idle_cpu (void) {
}
/*}}}*/

/*{{{  static INLINE unsigned int one_if_nz (unsigned int value, unsigned int mask)*/
static INLINE unsigned int one_if_nz (unsigned int value, unsigned int mask) {
	return (value & mask) ? 1 : 0;
}
/*}}}*/

/*{{{  static INLINE unsigned int one_if_z (unsigned int value, unsigned int mask)*/
static INLINE unsigned int one_if_z (unsigned int value, unsigned int mask) {
	return (value & mask) ? 0 : 1;
}
/*}}}*/

/*{{{  static WARM unsigned int pick_random_bit (unsigned int mask)*/
/* there is no cycle counter to draw from (and only one scheduler to pick) */
static WARM unsigned int pick_random_bit (unsigned int mask) {
	return bsf (mask);
}
/*}}}*/

/*{{{  static INLINE void serialise (void)*/
/* serialises the instruction stream - the strongest form of barrier */
static INLINE void serialise (void) {
	compiler_barrier ();
}
/*}}}*/

/*{{{  static INLINE void sti (void)*/
/* set interrupts enabled (for RMOX build) - there are none here */
static INLINE void sti (void) {
}
/*}}}*/

/*{{{  static INLINE void xmemcpy (void *src, void *dst, unsigned int count)*/
static INLINE void xmemcpy (void *src, void *dst, unsigned int count) {
	__builtin_memcpy (dst, src, count);
}
/*}}}*/

#endif /* !WASM32_ASM_OPS_H */

