/*
 *	exits.c -- the C functions of the programs of this directory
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

/*
 *	PROC C.trap.now (VAL INT how)     a fault in C code (6: exit (5))
 *	PROC B.park.forever ()            a blocking call that never returns
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#if defined(__wasm__)
#include <ccsp_wasm.h>
#else
typedef int word;
#endif

static volatile int zero = 0;
static void (*volatile no_function) (void) = NULL;

static int deeper (volatile int n)
{
	volatile char pad[256];

	pad[n & 255] = (char) n;
	return deeper (n + 1) + pad[(n + 1) & 255];
}

void _trap_now (word *w)
{
	switch ((int) w[0]) {
	case 0:
		__builtin_trap ();
	case 1:
		abort ();
	case 2:
		*((volatile int *) 0xfffffff0u) = 1;	/* outside any memory */
		break;
	case 3:
		no_function ();
		break;
	case 4:
		zero = 7 / zero;
		break;
	case 5:
		zero = deeper (1);
		break;
	case 6:
		fprintf (stdout, "C exit 5\n");
		exit (5);
	}
}

void _park_forever (word *w)
{
#if defined(__wasm__)
	ccsp_wasm_bcall_wait (CCSP_WASM_EV_USER);
#else
	for (;;) {
		pause ();
	}
#endif
}
