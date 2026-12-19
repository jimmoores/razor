/*
 *	sched.c -- tests of the CCSP kernel for WebAssembly: the scheduler,
 *	the host's time slice, and the ways in which a program ends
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

#include <limits.h>

#include "harness.h"

/*{{{  tick: the timeslice check in a loop */
/*
 *	BOOL other:
 *	SEQ
 *	  other := FALSE
 *	  PAR
 *	    INT t0, t, i, sum:
 *	    SEQ
 *	      tim ? t0
 *	      t, i, sum := t0, 0, 0
 *	      WHILE (t MINUS t0) < 20000
 *	        SEQ
 *	          sum := sum + i
 *	          i := i + 1
 *	          tim ? t
 *	      ...
 *	    other := TRUE
 *
 *	The loop runs for ten of the host's time slices.  The check at its
 *	end gives the processor back to the host whenever one is over, and
 *	the next ccsp_wasm_run () continues the loop: the process is not
 *	rescheduled, so the other one does not get to run before the loop
 *	has ended.
 */
DECLARE_PROC (P_tick);
static OCCAM_PROC (P_tick)
{
	PROC_BEGIN (P_tick);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: other; 4: t0; 5: t; 6: i; 7: sum */
	Wptr -= 8;
	Wptr[3] = 0;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-64], 4);
L1:
	LDTIMER (Wptr[4]);
	Wptr[5] = Wptr[4];
	Wptr[6] = 0;
	Wptr[7] = 0;
L2:
	if ((int) (Wptr[5] - Wptr[4]) >= 20000) {
		goto done;
	}
	Wptr[7] += Wptr[6];
	Wptr[6]++;
	LDTIMER (Wptr[5]);
	TICK (3);
L3:
	goto L2;
done:
	printf ("loop: has run for 20000 microseconds\n");
	printf ("loop: nothing was lost or done twice when it was interrupted: %s\n",
			(Wptr[7] == (word) (((unsigned long long) Wptr[6] * (Wptr[6] - 1)) / 2)) ? "yes" : "NO");
	printf ("loop: the host has had the processor back meanwhile: %s\n",
			(host_status_count[CCSP_WASM_RUNNABLE] >= 1) ? "yes" : "NO");
	printf ("loop: the other process has not run meanwhile: %s\n", (Wptr[3] == 0) ? "yes" : "NO");
	PAR_END (&Wptr[0]);
L4:
	Wptr[64 + 3] = 1;
	PAR_END (&Wptr[64]);
