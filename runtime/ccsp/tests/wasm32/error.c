/*
 *	error.c -- tests of the CCSP kernel for WebAssembly: run-time errors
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

#include "harness.h"

/*{{{  what generated code passes to the error entries */
/*
 *	the tables of file and procedure names of a compiled file: the
 *	number of names, the offset of each from the start of the table,
 *	the names
 */
static const struct {
	int count;
	int offsets[2];
	char names[2][12];
} file_names = { 2, { 12, 24 }, { "first.occ", "second.occ" } },
  proc_names = { 2, { 12, 24 }, { "main", "worker" } };

/* the two words that say what happened and where */
#define ERR_INFO1(op, bits, line)	(((word) (op) << 24) | ((word) (bits) << 16) | (word) (line))
#define ERR_INFO2(file, proc)		(((word) (file) << 16) | (word) (proc))
/*}}}*/

/*{{{  error-halt-*: each kind of error ends the program */
/*
 *	entered at label 1 to 10, one for each error entry of the kernel
 *	and one for a kernel call that is not part of the kernel as it is
 *	built for WebAssembly (the suspension of a dynamically loaded
 *	process).  None of the calls returns to its process: when an error
 *	does not end the program it stops the process for good.
 */
#define ERROR_KINDS	10

DECLARE_PROC (P_error);
static OCCAM_PROC (P_error)
{
	PROC_BEGIN (P_error);

	switch (lab) {
		GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10);
		NO_SUCH_LABEL;
	}
L1:
	printf ("1: an overflow\n");
	KEND (kernel_Y_overflow, ERR_INFO2 (1, 1), ERR_INFO1 (3, 0, 42), (word) &proc_names, (word) &file_names);
L2:
	printf ("2: a division by zero\n");
	KEND (kernel_Y_zero_div, ERR_INFO2 (0, 0), ERR_INFO1 (0, 0, 7), (word) &proc_names, (word) &file_names);
L3:
	printf ("3: a floating-point error\n");
	KEND (kernel_Y_floaterr, ERR_INFO2 (0, 1), ERR_INFO1 (0, 0, 9), (word) &proc_names, (word) &file_names, 0x24);
L4:
	printf ("4: an error set by the program\n");
	KEND (kernel_Y_Seterr, ERR_INFO2 (1, 0), ERR_INFO1 (0xfb, 0, 11), (word) &proc_names, (word) &file_names);
L5:
	printf ("5: a range error\n");
	KEND (kernel_Y_RangeCheckError, ERR_INFO2 (1, 1), ERR_INFO1 (3, 0xff, 13), (word) &proc_names, (word) &file_names);
L6:
	printf ("6: a range error without details\n");
	KEND0 (kernel_Y_BasicRangeError);
L7:
	printf ("7: an error without details\n");
	KEND0 (kernel_Y_BSeterr);
L8:
	printf ("8: an error without details or address\n");
	KEND0 (kernel_Y_BNSeterr);
L9:
	printf ("9: a kernel call that does not exist\n");
	KEND0 (kernel_Y_unsupported);
L10:
	printf ("10: a kernel call that this kernel is built without\n");
	KEND (kernel_Y_dynproc_suspend, 0);
}
/*}}}*/
/*{{{  error-stop: each kind of error stops its process, the others go on */
DECLARE_PROC (P_error_stop);
static OCCAM_PROC (P_error_stop)
{
	PROC_BEGIN (P_error_stop);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); NO_SUCH_LABEL; }
L0:
	/* word 0: i */
	Wptr -= 4;
	Wptr[0] = 1;
L1:
	KY (2, kernel_Y_startp, (word) &Wptr[-64 * (int) Wptr[0]], LA_OF (P_error, Wptr[0]) - LA (2));
L2:
	KY0 (3, kernel_Y_pause);
L3:
	Wptr[0]++;
	if (Wptr[0] <= ERROR_KINDS) {
		goto L1;
	}
	printf ("main: %d processes have been stopped by their errors; this one ends the program\n", ERROR_KINDS);
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  error-*-not-built-x: a call that always returns, which this kernel is built without */
/*
 *	The caller of such a call does not look at what the call returns,
 *	so the call cannot stop its process: it ends the program in either
 *	error mode.  (The call here is the one for debugging traces.)
 */
DECLARE_PROC (P_not_built_x);
static OCCAM_PROC (P_not_built_x)
{
	PROC_BEGIN (P_not_built_x);

	switch (lab) { GO (0); NO_SUCH_LABEL; }
L0:
	printf ("main: a kernel call that always returns and that this kernel is built without\n");
	KX (kernel_X_dtrace, 0, 0);
	printf ("main: the call has returned\n");
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  error-trap: the trap that prints the state of a process */
DECLARE_PROC (P_trap);
static OCCAM_PROC (P_trap)
{
	PROC_BEGIN (P_trap);

	switch (lab) { GO (0); NO_SUCH_LABEL; }
L0:
	KX (kernel_X_trap, 0x111, 0x222, 0x333);
	printf ("main: the trap has given back its three values: %s\n",
			(KOUT (0) == 0x111 && KOUT (1) == 0x222 && KOUT (2) == 0x333) ? "yes" : "NO");
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/

const ktest_t error_tests[] = {
	{ .name = "error-halt-overflow", .entry = &P_error_L[1] },
	{ .name = "error-halt-zero-div", .entry = &P_error_L[2] },
	{ .name = "error-halt-floaterr", .entry = &P_error_L[3] },
	{ .name = "error-halt-seterr", .entry = &P_error_L[4] },
	{ .name = "error-halt-range", .entry = &P_error_L[5] },
	{ .name = "error-halt-basic-range", .entry = &P_error_L[6] },
	{ .name = "error-halt-bseterr", .entry = &P_error_L[7] },
	{ .name = "error-halt-bnseterr", .entry = &P_error_L[8] },
	{ .name = "error-halt-unsupported", .entry = &P_error_L[9] },
	{ .name = "error-halt-not-built", .entry = &P_error_L[10] },
	{ .name = "error-halt-not-built-x", .entry = &P_not_built_x_L[0] },
	{ .name = "error-stop", .entry = &P_error_stop_L[0], .error_mode = 1 },
	{ .name = "error-stop-not-built-x", .entry = &P_not_built_x_L[0], .error_mode = 1 },
	{ .name = "error-trap", .entry = &P_trap_L[0] },
	{ .name = NULL }
};
