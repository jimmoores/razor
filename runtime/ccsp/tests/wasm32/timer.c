/*
 *	timer.c -- tests of the CCSP kernel for WebAssembly: time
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

/*
 *	Nothing that is printed here depends on how long something has
 *	taken, only on whether it has taken long enough: a delay has no
 *	upper limit on a busy machine.
 */

/*{{{  timer: the clock and delays */
/*
 *	TIMER tim:
 *	INT t0, t1:
 *	BOOL other:
 *	SEQ
 *	  other := FALSE
 *	  PAR
 *	    SEQ
 *	      tim ? t0
 *	      tim ? AFTER t0 MINUS 1000		-- no wait: the other process does not get to run
 *	      ...
 *	      tim ? AFTER t0 PLUS 20000
 *	      tim ? t1
 *	      ...
 *	    other := TRUE
 */
DECLARE_PROC (P_timer);
static OCCAM_PROC (P_timer)
{
	PROC_BEGIN (P_timer);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: other; 4: t0; 5: t1 */
	Wptr -= 8;
	Wptr[3] = 0;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-64], 4);
L1:
	LDTIMER (Wptr[4]);
	{
		/* what the time of day is now, less what the clock has just shown */
		int apart = (int) ((word) host_wall_us () - Wptr[4]);

		printf ("main: the clock shows the time of day in microseconds: %s\n",
				(apart > -1000000 && apart < 1000000) ? "yes" : "NO");
	}
	KY (2, kernel_Y_tin, Wptr[4] - 1000);
L2:
	printf ("main: a time that has passed is not waited for: %s\n", (Wptr[3] == 0) ? "yes" : "NO");
	KY (3, kernel_Y_tin, Wptr[4] + 20000);
L3:
	LDTIMER (Wptr[5]);
	printf ("main: after waiting for a time 20000 microseconds ahead it is later than that: %s\n",
			((int) (Wptr[5] - Wptr[4]) > 20000) ? "yes" : "NO");
	printf ("main: the other process has run meanwhile: %s\n", (Wptr[3] != 0) ? "yes" : "NO");
	printf ("main: the host has slept meanwhile: %s\n",
			(host_status_count[CCSP_WASM_SLEEP] >= 1 && host_slept_us > 0) ? "yes" : "NO");
	PAR_END (&Wptr[0]);
L4:
	Wptr[64 + 3] = 1;
	PAR_END (&Wptr[64]);
L5:
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  timer-order: delays end in the order of their times */
/*
 *	PROC sleeper (VAL INT t0, us)
 *	  TIMER tim:
 *	  SEQ
 *	    tim ? AFTER t0 PLUS us
 *	    ...
 *	:
 *	PAR
 *	  sleeper (t0, 30000)
 *	  sleeper (t0, 10000)
 *	  sleeper (t0, 20000)
 */
DECLARE_PROC (P_sleeper);
static OCCAM_PROC (P_sleeper)
{
	PROC_BEGIN (P_sleeper);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: the return address; 1: t0; 2: us */
	KY (1, kernel_Y_tin, Wptr[1] + Wptr[2]);
L1:
	printf ("sleeper: %d microseconds have passed\n", (int) Wptr[2]);
	ORET ();
}