L5:
	printf ("main: both have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}

static void finish_tick (int status)
{
	printf ("host: has not slept or waited: %s\n",
			(host_status_count[CCSP_WASM_SLEEP] + host_status_count[CCSP_WASM_WAIT] == 0) ? "yes" : "NO");
}
/*}}}*/
/*{{{  tick-slow-start: the first passes of a loop are slow */
/*
 *	[1000000]INT a, b:
 *	INT t0, t, n:
 *	SEQ
 *	  tim ? t0
 *	  t, n := t0, 0
 *	  WHILE (t MINUS t0) < 400000
 *	    SEQ
 *	      a := b			-- takes 2000 microseconds
 *	      n := n + 1
 *	      tim ? t
 *
 *	Code that takes long between two ticks, such as a large assignment,
 *	counts as one tick, so when the program starts with such a loop, the
 *	count that the kernel starts with decides how many passes run before
 *	the clock is first looked at.  That count is 1: the first call of
 *	ccsp_wasm_run () ends after a pass or two, at a time slice of 2000
 *	microseconds, and no call takes SLOW_BOUND_US or more.  (The
 *	assignment here is a function that computes, called as compiled code
 *	runs, not as a C. function: the kernel reads the clock after the first
 *	call of one of those.)
 */
#define SLOW_CODE_US	2000
#define SLOW_LOOP_US	400000
#define SLOW_BOUND_US	100000

/* the passes made in the first call of ccsp_wasm_run () */
static int slow_first_passes;

/* the large assignment */
static void slow_code (void)
{
	const long long t = host_time_us ();

	while ((host_time_us () - t) < SLOW_CODE_US) {
		;
	}
}

DECLARE_PROC (P_tick_slow_start);
static OCCAM_PROC (P_tick_slow_start)
{
	PROC_BEGIN (P_tick_slow_start);

	switch (lab) { GO (0); GO (1); GO (2); NO_SUCH_LABEL; }
L0:
	/* word 0: t0; 1: t; 2: n */
	Wptr -= 4;
	LDTIMER (Wptr[0]);
	Wptr[1] = Wptr[0];
	Wptr[2] = 0;
L1:
	if ((int) (Wptr[1] - Wptr[0]) >= SLOW_LOOP_US) {
		goto done;
	}
	slow_code ();
	Wptr[2]++;
	if (host_runs == 1) {
		slow_first_passes++;
	}
	LDTIMER (Wptr[1]);
	TICK (2);
L2:
	goto L1;
done:
	printf ("main: the loop has run for %d microseconds\n", SLOW_LOOP_US);
	printf ("main: the first call of ccsp_wasm_run () has ended after a pass or two: %s\n",
			(slow_first_passes >= 1 && slow_first_passes <= 2) ? "yes" : "NO");
	printf ("main: no call of ccsp_wasm_run () has taken %d microseconds or more: %s\n",
			SLOW_BOUND_US, (host_longest_run () < SLOW_BOUND_US) ? "yes" : "NO");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  priority: a process changes its priority */
/*
 *	PAR
 *	  SEQ					-- A
 *	    SETPRI (priority + 5)		-- lower: B runs first
 *	    ...
 *	    SETPRI (priority)
 *	    ...
 *	  SEQ					-- B
 *	    ...
 *	    RESCHEDULE ()
 *	    ...
 */
DECLARE_PROC (P_priority);
static OCCAM_PROC (P_priority)
{
	PROC_BEGIN (P_priority);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: the priority at the start */
	Wptr -= 4;
	KX0 (kernel_X_getpri);
	Wptr[3] = KOUT (0);
	printf ("main: priority %d\n", (int) Wptr[3]);
	PAR_BEGIN (2, 7);
	PAR_START (1, &Wptr[-64], 5);
L1:
	KY (2, kernel_Y_setpri, Wptr[3] + 5);
L2:
	KX0 (kernel_X_getpri);
	printf ("A: priority %d\n", (int) KOUT (0));
	KY (3, kernel_Y_setpri, Wptr[3] + 5);
L3:
	printf ("A: has set the same priority again\n");
	KY (4, kernel_Y_setpri, Wptr[3]);
L4:
	KX0 (kernel_X_getpri);
	printf ("A: priority %d\n", (int) KOUT (0));
	PAR_END (&Wptr[0]);
L5:
	printf ("B: runs first, because A has lowered its priority\n");
	KY0 (6, kernel_Y_pause);
L6:
	printf ("B: and still\n");
	PAR_END (&Wptr[64]);
L7:
	KX0 (kernel_X_getpri);
	printf ("main: both have ended; priority %d\n", (int) KOUT (0));
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  affinity: a process changes its processor affinity */
/*
 *	There is one processor.  An affinity that includes it puts the
 *	process on that processor's queue for its affinity; one that does
 *	not is no affinity.
 */
DECLARE_PROC (P_affinity);
static OCCAM_PROC (P_affinity)
{
	PROC_BEGIN (P_affinity);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); NO_SUCH_LABEL; }
L0:
	KX0 (kernel_X_getaff);
	printf ("main: affinity %d\n", (int) KOUT (0));
	KY (1, kernel_Y_setaff, 0);
L1:
	KX0 (kernel_X_getaff);
	printf ("main: affinity %d\n", (int) KOUT (0));
	KY (2, kernel_Y_setaff, 1);
L2:
	KX0 (kernel_X_getaff);
	printf ("main: affinity %d\n", (int) KOUT (0));
	KY (3, kernel_Y_setaff, 2);
L3:
	KX0 (kernel_X_getaff);
	printf ("main: affinity %d\n", (int) KOUT (0));
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  priority-channel: communication between processes of different priority */
/*
 *	CHAN INT c, d, e:
 *	PAR
 *	  SEQ					-- H
 *	    c ? x
 *	    d ! 8
 *	    tim ? AFTER t PLUS 2000
 *	    e ! 9
 *	  SEQ					-- L
 *	    SETPRI (priority + 5)
 *	    c ! 7
 *	    d ? y
 *	    e ? z
 *
 *	When a communication makes the process with the higher priority
 *	ready, that one continues first.
 */
DECLARE_PROC (P_priority_channel);
static OCCAM_PROC (P_priority_channel)
{
	PROC_BEGIN (P_priority_channel);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10); GO (11);
		NO_SUCH_LABEL;
	}
L0:
	/* words 0..2: the PAR; 3: c; 4: d; 5: e; 6: the priority at the start; 7: a value */
	Wptr -= 8;
	Wptr[3] = NotProcess_p;
	Wptr[4] = NotProcess_p;
	Wptr[5] = NotProcess_p;
	KX0 (kernel_X_getpri);
	Wptr[6] = KOUT (0);
	PAR_BEGIN (2, 11);
	PAR_START (1, &Wptr[-64], 6);
L1:
	KY (2, kernel_Y_setpri, Wptr[6] + 5);
L2:
	printf ("L: has lowered its priority\n");
	Wptr[7] = 7;
	KY (3, kernel_Y_out32, (word) &Wptr[3], (word) &Wptr[7]);
L3:
	printf ("L: after c ! 7\n");
	KY (4, kernel_Y_in32, (word) &Wptr[4], (word) &Wptr[7]);
L4:
	printf ("L: d ? %d\n", (int) Wptr[7]);
	KY (5, kernel_Y_in32, (word) &Wptr[5], (word) &Wptr[7]);
L5:
	printf ("L: e ? %d\n", (int) Wptr[7]);
	PAR_END (&Wptr[0]);
L6:
	/* H: word 0 is a value */
	KY (7, kernel_Y_in32, (word) &Wptr[64 + 3], (word) &Wptr[0]);
L7:
	printf ("H: c ? %d\n", (int) Wptr[0]);
	Wptr[0] = 8;
	KY (8, kernel_Y_out32, (word) &Wptr[64 + 4], (word) &Wptr[0]);
L8:
	printf ("H: after d ! 8\n");
	LDTIMER (Wptr[0]);
	KY (9, kernel_Y_tin, Wptr[0] + 2000);
L9:
	Wptr[0] = 9;
	KY (10, kernel_Y_out32, (word) &Wptr[64 + 5], (word) &Wptr[0]);
L10:
	printf ("H: after e ! 9\n");
	PAR_END (&Wptr[64]);
L11:
	KX0 (kernel_X_getpri);
	printf ("main: both have ended; priority %d is %s\n", (int) KOUT (0), (KOUT (0) == Wptr[6]) ? "the one at the start" : "NOT THE ONE AT THE START");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  stop-run: processes that take themselves off the processor */
/*
 *	B stops three times: with STOPP, which saves where it continues, and
 *	by entering the scheduler directly after saving that itself, the way
 *	inline code does.  A puts it back on the run queue each time (RUNP).
 */
DECLARE_PROC (P_stop_run);
static OCCAM_PROC (P_stop_run)
{
	PROC_BEGIN (P_stop_run);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); NO_SUCH_LABEL; }
