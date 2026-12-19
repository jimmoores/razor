/*
 *	KRoC scheduler startup code for occam (WebAssembly version)
 *	Copyright (C) 1995, 1996, 1997 D.C.Wood, P.H.Welch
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
 *	A WebAssembly module cannot block and is never interrupted, so an
 *	occam program does not run "inside" a call that lasts as long as the
 *	program does: the scheduler runs processes for a while and returns
 *	(ccsp_wasm_run (), see ccsp_wasm.h), and something outside it decides
 *	when to call it again.  A module can be started in two ways.
 *
 *	A host with an event loop of its own (the JavaScript host in
 *	runtime/wasmhost, under node or in a browser) calls razor_host_init ()
 *	once and then razor_run () again and again.  Each call runs the
 *	program for one time slice, and its result says when the next call
 *	is worth making: at once, when the first timeout expires
 *	(razor_wake_delay_us ()), or only after the host has signalled an
 *	event (razor_event ()).  In between the host does its own work.
 *
 *	A WebAssembly System Interface run-time that knows nothing of this
 *	calls _start, which arrives at main () below: the same loop written
 *	in C, which waits for the time and for standard input with
 *	poll_oneoff ().
 *
 *	Either way the program ends inside one of these calls, in exit ().
 *
 *	This file is not part of libkrocif.a.  It is installed as rtsmain.o,
 *	and the driver links it into every program by name: the linker keeps
 *	exported functions only from the objects that it is given, and
 *	nothing in a program refers to these.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <wasi/api.h>
#include <rts.h>
#include <kroc_io.h>

/*{{{  common variables */
char *short_cmdline	= NULL;
char *long_cmdline	= NULL;

int kroc_argc		= 0;
char **kroc_argv	= NULL;
/*}}}*/
/*{{{  private declarations */
/* the C library's constructors: _start calls them, a host that does not call _start has us do it */
extern void __wasm_call_ctors (void);

/* how the module was started */
#define HOST_NONE	0	/* not yet */
#define HOST_DRIVEN	1	/* razor_host_init (): the host calls razor_run () */
#define HOST_COMMAND	2	/* main (): the loop is here */

static int host_mode = HOST_NONE;

/* the time slice of the scheduler when the loop is here, in microseconds */
#define COMMAND_SLICE_US	20000

/* what host_wait () asks poll_oneoff () about */
#define WAIT_FOR_STDIN		1
#define WAIT_FOR_CLOCK		2
/*}}}*/

/*{{{  static void savecmdline (int argc, char **argv)*/
/*
 *	keeps the command line in one string: long_cmdline is all of it,
 *	short_cmdline what follows the name of the program
 */
static void savecmdline (int argc, char **argv)
{
	static char no_cmdline[1] = "";
	char *cmdline;
	size_t size = 1;
	int i;

	for (i = 0; i < argc; i++) {
		size += strlen (argv[i]) + 1;
	}
	cmdline = (char *) malloc (size);
	if (cmdline == NULL) {
		long_cmdline = &no_cmdline[0];
		short_cmdline = &no_cmdline[0];
		return;
	}

	i = 0;
	cmdline[0] = '\0';
	long_cmdline = &cmdline[0];
	short_cmdline = &cmdline[0];
	while (i < argc) {
		strcat (cmdline, argv[i]);
		i++;
		if (i < argc) {
			strcat (cmdline, " ");  /* separate arguments except the last one */
		}
		if (i == 1) {
			short_cmdline = &cmdline[strlen(cmdline)];
		}
	}
}
/*}}}*/
/*{{{  static void boot (int argc, char **argv)*/
/*
 *	initialises the run-time system and makes the occam program ready to
 *	run; does not run it
 */
