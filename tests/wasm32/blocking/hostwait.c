/*
 *	hostwait.c -- blocking calls that wait for events of the host, for hosted.occ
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
 *	PROC B.wait.ms (VAL INT ms, INT calls)
 *	PROC BX.wait.ms (CHAN OF INT kill, VAL INT ms, INT calls)
 *	        return after MS milliseconds; CALLS is the number of times
 *	        the function was called for it
 *	PROC C.post.time ()                signals the event of the waits,
 *	                                   for nothing
 *
 *	A wait parks its call and asks the host for an event when the time
 *	is over, with a function of the plug-in of the JavaScript host's
 *	tests (runtime/wasmhost/tests/razor-plugin-test.js): a program that
 *	uses this file runs in the Razor hosts only, with that plug-in.  A
 *	waiting call is called again for every event, whoever it was meant
 *	for, and decides from the clock whether it is done.
 */
#include <stddef.h>
#include <time.h>

#include <ccsp_wasm.h>

#define RAZOR_IMPORT(name)	__attribute__ ((import_module ("razor"), import_name (name)))

RAZOR_IMPORT ("test_post") extern void test_post (int events);
RAZOR_IMPORT ("test_post_later") extern void test_post_later (int events, int ms);

#define EV_TIME		CCSP_WASM_EV_USER

/*
 * The event of a wait is asked for a little later than the wait ends,
 * so that the call which is woken by it finds its time over: a wait that
 * asked for another event whenever it was woken too early would multiply
 * the events, because every event wakes every call that waits.
 */
#define MARGIN_MS	2

/*{{{  the calls that wait, by the address of their arguments */
#define MAX_WAITS	128

static struct {
	word *w;
	long long due;
	int calls;
} waits[MAX_WAITS];

static long long now_us (void)
{
	struct timespec ts;

	clock_gettime (CLOCK_MONOTONIC, &ts);
	return ((long long) ts.tv_sec * 1000000LL) + (long long) (ts.tv_nsec / 1000);
}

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
		waits[i].due = -1;
	}
	if (ccsp_wasm_bcall_retry () == 0) {
		/* a new call: forget what one with the same arguments left
		 * behind when it was killed */
		waits[i].due = -1;
	}
	return i;
}
/*}}}*/

/*{{{  void _wait_ms (word *w)*/
void _wait_ms (word *w)
{
	int ms = (int) w[0];
	word *calls = (word *) w[1];
	int i = slot_of (w);
	long long now = now_us ();

	if (waits[i].due < 0) {
		waits[i].due = now + ((long long) ms * 1000LL);
		waits[i].calls = 0;
		test_post_later (EV_TIME, ms + MARGIN_MS);
	}
	waits[i].calls++;
	if (now < waits[i].due) {
		/* not yet: the event was somebody else's */
		ccsp_wasm_bcall_wait (EV_TIME);
		return;
	}
	*calls = (word) waits[i].calls;
	waits[i].w = NULL;
}
/*}}}*/
/*{{{  void _post_time (word *w)*/
void _post_time (word *w)
{
	/* signalled while the program runs: the kernel takes it at its
	 * next scheduling point */
	test_post (EV_TIME);
}
/*}}}*/