L0:
	Wptr -= 4;
	PAR_BEGIN (2, 9);
	PAR_START (1, &Wptr[-64], 5);
L1:
	KY0 (2, kernel_Y_pause);
L2:
	printf ("A: runs B\n");
	KX (kernel_X_runp, (word) &Wptr[-64]);
	KY0 (3, kernel_Y_pause);
L3:
	printf ("A: runs B\n");
	KX (kernel_X_runp, (word) &Wptr[-64]);
	KY0 (4, kernel_Y_pause);
L4:
	printf ("A: runs B\n");
	KX (kernel_X_runp, (word) &Wptr[-64]);
	PAR_END (&Wptr[0]);
L5:
	printf ("B: stops (STOPP)\n");
	KY0 (6, kernel_Y_stopp);
L6:
	printf ("B: stops (FASTSCHEDULER)\n");
	Wptr[Iptr] = LA (7);
	KY0 (7, kernel_Y_fastscheduler);
L7:
	printf ("B: stops (OCCSCHEDULER)\n");
	Wptr[Iptr] = LA (8);
	KY0 (8, kernel_Y_occscheduler);
L8:
	printf ("B: ends\n");
	PAR_END (&Wptr[64]);
L9:
	printf ("main: both have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  shutdown-drain: what the other processes still do when the program ends */
/*
 *	Two processes are there before the top-level process, the way the
 *	processes behind the screen, error and keyboard channels of an occam
 *	program are:
 *
 *	PROC service (CHAN BYTE in?)
 *	  WHILE TRUE
 *	    BYTE ch:
 *	    SEQ
 *	      in ? ch
 *	      ...  print ch
 *	:
 *	PROC late (CHAN BYTE never?)
 *	  SEQ
 *	    tim ? AFTER now PLUS 10000
 *	    ...
 *	    never ? ch
 *	:
 *
 *	The top-level process ends while `service' has yet to print the last
 *	byte and `late' is still in its delay.  `service' goes on until it
 *	cannot; then no process is ready to run, and the program ends without
 *	waiting for the delay of `late' (on the other architectures the
 *	program ends at once, and neither goes on).
 */
static word service_ws[2][64];
static word service_channel = NotProcess_p;
static word never_channel = NotProcess_p;

DECLARE_PROC (P_service);
static OCCAM_PROC (P_service)
{
	PROC_BEGIN (P_service);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: ch; word 1: in */
	KY (1, kernel_Y_in8, Wptr[1], (word) &Wptr[0]);
L1:
	printf ("service: %c\n", (int) *((byte *) &Wptr[0]));
	goto L0;
}

DECLARE_PROC (P_late);
static OCCAM_PROC (P_late)
{
	PROC_BEGIN (P_late);

	switch (lab) { GO (0); GO (1); GO (2); NO_SUCH_LABEL; }
L0:
	/* word 0: a time, then ch; word 1: never */
	LDTIMER (Wptr[0]);
	KY (1, kernel_Y_tin, Wptr[0] + 10000);
L1:
	printf ("late: its delay is over\n");
	KY (2, kernel_Y_in8, Wptr[1], (word) &Wptr[0]);
L2:
	__builtin_trap ();
}

static void prepare_services (void)
{
	word *service = &service_ws[0][32];
	word *late = &service_ws[1][32];

	service[Iptr] = LA_OF (P_service, 0);
	service[1] = (word) &service_channel;
	service[Link] = (word) late;

	late[Iptr] = LA_OF (P_late, 0);
	late[1] = (word) &never_channel;
	late[Link] = NotProcess_p;

	host_first_processes = service;
}

/*
 *	SEQ
 *	  scr ! 'a'
 *	  scr ! 'b'
 */
DECLARE_PROC (P_shutdown_drain);
static OCCAM_PROC (P_shutdown_drain)
{
	PROC_BEGIN (P_shutdown_drain);

	switch (lab) { GO (0); GO (1); GO (2); NO_SUCH_LABEL; }
L0:
	/* word 0: for OUTBYTE */
	Wptr -= 1;
	KY (1, kernel_Y_outbyte, (word) 'a', (word) &service_channel);
L1:
	KY (2, kernel_Y_outbyte, (word) 'b', (word) &service_channel);
L2:
	printf ("main: ends; the last byte has been taken but not printed\n");
	Wptr += 1;
	KEND0 (kernel_Y_shutdown);
}

static void finish_drain (int status)
{
	printf ("host: has not slept: %s\n", (host_status_count[CCSP_WASM_SLEEP] == 0 && host_slept_us == 0) ? "yes" : "NO");
}
/*}}}*/
/*{{{  deadlock*: nothing can run, and nothing will */
/*
 *	CHAN INT c:
 *	INT x:
 *	c ? x
 */
DECLARE_PROC (P_deadlock);
static OCCAM_PROC (P_deadlock)
{
	PROC_BEGIN (P_deadlock);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: x; word 1: c */
	Wptr -= 2;
	Wptr[1] = NotProcess_p;
	printf ("main: c ? x, and nobody sends\n");
	KY (1, kernel_Y_in32, (word) &Wptr[1], (word) &Wptr[0]);
L1:
	__builtin_trap ();
}

/*
 *	CHAN INT c, d:
 *	PAR
 *	  SEQ
 *	    c ? x
 *	    d ! x
 *	  SEQ
 *	    d ? y
 *	    c ! y
 */
DECLARE_PROC (P_deadlock_par);
static OCCAM_PROC (P_deadlock_par)
{
	PROC_BEGIN (P_deadlock_par);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: c; 4: d; 5: x */
	Wptr -= 8;
	Wptr[3] = NotProcess_p;
	Wptr[4] = NotProcess_p;
	PAR_BEGIN (2, 4);
	PAR_START (1, &Wptr[-64], 3);
L1:
	printf ("A: c ? x\n");
	KY (2, kernel_Y_in32, (word) &Wptr[3], (word) &Wptr[5]);
L2:
	__builtin_trap ();
L3:
	printf ("B: d ? y\n");
	KY (4, kernel_Y_in32, (word) &Wptr[64 + 4], (word) &Wptr[0]);
L4:
	__builtin_trap ();
}
/*}}}*/
/*{{{  host-*: what the host is told, and misuse of its interface */
/*
 *	SEQ
 *	  ...  no timeout is pending
 *	  PAR
 *	    tim ? AFTER t PLUS 50000
 *	    ...  one is
 */
DECLARE_PROC (P_host_values);
static OCCAM_PROC (P_host_values)
{
	PROC_BEGIN (P_host_values);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: t */
	Wptr -= 4;
	printf ("main: no timeout is pending: the delay until the first is INT_MAX: %s\n",
			(ccsp_wasm_wake_delay_us () == INT_MAX) ? "yes" : "NO");
	printf ("main: no call is parked: the scheduler waits for no event: %s\n",
			(ccsp_wasm_waiting () == 0) ? "yes" : "NO");
	LDTIMER (Wptr[3]);
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-64], 3);
L1:
	KY0 (2, kernel_Y_pause);
