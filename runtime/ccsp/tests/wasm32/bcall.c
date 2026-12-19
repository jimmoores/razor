/*
 *	bcall.c -- tests of the CCSP kernel for WebAssembly: blocking calls
 *	of C functions, the events that release them, and when the scheduler
 *	waits for an event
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

extern void _killcall (word *w);

/*{{{  the external C functions */
/* a box that holds one value or is empty: the state from which the
 * functions decide whether they can finish */
static int box_full;
static word box_value;

/* how often _take has been called, how often of these for a call that had
 * been parked, and with which pointer the last time */
static int take_calls, take_retries;
static word *take_w;

/*{{{  PROC B.take (INT x), PROC BX.take (CHAN INT kill?, INT x)*/
/*
 *	takes the value out of the box; waits until there is one
 */
static void _take (word *w)
{
	take_calls++;
	if (ccsp_wasm_bcall_retry ()) {
		take_retries++;
	}
	take_w = w;

	if (!box_full) {
		ccsp_wasm_bcall_wait (EV_ONE);
		return;
	}
	box_full = 0;
	*((word *) w[0]) = box_value;
}
/*}}}*/
/*{{{  PROC B.either (INT x)*/
/*
 *	the same, but waits for either of two events
 */
static void _either (word *w)
{
	if (!box_full) {
		ccsp_wasm_bcall_wait (EV_ONE);
		ccsp_wasm_bcall_wait (EV_TWO);
		return;
	}
	box_full = 0;
	*((word *) w[0]) = box_value;
}
/*}}}*/
/*{{{  PROC C.give (VAL INT v)*/
/*
 *	puts a value in the box and signals that, the way a function does
 *	that the host calls back while the program runs
 */
static void _give (word *w)
{
	box_value = w[0];
	box_full = 1;
	ccsp_wasm_event (EV_ONE);
}
/*}}}*/
/*{{{  PROC B.self (INT n)*/
/*
 *	signals the event that it then waits for
 */
static int self_signalled;

static void _self (word *w)
{
	if (!self_signalled) {
		self_signalled = 1;
		ccsp_wasm_event (EV_TWO);
		ccsp_wasm_bcall_wait (EV_TWO);
		return;
	}
	*((word *) w[0]) = (word) ccsp_wasm_bcall_retry ();
}
/*}}}*/
/*{{{  PROC B.put (VAL INT n), PROC B.get (VAL INT n, INT sum)*/
/*
 *	a pipe with room for PIPE_ROOM values between two calls: B.put puts
 *	the values 1 to N in, B.get takes N values out and adds them up.
 *	Each signals the event of the other when it has made data (EV_TWO)
 *	or room (EV_ONE), and waits for its own when it cannot go on: the
 *	host signals nothing, the two calls wake each other.
 */
#define PIPE_ROOM	2

static word pipe_values[PIPE_ROOM];
static int pipe_in, pipe_out;		/* how many values have been put in, taken out */
static int put_next, get_left;
static word get_sum;
static int put_calls, get_calls;

static void _put (word *w)
{
	const int n = (int) w[0];

	put_calls++;
	if (!ccsp_wasm_bcall_retry ()) {
		put_next = 1;
	}
	if (put_next <= n && (pipe_in - pipe_out) < PIPE_ROOM) {
		while (put_next <= n && (pipe_in - pipe_out) < PIPE_ROOM) {
			pipe_values[pipe_in % PIPE_ROOM] = (word) put_next;
			pipe_in++;
			put_next++;
		}
		ccsp_wasm_event (EV_TWO);
	}
	if (put_next <= n) {
		ccsp_wasm_bcall_wait (EV_ONE);
	}
}

static void _get (word *w)
{
	get_calls++;
	if (!ccsp_wasm_bcall_retry ()) {
		get_left = (int) w[0];
		get_sum = 0;
	}
	if (get_left > 0 && pipe_in > pipe_out) {
		while (get_left > 0 && pipe_in > pipe_out) {
			get_sum += pipe_values[pipe_out % PIPE_ROOM];
			pipe_out++;
			get_left--;
		}
		ccsp_wasm_event (EV_ONE);
	}
	if (get_left > 0) {
		ccsp_wasm_bcall_wait (EV_TWO);
		return;
	}
	*((word *) w[1]) = get_sum;
}
/*}}}*/
/*{{{  PROC B.again (VAL INT n, INT calls), PROC B.again.for (VAL INT us, INT calls)*/
/*
 *	B.again wants to be called again until it has been called N times
 *	(it polls something that no event announces), and says so with an
 *	event of its own.  B.again.for does the same for US microseconds.
 */
static int again_calls;
static long long again_start;

static void _again (word *w)
{
	if (!ccsp_wasm_bcall_retry ()) {
		again_calls = 0;
	}
	again_calls++;
	if (again_calls < (int) w[0]) {
		ccsp_wasm_event (EV_ONE);
		ccsp_wasm_bcall_wait (EV_ONE);
		return;
	}
	*((word *) w[1]) = (word) again_calls;
}

static void _again_for (word *w)
{
	if (!ccsp_wasm_bcall_retry ()) {
		again_calls = 0;
		again_start = host_time_us ();
	}
	again_calls++;
	if ((host_time_us () - again_start) < (long long) w[0]) {
		ccsp_wasm_event (EV_ONE);
		ccsp_wasm_bcall_wait (EV_ONE);
		return;
	}
	*((word *) w[1]) = (word) again_calls;
}
/*}}}*/
/*{{{  PROC B.busy.again (VAL INT us, INT calls), PROC B.busy (VAL INT us)*/
/*
 *	B.busy.again computes for BUSY_US microseconds each time it is
 *	called, and wants to be called again (an event of its own) until US
 *	microseconds have passed.  B.busy computes for US microseconds.
 */
#define BUSY_US		20

static void busy_for (long long us)
{
	const long long t = host_time_us ();

	while ((host_time_us () - t) < us) {
		;
	}
}

static void _busy_again (word *w)
{
	if (!ccsp_wasm_bcall_retry ()) {
		again_calls = 0;
		again_start = host_time_us ();
	}
	again_calls++;
	busy_for (BUSY_US);
	if ((host_time_us () - again_start) < (long long) w[0]) {
		ccsp_wasm_event (EV_ONE);
		ccsp_wasm_bcall_wait (EV_ONE);
		return;
	}
	*((word *) w[1]) = (word) again_calls;
}

