/*
 *	krocif.c -- kroc interface (separated out from CCSP run-time)
 *	Copyright (C) 2006 Fred Barnes <frmb@kent.ac.uk>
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

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#endif

#include <stdio.h>

#ifdef HAVE_STRING_H
#include <string.h>
#endif
#ifdef HAVE_SYS_TYPES_H
#include <sys/types.h>
#endif
#ifdef HAVE_SYS_UIO_H
#include <sys/uio.h>
#endif
#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif
#include <fcntl.h>

/* link with CCSP */
#include <ccsp.h>

#if defined(TARGET_CPU_WASM32)
#include <poll.h>
#endif

/* local headers */
#include <tlpcodes.h>
#include <kroc_io.h>

/* constants */
#define KBD_WORKSPACE_WORDS 64
#define SCR_WORKSPACE_WORDS 64
#define ERR_WORKSPACE_WORDS 64

static int stdin_is_tty;

extern int using_keyboard;
extern FILE *kroc_out, *kroc_err;

/*{{{  workspaces/channels/etc. for keyboard, screen and error processes*/
static word *kbd_workspace_bottom;
static word *scr_workspace_bottom;
static word *err_workspace_bottom;

/* pointers to the right offsets into each workspace for convenience */
static word *kbd_ws;
static word *scr_ws;
static word *err_ws;

/* actual locations holding channel-words -- large if SHARED anon-ct */
static word **kbd_chan;
static word **scr_chan;
static word **err_chan;

static word *kbd_termchan;

/* defined in generate code */
#if defined(TARGET_CPU_WASM32)
/* an occam PROC is a function that the kernel calls there, and the code
 * address a process starts at is the address of a descriptor of it */
extern ccsp_kdisp_t O_kroc_screen_process (struct _sched_t *sched, word *Wptr, word lab, word depth);
extern ccsp_kdisp_t O_kroc_error_process (struct _sched_t *sched, word *Wptr, word lab, word depth);
extern ccsp_kdisp_t O_kroc_keyboard_process (struct _sched_t *sched, word *Wptr, word lab, word depth);

static const occam_label_t kbd_process_entry = { O_kroc_keyboard_process, 0 };
static const occam_label_t scr_process_entry = { O_kroc_screen_process, 0 };
static const occam_label_t err_process_entry = { O_kroc_error_process, 0 };
#else
extern void O_kroc_screen_process (void);
extern void O_kroc_error_process (void);
extern void O_kroc_keyboard_process (void);
#endif
/*}}}*/

/*{{{  static word **setup_chan (word init_state) */
static word **setup_chan (word init_state)
{
	mt_cb_t *cb = ccsp_mt_alloc (
		MT_SIMPLE | MT_MAKE_TYPE (MT_CB) | MT_CB_SHARED | MT_CB_STATE_SPACE, 
		1
	);

	/* cb->channels[0] = NotProcess_p; */
	mt_cb_get_pony_state (cb)->state = init_state;

	return (word **) cb;
}
/*}}}*/

/*{{{  void init_occam_io (int tlpiface)*/
/*
 *	initialises the occam IO workspaces
 */
