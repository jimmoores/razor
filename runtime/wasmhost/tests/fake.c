/*
 *	fake.c -- a stand-in for a Razor program, to test the JavaScript host
 *	Copyright (C) 2026 The Razor developers
 *
 *	It exports what a Razor WebAssembly module exports to its host
 *	(razor_abi, razor_host_init, razor_run, razor_wake_delay_us,
 *	razor_event, razor_waiting) but contains no occam and no kernel:
 *	a small "scheduler" executes the steps named by the program's
 *	arguments, one after the other, and returns to the host like the
 *	real one does (slice used up, sleeping until a time, waiting for
 *	an event).  See step () for the steps.
 *
 *	Compiled plainly (WASI imports only); with -DFAKE_RAZOR_IMPORTS for
 *	the steps that call functions of the "razor" import module
 *	(tests/razor-plugin-test.js provides them, except
 *	razor.test_missing, which nothing provides); with -DFAKE_ABI=N to
 *	claim another version of the host interface; with
 *	-DFAKE_FOREIGN_IMPORT to import a function that no Razor host has;
 *	and with -DFAKE_BULK_MIB=N to make the module file N MiB larger
 *	(browsers compile a large module only asynchronously).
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <wasi/api.h>

#ifndef FAKE_ABI
#define FAKE_ABI	1
#endif

/* results of razor_run, and one more for the steps */
#define RUNNABLE	0
#define SLEEP		1
#define WAIT		2
#define DONE		3

#define EV_STDIN	0x1

extern void __wasm_call_ctors (void);

/*{{{  imports from the host*/
#ifdef FAKE_RAZOR_IMPORTS
#define RAZOR_IMPORT(NAME) __attribute__((import_module ("razor"), import_name (NAME)))

RAZOR_IMPORT ("host_caps") extern int host_caps (void);
RAZOR_IMPORT ("test_add") extern int test_add (int a, int b);
RAZOR_IMPORT ("test_upper") extern int test_upper (const char *in, int in_len, char *out, int out_size);
RAZOR_IMPORT ("test_sum") extern int test_sum (const int *words, int count);
RAZOR_IMPORT ("test_half") extern double test_half (double x);
RAZOR_IMPORT ("test_post") extern void test_post (int events);
RAZOR_IMPORT ("test_post_later") extern void test_post_later (int events, int ms);
RAZOR_IMPORT ("test_swallow") extern void test_swallow (int events);
RAZOR_IMPORT ("test_throw") extern void test_throw (void);
RAZOR_IMPORT ("test_throw_later") extern void test_throw_later (int ms);
RAZOR_IMPORT ("test_stream") extern void test_stream (void);
RAZOR_IMPORT ("test_element") extern int test_element (const char *text, int text_len);
RAZOR_IMPORT ("test_click") extern void test_click (int element);
RAZOR_IMPORT ("test_clicks") extern int test_clicks (void);
RAZOR_IMPORT ("test_missing") extern void test_missing (void);
#endif
#ifdef FAKE_FOREIGN_IMPORT
__attribute__((import_module ("env"), import_name ("foreign"))) extern void foreign (void);
#endif
/*}}}*/
/*{{{  state*/
static int booted, constructed;
static char **steps;
static int nsteps, pc;
static int step_started;		/* the current step has run before */
static long long step_deadline;		/* for a sleeping step: when it ends (microseconds) */
static long long stamp_time;
static unsigned int pending_events;	/* signalled by the host and not yet looked at */
static unsigned int waiting_mask;	/* what the current step waits for */
static int in_run, reentered;
static int last_slice;			/* what the host gave the current run */
static int events_total, events_nested;
static int exit_in_event = -1, exit_in_waiting = -1, exit_in_delay = -1;
static char *grown;
#ifdef FAKE_BULK_MIB
/* ballast: initialised data is stored in the module file byte for byte */
static volatile unsigned char bulk[FAKE_BULK_MIB << 20] = { [0] = 1, [(FAKE_BULK_MIB << 20) - 1] = 2 };
#endif
/*}}}*/

