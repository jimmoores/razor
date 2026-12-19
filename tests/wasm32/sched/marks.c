/*
 *	marks.c -- a trace of letters that processes leave without being scheduled for it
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
 *	PROC C.mark (VAL BYTE ch)                  adds a letter to the trace
 *	PROC C.marks ([]BYTE trace, INT len)       gives the trace and empties it
 *
 *	An ordinary call of C is not a scheduling point, so the order of the
 *	letters is the order in which the processes ran.
 */
#if defined(__wasm__)
#include <ccsp_wasm.h>
#else
typedef long word;
#endif

#define MAX_MARKS	1024

static char marks[MAX_MARKS];
static volatile int used = 0;

/*{{{  void _mark (word *w)*/
void _mark (word *w)
{
	int at = __sync_fetch_and_add (&used, 1);

	if (at < MAX_MARKS) {
		marks[at] = (char) w[0];
	}
}
/*}}}*/
/*{{{  void _marks (word *w)*/
void _marks (word *w)
{
	char *trace = (char *) w[0];
	int room = (int) w[1];
	word *len = (word *) w[2];
	int i, n = used;

	if (n > MAX_MARKS) {
		n = MAX_MARKS;
	}
	if (n > room) {
		n = room;
	}
	for (i = 0; i < n; i++) {
		trace[i] = marks[i];
	}
	*len = (word) n;
	used = 0;
}
/*}}}*/