int init_occam_io (int tlpiface)
{
	int i;

	#if defined(DM_DEBUG) && (DM_DEBUG == 1)
		extadd_ord_mem (_kbd_workspace_bottom, 13 * sizeof(word), MODE_READ | MODE_WRITE);
		extadd_ord_mem (_scr_workspace_bottom, 128 * sizeof(word), MODE_READ | MODE_WRITE);
		extadd_ord_mem (_err_workspace_bottom, 12 * sizeof(word), MODE_READ | MODE_WRITE);
		extadd_ord_mem (kbd_chan, 8 * sizeof(word), MODE_READ | MODE_WRITE);
		extadd_ord_mem (scr_chan, 8 * sizeof(word), MODE_READ | MODE_WRITE);
		extadd_ord_mem (err_chan, 8 * sizeof(word), MODE_READ | MODE_WRITE);
	#endif

	kbd_workspace_bottom = (word *) dmem_alloc (KBD_WORKSPACE_WORDS * sizeof(word));
	for (i = 0; i < KBD_WORKSPACE_WORDS; ++i) {
		kbd_workspace_bottom[i] = 0;
	}

	scr_workspace_bottom = (word *) dmem_alloc (SCR_WORKSPACE_WORDS * sizeof(word));
	for (i = 0; i < SCR_WORKSPACE_WORDS; ++i) {
		scr_workspace_bottom[i] = 0;
	}

	err_workspace_bottom = (word *) dmem_alloc (ERR_WORKSPACE_WORDS * sizeof(word));
	for (i = 0; i < ERR_WORKSPACE_WORDS; ++i) {
		err_workspace_bottom[i] = 0;
	}
	
	kbd_chan = setup_chan (0x00020001); /* server shared not claimed, client unshared */
	scr_chan = setup_chan (0x00010002); /* client shared not claimed, server unshared */
	err_chan = setup_chan (0x00010002); /* client shared not claimed, server unshared */

	kbd_ws = &(kbd_workspace_bottom[KBD_WORKSPACE_WORDS - 4]);
	kbd_ws[-3] = 0;
	kbd_ws[-2] = (word) NotProcess_p;
	/* Get the address of the occam-generated symbol, bypassing C name-mangling. */
#if defined(__aarch64__) && defined(__APPLE__)
	asm ("adrp %0, _O_kroc_keyboard_process@PAGE\n\t"
		 "add  %0, %0, _O_kroc_keyboard_process@PAGEOFF" : "=r" (kbd_ws[-1]));
#elif defined(__aarch64__)
	asm ("adrp %0, :got:O_kroc_keyboard_process\n\t"
		 "ldr  %0, [%0, :got_lo12:O_kroc_keyboard_process]" : "=r" (kbd_ws[-1]));
#elif defined(__x86_64__)
	asm ("leaq O_kroc_keyboard_process(%%rip), %0" : "=r" (kbd_ws[-1]));
#elif defined(__i386__)
	asm ("movl $O_kroc_keyboard_process, %0" : "=r" (kbd_ws[-1]));
#elif defined(TARGET_CPU_WASM32)
	kbd_ws[-1] = (word) &kbd_process_entry;
#else
#error "do not know how to take the address of an occam PROC on this target"
#endif
	for (i = -10; i <= 2; i++) {
		if (i != -1) kbd_ws[i] = 0;
	}
	kbd_ws[-2] = (word) NotProcess_p;
	kbd_ws[1] = (word) kbd_chan;
	kbd_ws[2] = (word) &kbd_termchan;
	kbd_termchan = NotProcess_p;

	scr_ws = &(scr_workspace_bottom[SCR_WORKSPACE_WORDS - 4]);
	for (i = -10; i <= 2; i++) {
		if (i != -1) scr_ws[i] = 0;
	}
	scr_ws[-2] = (word) NotProcess_p;
	/* Get the address of the occam-generated symbol, bypassing C name-mangling. */
#if defined(__aarch64__) && defined(__APPLE__)
	asm ("adrp %0, _O_kroc_screen_process@PAGE\n\t"
	     "add  %0, %0, _O_kroc_screen_process@PAGEOFF" : "=r" (scr_ws[-1]));
#elif defined(__aarch64__)
	asm ("adrp %0, :got:O_kroc_screen_process\n\t"
	     "ldr  %0, [%0, :got_lo12:O_kroc_screen_process]" : "=r" (scr_ws[-1]));
#elif defined(__x86_64__)
	asm ("leaq O_kroc_screen_process(%%rip), %0" : "=r" (scr_ws[-1]));
#elif defined(__i386__)
	asm ("movl $O_kroc_screen_process, %0" : "=r" (scr_ws[-1]));
#elif defined(TARGET_CPU_WASM32)
	scr_ws[-1] = (word) &scr_process_entry;
#else
#error "do not know how to take the address of an occam PROC on this target"
#endif
	scr_ws[1] = (word) scr_chan;

	err_ws = &(err_workspace_bottom[ERR_WORKSPACE_WORDS - 4]);
	for (i = -10; i <= 2; i++) {
		if (i != -1) err_ws[i] = 0;
	}
	err_ws[-2] = (word) NotProcess_p;
	/* Get the address of the occam-generated symbol, bypassing C name-mangling. */
#if defined(__aarch64__) && defined(__APPLE__)
	asm ("adrp %0, _O_kroc_error_process@PAGE\n\t"
	     "add  %0, %0, _O_kroc_error_process@PAGEOFF" : "=r" (err_ws[-1]));
#elif defined(__aarch64__)
	asm ("adrp %0, :got:O_kroc_error_process\n\t"
	     "ldr  %0, [%0, :got_lo12:O_kroc_error_process]" : "=r" (err_ws[-1]));
#elif defined(__x86_64__)
	asm ("leaq O_kroc_error_process(%%rip), %0" : "=r" (err_ws[-1]));
#elif defined(__i386__)
	asm ("movl $O_kroc_error_process, %0" : "=r" (err_ws[-1]));
#elif defined(TARGET_CPU_WASM32)
	err_ws[-1] = (word) &err_process_entry;
#else
#error "do not know how to take the address of an occam PROC on this target"
#endif
	err_ws[1] = (word) err_chan;

	return 0;
}
/*}}}*/
/*{{{  bool kbd_ready (void)*/
/*
 *	returns true if the keyboard handler is blocked on the keyboard
 *	channel.
 */