static void _busy (word *w)
{
	busy_for ((long long) w[0]);
}
/*}}}*/
/*{{{  PROC B.slow.again (VAL INT runs, INT calls)*/
/*
 *	computes for SLOW_US microseconds, longer than the time slice of its
 *	test, each time it is called, and wants to be called again (an event
 *	of its own) until the other process of the test has run in RUNS
 *	different calls of ccsp_wasm_run ().  Which calls of ccsp_wasm_run ()
 *	the function was called in, and which the other process ran in, is
 *	kept for the first SLOW_RUNS_MAX of them.
 */
#define SLOW_US		3000
#define SLOW_RUNS_MAX	256

static int slow_calls;
static unsigned char slow_called_in[SLOW_RUNS_MAX];
static unsigned char slow_other_in[SLOW_RUNS_MAX];
static int slow_other_runs, slow_other_last;

static void _slow_again (word *w)
{
	slow_calls++;
	if (host_runs < SLOW_RUNS_MAX) {
		slow_called_in[host_runs] = 1;
	}
	busy_for (SLOW_US);
	if (slow_other_runs < (int) w[0]) {
		ccsp_wasm_event (EV_ONE);
		ccsp_wasm_bcall_wait (EV_ONE);
		return;
	}
	*((word *) w[1]) = (word) slow_calls;
}

/* the other process makes a pass */
static void slow_other_ran (void)
{
	if (host_runs != slow_other_last) {
		slow_other_last = host_runs;
		slow_other_runs++;
	}
	if (host_runs < SLOW_RUNS_MAX) {
		slow_other_in[host_runs] = 1;
	}
}
/*}}}*/
/*{{{  PROC B.nop ()*/
static int nop_calls;

static void _nop (word *w)
{
	nop_calls++;
}
/*}}}*/
/*{{{  PROC BX.selfkill (CHAN INT kill?, INT result)*/
/*
 *	kills its own call, then asks to be parked
 */
static void _selfkill (word *w)
{
	word args[2];

	args[0] = w[-1];
	args[1] = w[0];
	_killcall (args);

	ccsp_wasm_bcall_wait (EV_ONE);
}
/*}}}*/
/*{{{  PROC C.wait.outside ()*/
static void _wait_outside (word *w)
{
	ccsp_wasm_bcall_wait (EV_ONE);
}
/*}}}*/
/*}}}*/
/*{{{  what the host does when the scheduler waits */
static int waits;

static int waiting_fill (void)
{
	printf ("host: the scheduler waits for the events 0x%x; puts 77 in the box and signals 0x%x\n",
			ccsp_wasm_waiting (), (unsigned int) EV_ONE);
	box_value = 77;
	box_full = 1;
	ccsp_wasm_event (EV_ONE);

	return 1;
}

static int waiting_fill_other_event (void)
{
	printf ("host: the scheduler waits for the events 0x%x; puts 77 in the box and signals 0x%x\n",
			ccsp_wasm_waiting (), (unsigned int) EV_TWO);
	box_value = 77;
	box_full = 1;
	ccsp_wasm_event (EV_TWO);

	return 1;
}

static int waiting_spurious (void)
{
	waits++;
	printf ("host: the scheduler waits; the function has been called %d times; ", take_calls);
	switch (waits) {
	case 1:
		printf ("signals an event that nothing waits for\n");
		ccsp_wasm_event (EV_TWO);
		break;
	case 2:
		printf ("signals the event, with the box still empty\n");
		ccsp_wasm_event (EV_ONE);
		break;
	default:
		printf ("puts 78 in the box and signals the event\n");
		box_value = 78;
		box_full = 1;
		ccsp_wasm_event (EV_ONE);
		break;
	}

	return 1;
}

static void finish_not_waited (int status)
{
	printf ("host: has not been asked to wait: %s\n", (host_status_count[CCSP_WASM_WAIT] == 0) ? "yes" : "NO");
}
/*}}}*/

/*{{{  bcall-park: a call is parked and an event releases it */
/*
 *	PAR
 *	  INT x:
 *	  SEQ
 *	    B.take (x)
 *	    ...
 *	  SEQ i = 0 FOR 3
 *	    SEQ
 *	      ...
 *	      RESCHEDULE ()
 */
DECLARE_PROC (P_park);
static OCCAM_PROC (P_park)
{
	PROC_BEGIN (P_park);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: x */
	Wptr -= 4;
	Wptr[3] = 0;
	PAR_BEGIN (2, 6);
	PAR_START (1, &Wptr[-64], 3);
L1:
	printf ("A: B.take (x)\n");
	Wptr[-3] = (word) &Wptr[3];
	BCALL (2, _take);
L2:
	printf ("A: x = %d\n", (int) Wptr[3]);
	printf ("A: the function was given the address of its first argument: %s\n", (take_w == &Wptr[-3]) ? "yes" : "NO");
	printf ("A: it was called %d times, %d of them for a call that had been parked\n", take_calls, take_retries);
	PAR_END (&Wptr[0]);
L3:
	/* word 0: i */
	Wptr[0] = 0;
L4:
	printf ("B: runs while the call is parked\n");
	KY0 (5, kernel_Y_pause);
L5:
	Wptr[0]++;
	if (Wptr[0] < 3) {
		goto L4;
	}
	PAR_END (&Wptr[64]);
L6:
	printf ("main: both have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bcall-spurious, bcall-two-events, bcall-own-event: one call and its events */
/*
 *	INT x:
 *	SEQ
 *	  B.take (x)		-- label 0
 *	  ...
 *
 *	label 3: B.either (x); label 4: B.self (x)
 */
DECLARE_PROC (P_one_call);
static OCCAM_PROC (P_one_call)
{
	PROC_BEGIN (P_one_call);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); NO_SUCH_LABEL; }
L0:
	/* word 0: x */
	Wptr -= 1;
	Wptr[0] = 0;
	printf ("main: B.take (x)\n");
	Wptr[-3] = (word) &Wptr[0];
	BCALL (1, _take);
L1:
	printf ("main: x = %d\n", (int) Wptr[0]);
	printf ("main: the function was called %d times, %d of them for a call that had been parked\n", take_calls, take_retries);
	goto end;
L3:
	Wptr -= 1;
	Wptr[0] = 0;
	printf ("main: B.either (x)\n");
	Wptr[-3] = (word) &Wptr[0];
	BCALL (2, _either);
L4:
	Wptr -= 1;
	Wptr[0] = 0;
	printf ("main: B.self (x)\n");
	Wptr[-3] = (word) &Wptr[0];
	BCALL (2, _self);
L2:
	printf ("main: x = %d\n", (int) Wptr[0]);
end:
	Wptr += 1;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bcall-each-other: two parked calls wake each other */
/*
 *	INT sum:
 *	PAR
 *	  B.put (10)
 *	  B.get (10, sum)
 *
 *	The pipe has room for two values, so the values go through it in
 *	five rounds, and each round takes a delivery for each call: the
 *	event that a function signals there is the only thing that can wake
 *	the other call.
 */
#define PIPE_VALUES	10

DECLARE_PROC (P_each_other);
static OCCAM_PROC (P_each_other)
{
	PROC_BEGIN (P_each_other);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: sum */
	Wptr -= 4;
	Wptr[3] = 0;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-64], 3);
