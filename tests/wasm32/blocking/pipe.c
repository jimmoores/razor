/*
 *	pipe.c -- blocking calls that wake each other, for mutual.occ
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
 *	PROC B.pipe.write (VAL INT n)      writes the bytes 0, 1, 2, ... (the
 *	                                   count MOD 256) into the pipe, N of them
 *	PROC B.pipe.read (VAL INT n, INT sum)
 *	                                   reads N bytes from the pipe; SUM is
 *	                                   what they add up to
 *	PROC B.again (VAL INT n, INT calls)
 *	                                   returns once it has been called N
 *	                                   times; CALLS says how often
 *
 *	The pipe holds PIPE_ROOM bytes; one call of each end can be in
 *	progress at a time.  For WebAssembly an end that cannot go on parks
 *	its call until the other end signals that it has made room or data:
 *	nothing else signals those events, the host has no part in it.
 *	B.again wants to be called again, until it has been called N times,
 *	and says so with an event of its own.  For the other targets, where a
 *	blocking call has a thread of its own, an end that cannot go on
 *	sleeps a little and looks again, and B.again returns at once with N,
 *	so that the program can be built there as well.
 */
#include <stddef.h>
#include <unistd.h>

#if defined(__wasm__)
#include <ccsp_wasm.h>

#define EV_DATA		(CCSP_WASM_EV_USER << 0)
#define EV_ROOM		(CCSP_WASM_EV_USER << 1)
#define EV_AGAIN	(CCSP_WASM_EV_USER << 2)
#else
typedef long word;
#endif

#define PIPE_ROOM	16

static unsigned char pipe_bytes[PIPE_ROOM];
/* how many bytes have been written into the pipe, and read from it: each
 * is changed by one end only */
static volatile int pipe_in, pipe_out;

/* the progress of the calls (each must be prepared to be called again) */
static int write_next, read_left;
static word read_sum;

/*{{{  void _pipe_write (word *w)*/
void _pipe_write (word *w)
{
	const int n = (int) w[0];
#if defined(__wasm__)
	int made = 0;

	if (!ccsp_wasm_bcall_retry ()) {
		write_next = 0;
	}
	while (write_next < n && (pipe_in - pipe_out) < PIPE_ROOM) {
		pipe_bytes[pipe_in % PIPE_ROOM] = (unsigned char) write_next;
		pipe_in++;
		write_next++;
		made = 1;
	}
	if (made) {
		ccsp_wasm_event (EV_DATA);
	}
	if (write_next < n) {
		ccsp_wasm_bcall_wait (EV_ROOM);
	}
#else
	write_next = 0;
	while (write_next < n) {
		if (((pipe_in - pipe_out) < PIPE_ROOM)) {
			pipe_bytes[pipe_in % PIPE_ROOM] = (unsigned char) write_next;
			__sync_synchronize ();
			pipe_in++;
			write_next++;
		} else {
			usleep (1000);
		}
	}
#endif
}
/*}}}*/
/*{{{  void _pipe_read (word *w)*/
void _pipe_read (word *w)
{
	const int n = (int) w[0];
	word *sum = (word *) w[1];
#if defined(__wasm__)
	int made = 0;

	if (!ccsp_wasm_bcall_retry ()) {
		read_left = n;
		read_sum = 0;
	}
	while (read_left > 0 && pipe_in > pipe_out) {
		read_sum += (word) pipe_bytes[pipe_out % PIPE_ROOM];
		pipe_out++;
		read_left--;
		made = 1;
	}
	if (made) {
		ccsp_wasm_event (EV_ROOM);
	}
	if (read_left > 0) {
		ccsp_wasm_bcall_wait (EV_DATA);
		return;
	}
#else
	read_left = n;
	read_sum = 0;
	while (read_left > 0) {
		if (pipe_in > pipe_out) {
			__sync_synchronize ();
			read_sum += (word) pipe_bytes[pipe_out % PIPE_ROOM];
			__sync_synchronize ();
			pipe_out++;
			read_left--;
		} else {
			usleep (1000);
		}
	}
#endif
	*sum = read_sum;
}
/*}}}*/
/*{{{  void _again (word *w)*/
static int again_calls;

void _again (word *w)
{
	const int n = (int) w[0];
	word *calls = (word *) w[1];
#if defined(__wasm__)
	if (!ccsp_wasm_bcall_retry ()) {
		again_calls = 0;
	}
	again_calls++;
	if (again_calls < n) {
		ccsp_wasm_event (EV_AGAIN);
		ccsp_wasm_bcall_wait (EV_AGAIN);
		return;
	}
#else
	again_calls = n;
#endif
	*calls = (word) again_calls;
}
/*}}}*/