DECLARE_PROC (P_timer_order);
static OCCAM_PROC (P_timer_order)
{
	PROC_BEGIN (P_timer_order);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: t0 */
	Wptr -= 4;
	LDTIMER (Wptr[3]);
	PAR_BEGIN (3, 8);
	PAR_START (1, &Wptr[-64], 4);
L1:
	PAR_START (2, &Wptr[-128], 6);
L2:
	Wptr[-3] = Wptr[3];
	Wptr[-2] = 30000;
	OCALL (3, P_sleeper);
L3:
	PAR_END (&Wptr[0]);
L4:
	Wptr[-3] = Wptr[64 + 3];
	Wptr[-2] = 10000;
	OCALL (5, P_sleeper);
L5:
	PAR_END (&Wptr[64]);
L6:
	Wptr[-3] = Wptr[128 + 3];
	Wptr[-2] = 20000;
	OCALL (7, P_sleeper);
L7:
	PAR_END (&Wptr[128]);
L8:
	printf ("main: all three have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  timer-alt-*: an ALT with a timeout */
/*
 *	PROC talt (CHAN INT c?, VAL INT delay)
 *	  TIMER tim:
 *	  INT t, x:
 *	  SEQ
 *	    tim ? t
 *	    PRI ALT
 *	      c ? x
 *	        ...
 *	      tim ? AFTER t PLUS delay
 *	        ...
 *	:
 */
DECLARE_PROC (P_talt);
static OCCAM_PROC (P_talt)
{
	PROC_BEGIN (P_talt);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9);
		NO_SUCH_LABEL;
	}
L0:
	/* word 0: for the ALT; 1: x; 2: the timeout; 3: the return address; 4: c; 5: delay */
	Wptr -= 3;
	LDTIMER (Wptr[2]);
	Wptr[2] += Wptr[5];
	KX0 (kernel_X_talt);
	KY (1, kernel_Y_enbc3, LA (5), 1, Wptr[4]);
L1:
	Wptr[0] = KOUT (0);
	KY (2, kernel_Y_enbt3, LA (4), 1, Wptr[2]);
L2:
	/* (an enabling call that comes back has the value of its guard) */
	printf ("talt: neither guard is ready, both are wanted: %s\n", (Wptr[0] == 1 && KOUT (0) == 1) ? "yes" : "NO");
	KY0 (3, kernel_Y_taltwt);
L3:
L4:
	KX (kernel_X_ndist, LA (8) - LA (6), 1, Wptr[2]);
L5:
	KX (kernel_X_ndisc, LA (7) - LA (6), 1, Wptr[4]);
	KY0 (6, kernel_Y_altend);
L6:
	__builtin_trap ();
L7:
	KY (9, kernel_Y_in32, Wptr[4], (word) &Wptr[1]);
L9:
	printf ("talt: c ? %d\n", (int) Wptr[1]);
	goto end;
L8:
	LDTIMER (Wptr[1]);
	printf ("talt: timeout; its time has come: %s\n", ((int) (Wptr[1] - Wptr[2]) >= 0) ? "yes" : "NO");
end:
	Wptr += 3;
	ORET ();
}

/*
 *	the same with the calls that the transputer has (ENBC, ENBT, DISC,
 *	DIST): they take no code addresses, and the first guard that is
 *	found ready while disabling is the one taken
 */
DECLARE_PROC (P_talt_classic);
static OCCAM_PROC (P_talt_classic)
{
	PROC_BEGIN (P_talt_classic);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* word 0: for the ALT; 1: x; 2: the timeout; 3: the return address; 4: c; 5: delay */
	Wptr -= 3;
	LDTIMER (Wptr[2]);
	Wptr[2] += Wptr[5];
	KX0 (kernel_X_talt);
	KX (kernel_X_enbc, 1, Wptr[4]);
	KX (kernel_X_enbt, 1, Wptr[2]);
	KY0 (1, kernel_Y_taltwt);
L1:
	KX (kernel_X_disc, LA (3) - LA (2), 1, Wptr[4]);
	KX (kernel_X_dist, LA (4) - LA (2), 1, Wptr[2]);
	KY0 (2, kernel_Y_altend);
L2:
	__builtin_trap ();
L3:
	KY (5, kernel_Y_in32, Wptr[4], (word) &Wptr[1]);
L5:
	printf ("talt: c ? %d\n", (int) Wptr[1]);
	goto end;
L4:
	LDTIMER (Wptr[1]);
	printf ("talt: timeout; its time has come: %s\n", ((int) (Wptr[1] - Wptr[2]) >= 0) ? "yes" : "NO");
end:
	Wptr += 3;
	ORET ();
}

/*
 *	CHAN INT c:
 *	talt (c?, delay)		-- nothing is ever sent
 *
 *	Label 0: a timeout 10000 microseconds ahead; label 2: one that was
 *	due 1000 microseconds ago; label 3: the first again, with the
 *	transputer's calls.
 */
DECLARE_PROC (P_talt_alone);
static OCCAM_PROC (P_talt_alone)
{
	PROC_BEGIN (P_talt_alone);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); NO_SUCH_LABEL; }
L0:
	Wptr -= 4;
	Wptr[3] = NotProcess_p;
	Wptr[-3] = (word) &Wptr[3];
	Wptr[-2] = 10000;
	OCALL (1, P_talt);
	goto L1;