L1:
	printf ("A: B.put (%d)\n", PIPE_VALUES);
	Wptr[-3] = PIPE_VALUES;
	BCALL (2, _put);
L2:
	printf ("A: the values are in; the function was called %d times\n", put_calls);
	PAR_END (&Wptr[0]);
L3:
	printf ("B: B.get (%d, sum)\n", PIPE_VALUES);
	Wptr[-3] = PIPE_VALUES;
	Wptr[-2] = (word) &Wptr[64 + 3];
	BCALL (4, _get);
L4:
	printf ("B: sum = %d; the function was called %d times\n", (int) Wptr[64 + 3], get_calls);
	PAR_END (&Wptr[64]);
L5:
	printf ("main: both have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bcall-again, bcall-again-slice: a call that signals its own event */
/*
 *	INT calls:
 *	SEQ
 *	  B.again (6, calls)		-- label 0
 *	  ...
 *
 *	label 2: B.again.for (20000, calls), in time slices of 2000
 *	microseconds: the calls of the function do not keep the host from
 *	the processor.
 */
DECLARE_PROC (P_again);
static OCCAM_PROC (P_again)
{
	PROC_BEGIN (P_again);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); NO_SUCH_LABEL; }
L0:
	/* word 0: calls */
	Wptr -= 1;
	Wptr[0] = 0;
	printf ("main: B.again (6, calls)\n");
	Wptr[-3] = 6;
	Wptr[-2] = (word) &Wptr[0];
	BCALL (1, _again);
L1:
	printf ("main: calls = %d\n", (int) Wptr[0]);
	goto end;
L2:
	Wptr -= 1;
	Wptr[0] = 0;
	printf ("main: B.again.for (20000, calls)\n");
	Wptr[-3] = 20000;
	Wptr[-2] = (word) &Wptr[0];
	BCALL (3, _again_for);
L3:
	printf ("main: the function has been called for 20000 microseconds: %s\n",
			((host_time_us () - again_start) >= 20000 && (int) Wptr[0] == again_calls) ? "yes" : "NO");
	printf ("main: the host has had the processor back meanwhile: %s\n",
			(host_status_count[CCSP_WASM_RUNNABLE] >= 1) ? "yes" : "NO");
end:
	Wptr += 1;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bcall-again-warm, bcall-loop-warm, ccall-loop-warm, ccall-loop-slow, ccall-loop-mixed, ccall-loop-look: calls that take time after cheap ticks */
/*
 *	INT t0, t, i, calls:
 *	SEQ
 *	  tim ? t0
 *	  t, i := t0, 0
 *	  WHILE (t MINUS t0) < 50000
 *	    SEQ
 *	      i := i + 1
 *	      IF
 *	        (i /\ 1023) = 0
 *	          tim ? t
 *	        TRUE
 *	          SKIP
 *	  B.busy.again (300000, calls)		-- label 0
 *
 *	label 1: the same, then instead of B.busy.again
 *
 *	  tim ? t0
 *	  t, calls := t0, 0
 *	  WHILE (t MINUS t0) < 300000
 *	    SEQ
 *	      B.busy (20)
 *	      calls := calls + 1
 *	      tim ? t
 *
 *	label 9: the same loop, with C.busy (20) instead of B.busy (20)
 *
 *	label 12: the same cheap ticks, then
 *
 *	  SEQ i = 0 FOR 40
 *	    C.busy (0)
 *	  PAR
 *	    SKIP
 *	    ... the same loop, with C.busy (20000)
 *	  SEQ i = 0 FOR 40
 *	    C.busy (0)
 *
 *	label 15: the same cheap ticks, then the same loop with
 *
 *	      C.busy (0)
 *	      C.busy (20000)
 *
 *	label 17: the same cheap ticks, then calls of C.busy (0) until the
 *	kernel is to be told after the next CCALLS_MAX calls, cheap ticks
 *	until the clock is looked at (without the end of the time slice),
 *	and the loop with C.busy (20000)
 *
 *	The cheap ticks raise the count from which the clock is looked at;
 *	they go on after the 50 ms until the host makes another call of
 *	ccsp_wasm_run (), which restarts the count, so that the calls start
 *	with all of it.  Each call of the functions then computes for 20
 *	microseconds and counts as one tick, the scheduler's, or less (the
 *	loop has no tick of its own: the call is a scheduling point); a C.
 *	call counts as nothing, and its loop has a tick of its own.  The
 *	time slice is 2000 microseconds, and no call of ccsp_wasm_run () may
 *	take WARM_BOUND_US or more.  The kernel is told about C. calls after
 *	a number of them that is doubled while they are quick and set back
 *	to one when they are slow, and after the first one after a look at
 *	the clock or a switch from one process to another.  A few calls of
 *	C.busy (20000) take WARM_BOUND_US: the count that the quick calls of
 *	the other process left part-way down must not hide them, nor the
 *	count that quick calls of the same process left when the clock was
 *	looked at, and neither may quick calls in between.  After them,
 *	quick calls are counted in a few again: ccsp_occam_regs.ccalls is
 *	restarted with more than one.
 */
#define WARM_US		50000
#define WARM_CALLS_US	300000
#define WARM_BOUND_US	100000
#define SLOW_CCALL_US	20000
#define QUICK_CCALLS	40
#define SLOW_WS		32
/* the most calls after which the kernel is told (the kernel's WASM_CCALLS_MAX) */
#define CCALLS_MAX	16
/* how many quick calls label 17 makes at most to get there */
#define CCALLS_MAX_TRIES	1000

