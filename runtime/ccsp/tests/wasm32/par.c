/*
 *	par.c -- tests of the CCSP kernel for WebAssembly: parallel
 *	processes and procedure calls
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

/*{{{  par: four processes that call a procedure */
/*
 *	PROC worker (VAL INT id)
 *	  SEQ
 *	    ...
 *	    RESCHEDULE ()
 *	    ...
 *	:
 *	PAR
 *	  worker (0)
 *	  worker (1)
 *	  worker (2)
 *	  worker (3)
 */
DECLARE_PROC (P_worker);
static OCCAM_PROC (P_worker)
{
	PROC_BEGIN (P_worker);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: the return address; word 1: id */
	printf ("worker %d: starts\n", (int) Wptr[1]);
	KY0 (1, kernel_Y_pause);
L1:
	printf ("worker %d: ends\n", (int) Wptr[1]);
	ORET ();
}

DECLARE_PROC (P_par);
static OCCAM_PROC (P_par)
{
	PROC_BEGIN (P_par);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10); GO (11);
		NO_SUCH_LABEL;
	}
L0:
	Wptr -= 4;
	PAR_BEGIN (4, 10);
	PAR_START (1, &Wptr[-64], 5);
L1:
	PAR_START (2, &Wptr[-128], 6);
L2:
	PAR_START (3, &Wptr[-192], 7);
L3:
	Wptr[-3] = 0;
	OCALL (4, P_worker);
L4:
	PAR_END (&Wptr[0]);
L5:
	Wptr[-3] = 1;
	OCALL (8, P_worker);
L8:
	PAR_END (&Wptr[64]);
L6:
	Wptr[-3] = 2;
	OCALL (9, P_worker);
L9:
	PAR_END (&Wptr[128]);
L7:
	Wptr[-3] = 3;
	OCALL (11, P_worker);
L11:
	PAR_END (&Wptr[192]);
L10:
	printf ("main: all four have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  par-many: a replicated PAR of 100 processes */
/*
 *	INT sum:
 *	SEQ
 *	  sum := 0
 *	  PAR i = 0 FOR 100
 *	    SEQ
 *	      RESCHEDULE ()
 *	      sum := sum + i
 *
 *	More processes than the scheduler runs from one batch without
 *	looking at its other queues: starting them takes the starting
 *	process off the processor several times.
 */
#define MANY		100
#define MANY_WS		32

DECLARE_PROC (P_par_many);
static OCCAM_PROC (P_par_many)
{
	PROC_BEGIN (P_par_many);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: sum; 4: i; 5: the workspace of the next process */
	Wptr -= 8;
	Wptr[3] = 0;
	PAR_BEGIN (MANY + 1, 5);
	Wptr[4] = 0;
	Wptr[5] = (word) &Wptr[-MANY_WS];
L1:
	((word *) Wptr[5])[0] = Wptr[4];
	((word *) Wptr[5])[1] = (word) Wptr;
	KY (2, kernel_Y_startp, Wptr[5], LA (3) - LA (2));
L2:
	Wptr[5] -= MANY_WS * sizeof (word);
	Wptr[4]++;
	if (Wptr[4] < MANY) {
		TICK (6);
		goto L1;
	}
	PAR_END (&Wptr[0]);
L6:
	goto L1;
L3:
	/* one of the processes: word 0 is i, word 1 the workspace of main */
	KY0 (4, kernel_Y_pause);
L4:
	((word *) Wptr[1])[3] += Wptr[0];
	KEND (kernel_Y_endp, Wptr[1]);
L5:
	printf ("main: %d processes have ended, sum = %d\n", MANY, (int) Wptr[3]);
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  call-depth: procedure calls nested more deeply than direct C calls go */
/*
 *	PROC count (VAL INT n, INT sum)
 *	  SEQ
 *	    sum := sum + n
 *	    IF
 *	      n > 0
 *	        count (n - 1, sum)
 *	      TRUE
 *	        RESCHEDULE ()
 *	:
 *
 *	Below OCCAM_MAX_CALL_DEPTH calls a call is no C call any more: the
 *	callee is entered by the dispatch loop, and so is everything that
 *	returns from there.
 */
#define DEPTH		200

DECLARE_PROC (P_count);
static OCCAM_PROC (P_count)
{
	PROC_BEGIN (P_count);

	switch (lab) { GO (0); GO (1); GO (2); NO_SUCH_LABEL; }
L0:
	/* word 0: the return address; word 1: n; word 2: the address of sum */
	*((word *) Wptr[2]) += Wptr[1];
	if (Wptr[1] == 0) {
		goto bottom;
	}
	Wptr[-3] = Wptr[1] - 1;
	Wptr[-2] = Wptr[2];
	OCALL (1, P_count);
L1:
	ORET ();
bottom:
	KY0 (2, kernel_Y_pause);
L2:
	ORET ();
}

DECLARE_PROC (P_call_depth);
static OCCAM_PROC (P_call_depth)
{
	PROC_BEGIN (P_call_depth);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	Wptr -= 4;
	Wptr[3] = 0;
	Wptr[-3] = DEPTH;
	Wptr[-2] = (word) &Wptr[3];
	OCALL (1, P_count);
L1:
	printf ("main: %d calls deep (%d of them direct), sum = %d\n", DEPTH, OCCAM_MAX_CALL_DEPTH, (int) Wptr[3]);
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/

const ktest_t par_tests[] = {
	{ .name = "par", .entry = &P_par_L[0] },
	{ .name = "par-many", .entry = &P_par_many_L[0] },
	{ .name = "call-depth", .entry = &P_call_depth_L[0] },
	{ .name = NULL }
};