L2:
	Wptr -= 4;
	Wptr[3] = NotProcess_p;
	Wptr[-3] = (word) &Wptr[3];
	Wptr[-2] = (word) -1000;
	OCALL (1, P_talt);
	goto L1;
L3:
	Wptr -= 4;
	Wptr[3] = NotProcess_p;
	Wptr[-3] = (word) &Wptr[3];
	Wptr[-2] = 10000;
	OCALL (1, P_talt_classic);
L1:
	printf ("main: the channel word is %d\n", (int) Wptr[3]);
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}

static void finish_slept (int status)
{
	printf ("host: has slept: %s\n", (host_status_count[CCSP_WASM_SLEEP] >= 1 && host_slept_us > 0) ? "yes" : "NO");
}

static void finish_not_slept (int status)
{
	printf ("host: has not slept: %s\n", (host_status_count[CCSP_WASM_SLEEP] == 0) ? "yes" : "NO");
}

/*
 *	CHAN INT c:
 *	PAR
 *	  SEQ
 *	    tim ? t
 *	    tim ? AFTER t PLUS 5000
 *	    c ! 9
 *	  talt (c?, 5000000)		-- the timeout is abandoned
 */
#define ABANDONED_US	5000000

DECLARE_PROC (P_talt_channel);
static OCCAM_PROC (P_talt_channel)
{
	PROC_BEGIN (P_talt_channel);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: c; 4: t, then the value */
	Wptr -= 8;
	Wptr[3] = NotProcess_p;
	PAR_BEGIN (2, 6);
	PAR_START (1, &Wptr[-64], 4);
L1:
	LDTIMER (Wptr[4]);
	KY (2, kernel_Y_tin, Wptr[4] + 5000);
L2:
	Wptr[4] = 9;
	printf ("drv: c ! 9\n");
	KY (3, kernel_Y_out32, (word) &Wptr[3], (word) &Wptr[4]);
L3:
	PAR_END (&Wptr[0]);
L4:
	Wptr[-3] = (word) &Wptr[64 + 3];
	Wptr[-2] = ABANDONED_US;
	OCALL (5, P_talt);
L5:
	PAR_END (&Wptr[64]);
L6:
	printf ("main: both have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}

static void finish_abandoned (int status)
{
	printf ("host: has slept, but not until the abandoned timeout: %s\n",
			(host_status_count[CCSP_WASM_SLEEP] >= 1 && host_slept_us > 0 && host_slept_us < (ABANDONED_US - 1000000)) ? "yes" : "NO");
}
/*}}}*/
/*{{{  timer-busy*: a timeout while two processes communicate for ever */
/*
 *	PROC ping (CHAN INT a!, b?, []INT state)	-- state[0]: go on; state[1]: round trips
 *	  SEQ
 *	    WHILE state[0] <> 0
 *	      SEQ
 *	        a ! state[1]
 *	        b ? state[1]
 *	    a ! (-1)
 *	:
 *	PROC pong (CHAN INT a?, b!)
 *	  INT x:
 *	  SEQ
 *	    a ? x
 *	    WHILE x >= 0
 *	      SEQ
 *	        b ! x + 1
 *	        a ? x
 *	:
 *
 *	The two never look at the time and their loops have no timeslice
 *	check: they would go on for ever.  Only the scheduler, which they
 *	enter all the time, can notice that the third process's timeout has
 *	come, and that the host's time slice is over.
 */
DECLARE_PROC (P_ping);
static OCCAM_PROC (P_ping)
{
	PROC_BEGIN (P_ping);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); NO_SUCH_LABEL; }
L0:
	/* word 0: for OUTWORD; 1: the return address; 2: a; 3: b; 4: state */
	Wptr -= 1;
L1:
	if (((word *) Wptr[4])[0] == 0) {
		goto stop;
	}
	KY (2, kernel_Y_out32, Wptr[2], (word) &((word *) Wptr[4])[1]);
L2:
	KY (3, kernel_Y_in32, Wptr[3], (word) &((word *) Wptr[4])[1]);
L3:
	goto L1;
stop:
	KY (4, kernel_Y_outword, (word) -1, Wptr[2]);
L4:
	Wptr += 1;
	ORET ();
}

DECLARE_PROC (P_pong);
static OCCAM_PROC (P_pong)
{
	PROC_BEGIN (P_pong);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); NO_SUCH_LABEL; }