/* the process of the PAR of label 12 that calls C.busy (20000) */
DECLARE_PROC (P_slow);
static OCCAM_PROC (P_slow)
{
	PROC_BEGIN (P_slow);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: where the count of calls goes; 1: the workspace of the PAR;
	 * 2: t0; 3: t; 4: calls */
	printf ("slow: C.busy (%d) for %d microseconds\n", SLOW_CCALL_US, WARM_CALLS_US);
	Wptr[4] = 0;
	LDTIMER (Wptr[2]);
	Wptr[3] = Wptr[2];
again:
	if ((int) (Wptr[3] - Wptr[2]) >= WARM_CALLS_US) {
		*((word *) Wptr[0]) = Wptr[4];
		PAR_END (Wptr[1]);
	}
	Wptr[-3] = SLOW_CCALL_US;
	CCALL (_busy);
	Wptr[4]++;
	LDTIMER (Wptr[3]);
	TICK (1);
L1:
	goto again;
}

/*
 *	the quick calls and the PAR of label 12, called with the address of
 *	the count of calls (the PAR's own process does nothing in it)
 */
DECLARE_PROC (P_switch);
static OCCAM_PROC (P_switch)
{
	PROC_BEGIN (P_switch);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: i; 4: the workspace of the other process;
	 * 5: the return address; 6: the address of the count of calls */
	Wptr -= 5;
	Wptr[3] = 0;
quick:
	if ((int) Wptr[3] >= QUICK_CCALLS) {
		goto quick_made;
	}
	Wptr[-3] = 0;
	CCALL (_busy);
	Wptr[3]++;
	TICK (1);
L1:
	goto quick;
quick_made:
	printf ("main: %d calls of C.busy (0), then another process calls C.busy (%d)\n", QUICK_CCALLS, SLOW_CCALL_US);
	PAR_BEGIN (2, 3);
	Wptr[4] = (word) &Wptr[-SLOW_WS];
	((word *) Wptr[4])[0] = Wptr[6];
	((word *) Wptr[4])[1] = (word) Wptr;
	KY (2, kernel_Y_startp, Wptr[4], LA_OF (P_slow, 0) - LA (2));
L2:
	PAR_END (&Wptr[0]);
L3:
	Wptr += 5;
	ORET ();
}

DECLARE_PROC (P_warm);
static OCCAM_PROC (P_warm)
{
	PROC_BEGIN (P_warm);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10); GO (11);
		GO (12); GO (13); GO (14); GO (15); GO (16); GO (17); GO (18); GO (19); NO_SUCH_LABEL;
	}
L0:
	/* word 0: what follows the cheap ticks (0: B.busy.again, 1: B.busy,
	 * 2: C.busy, 3: the PAR, then quick C.busy, 4: quick and slow C.busy
	 * in turn, 5: quick C.busy, a look at the clock, slow C.busy); 1: t0;
	 * 2: t; 3: i; 4: calls; 5: the call of ccsp_wasm_run () in which the
	 * 50 ms were over */
	Wptr -= 6;
	Wptr[0] = 0;
	goto warm;
L1:
	Wptr -= 6;
	Wptr[0] = 1;
	goto warm;
L9:
	Wptr -= 6;
	Wptr[0] = 2;
	goto warm;
L12:
	Wptr -= 6;
	Wptr[0] = 3;
	goto warm;
L15:
	Wptr -= 6;
	Wptr[0] = 4;
	goto warm;
L17:
	Wptr -= 6;
	Wptr[0] = 5;
warm:
	LDTIMER (Wptr[1]);
	Wptr[2] = Wptr[1];
	Wptr[3] = 0;
	Wptr[4] = 0;
L2:
	if ((int) (Wptr[2] - Wptr[1]) >= WARM_US) {
		goto warmed;
	}
	Wptr[3]++;
	if ((Wptr[3] & 1023) == 0) {
		LDTIMER (Wptr[2]);
	}
	TICK (3);
L3:
	goto L2;
warmed:
	printf ("main: cheap ticks for %d microseconds\n", WARM_US);
	Wptr[5] = (word) host_runs;
L7:
	if ((int) Wptr[5] != host_runs) {
		goto charged;
	}
	TICK (8);
L8:
	goto L7;
charged:
	host_longest_run_us = 0;
	if (Wptr[0] == 1) {
		goto loop;
	} else if (Wptr[0] == 2) {
		goto cloop;
	} else if (Wptr[0] == 3) {
		goto switched;
	} else if (Wptr[0] == 4) {
		goto mloop;
	} else if (Wptr[0] == 5) {
		goto looked;
	}
	printf ("main: B.busy.again (%d, calls)\n", WARM_CALLS_US);
	Wptr[-3] = WARM_CALLS_US;
	Wptr[-2] = (word) &Wptr[4];
	BCALL (4, _busy_again);
L4:
	printf ("main: the function has been called for %d microseconds: %s\n", WARM_CALLS_US,
			((host_time_us () - again_start) >= WARM_CALLS_US && (int) Wptr[4] == again_calls) ? "yes" : "NO");
	goto end;
loop:
	printf ("main: B.busy (%d) for %d microseconds\n", BUSY_US, WARM_CALLS_US);
	LDTIMER (Wptr[1]);
	Wptr[2] = Wptr[1];
L5:
	if ((int) (Wptr[2] - Wptr[1]) >= WARM_CALLS_US) {
		goto calls_made;
	}
	Wptr[-3] = BUSY_US;
	BCALL (6, _busy);
L6:
	Wptr[4]++;
	LDTIMER (Wptr[2]);
	goto L5;
cloop:
	printf ("main: C.busy (%d) for %d microseconds\n", BUSY_US, WARM_CALLS_US);
	LDTIMER (Wptr[1]);
	Wptr[2] = Wptr[1];
L10:
	if ((int) (Wptr[2] - Wptr[1]) >= WARM_CALLS_US) {
		goto calls_made;
	}
	Wptr[-3] = BUSY_US;
	CCALL (_busy);
	Wptr[4]++;
	LDTIMER (Wptr[2]);
	TICK (11);
L11:
	goto L10;
switched:
	Wptr[-3] = (word) &Wptr[4];
	OCALL (13, P_switch);
L13:
	/* word 1: whether the count has been restarted with more than one */
	Wptr[1] = 0;
	Wptr[3] = 0;
quick:
	if ((int) Wptr[3] >= QUICK_CCALLS) {
		goto quick_made;
	}
	Wptr[-3] = 0;
	CCALL (_busy);
	if (ccsp_occam_regs.ccalls > 1) {
		Wptr[1] = 1;
	}
	Wptr[3]++;
	TICK (14);
L14:
	goto quick;