/*{{{  static long long now_us (void)*/
static long long now_us (void)
{
	struct timespec ts;

	clock_gettime (CLOCK_MONOTONIC, &ts);
	return (long long) ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}
/*}}}*/
/*{{{  static void my_constructor (void)*/
__attribute__((constructor)) static void my_constructor (void)
{
	constructed++;
}
/*}}}*/
/*{{{  static int read_key (int *key)*/
/*
 *	the keyboard read of the real run time: ask with a zero timeout
 *	first, read one byte only when the answer is "readable".
 *	1 = *key is a key, 0 = end of input, -1 = nothing there yet
 */
static int read_key (int *key)
{
	struct pollfd p = { 0, POLLIN, 0 };
	unsigned char c;
	int n;

	if (poll (&p, 1, 0) == 0) {
		return -1;
	}
	n = (int) read (0, &c, 1);
	if (n == 1) {
		*key = c;
		return 1;
	}
	return 0;
}
/*}}}*/
/*{{{  static int recurse (int n)*/
static volatile int endless = 1;

static int recurse (int n)
{
	volatile char pad[512];

	pad[0] = (char) n;
	if (!endless) {
		return 0;
	}
	return recurse (n + 1) + pad[0];
}
/*}}}*/
/*{{{  static int step (const char *s)*/
/*
 *	executes (some more of) one step; DONE when it is over
 */