L0:
	/* word 0: x; 1: the return address; 2: a; 3: b */
	Wptr -= 1;
	KY (1, kernel_Y_in32, Wptr[2], (word) &Wptr[0]);
L1:
	if ((int) Wptr[0] < 0) {
		goto stop;
	}
	Wptr[0]++;
	KY (2, kernel_Y_out32, Wptr[3], (word) &Wptr[0]);
L2:
	KY (3, kernel_Y_in32, Wptr[2], (word) &Wptr[0]);
L3:
	goto L1;
stop:
	Wptr += 1;
	ORET ();
}

/*
 *	CHAN INT a, b:
 *	[2]INT state:
 *	TIMER tim:
 *	INT t0:
 *	SEQ
 *	  state := [1, 0]
 *	  tim ? t0
 *	  PAR
 *	    ping (a!, b?, state)
 *	    pong (a?, b!)
 *	    SEQ
 *	      tim ? AFTER t0 PLUS 30000
 *	      state[0] := 0
 */
DECLARE_PROC (P_timer_busy);
static OCCAM_PROC (P_timer_busy)
{
	PROC_BEGIN (P_timer_busy);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: a; 4: b; 5, 6: state; 7: t0 */
	Wptr -= 8;
	Wptr[3] = NotProcess_p;
	Wptr[4] = NotProcess_p;
	Wptr[5] = 1;
	Wptr[6] = 0;
	LDTIMER (Wptr[7]);
	PAR_BEGIN (3, 8);
	PAR_START (1, &Wptr[-64], 4);
L1:
	PAR_START (2, &Wptr[-128], 6);
L2:
	Wptr[-3] = (word) &Wptr[3];
	Wptr[-2] = (word) &Wptr[4];
	Wptr[-1] = (word) &Wptr[5];
	OCALL (3, P_ping);
L3:
	PAR_END (&Wptr[0]);
L4:
	Wptr[-3] = (word) &Wptr[64 + 3];
	Wptr[-2] = (word) &Wptr[64 + 4];
	OCALL (5, P_pong);
L5:
	PAR_END (&Wptr[64]);
L6:
	KY (7, kernel_Y_tin, Wptr[128 + 7] + 30000);
L7:
	printf ("timer: the timeout has come\n");
	Wptr[128 + 5] = 0;
	PAR_END (&Wptr[128]);
L8:
	LDTIMER (Wptr[0]);
	printf ("main: all three have ended; later than the timeout: %s; round trips made: %s\n",
			((int) (Wptr[0] - Wptr[7]) > 30000) ? "yes" : "NO",
			((int) Wptr[6] > 0) ? "yes" : "NO");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}

static void finish_busy_slices (int status)
{
	printf ("host: its time slice has ended meanwhile: %s\n", (host_status_count[CCSP_WASM_RUNNABLE] >= 1) ? "yes" : "NO");
	printf ("host: has not slept: %s\n", (host_status_count[CCSP_WASM_SLEEP] == 0) ? "yes" : "NO");
}

static void finish_busy_unlimited (int status)
{
	printf ("host: has not had the processor back: %s\n",
			(host_status_count[CCSP_WASM_RUNNABLE] + host_status_count[CCSP_WASM_SLEEP] + host_status_count[CCSP_WASM_WAIT] == 0) ? "yes" : "NO");
}
/*}}}*/

const ktest_t timer_tests[] = {
	{ .name = "timer", .entry = &P_timer_L[0] },
	{ .name = "timer-order", .entry = &P_timer_order_L[0] },
	{ .name = "timer-alt-timeout", .entry = &P_talt_alone_L[0], .finish = finish_slept },
	{ .name = "timer-alt-past", .entry = &P_talt_alone_L[2], .finish = finish_not_slept },
	{ .name = "timer-alt-classic", .entry = &P_talt_alone_L[3], .finish = finish_slept },
	{ .name = "timer-alt-channel", .entry = &P_talt_channel_L[0], .finish = finish_abandoned },
	{ .name = "timer-busy", .entry = &P_timer_busy_L[0], .slice_us = 2000, .finish = finish_busy_slices },
	{ .name = "timer-busy-unlimited", .entry = &P_timer_busy_L[0], .finish = finish_busy_unlimited },
	{ .name = NULL }
};