bool kbd_ready (void)
{
	if ((kbd_chan[0] != NotProcess_p) && (kbd_chan[0] >= kbd_workspace_bottom) && (kbd_chan[0] <= kbd_ws)) {
		return true;
	}
	return false;
}
/*}}}*/
/*{{{  bool process_blocked_on_kbd (void)*/
/*
 *	returns true if a process other than the keyboard handler is
 *	blocked on the keyboard channel.
 */
bool process_blocked_on_kbd (void)
{
	if ((kbd_chan[0] != NotProcess_p) && ((kbd_chan[0] < kbd_workspace_bottom) || (kbd_chan[0] > kbd_ws))) {
		return true;
	}
	return false;
}
/*}}}*/


/*{{{  word *kbd_chan_addr (void)*/
word *kbd_chan_addr (void)
{
	return (word *) &(kbd_chan[0]);
}
/*}}}*/
/*{{{  word *scr_chan_addr (void)*/
word *scr_chan_addr (void)
{
	return (word *) &(scr_chan[0]);
}
/*}}}*/
/*{{{  word *err_chan_addr (void)*/
word *err_chan_addr (void)
{
	return (word *) &(err_chan[0]);
}
/*}}}*/

/*{{{  word *kbd_workspace (void)*/
word *kbd_workspace (void)
{
	return (word *) kbd_ws;
}
/*}}}*/
/*{{{  word *scr_workspace (void)*/
word *scr_workspace (void)
{
	return (word *) scr_ws;
}
/*}}}*/
/*{{{  word *err_workspace (void)*/
word *err_workspace (void)
{
	return (word *) err_ws;
}
/*}}}*/


/*{{{  void init_kbdio (int is_a_tty)*/
/*
 *	initialises keyboard (or input) stuff
 */
void init_kbdio (int is_a_tty)
{
	stdin_is_tty = is_a_tty;
	return;
}
/*}}}*/
#if 0
/*{{{  int kill_kbdio (void)*/
/*
 *	kills the "keyboard process" (which might be blocked in terminal read)
 */
int kill_kbdio (void)
{
	word ws_arry[2];
	int status;

	if (using_keyboard) {
		ws_arry[0] = (word) &kbd_termchan;
		ws_arry[1] = (word) &status;
		_killcall (ws_arry);
	} else {
		status = 0;
	}
	return status;
}
/*}}}*/
#endif
#if defined(TARGET_CPU_WASM32)
/*{{{  void kbd_input_report (bool reported)*/
/*
 *	The loop that runs the program as a command (rtsmain_wasm32.c) waits
 *	for standard input on behalf of a parked keyboard read, and says
 *	here what the host answered: REPORTED when something can be read (a
 *	byte, the end, an error), false when that is no longer news.  The
 *	read that follows then reads without asking the host a second time.
 *	It could not rely on its own question everywhere: node:wasi never
 *	reports a pipe when the question allows less than a millisecond for
 *	the answer, and a read that parked on that every time would never
 *	get its byte.
 */
static bool kbd_input_reported = false;

void kbd_input_report (bool reported)
{
	kbd_input_reported = reported;
}
/*}}}*/
#endif
/*{{{  void read_keyboard (word *wsptr)*/
/*
 *	reads the keyboard and places a byte at (char *)wsptr[0]
 */
#if defined(TARGET_CPU_WASM32)
/*
 *	A WebAssembly module has one thread and must not wait in a read: the
 *	kernel calls this function itself, and calls it again when its host
 *	has signalled that something has happened on standard input.  So it
 *	asks first and reads only what is there; when nothing is, the call is
 *	parked and the other processes run.  (Asking is also how a host that
 *	collects the keys itself learns that the program uses the keyboard,
 *	and the reason not to read through stdio, which would take more than
 *	the one byte.)
 */
