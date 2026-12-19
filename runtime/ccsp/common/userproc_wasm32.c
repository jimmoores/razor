/*
 *	CCSP user process (WebAssembly version)
 *	Copyright (C) 1995, 1996, 1997  D.C. Wood, P.H. Welch, D.J. Beckett
 *	Modification for RMOX (C) 2002 Brian Vinter / Fred Barnes
 *	Modifications Copyright (C) 2000-2006 Fred Barnes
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
 * What userproc.c provides to the kernel, for a WebAssembly module: there
 * are no signals, no interval timer, no pipe and no threads.  The
 * scheduler never blocks; it returns to its host instead, which calls it
 * again when time has passed or an event has arrived (the end of
 * kernel/sched.c), so nothing here waits for anything.
 */

/*{{{ includes */
#ifdef HAVE_CONFIG_H
	#include <config.h>
#endif

#include <stdlib.h>
#include <time.h>

#include <kernel.h>
#include <rts.h>

#include <dmem_if.h>
#include <ccsp_if.h>
#include <arch/asm_ops.h>
#include <arch/atomics.h>
/*}}}*/

/*{{{  private declarations*/
static bool clock_started = false;
static unsigned int clock_base;		/* wall-clock time when the clock was started, microseconds */
static struct timespec clock_start;	/* monotonic time at that moment */
/*}}}*/

/*{{{  static void userproc_exit (int exit_status, bool dump_core) */
/*
 *	local exit function
 */
static void userproc_exit (int exit_status, bool dump_core) __attribute__ ((noreturn));
static void userproc_exit (int exit_status, bool dump_core)
{
	if (exit_status) {
		ccsp_show_last_debug_insert ();
	}

	dmem_shutdown ();

	if (ccsp_exit_handler != NULL) {
		ccsp_exit_handler (exit_status, dump_core);
	}
	/* the program has ended, whatever the exit handler thinks */
	exit (exit_status);
}
/*}}}*/
/*{{{  void ccsp_kernel_exit (int exit_status, word iptr)*/
/*
 *	called from run-time kernel to exit
 */
void ccsp_kernel_exit (int exit_status, word iptr)
{
	userproc_exit (exit_status, false);
}
/*}}}*/
/*{{{  void ccsp_bad_exit (void)*/
/*
 *	bad exit
 */
void ccsp_bad_exit (void)
{
	if (RTS_TRACING) {
		BMESSAGE ("userproc: I've been murdered!\n");
	}
	userproc_exit (CCSP_WASM_BAD_EXIT, 1);
}
/*}}}*/
/*{{{  static void set_error_flag (int erfl)*/
static void set_error_flag (int erfl)
{
	if (erfl) {
		BMESSAGE ("error flag set\n");
		FFLUSH (stderr);
	}
}
/*}}}*/
/*{{{  void ccsp_dead (int erfl)*/
void ccsp_dead (int erfl)
{
	MESSAGE0 ("\n");
	BMESSAGE ("program deadlocked (no processes to run)\n");
	FFLUSH (stderr);
	set_error_flag (erfl);
	userproc_exit (2, 0);
}
/*}}}*/
/*{{{  void ccsp_dead_quiet (int erfl)*/
void ccsp_dead_quiet (int erfl)
{
	FFLUSH (stderr);
	set_error_flag (erfl);
	userproc_exit (2, 0);
}
/*}}}*/

/*{{{  void ccsp_wake_thread (sched_t scheduler)*/
/*
 *	there is no sleeping thread to wake: the scheduler looks at its
 *	synchronisation flags itself before it gives the processor back
 */
void ccsp_wake_thread (sched_t *scheduler, int sync_bit)
{
	att_safe_clear_bit (&sleeping_threads, scheduler->index);
	weak_write_barrier ();
	att_safe_set_bit (&(scheduler->sync), sync_bit);
}
/*}}}*/
/*{{{  static void start_clock (void)*/
static void start_clock (void)
{
	struct timespec wall;

	clock_gettime (CLOCK_REALTIME, &wall);
	clock_gettime (CLOCK_MONOTONIC, &clock_start);

	clock_base = (unsigned int) (((unsigned long long) wall.tv_sec * 1000000ULL)
			+ ((unsigned long long) wall.tv_nsec / 1000ULL));
	clock_started = true;
}
/*}}}*/
/*{{{  unsigned int ccsp_rtime (void)*/
/*
 *	the time in microseconds, as occam sees it (it wraps around every 71
 *	minutes or so): the wall-clock time at which the clock was started
 *	plus the time that has passed on the monotonic clock since then.  So
 *	it never goes backwards while a program runs, and it starts at a
 *	different value on every run, like the time of day does (programs
 *	seed their random numbers with it).
 */
unsigned int ccsp_rtime (void)
{
	struct timespec now;
	long long ns;

	if (!clock_started) {
		start_clock ();
	}

	clock_gettime (CLOCK_MONOTONIC, &now);
	ns = ((long long) (now.tv_sec - clock_start.tv_sec) * 1000000000LL)
			+ (long long) (now.tv_nsec - clock_start.tv_nsec);

	return clock_base + (unsigned int) (ns / 1000LL);
}
/*}}}*/
/*{{{  void ccsp_set_next_alarm (sched_t *sched, unsigned int usecs)*/
/*
 *	The kernel calls this when the first timeout in its timer queue
 *	changes.  There is no alarm to set: the scheduler compares the clock
 *	with the head of the timer queue from time to time while processes
 *	run, and its host takes the next wake-up time from the timer queue
 *	(ccsp_wasm_wake_delay_us ()) when nothing can run.
 */
void ccsp_set_next_alarm (sched_t *sched, unsigned int usecs)
{
	return;
}
/*}}}*/
/*{{{  void ccsp_init_signal_pipe (sched_t *sched)*/
/*
 *	Called from run-time kernel
 */
void ccsp_init_signal_pipe (sched_t *sched)
{
	/* nothing ever sleeps on a pipe */
	sched->signal_in = -1;
	sched->signal_out = -1;
}
/*}}}*/
/*{{{  unsigned int ccsp_spin_us (void)*/
unsigned int ccsp_spin_us (void)
{
	return 0;
}
/*}}}*/
/*{{{  void ccsp_new_thread (void)*/
void ccsp_new_thread (void)
{
	return;
}
/*}}}*/
/*{{{ PROC C.ccsp.new.thread () */
void _ccsp_new_thread (word *ws) {
	ccsp_new_thread ();
}
/*}}}*/
/*{{{  void ccsp_start_threads (void)*/
void ccsp_start_threads (void)
{
	return;
}
/*}}}*/
/*{{{  void ccsp_user_process_init (void)*/
bool ccsp_user_process_init (void)
{
	start_clock ();

	if (RTS_TRACING) {
		MESSAGE ("USERPROC: synchronised ok\n");
		FFLUSH (stderr);
	}

	return true;
}
/*}}}*/