quick_made:
	printf ("main: after %d calls of C.busy (0) the kernel is told after every few calls again: %s\n",
			QUICK_CCALLS, Wptr[1] ? "yes" : "NO");
	goto calls_made;
mloop:
	printf ("main: C.busy (0) and C.busy (%d) in turn for %d microseconds\n", SLOW_CCALL_US, WARM_CALLS_US);
	LDTIMER (Wptr[1]);
	Wptr[2] = Wptr[1];
mixed:
	if ((int) (Wptr[2] - Wptr[1]) >= WARM_CALLS_US) {
		goto calls_made;
	}
	Wptr[-3] = 0;
	CCALL (_busy);
	Wptr[-3] = SLOW_CCALL_US;
	CCALL (_busy);
	Wptr[4]++;
	LDTIMER (Wptr[2]);
	TICK (16);
L16:
	goto mixed;
looked:
	printf ("main: C.busy (0) until the kernel is told after %d calls, cheap ticks until the clock is looked at, then C.busy (%d) for %d microseconds\n",
			CCALLS_MAX, SLOW_CCALL_US, WARM_CALLS_US);
look_again:
	/* word 5: the call of ccsp_wasm_run () in which the quick calls are
	 * made; 3: how many */
	Wptr[5] = (word) host_runs;
	Wptr[3] = 0;
look_quick:
	Wptr[-3] = 0;
	CCALL (_busy);
	Wptr[3]++;
	if (ccsp_occam_regs.ccalls < CCALLS_MAX && (int) Wptr[3] < CCALLS_MAX_TRIES) {
		goto look_quick;
	}
	/* word 2: the count that the look finds; 1: the count of ticks
	 * before a tick, which is restarted, and so goes up, when the tick
	 * makes the kernel look at the clock */
	Wptr[2] = ccsp_occam_regs.ccalls;
look_ticks:
	Wptr[1] = ccsp_occam_regs.tick;
	TICK (18);
L18:
	if ((int) Wptr[5] != host_runs) {
		/* the look has ended the time slice: the call of
		 * ccsp_wasm_run () that continues the process restarts the
		 * count of calls */
		goto look_again;
	}
	if (ccsp_occam_regs.tick < (int) Wptr[1]) {
		goto look_ticks;
	}
	printf ("main: the kernel was to be told after %d calls when the clock was looked at: %s\n",
			CCALLS_MAX, ((int) Wptr[2] == CCALLS_MAX) ? "yes" : "NO");
	LDTIMER (Wptr[1]);
	Wptr[2] = Wptr[1];
L19:
	if ((int) (Wptr[2] - Wptr[1]) >= WARM_CALLS_US) {
		goto calls_made;
	}
	Wptr[-3] = SLOW_CCALL_US;
	CCALL (_busy);
	Wptr[4]++;
	LDTIMER (Wptr[2]);
	TICK (19);
	goto L19;
calls_made:
	printf ("main: the calls have been made: %s\n", ((int) Wptr[4] > 0) ? "yes" : "NO");
end:
	printf ("main: no call of ccsp_wasm_run () since the cheap ticks has taken %d microseconds or more: %s\n",
			WARM_BOUND_US, (host_longest_run () < WARM_BOUND_US) ? "yes" : "NO");
	Wptr += 6;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bcall-again-long: a call that computes for longer than the time slice */
/*
 *	BOOL done:
 *	SEQ
 *	  done := FALSE
 *	  PAR
 *	    INT calls:
 *	    SEQ				-- A
 *	      B.slow.again (10, calls)
 *	      done := TRUE
 *	    WHILE NOT done		-- B
 *	      RESCHEDULE ()
 *
 *	Each call of the function takes longer than the time slice of 2000
 *	microseconds, so every call of ccsp_wasm_run () after the first starts
 *	with a delivery that uses up its slice.  Each must still continue B,
 *	the one process that is ready, and the function waits for B to have
 *	run in ten of them.  Checked: B has run in every call of
 *	ccsp_wasm_run () in which the function was called, but the first (A
 *	makes the call there) and the last (where the call ends).
 */
#define SLOW_RUNS	10

/*
 *	whether B has run in every call of ccsp_wasm_run () in which the
 *	function was called, but the first and the last
 */
static int slow_other_kept_up (void)
{
	int first = -1, last = -1, r;

	for (r = 0; r < SLOW_RUNS_MAX; r++) {
		if (slow_called_in[r]) {
			if (first < 0) {
				first = r;
			}
			last = r;
		}
	}
	for (r = first + 1; r < last; r++) {
		if (slow_called_in[r] && !slow_other_in[r]) {
			return 0;
		}
	}

	return (first >= 0);
}

/* in how many calls of ccsp_wasm_run () the function was called */
static int slow_runs_called (void)
{
	int n = 0, r;

	for (r = 0; r < SLOW_RUNS_MAX; r++) {
		n += slow_called_in[r];
	}

	return n;
}

DECLARE_PROC (P_again_long);
static OCCAM_PROC (P_again_long)
{
	PROC_BEGIN (P_again_long);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: done; 4: calls */
	Wptr -= 8;
	Wptr[3] = 0;
	Wptr[4] = 0;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-64], 3);
L1:
	printf ("A: B.slow.again (%d, calls)\n", SLOW_RUNS);
	Wptr[-3] = SLOW_RUNS;
	Wptr[-2] = (word) &Wptr[4];
	BCALL (2, _slow_again);
L2:
	Wptr[3] = 1;
	PAR_END (&Wptr[0]);
L3:
	if (Wptr[64 + 3] != 0) {
		PAR_END (&Wptr[64]);
	}
	slow_other_ran ();
	KY0 (4, kernel_Y_pause);
L4:
	goto L3;
L5:
	printf ("main: both have ended; each call of the function took longer than the time slice\n");
	printf ("main: the function was called in more than %d calls of ccsp_wasm_run (): %s\n",
			SLOW_RUNS, (slow_runs_called () > SLOW_RUNS) ? "yes" : "NO");
	printf ("main: B has run in each of them, but the first and the last: %s\n",
			slow_other_kept_up () ? "yes" : "NO");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bcall-event-inside: the event is signalled by a C function that the program calls */
/*
 *	PAR
 *	  INT x:
 *	  SEQ
 *	    B.take (x)
 *	    ...
 *	  SEQ
 *	    C.give (5)
 *	    ...
 */
DECLARE_PROC (P_event_inside);
static OCCAM_PROC (P_event_inside)
{
	PROC_BEGIN (P_event_inside);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: x */
	Wptr -= 4;
	Wptr[3] = 0;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-64], 3);