static void boot (int argc, char **argv)
{
	kroc_argc = argc;

	kroc_argv = argv;

	savecmdline (argc, argv);

	ccsp_set_branding ("KRoC");

	/* (the exit handler that this installs is the right one here: the
	 * terminal belongs to the host, there are no modes to put back) */
	if (!ccsp_init()) {
		exit (1);
	}

	if (occam_uses_keyboard ()) {
		ccsp_set_external_event_hook (true, process_blocked_on_kbd, kbd_ready);
	}

	init_kbdio (0);
	user_process (0);
}
/*}}}*/
/*{{{  static bool host_arguments (int *argc, char ***argv)*/
/*
 *	fetches the arguments of the program from the host (the C library
 *	does that only on the way from _start to main ())
 */
static bool host_arguments (int *argc, char ***argv)
{
	__wasi_size_t count = 0, size = 0;
	uint8_t **vector;
	uint8_t *strings;

	if (__wasi_args_sizes_get (&count, &size) != 0) {
		return false;
	}

	vector = (uint8_t **) calloc (count + 1, sizeof (uint8_t *));
	strings = (uint8_t *) malloc (size + 1);
	if (vector == NULL || strings == NULL) {
		return false;
	}
	if (count > 0 && __wasi_args_get (vector, strings) != 0) {
		return false;
	}
	vector[count] = NULL;

	*argc = (int) count;
	*argv = (char **) vector;

	return true;
}
/*}}}*/
/*{{{  static void host_directory (void)*/
/*
 *	A host that shows the program the whole file system starts it at the
 *	root, and says in PWD where its user is: go there, so that the
 *	relative file names of the program mean what its user expects.  (A
 *	host that shows it only some directories has no such place: the
 *	change fails, and nothing is lost.)
 */
static void host_directory (void)
{
	const char *pwd = getenv ("PWD");

	if (pwd != NULL && pwd[0] == '/') {
		(void) chdir (pwd);
	}
}
/*}}}*/
/*{{{  static void host_wait (int delay_us, bool for_stdin)*/
/*
 *	gives the processor up until DELAY_US microseconds have passed (less
 *	than zero: no limit) or, when FOR_STDIN, until something can be read
 *	from standard input, which is then signalled to the kernel.
 *
 *	Standard input is asked about only while a keyboard read is parked
 *	on it: poll_oneoff () reports input for as long as it is there, and
 *	a loop that always asked would spin whenever there is input that
 *	nobody reads.
 */
static void host_wait (int delay_us, bool for_stdin)
{
	__wasi_subscription_t subs[2];
	__wasi_event_t events[2];
	__wasi_size_t nsubs = 0, nevents = 0, i;

	memset (subs, 0, sizeof (subs));
	if (for_stdin) {
		subs[nsubs].userdata = WAIT_FOR_STDIN;
		subs[nsubs].u.tag = __WASI_EVENTTYPE_FD_READ;
		subs[nsubs].u.u.fd_read.file_descriptor = 0;
		nsubs++;
	}
	if (delay_us >= 0) {
		subs[nsubs].userdata = WAIT_FOR_CLOCK;
		subs[nsubs].u.tag = __WASI_EVENTTYPE_CLOCK;
		subs[nsubs].u.u.clock.id = __WASI_CLOCKID_MONOTONIC;
		subs[nsubs].u.u.clock.timeout = ((__wasi_timestamp_t) delay_us) * 1000;
		nsubs++;
	}
	if (nsubs == 0) {
		return;
	}

	if (__wasi_poll_oneoff (subs, events, nsubs, &nevents) != 0) {
		/* a system that cannot wait for standard input: the read
		 * will have to wait for it */
		if (for_stdin) {
			ccsp_wasm_event (CCSP_WASM_EV_STDIN);
		}
		return;
	}

	for (i = 0; i < nevents; i++) {
		if (events[i].userdata == WAIT_FOR_STDIN) {
			/* a byte, the end, or an error: the read finds out,
			 * and need not ask again */
			kbd_input_report (true);
			ccsp_wasm_event (CCSP_WASM_EV_STDIN);
		}
	}
}
/*}}}*/

