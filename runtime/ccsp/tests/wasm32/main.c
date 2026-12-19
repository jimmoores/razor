/*
 *	main.c -- tests of the CCSP kernel for WebAssembly: the host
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
 *	usage: ktest NAME	run the test NAME
 *	       ktest list	print the names of the tests
 *
 *	This is a WASI command.  It starts the kernel with the top-level
 *	process of the test, as libkrocif starts it with the top-level
 *	process of an occam program, and then is the kernel's host: it calls
 *	ccsp_wasm_run () again and again, sleeps when the scheduler waits for
 *	a timeout and signals events when it waits for those.  The program
 *	ends inside ccsp_wasm_run (), through the exit handler.
 */

#include <time.h>

#include "harness.h"

/*{{{  variables */
int host_status_count[3];
long long host_slept_us;
int host_runs;
long long host_longest_run_us;
word *host_first_processes = NotProcess_p;

/* when the call of ccsp_wasm_run () in progress was made */
static long long run_start_us;

static const ktest_t *const groups[] = {
	chan_tests, par_tests, alt_tests, timer_tests,
	bcall_tests, mobile_tests, error_tests, sched_tests
};
#define GROUPS	((int) (sizeof (groups) / sizeof (groups[0])))

static const ktest_t *test;

/* the workspace of the top-level process: it starts near the top (a
 * workspace grows downwards) */
#define MAIN_WS_WORDS	16384
static word main_ws[MAIN_WS_WORDS];
/*}}}*/

extern int kcalls_check (void);

/*{{{  the return from the stub of an external call */
static ccsp_kdisp_t extcall_return_code (sched_t *sched, word *Wptr, word lab, word depth)
{
	return K_DISP (Wptr + 4, Wptr[0]);
}

const occam_label_t extcall_return = { extcall_return_code, 0 };
/*}}}*/

/*{{{  long long host_time_us (void)*/
long long host_time_us (void)
{
	struct timespec now;

	clock_gettime (CLOCK_MONOTONIC, &now);

	return ((long long) now.tv_sec * 1000000LL) + ((long long) now.tv_nsec / 1000LL);
}
/*}}}*/
/*{{{  long long host_wall_us (void)*/
long long host_wall_us (void)
{
	struct timespec now;

	clock_gettime (CLOCK_REALTIME, &now);

	return ((long long) now.tv_sec * 1000000LL) + ((long long) now.tv_nsec / 1000LL);
}
/*}}}*/
/*{{{  long long host_longest_run (void)*/
long long host_longest_run (void)
{
	const long long us = host_time_us () - run_start_us;

	return (us > host_longest_run_us) ? us : host_longest_run_us;
}
/*}}}*/
/*{{{  static void host_sleep_us (int us)*/
static void host_sleep_us (int us)
{
	struct timespec delay;

	delay.tv_sec = us / 1000000;
	delay.tv_nsec = (long) (us % 1000000) * 1000L;
	nanosleep (&delay, NULL);
	host_slept_us += us;
}
/*}}}*/
/*{{{  void host_kx_failed (const char *name)*/
void host_kx_failed (const char *name)
{
	printf ("host: %s has written the word below the workspace pointer of its caller\n", name);
	fflush (stdout);
	exit (97);
}
/*}}}*/
/*{{{  static void host_exit (int status, bool core)*/
/*
 *	the kernel's exit handler: every way in which a program can end
 *	comes through here
 */
static void host_exit (int status, bool core)
{
	if (test != NULL && test->finish != NULL) {
		test->finish (status);
	}
	ccsp_default_exit_handler (status, core);
}
/*}}}*/
/*{{{  static const ktest_t *find_test (const char *name)*/
static const ktest_t *find_test (const char *name)
{
	int g;

	for (g = 0; g < GROUPS; g++) {
		const ktest_t *t;

		for (t = groups[g]; t->name != NULL; t++) {
			if (name == NULL) {
				printf ("%s\n", t->name);
			} else if (strcmp (t->name, name) == 0) {
				return t;
			}
		}
	}

	return NULL;
}
/*}}}*/
/*{{{  int main (int argc, char **argv)*/
int main (int argc, char **argv)
{
	word *Wptr;

	if (argc != 2) {
		fprintf (stderr, "usage: %s NAME | list\n", argv[0]);
		return 99;
	}
	if (strcmp (argv[1], "list") == 0) {
		printf ("kernel-calls\n");
		find_test (NULL);
		return 0;
	}
	if (strcmp (argv[1], "kernel-calls") == 0) {
		return kcalls_check ();
	}
	if ((test = find_test (argv[1])) == NULL) {
		fprintf (stderr, "%s: no test called %s\n", argv[0], argv[1]);
		return 99;
	}

	/* start the kernel */
	ccsp_set_branding ("KRoC");
	if (!ccsp_init ()) {
		return 99;
	}
	ccsp_set_exit_handler (host_exit);
	ccsp_set_error_mode (test->error_mode);
	if (test->prepare != NULL) {
		test->prepare ();
	}

	/* make the top-level process (and those in host_first_processes)
	 * runnable; this returns */
	Wptr = &main_ws[MAIN_WS_WORDS - 64];
	ccsp_occam_entry (main_ws, sizeof (main_ws), (word) test->entry, Wptr, host_first_processes);

	for (;;) {
		int status;

		host_runs++;
		run_start_us = host_time_us ();
		status = ccsp_wasm_run (test->slice_us);
		host_longest_run_us = host_longest_run ();
		host_status_count[status]++;

		switch (status) {
		case CCSP_WASM_RUNNABLE:
			/* the time slice is over: a real host looks after
			 * its own business here */
			break;
		case CCSP_WASM_SLEEP:
			if (test->sleeping == NULL || !test->sleeping ()) {
				int us = ccsp_wasm_wake_delay_us ();

				if (us > 0) {
					host_sleep_us (us);
				}
			}
			break;
		case CCSP_WASM_WAIT:
			if (test->waiting == NULL || !test->waiting ()) {
				printf ("host: the scheduler waits for an event that will not come\n");
				fflush (stdout);
				return 98;
			}
			break;
		default:
			printf ("host: ccsp_wasm_run () returned %d\n", status);
			fflush (stdout);
			return 98;
		}
	}
}
/*}}}*/