L2:
	{
		int us = ccsp_wasm_wake_delay_us ();

		printf ("main: a timeout 50000 microseconds ahead is pending: the delay is that or less: %s\n",
				(us > 0 && us <= 50001) ? "yes" : "NO");
	}
	PAR_END (&Wptr[0]);
L3:
	KY (4, kernel_Y_tin, Wptr[64 + 3] + 50000);
L4:
	printf ("other: the timeout has come: the delay until the first is INT_MAX again: %s\n",
			(ccsp_wasm_wake_delay_us () == INT_MAX) ? "yes" : "NO");
	PAR_END (&Wptr[64]);
L5:
	printf ("main: both have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}

static void prepare_host_values (void)
{
	printf ("host: before the kernel is started: the delay until the first timeout is INT_MAX: %s\n",
			(ccsp_wasm_wake_delay_us () == INT_MAX) ? "yes" : "NO");
	printf ("host: before the kernel is started: the scheduler waits for no event: %s\n",
			(ccsp_wasm_waiting () == 0) ? "yes" : "NO");
}

/* the scheduler is entered from inside a process */
DECLARE_PROC (P_run_nested);
static OCCAM_PROC (P_run_nested)
{
	PROC_BEGIN (P_run_nested);

	switch (lab) { GO (0); NO_SUCH_LABEL; }
L0:
	printf ("main: calls ccsp_wasm_run ()\n");
	ccsp_wasm_run (0);
	printf ("main: IT HAS RETURNED\n");
	KEND0 (kernel_Y_shutdown);
}

/* the scheduler is entered before the kernel has been started */
static void prepare_run_too_early (void)
{
	printf ("host: calls ccsp_wasm_run () before the kernel is started\n");
	ccsp_wasm_run (0);
	printf ("host: IT HAS RETURNED\n");
}
/*}}}*/

const ktest_t sched_tests[] = {
	{ .name = "tick", .entry = &P_tick_L[0], .slice_us = 2000, .finish = finish_tick },
	{ .name = "tick-slow-start", .entry = &P_tick_slow_start_L[0], .slice_us = 2000, .finish = finish_tick },
	{ .name = "priority", .entry = &P_priority_L[0] },
	{ .name = "affinity", .entry = &P_affinity_L[0] },
	{ .name = "priority-channel", .entry = &P_priority_channel_L[0] },
	{ .name = "stop-run", .entry = &P_stop_run_L[0] },
	{ .name = "shutdown-drain", .entry = &P_shutdown_drain_L[0], .prepare = prepare_services, .finish = finish_drain },
	{ .name = "deadlock", .entry = &P_deadlock_L[0] },
	{ .name = "deadlock-par", .entry = &P_deadlock_par_L[0] },
	{ .name = "host-values", .entry = &P_host_values_L[0], .prepare = prepare_host_values },
	{ .name = "host-run-nested", .entry = &P_run_nested_L[0] },
	{ .name = "host-run-too-early", .entry = &P_run_nested_L[0], .prepare = prepare_run_too_early },
	{ .name = NULL }
};