static int step (const char *s)
{
	const char *arg = strchr (s, ':');
	char name[32];
	size_t len = arg ? (size_t) (arg - s) : strlen (s);
	int first = !step_started;

	if (len >= sizeof name) {
		len = sizeof name - 1;
	}
	memcpy (name, s, len);
	name[len] = '\0';
	arg = arg ? arg + 1 : "";
	step_started = 1;

	/*{{{  output*/
	if (!strcmp (name, "out")) {
		/* a line through stdio, not flushed */
		printf ("%s\n", arg);
	} else if (!strcmp (name, "say")) {
		printf ("%s\n", arg);
		fflush (stdout);
	} else if (!strcmp (name, "raw")) {
		/* text as it is; "\e" is ESC, "\n" LF, "\r" CR, "\\" a backslash, "\xHH" any byte */
		for (; *arg; arg++) {
			if (*arg == '\\' && arg[1] == 'e') {
				putchar (27);
				arg++;
			} else if (*arg == '\\' && arg[1] == 'n') {
				putchar ('\n');
				arg++;
			} else if (*arg == '\\' && arg[1] == 'r') {
				putchar ('\r');
				arg++;
			} else if (*arg == '\\' && arg[1] == 'x' && arg[2] && arg[3]) {
				char hex[3] = { arg[2], arg[3], '\0' };

				putchar ((int) strtol (hex, NULL, 16));
				arg += 3;
			} else if (*arg == '\\' && arg[1] == '\\') {
				putchar ('\\');
				arg++;
			} else {
				putchar (*arg);
			}
		}
		fflush (stdout);
	} else if (!strcmp (name, "err")) {
		fprintf (stderr, "%s\n", arg);
	} else if (!strcmp (name, "flush")) {
		fflush (stdout);
	} else if (!strcmp (name, "lines")) {
		/* complete lines without a flush: a terminal must show each at once */
		int i, n = atoi (arg);

		for (i = 0; i < n; i++) {
			printf ("line %d of output\n", i + 1);
		}
	} else if (!strcmp (name, "big")) {
		/* arg KiB of output: lines of 64 characters, numbered */
		long i, n = atol (arg) * 16;

		for (i = 0; i < n; i++) {
			printf ("%08ld %s\n", i, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ01");
		}
	/*}}}*/
	/*{{{  time*/
	} else if (!strcmp (name, "sleep")) {
		/* arg milliseconds, returning to the host */
		if (first) {
			step_deadline = now_us () + atoll (arg) * 1000;
		}
		if (now_us () < step_deadline) {
			return SLEEP;
		}
	} else if (!strcmp (name, "busy")) {
		/* compute for arg milliseconds without ever waiting */
		if (first) {
			step_deadline = now_us () + atoll (arg) * 1000;
		}
		if (now_us () < step_deadline) {
			return RUNNABLE;
		}
	} else if (!strcmp (name, "spin")) {
		/* compute for ever */
		return RUNNABLE;
	} else if (!strcmp (name, "work")) {
		/* C code that computes for arg milliseconds without waiting, and without going back to the host in between */
		long long end = now_us () + atoll (arg) * 1000;

		while (now_us () < end) {
			continue;
		}
	} else if (!strcmp (name, "stamp")) {
		/* milliseconds since the previous stamp, rounded down to a multiple of arg (default 1) */
		long long t = now_us ();
		long ms = (long) ((t - stamp_time) / 1000), unit = *arg ? atol (arg) : 1;

		if (stamp_time != 0) {
			printf ("elapsed %ld ms\n", ms - ms % unit);
		}
		stamp_time = t;
	} else if (!strcmp (name, "slice")) {
		printf ("slice %d us\n", last_slice);
	} else if (!strcmp (name, "yield")) {
		printf ("yield %d\n", sched_yield ());
	} else if (!strcmp (name, "pollsleep")) {
		/* C code that blocks in poll () for arg milliseconds */
		long long t = now_us ();

		poll (NULL, 0, atoi (arg));
		printf ("pollsleep %s\n", now_us () - t >= atoll (arg) * 1000 ? "ok" : "too short");
	} else if (!strcmp (name, "clocks")) {
		struct timespec rt, mono1, mono2;

		clock_gettime (CLOCK_REALTIME, &rt);
		clock_gettime (CLOCK_MONOTONIC, &mono1);
		clock_gettime (CLOCK_MONOTONIC, &mono2);
		printf ("clocks %s\n", (rt.tv_sec > 1700000000 && (mono2.tv_sec > mono1.tv_sec || (mono2.tv_sec == mono1.tv_sec && mono2.tv_nsec >= mono1.tv_nsec))) ? "ok" : "wrong");
	} else if (!strcmp (name, "random")) {
		unsigned char a[16], b[16];

		memset (a, 0, sizeof a);
		memset (b, 0, sizeof b);
		printf ("random %s\n", (getentropy (a, sizeof a) == 0 && getentropy (b, sizeof b) == 0 && memcmp (a, b, sizeof a) != 0) ? "ok" : "wrong");
	/*}}}*/
	/*{{{  keyboard*/
	} else if (!strcmp (name, "key") || !strcmp (name, "keys") || !strcmp (name, "echo")) {
		/*
		 * key: one key, printed as a number.  keys:N: N keys.
		 * echo: every key written back as it is, until end of input.
		 */
		static int count;
		int key, want = !strcmp (name, "keys") ? atoi (arg) : 1, echo = !strcmp (name, "echo");

		if (first) {
			count = 0;
		}
		for (;;) {
			int r = read_key (&key);

			if (r < 0) {
				fflush (stdout);
				waiting_mask = EV_STDIN;
				return WAIT;
			}
			if (r == 0) {
				printf (echo ? "[end of input]\n" : "key eof\n");
				fflush (stdout);
				break;
			}
			if (echo) {
				putchar (key);
				if (key == '\n') {
					fflush (stdout);
				}
			} else {
				printf ("key %d\n", key);
				fflush (stdout);
				if (++count >= want) {
					break;
				}
			}
		}
	} else if (!strcmp (name, "gets")) {
		/* C code that reads a line through stdio, without asking first */
		char line[256];

		if (fgets (line, sizeof line, stdin)) {
			line[strcspn (line, "\n")] = '\0';
			printf ("line \"%s\"\n", line);
		} else {
			printf ("gets: end of input\n");
		}
		fflush (stdout);
	} else if (!strcmp (name, "slurp")) {
		/* C code that reads all there is through stdio: the number of bytes, and a sum that depends on their order */
		unsigned int n = 0, sum = 0;
		int c;

		while ((c = getchar ()) != EOF) {
			sum = sum * 31 + (unsigned int) c;
			n++;
		}
		printf ("slurp %u bytes, sum %u\n", n, sum);
		fflush (stdout);
	} else if (!strcmp (name, "pollin")) {
		/* C code that blocks in poll () until there is input */
		struct pollfd p = { 0, POLLIN, 0 };
		int r = poll (&p, 1, -1);

		printf ("pollin %d revents %d\n", r, (int) p.revents);
		fflush (stdout);
	} else if (!strcmp (name, "pollwait")) {
		/*
		 * pollwait:MS:N -- C code that waits for input in a loop of up
		 * to N polls with a time limit of MS milliseconds each (0: it
		 * only asks), without going back to the host in between, and
		 * then reads what there is
		 */
		const char *count = strchr (arg, ':');
		int ms = atoi (arg), n = count ? atoi (count + 1) : 10, i, k;
		char buf[256];

		for (i = 1; i <= n; i++) {
			struct pollfd p = { 0, POLLIN, 0 };

			if (poll (&p, 1, ms) > 0) {
				break;
			}
		}
		if (i > n) {
			printf ("pollwait: nothing in %d poll(s)\n", n);
		} else if ((k = (int) read (0, buf, sizeof buf - 1)) > 0) {
			buf[k] = '\0';
			buf[strcspn (buf, "\n")] = '\0';
			printf ("pollwait: input at poll %d: \"%s\"\n", i, buf);
		} else {
			printf ("pollwait: end of input at poll %d\n", i);
		}
		fflush (stdout);
	} else if (!strcmp (name, "nonblock")) {
		/* a non-blocking read of an empty standard input */
		unsigned char c;
		int n;

		fcntl (0, F_SETFL, fcntl (0, F_GETFL) | O_NONBLOCK);
		errno = 0;
		n = (int) read (0, &c, 1);
		printf ("nonblock read %d %s\n", n, (n < 0 && errno == EAGAIN) ? "EAGAIN" : "");
		fcntl (0, F_SETFL, fcntl (0, F_GETFL) & ~O_NONBLOCK);
	/*}}}*/
	/*{{{  events*/
	} else if (!strcmp (name, "wait")) {
		/*
		 * park until the host has signalled one of the events in arg.
		 * (Unlike the real kernel this remembers events that arrived
		 * before the wait: the tests are easier to read that way.)
		 */
		unsigned int mask = (unsigned int) strtoul (arg, NULL, 0);

		if (!(pending_events & mask)) {
			waiting_mask = mask;
			return WAIT;
		}
		printf ("woke %u\n", pending_events & mask);
		fflush (stdout);
		pending_events &= ~mask;
	} else if (!strcmp (name, "events")) {
		printf ("events %d nested %d reentered %d\n", events_total, events_nested, reentered);
	/*}}}*/
	/*{{{  ways to end*/
	} else if (!strcmp (name, "exit")) {
		exit (atoi (arg));
	} else if (!strcmp (name, "_exit")) {
		_Exit (atoi (arg));
	} else if (!strcmp (name, "trap")) {
		fflush (stdout);
		__builtin_trap ();
	} else if (!strcmp (name, "overflow")) {
		fflush (stdout);
		printf ("%d\n", recurse (0));
	} else if (!strcmp (name, "wild")) {
		/* a system call with a pointer outside the memory */
		fflush (stdout);
		write (1, (const void *) 0xfffffff0u, 64);
	} else if (!strcmp (name, "exit-in-event")) {
		exit_in_event = atoi (arg);
	} else if (!strcmp (name, "exit-in-waiting")) {
		exit_in_waiting = atoi (arg);
	} else if (!strcmp (name, "exit-in-delay")) {
		exit_in_delay = atoi (arg);
	/*}}}*/
	/*{{{  memory and files*/
	} else if (!strcmp (name, "grow")) {
		/* make the memory grow by arg MiB, which detaches every view the host holds */
		size_t n = (size_t) atol (arg) << 20;

		grown = malloc (n);
		if (grown) {
			memset (grown, 'g', n);
			snprintf (grown + n - 64, 64, "text above the old end of the memory");
			printf ("%s\n", grown + n - 64);
		} else {
			printf ("grow failed\n");
		}
	} else if (!strcmp (name, "write") || !strcmp (name, "append")) {
		/* write:PATH:TEXT */
		char path[512];
		const char *text = strchr (arg, ':');
		FILE *f;

		snprintf (path, sizeof path, "%.*s", text ? (int) (text - arg) : (int) strlen (arg), arg);
		f = fopen (path, name[0] == 'w' ? "w" : "a");
		if (f) {
			fprintf (f, "%s\n", text ? text + 1 : "");
			printf ("write %s %s\n", path, fclose (f) == 0 ? "ok" : strerror (errno));
		} else {
			printf ("write %s: %s\n", path, strerror (errno));
		}
	} else if (!strcmp (name, "read")) {
		char line[256];
		FILE *f = fopen (arg, "r");

		if (f) {
			while (fgets (line, sizeof line, f)) {
				line[strcspn (line, "\n")] = '\0';
				printf ("read %s: \"%s\"\n", arg, line);
			}
			fclose (f);
		} else {
			printf ("read %s: %s\n", arg, strerror (errno));
		}
	} else if (!strcmp (name, "size")) {
		struct stat st;

		if (stat (arg, &st) == 0) {
			printf ("size %s: %ld %s\n", arg, (long) st.st_size, S_ISDIR (st.st_mode) ? "directory" : "file");
		} else {
			printf ("size %s: %s\n", arg, strerror (errno));
		}
	} else if (!strcmp (name, "tail")) {
		/* the last arg2 bytes of a file: seeks */
		char path[512], buf[64];
		const char *count = strchr (arg, ':');
		long n = count ? atol (count + 1) : 8;
		FILE *f;

		snprintf (path, sizeof path, "%.*s", count ? (int) (count - arg) : (int) strlen (arg), arg);
		f = fopen (path, "r");
		if (f && n < (long) sizeof buf && fseek (f, -n, SEEK_END) == 0) {
			n = (long) fread (buf, 1, (size_t) n, f);
			buf[n] = '\0';
			buf[strcspn (buf, "\n")] = '\0';
			printf ("tail %s: \"%s\" at %ld\n", path, buf, ftell (f));
		} else {
			printf ("tail %s: %s\n", path, strerror (errno));
		}
		if (f) {
			fclose (f);
		}
	} else if (!strcmp (name, "ls")) {
		/* the names in a directory, sorted */
		char names[32][64];
		int n = 0, i, j;
		DIR *d = opendir (arg);
		struct dirent *e;

		if (d) {
			while ((e = readdir (d)) != NULL && n < 32) {
				if (strcmp (e->d_name, ".") && strcmp (e->d_name, "..")) {
					snprintf (names[n++], 64, "%s%s", e->d_name, e->d_type == DT_DIR ? "/" : "");
				}
			}
			closedir (d);
			for (i = 0; i < n; i++) {
				for (j = i + 1; j < n; j++) {
					if (strcmp (names[j], names[i]) < 0) {
						char t[64];

						memcpy (t, names[i], 64);
						memcpy (names[i], names[j], 64);
						memcpy (names[j], t, 64);
					}
				}
			}
			printf ("ls %s:", arg);
			for (i = 0; i < n; i++) {
				printf (" %s", names[i]);
			}
			printf ("\n");
		} else {
			printf ("ls %s: %s\n", arg, strerror (errno));
		}
	} else if (!strcmp (name, "remove")) {
		printf ("remove %s: %s\n", arg, remove (arg) == 0 ? "ok" : strerror (errno));
	} else if (!strcmp (name, "cwd")) {
		char buf[512];

		printf ("cwd %s\n", getcwd (buf, sizeof buf) ? buf : strerror (errno));
	/*}}}*/
	/*{{{  what the host tells the program*/
	} else if (!strcmp (name, "argv")) {
		printf ("argv0 %s\n", steps[-1]);
	} else if (!strcmp (name, "env")) {
		const char *v = getenv (arg);

		printf ("env %s%s%s\n", arg, v ? "=" : " is not set", v ? v : "");
	} else if (!strcmp (name, "tty")) {
		printf ("tty %d %d %d\n", isatty (0), isatty (1), isatty (2));
	} else if (!strcmp (name, "ctors")) {
		printf ("constructors ran %d time(s)\n", constructed);
	/*}}}*/
	/*{{{  the razor import module*/
#ifdef FAKE_RAZOR_IMPORTS
	} else if (!strcmp (name, "caps")) {
		printf ("caps %d\n", host_caps ());
	} else if (!strcmp (name, "add")) {
		const char *b = strchr (arg, ':');

		printf ("add %d\n", test_add (atoi (arg), b ? atoi (b + 1) : 0));
	} else if (!strcmp (name, "upper")) {
		char out[64];
		int n = test_upper (arg, (int) strlen (arg), out, (int) sizeof out - 1);

		out[n < 0 ? 0 : n] = '\0';
		printf ("upper %d \"%s\"\n", n, out);
	} else if (!strcmp (name, "sum")) {
		int words[5] = { 1, -2, 3, -4, 50000 };

		printf ("sum %d half %g\n", test_sum (words, 5), test_half (5.0));
	} else if (!strcmp (name, "post")) {
		/* the plug-in signals events from inside the call: razor_event runs while razor_run is on the stack */
		int before = events_nested;

		test_post ((int) strtol (arg, NULL, 0));
		printf ("post: %d nested event call(s), pending %u\n", events_nested - before, pending_events);
	} else if (!strcmp (name, "later")) {
		/* later:EVENTS:MS -- the plug-in signals the events after MS milliseconds */
		const char *ms = strchr (arg, ':');

		test_post_later ((int) strtol (arg, NULL, 0), ms ? atoi (ms + 1) : 0);
	} else if (!strcmp (name, "swallow")) {
		/* as post, but the plug-in catches whatever the event call throws */
		test_swallow ((int) strtol (arg, NULL, 0));
		printf ("swallow returned\n");
		fflush (stdout);
	} else if (!strcmp (name, "throw")) {
		fflush (stdout);
		test_throw ();
		printf ("throw returned\n");
	} else if (!strcmp (name, "throwlater")) {
		/* the plug-in throws from a timer, arg milliseconds from now: while the program is not being called */
		test_throw_later (atoi (arg));
	} else if (!strcmp (name, "stream")) {
		/* the plug-in uses the host's own output stream (as console.log does), which changes the pipe for everybody */
		test_stream ();
	} else if (!strcmp (name, "element")) {
		printf ("element %d\n", test_element (arg, (int) strlen (arg)));
	} else if (!strcmp (name, "click")) {
		/* the plug-in clicks the element; its listener signals an event at once */
		int before = events_nested;

		test_click (atoi (arg));
		printf ("click: %d nested event call(s), %d click(s) seen\n", events_nested - before, test_clicks ());
	} else if (!strcmp (name, "missing")) {
		fflush (stdout);
		test_missing ();
		printf ("missing returned\n");
#endif
#ifdef FAKE_FOREIGN_IMPORT
	} else if (!strcmp (name, "foreign")) {
		foreign ();
#endif
#ifdef FAKE_BULK_MIB
	} else if (!strcmp (name, "bulk")) {
		printf ("bulk %d in %d MiB\n", bulk[0] + bulk[sizeof bulk - 1], FAKE_BULK_MIB);
#endif
	/*}}}*/
	} else {
		fprintf (stderr, "fake: unknown step \"%s\"\n", s);
		exit (99);
	}
	return DONE;
}
/*}}}*/

/*{{{  int razor_abi (void)*/
__attribute__((export_name ("razor_abi"))) int razor_abi (void)
{
	return FAKE_ABI;
}
/*}}}*/
/*{{{  int razor_host_init (void)*/
__attribute__((export_name ("razor_host_init"))) int razor_host_init (void)
{
	static char *no_args[] = { "fake", NULL };
	const char *s;

	if (booted) {
		return 1;
	}
	booted = 1;
	__wasm_call_ctors ();

	/* what the real run time does: the host preopens the root, the program goes to where it was started */
	s = getenv ("PWD");
	if (s) {
		chdir (s);
	}
	s = getenv ("FAKE_INIT_EXIT");
	if (s) {
		printf ("exit from init\n");
		exit (atoi (s));
	}
	s = getenv ("FAKE_INIT_FAIL");
	if (s) {
		return atoi (s);
	}
	s = getenv ("FAKE_INIT_TRAP");
	if (s) {
		__builtin_trap ();
	}
	/* the arguments are the steps; the C library fetches them only for main (), so ask the host */
	{
		__wasi_size_t argc, size;
		uint8_t **argv;

		if (__wasi_args_sizes_get (&argc, &size) != 0 || argc == 0) {
			steps = no_args + 1;
			nsteps = 0;
			return 0;
		}
		argv = calloc (argc + 1, sizeof (uint8_t *));
		if (__wasi_args_get (argv, malloc (size)) != 0) {
			return 2;
		}
		steps = (char **) argv + 1;
		nsteps = (int) argc - 1;
	}
	return 0;
}
/*}}}*/
/*{{{  int razor_run (int slice_us)*/
__attribute__((export_name ("razor_run"))) int razor_run (int slice_us)
{
	long long start = now_us ();

	if (in_run) {
		reentered++;
		fprintf (stderr, "fake: razor_run was re-entered\n");
		return RUNNABLE;
	}
	in_run = 1;
	last_slice = slice_us;
	for (;;) {
		int r;

		if (pc >= nsteps) {
			/* the program ends as an occam program does: from inside the scheduler */
			exit (0);
		}
		waiting_mask = 0;
		r = step (steps[pc]);
		if (r == DONE) {
			pc++;
			step_started = 0;
			continue;
		}
		if (r == SLEEP || r == WAIT) {
			in_run = 0;
			return r;
		}
		if (slice_us > 0 && now_us () - start >= slice_us) {
			in_run = 0;
			return RUNNABLE;
		}
	}
}
/*}}}*/
/*{{{  int razor_wake_delay_us (void)*/
__attribute__((export_name ("razor_wake_delay_us"))) int razor_wake_delay_us (void)
{
	long long d = step_deadline - now_us ();

	if (exit_in_delay >= 0) {
		printf ("exit from razor_wake_delay_us\n");
		exit (exit_in_delay);
	}
	return d < 0 ? 0 : (int) d;
}
/*}}}*/
/*{{{  void razor_event (int events)*/
__attribute__((export_name ("razor_event"))) void razor_event (int events)
{
	events_total++;
	if (in_run) {
		events_nested++;
	}
	if (exit_in_event >= 0) {
		printf ("exit from razor_event\n");
		exit (exit_in_event);
	}
	pending_events |= (unsigned int) events;
}
/*}}}*/
/*{{{  int razor_waiting (void)*/
__attribute__((export_name ("razor_waiting"))) int razor_waiting (void)
{
	if (exit_in_waiting >= 0) {
		printf ("exit from razor_waiting\n");
		exit (exit_in_waiting);
	}
	return (int) waiting_mask;
}
/*}}}*/
/*{{{  int main (void)*/
int main (void)
{
	fprintf (stderr, "fake: this module only runs under the Razor JavaScript host\n");
	return 3;
}
/*}}}*/