/*{{{  int razor_abi (void)*/
/*
 *	the version of the interface between the module and its host: a
 *	host asks first, and refuses a module that it does not know
 */
__attribute__ ((export_name ("razor_abi"))) int razor_abi (void)
{
	return CCSP_WASM_ABI;
}
/*}}}*/
/*{{{  int razor_host_init (void)*/
/*
 *	called once by a host that drives the program with razor_run ():
 *	initialises the C library and the run-time system and makes the
 *	occam program ready to run.  Returns 0; non-zero if the module was
 *	started before (1) or its arguments cannot be had (2).
 */
__attribute__ ((export_name ("razor_host_init"))) int razor_host_init (void)
{
	char **argv;
	int argc;

	if (host_mode != HOST_NONE) {
		return 1;
	}
	host_mode = HOST_DRIVEN;

	__wasm_call_ctors ();

	if (!host_arguments (&argc, &argv)) {
		return 2;
	}
	host_directory ();

	boot (argc, argv);

	return 0;
}
/*}}}*/
/*{{{  int razor_run (int slice_us)*/
/*
 *	runs occam processes for about SLICE_US microseconds; returns
 *	CCSP_WASM_RUNNABLE (call again soon), CCSP_WASM_SLEEP (call again
 *	after razor_wake_delay_us () microseconds, or when an event has been
 *	signalled) or CCSP_WASM_WAIT (call again when an event has been
 *	signalled).  Does not return when the program ends.
 */
__attribute__ ((export_name ("razor_run"))) int razor_run (int slice_us)
{
	return ccsp_wasm_run (slice_us);
}
/*}}}*/
/*{{{  int razor_wake_delay_us (void)*/
/*
 *	the time in microseconds until the first timeout of the program
 *	expires (never negative)
 */
__attribute__ ((export_name ("razor_wake_delay_us"))) int razor_wake_delay_us (void)
{
	return ccsp_wasm_wake_delay_us ();
}
/*}}}*/
/*{{{  void razor_event (int events)*/
/*
 *	the host signals events (CCSP_WASM_EV_...).  They are only recorded
 *	here, so this may be called at any time, also while razor_run ()
 *	executes.
 */
__attribute__ ((export_name ("razor_event"))) void razor_event (int events)
{
	ccsp_wasm_event ((unsigned int) events);
}
/*}}}*/
/*{{{  int razor_waiting (void)*/
/*
 *	the events that something in the program is waiting for
 */
__attribute__ ((export_name ("razor_waiting"))) int razor_waiting (void)
{
	return (int) ccsp_wasm_waiting ();
}
/*}}}*/

/*{{{  int main (int argc, char **argv)*/
/*
 *	start here when the module is run as a command
 */
int main (int argc, char **argv)
{
	if (host_mode != HOST_NONE) {
		fprintf (stderr, "KRoC: fatal: the program has been started already\n");
		return 1;
	}
	host_mode = HOST_COMMAND;

	boot (argc, argv);

	for (;;) {
		int status = ccsp_wasm_run (COMMAND_SLICE_US);
		bool for_stdin = (ccsp_wasm_waiting () & CCSP_WASM_EV_STDIN) != 0;

		/* what the host said about standard input before this run
		 * was for this run only */
		kbd_input_report (false);

		switch (status) {
		case CCSP_WASM_RUNNABLE:
			/* processes are still running: only look */
			if (for_stdin) {
				host_wait (0, true);
			}
			break;
		case CCSP_WASM_SLEEP:
			host_wait (ccsp_wasm_wake_delay_us (), for_stdin);
			break;
		case CCSP_WASM_WAIT:
			if (!for_stdin) {
				/* (a program that waits for nothing at all has
				 * deadlocked, and the kernel has said so) */
				fprintf (stderr, "KRoC: fatal: the program waits for an event that only the Razor host can signal\n");
				user_bad_exit ();
			}
			host_wait (-1, true);
			break;
		}
	}

	return 0;
}
/*}}}*/
