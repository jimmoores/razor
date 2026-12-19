/*
 *	flags.c -- blocking calls (B. and BX. externals) for plain.occ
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
 *	PROC B.wait.flag (VAL INT n, INT calls)
 *	PROC BX.wait.flag (CHAN OF INT kill, VAL INT n, INT calls)
 *	        return once flag N is set; CALLS is the number of times the
 *	        function was called for it
 *	PROC C.set.flag (VAL INT n)        sets flag N and signals the event
 *	PROC C.post.flag ()                signals the event for nothing
 *	PROC B.nop (), PROC C.nop ()       return at once
 *
 *	For WebAssembly a wait parks the call until the event of the flags
 *	is signalled, which the program does itself here: no host is needed
 *	for it.  For the other targets, where a blocking call has a thread
 *	of its own, the wait sleeps: the same occam program can be run there
 *	to compare.
 */
#include <stddef.h>
#include <unistd.h>

#if defined(__wasm__)
#include <ccsp_wasm.h>

#define EV_FLAG		CCSP_WASM_EV_USER
#else
typedef long word;
#endif

#define MAX_FLAGS	8

static volatile int flags[MAX_FLAGS];

#if defined(__wasm__)
/*{{{  the number of times each waiting call was called, by the address of its arguments */
#define MAX_WAITS	128

static struct {
	word *w;
	int calls;
} waits[MAX_WAITS];

static int slot_of (word *w)
{
	int i, free = 0;

	for (i = 0; i < MAX_WAITS; i++) {
		if (waits[i].w == w) {
			break;
		} else if (waits[i].w == NULL) {
			free = i;
		}
	}
	if (i == MAX_WAITS) {
		i = free;
		waits[i].w = w;
		waits[i].calls = 0;
	}
	if (ccsp_wasm_bcall_retry () == 0) {
		/* a new call: forget what one with the same arguments left
		 * behind when it was killed */
		waits[i].calls = 0;
	}
	return i;
}
/*}}}*/
#endif

/*{{{  void _wait_flag (word *w)*/
void _wait_flag (word *w)
{
	int n = (int) w[0];
	word *calls = (word *) w[1];
#if defined(__wasm__)
	int i = slot_of (w);

	waits[i].calls++;
	if (!flags[n]) {
		ccsp_wasm_bcall_wait (EV_FLAG);
		return;
	}
	*calls = (word) waits[i].calls;
	waits[i].w = NULL;
#else
	while (!flags[n]) {
		usleep (1000);
	}
	*calls = 1;
#endif
}
/*}}}*/
/*{{{  void _set_flag (word *w)*/
void _set_flag (word *w)
{
	flags[(int) w[0]] = 1;
#if defined(__wasm__)
	/* signalled while the program runs: the kernel takes it at its
	 * next scheduling point */
	ccsp_wasm_event (EV_FLAG);
#endif
}
/*}}}*/
/*{{{  void _post_flag (word *w)*/
void _post_flag (word *w)
{
#if defined(__wasm__)
	ccsp_wasm_event (EV_FLAG);
#endif
}
/*}}}*/
/*{{{  void _nop (word *w)*/
void _nop (word *w)
{
}
/*}}}*/
