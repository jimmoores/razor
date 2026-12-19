/*
 *	kcalls.c -- tests of the CCSP kernel for WebAssembly: every kernel
 *	call exists, with the arguments the kernel table gives it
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
 *	Most of this test happens when the program is linked.  kcalls.h
 *	declares every kernel call with the number of inputs that the kernel
 *	table says, and kcalls_call () in it calls each of them like that.
 *	The linker refuses a call whose arguments are not those of the
 *	function's definition (the program is linked with --fatal-warnings;
 *	without it that is a warning, and the call becomes a trap).  It
 *	compares calls only, which is why the table of addresses is not
 *	enough.  What is left to do at run time is to look at the addresses.
 */

#define KCALLS_TABLE
#include "harness.h"

/* never anything but 0, which the compiler cannot know: the calls in
 * kcalls_call () have to be in the program, and must not be made */
static volatile int call_them;

/*{{{  int kcalls_check (void)*/
int kcalls_check (void)
{
	int x_calls = 0, y_calls = 0;
	int errors = 0;
	int i, j;

	if (call_them) {
		kcalls_call (call_them, NULL, NULL);
	}

	for (i = 0; i < KCALLS_COUNT; i++) {
		if (kcalls[i].name[0] == 'X') {
			x_calls++;
		} else {
			y_calls++;
		}
		if (kcalls[i].address == NULL) {
			printf ("kernel_%s is not defined\n", kcalls[i].name);
			errors++;
		}
		for (j = 0; j < i; j++) {
			if (kcalls[j].address == kcalls[i].address) {
				printf ("kernel_%s and kernel_%s are the same function\n", kcalls[j].name, kcalls[i].name);
				errors++;
			}
		}
	}
	printf ("%d kernel calls linked: %d X_, %d Y_\n", KCALLS_COUNT, x_calls, y_calls);

	for (i = 0; i < KCALLS_OTHER_COUNT; i++) {
		if (kcalls_other[i].address != NULL) {
			printf ("kernel_%s is defined\n", kcalls_other[i].name);
			errors++;
		} else {
			printf ("kernel_%s is not defined\n", kcalls_other[i].name);
		}
	}

	return (errors == 0) ? 0 : 1;
}
/*}}}*/