void read_keyboard (word *wsptr)
{
	word *ch = (word *)(wsptr[0]);
	struct pollfd pfd;
	unsigned char tty_char;
	int n;

	if (kbd_input_reported) {
		/* the host has just said that there is something */
		kbd_input_reported = false;
	} else {
		pfd.fd = 0;
		pfd.events = POLLIN;
		pfd.revents = 0;
		if (poll (&pfd, 1, 0) == 0) {
			/* nothing yet */
			ccsp_wasm_bcall_wait (CCSP_WASM_EV_STDIN);
			return;
		}
	}

	/* a byte, the end of the input, or a host that cannot say which
	 * (it fails the question for files): the read finds out */
	n = read (0, &tty_char, 1);
	if (n < 1) {
		*ch = -1;
	} else {
		*ch = (int)((word) tty_char);
	}
	return;
}
#else
void read_keyboard (word *wsptr)
{
	word *ch = (word *)(wsptr[0]);
	int c_read, n;
	unsigned char tty_char;

	if (!stdin_is_tty) {
		c_read = getc (stdin);
		n = (c_read == EOF) ? 0 : 1;
		tty_char = (unsigned char)c_read;
	} else {
		n = read (0, &tty_char, 1);
	}
	if (n < 1) {
		*ch = -1;
	} else {
		*ch = (int)((word) tty_char);
	}
	return;
}
#endif
/*}}}*/

/*  output handling*/
#define KROC_OUTPUT_BUFFER_SIZE 256

/*{{{  void write_screen (word *wsptr)*/
/*
 *	krocif.s calls this to print something on the screen channel
 *	PROC C.write.screen (VAL []BYTE buffer)
 */
void write_screen (word *wsptr)
{
	const char *buffer = (char *)(wsptr[0]);

#if defined(TARGET_CPU_WASM32)
	if (fputs (buffer, kroc_out) == EOF || fflush (kroc_out) == EOF) {
		user_output_failed (fileno (kroc_out));
	}
#else
	fputs (buffer, kroc_out);
	fflush (kroc_out);
#endif
	return;
}
/*}}}*/
/*{{{  void write_error (word *wsptr)*/
/*
 *	krocif.s calls this to print something on the error channel
 *	PROC C.write.error (VAL BYTE ch)
 */
void write_error (word *wsptr)
{
#if defined(TARGET_CPU_WASM32)
	if (fputc ((int)(wsptr[0]), kroc_err) == EOF || fflush (kroc_err) == EOF) {
		user_output_failed (fileno (kroc_err));
	}
#else
	fputc ((int)(wsptr[0]), kroc_err);
	fflush (kroc_err);
#endif
	return;
}
/*}}}*/
/*{{{  void out_stderr (word *wsptr)*/
/*
 *	this is available for debugging
 *	PROC C.out.stderr (VAL []BYTE str)
 */
void out_stderr (word *wsptr)
{
	const char *buf = (char*)(wsptr[0]);
	int slen = (int)(wsptr[1]);

	fflush (kroc_err);
#if defined(TARGET_CPU_WASM32)
	if (write (fileno (kroc_err), buf, slen) < 0) {
		user_output_failed (fileno (kroc_err));
	}
#else
	write (fileno (kroc_err), buf, slen);
#endif
	return;
}
/*}}}*/
/*{{{  void out_stderr_int (word *wsptr)*/
/*
 *	this is available for debugging
 *	PROC C.out.stderr.int (VAL INT n)
 */
void out_stderr_int (word *wsptr)
{
	const int n = (int)(wsptr[0]);

#if defined(TARGET_CPU_WASM32)
	if (fprintf (kroc_err, "%d", n) < 0 || fflush (kroc_err) == EOF) {
		user_output_failed (fileno (kroc_err));
	}
#else
	fprintf (kroc_err, "%d", n);
	fflush (kroc_err);
#endif
	return;
}
/*}}}*/

/* Create aliases for external linkage from occam code.
 * The occam toolchain expects these exact symbol names.
 * On macOS, C symbols get a leading underscore automatically, so
 * _read_keyboard becomes __read_keyboard in the object file.
 * On Linux, there is no automatic prefix, so we need _read_keyboard. */
#if defined(__APPLE__)
void _read_keyboard (word *wsptr) asm("__read_keyboard");
void _write_screen (word *wsptr) asm("__write_screen");
void _write_error (word *wsptr) asm("__write_error");
void _out_stderr (word *wsptr) asm("__out_stderr");
void _out_stderr_int (word *wsptr) asm("__out_stderr_int");
#else
void _read_keyboard (word *wsptr) asm("_read_keyboard");
void _write_screen (word *wsptr) asm("_write_screen");
void _write_error (word *wsptr) asm("_write_error");
void _out_stderr (word *wsptr) asm("_out_stderr");
void _out_stderr_int (word *wsptr) asm("_out_stderr_int");
#endif
void _read_keyboard (word *wsptr) { read_keyboard(wsptr); }
void _write_screen (word *wsptr) { write_screen(wsptr); }
void _write_error (word *wsptr) { write_error(wsptr); }
void _out_stderr (word *wsptr) { out_stderr(wsptr); }
void _out_stderr_int (word *wsptr) { out_stderr_int(wsptr); }
