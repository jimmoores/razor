/*
 *	KRoC user process startup (WebAssembly version)
 *	Copyright (C) 1995, 1996, 1997  D.C. Wood, P.H. Welch, D.J. Beckett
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
 *	What userproc.c provides to the rest of the library, for a
 *	WebAssembly module.  No signal can arrive there, so nothing is caught
 *	and there is no place to jump back to: user_process () sets the occam
 *	program up and returns, and the host of the module runs the program
 *	(rtsmain_wasm32.c).
 */

#ifdef HAVE_CONFIG_H
	#include <config.h>
#endif

#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

#include <rts.h>

/*{{{  global variables*/
FILE *kroc_in	= NULL;
FILE *kroc_out	= NULL;
FILE *kroc_err	= NULL;
/*}}}*/

/*{{{  void user_bad_exit (void)*/
/*
 *	bad exit (with the status that the kernel has for one)
 */
void user_bad_exit (void)
{
	ccsp_exit (CCSP_WASM_BAD_EXIT, 1);
}
/*}}}*/
/*{{{  void user_good_exit (void)*/
/*
 *	good exit (status 0)
 */
void user_good_exit (void)
{
	ccsp_exit (0, 0);
}
/*}}}*/

/*{{{  void user_output_failed (int fd)*/
/*
 *	called when a write to descriptor FD has failed.  A WebAssembly
 *	module gets no SIGPIPE: a write to a pipe whose reader has gone fails
 *	instead.  A native program ends on that signal, tidily and with
 *	status 0 (user_signal_good_exit () in userproc.c), and so does this
 *	one.  Not every host says EPIPE: wasmtime reports any failed write to
 *	standard output or standard error as an I/O error, and does not say
 *	what the two are connected to either.  Such an error on one of them
 *	is taken to mean the same, unless the host says that it is a file.
 *	Any other failure is left to the caller.
 */
void user_output_failed (int fd)
{
	const int error = errno;
	struct stat st;

	if (error == EPIPE) {
		user_good_exit ();
	} else if (error == EIO && (fd == STDOUT_FILENO || fd == STDERR_FILENO)) {
		if (fstat (fd, &st) == 0 && !S_ISREG (st.st_mode)) {
			user_good_exit ();
		}
	}
	errno = error;
}
/*}}}*/

/*{{{  void user_process (bool is_a_tty)*/
/*
 *	makes the occam program ready to run
 */
void user_process (bool is_a_tty)
{
	/* kroc channels */
	kroc_in = stdin;
	kroc_out = stdout;
	kroc_err = stderr;

	_occ_enter ();
}
/*}}}*/