L1:
	printf ("A: B.take (x)\n");
	Wptr[-3] = (word) &Wptr[3];
	BCALL (2, _take);
L2:
	printf ("A: x = %d\n", (int) Wptr[3]);
	PAR_END (&Wptr[0]);
L3:
	printf ("B: C.give (5)\n");
	Wptr[-3] = 5;
	CCALL (_give);
	printf ("B: the function of the parked call is not called from inside C.give: %s\n", (take_calls == 1) ? "yes" : "NO");
	KY0 (4, kernel_Y_pause);
L4:
	printf ("B: it has been called once B has given up the processor: %s\n", (take_calls == 2) ? "yes" : "NO");
	PAR_END (&Wptr[64]);
L5:
	printf ("main: both have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bcall-no-park: a call that does not park is a scheduling point all the same */
/*
 *	PAR
 *	  SEQ i = 0 FOR 4		-- A
 *	    B.nop ()
 *	  SEQ i = 0 FOR 20		-- B
 *	    RESCHEDULE ()
 */
#define NO_PARK_CALLS		4
#define NO_PARK_RESCHEDULES	20

/* the order in which things happened: an A after each call, a B before each reschedule */
static char order[64];
static int order_n;

static void order_add (char c)
{
	if (order_n < (int) sizeof (order) - 1) {
		order[order_n++] = c;
	}
}

/*
 *	whether B has run between any two calls of A, and before the first
 *	has ended, for as long as there was a B
 */
static int order_is_fair (void)
{
	int i, b = 0;

	for (i = 0; i < order_n; i++) {
		if (order[i] == 'B') {
			b++;
		} else if (b < NO_PARK_RESCHEDULES && (i == 0 || order[i - 1] != 'B')) {
			return 0;
		}
	}

	return (b == NO_PARK_RESCHEDULES);
}

DECLARE_PROC (P_no_park);
static OCCAM_PROC (P_no_park)
{
	PROC_BEGIN (P_no_park);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: i */
	Wptr -= 4;
	PAR_BEGIN (2, 7);
	PAR_START (1, &Wptr[-64], 4);
L1:
	Wptr[3] = 0;
L2:
	BCALL (3, _nop);
L3:
	order_add ('A');
	Wptr[3]++;
	if (Wptr[3] < NO_PARK_CALLS) {
		goto L2;
	}
	PAR_END (&Wptr[0]);
L4:
	/* word 0: i */
	Wptr[0] = 0;
L5:
	order_add ('B');
	KY0 (6, kernel_Y_pause);
L6:
	Wptr[0]++;
	if (Wptr[0] < NO_PARK_RESCHEDULES) {
		goto L5;
	}
	PAR_END (&Wptr[64]);
L7:
	printf ("main: both have ended; the function was called %d times\n", nop_calls);
	printf ("main: after each call B has run before A went on, as long as there was a B: %s\n",
			order_is_fair () ? "yes" : order);
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bcall-sleep-event: a parked call while a timeout is pending */
/*
 *	PAR
 *	  INT x:
 *	  SEQ
 *	    B.take (x)
 *	    ...
 *	  SEQ
 *	    tim ? AFTER t PLUS 500000
 *	    ...
 */
DECLARE_PROC (P_sleep_event);
static OCCAM_PROC (P_sleep_event)
{
	PROC_BEGIN (P_sleep_event);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: x */
	Wptr -= 4;
	Wptr[3] = 0;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-64], 3);
L1:
	printf ("A: B.take (x)\n");
	Wptr[-3] = (word) &Wptr[3];
	BCALL (2, _take);
L2:
	printf ("A: x = %d\n", (int) Wptr[3]);
	PAR_END (&Wptr[0]);
L3:
	/* word 0: t */
	LDTIMER (Wptr[0]);
	KY (4, kernel_Y_tin, Wptr[0] + 500000);
L4:
	printf ("B: its delay is over\n");
	PAR_END (&Wptr[64]);
L5:
	printf ("main: both have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}

static int sleeping_fill_once (void)
{
	waits++;
	if (waits > 1) {
		return 0;
	}
	printf ("host: the scheduler waits for a timeout, and for the events 0x%x; puts 79 in the box and signals 0x%x\n",
			ccsp_wasm_waiting (), (unsigned int) EV_ONE);
	box_value = 79;
	box_full = 1;
	ccsp_wasm_event (EV_ONE);

	return 1;
}
/*}}}*/
/*{{{  bcall-wait-outside: asking to be parked when no blocking call is running */
DECLARE_PROC (P_wait_outside);
static OCCAM_PROC (P_wait_outside)
{
	PROC_BEGIN (P_wait_outside);

	switch (lab) { GO (0); NO_SUCH_LABEL; }
L0:
	printf ("main: outside a blocking call ccsp_wasm_bcall_retry () is 0: %s\n", (ccsp_wasm_bcall_retry () == 0) ? "yes" : "NO");
	printf ("main: C.wait.outside ()\n");
	CCALL (_wait_outside);
	printf ("main: IT HAS RETURNED\n");
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/

/*{{{  bx-kill-parked: a parked call is killed */
/*
 *	CHAN INT kill:
 *	INT x:
 *	SEQ
 *	  x := -1
 *	  PAR
 *	    SEQ
 *	      BX.take (kill, x)
 *	      ...
 *	    SEQ
 *	      KILLCALL (kill)
 *	      C.give (9)
 *	      ...
 */
DECLARE_PROC (P_kill_parked);
static OCCAM_PROC (P_kill_parked)
{
	PROC_BEGIN (P_kill_parked);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: kill; 4: x */
	Wptr -= 8;
	Wptr[3] = NotProcess_p;
	Wptr[4] = (word) -1;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-64], 3);
L1:
	printf ("A: BX.take (kill, x)\n");
	Wptr[-3] = (word) &Wptr[3];
	Wptr[-2] = (word) &Wptr[4];
	BXCALL (2, _take);
L2:
	printf ("A: continues; x is untouched: %s\n", (Wptr[4] == (word) -1) ? "yes" : "NO");
	printf ("A: the function was given the address of its second argument: %s\n", (take_w == &Wptr[-2]) ? "yes" : "NO");
	printf ("A: it was called %d times\n", take_calls);
	PAR_END (&Wptr[0]);
L3:
	printf ("B: the kill word holds something of the kernel's: %s\n", (Wptr[64 + 3] > 2) ? "yes" : "NO");
	KX (kernel_X_bx_kill, (word) &Wptr[64 + 3]);
	printf ("B: KILLCALL gives %d; the kill word is %d\n", (int) KOUT (0), (int) Wptr[64 + 3]);
	printf ("B: C.give (9)\n");
	Wptr[-3] = 9;
	CCALL (_give);
	KY0 (4, kernel_Y_pause);
L4:
	PAR_END (&Wptr[64]);
L5:
	printf ("main: both have ended; the box is still full: %s\n", box_full ? "yes" : "NO");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bx-kill-before: a call is killed before it is dispatched, and the other results of KILLCALL */
/*
 *	CHAN INT kill:
 *	INT x, result:
 *	SEQ
 *	  x := -1
 *	  KILLCALL (kill)
 *	  KILLCALL (kill)
 *	  BX.take (kill, x)		-- not executed
 *	  ...
 *	  BX.take (kill, x)
 *	  ...
 *	  C.killcall (kill, result)
 */
DECLARE_PROC (P_kill_before);
static OCCAM_PROC (P_kill_before)
{
	PROC_BEGIN (P_kill_before);

	switch (lab) { GO (0); GO (1); GO (2); NO_SUCH_LABEL; }
L0:
	/* word 0: kill; 1: x; 2: result */
	Wptr -= 4;
	Wptr[0] = NotProcess_p;
	Wptr[1] = (word) -1;
	KX (kernel_X_bx_kill, (word) &Wptr[0]);
	printf ("main: KILLCALL with no call there gives %d; the kill word is %d\n", (int) KOUT (0), (int) Wptr[0]);
	KX (kernel_X_bx_kill, (word) &Wptr[0]);
	printf ("main: KILLCALL once more gives %d; the kill word is %d\n", (int) KOUT (0), (int) Wptr[0]);

	box_value = 80;
	box_full = 1;
	printf ("main: BX.take (kill, x)\n");
	Wptr[-3] = (word) &Wptr[0];
	Wptr[-2] = (word) &Wptr[1];
	BXCALL (1, _take);
L1:
	printf ("main: the function was called %d times; x is untouched: %s; the kill word is %d\n",
			take_calls, (Wptr[1] == (word) -1) ? "yes" : "NO", (int) Wptr[0]);

	printf ("main: BX.take (kill, x)\n");
	Wptr[-3] = (word) &Wptr[0];
	Wptr[-2] = (word) &Wptr[1];
	BXCALL (2, _take);
L2:
	printf ("main: the function was called %d times; x = %d; the kill word is %d\n",
			take_calls, (int) Wptr[1], (int) Wptr[0]);

	/* the value that says "the call has ended" on machines where a
	 * call can end while it is being killed */
	Wptr[0] = 2;
	KX (kernel_X_bx_kill, (word) &Wptr[0]);
	printf ("main: KILLCALL with the kill word at 2 gives %d; the kill word is %d\n", (int) KOUT (0), (int) Wptr[0]);

	Wptr[-3] = (word) &Wptr[0];
	Wptr[-2] = (word) &Wptr[2];
	CCALL (_killcall);
	printf ("main: C.killcall with no call there gives %d; the kill word is %d\n", (int) Wptr[2], (int) Wptr[0]);

	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  bx-kill-self: a function kills its own call */
/*
 *	CHAN INT kill:
 *	INT result:
 *	BX.selfkill (kill, result)
 */
DECLARE_PROC (P_kill_self);
static OCCAM_PROC (P_kill_self)
{
	PROC_BEGIN (P_kill_self);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: kill; 1: result */
	Wptr -= 2;
	Wptr[0] = NotProcess_p;
	Wptr[1] = 99;
	printf ("main: BX.selfkill (kill, result)\n");
	Wptr[-3] = (word) &Wptr[0];
	Wptr[-2] = (word) &Wptr[1];
	BXCALL (1, _selfkill);
L1:
	printf ("main: continues although the function asked to be parked; result = %d; the kill word is %d\n",
			(int) Wptr[1], (int) Wptr[0]);
	Wptr += 2;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/

/*{{{  kbd-*: waiting for an event, or deadlock?  The way it is for an occam program */
/*
 *	An occam program has a process behind its keyboard channel that is
 *	in a blocking call nearly all the time:
 *
 *	PROC kbd (CHAN BYTE out!)
 *	  WHILE TRUE
 *	    BYTE ch:
 *	    SEQ
 *	      BX.key (kill, ch)
 *	      out ! ch
 *	:
 *
 *	That call must not keep a deadlocked program alive, so the kernel is
 *	told (ccsp_set_external_event_hook ()) that one of the pending calls
 *	is of this kind, and is given two functions that say whether a
 *	process waits for the keyboard and whether a key is there.
 */
static word kbd_ws[64];
static word keys_channel = NotProcess_p;

static int key_ready;
static byte key_value;
static int key_calls;

/* what the function says that tells the kernel "a key is there" */
static int hook_says_ready;

/*{{{  PROC BX.key (CHAN INT kill?, BYTE ch)*/
static void _key (word *w)
{
	key_calls++;
	if (!key_ready) {
		ccsp_wasm_bcall_wait (CCSP_WASM_EV_STDIN);
		return;
	}
	key_ready = 0;
	*((byte *) w[0]) = key_value;
}
/*}}}*/

DECLARE_PROC (P_kbd);
static OCCAM_PROC (P_kbd)
{
	PROC_BEGIN (P_kbd);

	switch (lab) { GO (0); GO (1); GO (2); NO_SUCH_LABEL; }
L0:
	/* word 0: ch; 1: kill; 2: out */
	Wptr[1] = NotProcess_p;
	Wptr[-3] = (word) &Wptr[1];
	Wptr[-2] = (word) &Wptr[0];
	BXCALL (1, _key);
L1:
	KY (2, kernel_Y_out8, Wptr[2], (word) &Wptr[0]);
L2:
	goto L0;
}

static bool kbd_blocked (void)
{
	return (keys_channel != NotProcess_p);
}

static bool kbd_ready (void)
{
	return (hook_says_ready != 0);
}

static void prepare_kbd (void)
{
	word *ws = &kbd_ws[32];

	ws[Iptr] = LA_OF (P_kbd, 0);
	ws[Link] = NotProcess_p;
	ws[2] = (word) &keys_channel;
	host_first_processes = ws;

	ccsp_set_external_event_hook (1, kbd_blocked, kbd_ready);
}

static void prepare_kbd_ready (void)
{
	prepare_kbd ();
	hook_says_ready = 1;
}

static void finish_kbd (int status)
{
	printf ("host: the function of the keyboard call has been called %d times\n", key_calls);
	printf ("host: has been asked to wait %d times\n", host_status_count[CCSP_WASM_WAIT]);
}

static int waiting_key (void)
{
	printf ("host: the scheduler waits for the events 0x%x; a key arrives\n", ccsp_wasm_waiting ());
	key_value = 'k';
	key_ready = 1;
	ccsp_wasm_event (CCSP_WASM_EV_STDIN);

	return 1;
}

static int waiting_not_ready_any_more (void)
{
	printf ("host: the scheduler waits for the events 0x%x; the key that was said to be there is not\n", ccsp_wasm_waiting ());
	hook_says_ready = 0;

	return 1;
}

/*
 *	label 0: the program waits on a channel of its own: deadlock
 *	label 2: it waits for a key
 *	label 4: it is in a blocking call of its own
 *	label 6: it ends
 */
DECLARE_PROC (P_kbd_main);
static OCCAM_PROC (P_kbd_main)
{
	PROC_BEGIN (P_kbd_main);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); NO_SUCH_LABEL; }
L0:
	/* word 0: x; 1: c */
	Wptr -= 2;
	Wptr[1] = NotProcess_p;
	printf ("main: c ? x, and nobody sends\n");
	KY (1, kernel_Y_in32, (word) &Wptr[1], (word) &Wptr[0]);
L1:
	__builtin_trap ();
L2:
	Wptr -= 2;
	Wptr[0] = 0;
	printf ("main: keys ? ch\n");
	KY (3, kernel_Y_in8, (word) &keys_channel, (word) &Wptr[0]);
L3:
	printf ("main: ch = %c\n", (int) *((byte *) &Wptr[0]));
	goto end;
L4:
	Wptr -= 2;
	Wptr[0] = 0;
	printf ("main: B.take (x)\n");
	Wptr[-3] = (word) &Wptr[0];
	BCALL (5, _take);
L5:
	printf ("main: x = %d\n", (int) Wptr[0]);
	goto end;
L6:
	Wptr -= 2;
	printf ("main: ends\n");
end:
	Wptr += 2;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  event-hook-other: an external event that is not a blocking call */
static int other_blocked;

static bool other_event_blocked (void)
{
	return (other_blocked != 0);
}

static void prepare_other_event (void)
{
	other_blocked = 1;
	ccsp_set_external_event_hook (0, other_event_blocked, NULL);
}

static int waiting_other_event (void)
{
	printf ("host: the scheduler waits for the events 0x%x; the process is said not to wait for the external event any more\n",
			ccsp_wasm_waiting ());
	other_blocked = 0;

	return 1;
}

static void finish_waited (int status)
{
	printf ("host: has been asked to wait %d times\n", host_status_count[CCSP_WASM_WAIT]);
}
/*}}}*/

const ktest_t bcall_tests[] = {
	{ .name = "bcall-park", .entry = &P_park_L[0], .waiting = waiting_fill },
	{ .name = "bcall-spurious", .entry = &P_one_call_L[0], .waiting = waiting_spurious },
	{ .name = "bcall-two-events", .entry = &P_one_call_L[3], .waiting = waiting_fill_other_event },
	{ .name = "bcall-own-event", .entry = &P_one_call_L[4], .finish = finish_not_waited },
	{ .name = "bcall-each-other", .entry = &P_each_other_L[0], .finish = finish_not_waited },
	{ .name = "bcall-again", .entry = &P_again_L[0], .finish = finish_not_waited },
	{ .name = "bcall-again-slice", .entry = &P_again_L[2], .slice_us = 2000, .finish = finish_not_waited },
	{ .name = "bcall-again-warm", .entry = &P_warm_L[0], .slice_us = 2000, .finish = finish_not_waited },
	{ .name = "bcall-loop-warm", .entry = &P_warm_L[1], .slice_us = 2000, .finish = finish_not_waited },
	{ .name = "ccall-loop-warm", .entry = &P_warm_L[9], .slice_us = 2000, .finish = finish_not_waited },
	{ .name = "ccall-loop-slow", .entry = &P_warm_L[12], .slice_us = 2000, .finish = finish_not_waited },
	{ .name = "ccall-loop-mixed", .entry = &P_warm_L[15], .slice_us = 2000, .finish = finish_not_waited },
	{ .name = "ccall-loop-look", .entry = &P_warm_L[17], .slice_us = 2000, .finish = finish_not_waited },
	{ .name = "bcall-again-long", .entry = &P_again_long_L[0], .slice_us = 2000, .finish = finish_not_waited },
	{ .name = "bcall-event-inside", .entry = &P_event_inside_L[0], .finish = finish_not_waited },
	{ .name = "bcall-no-park", .entry = &P_no_park_L[0], .finish = finish_not_waited },
	{ .name = "bcall-sleep-event", .entry = &P_sleep_event_L[0], .sleeping = sleeping_fill_once, .finish = finish_not_waited },
	{ .name = "bcall-wait-outside", .entry = &P_wait_outside_L[0] },
	{ .name = "bx-kill-parked", .entry = &P_kill_parked_L[0], .finish = finish_not_waited },
	{ .name = "bx-kill-before", .entry = &P_kill_before_L[0], .finish = finish_not_waited },
	{ .name = "bx-kill-self", .entry = &P_kill_self_L[0], .finish = finish_not_waited },
	{ .name = "kbd-deadlock", .entry = &P_kbd_main_L[0], .prepare = prepare_kbd, .finish = finish_kbd },
	{ .name = "kbd-wait", .entry = &P_kbd_main_L[2], .prepare = prepare_kbd, .waiting = waiting_key, .finish = finish_kbd },
	{ .name = "kbd-other-call", .entry = &P_kbd_main_L[4], .prepare = prepare_kbd, .waiting = waiting_fill, .finish = finish_kbd },
	{ .name = "kbd-ready", .entry = &P_kbd_main_L[0], .prepare = prepare_kbd_ready, .waiting = waiting_not_ready_any_more, .finish = finish_kbd },
	{ .name = "kbd-shutdown", .entry = &P_kbd_main_L[6], .prepare = prepare_kbd, .finish = finish_kbd },
	{ .name = "event-hook-other", .entry = &P_kbd_main_L[0], .prepare = prepare_other_event, .waiting = waiting_other_event, .finish = finish_waited },
	{ .name = NULL }
};
