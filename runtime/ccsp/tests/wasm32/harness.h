/*
 *	harness.h -- tests of the CCSP kernel for WebAssembly: what the test
 *	programs share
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
 *	The tests are occam processes written by hand, in the form in which
 *	tranx86 writes them for WebAssembly (ccsp_wasm.h describes it):
 *
 *	- a process is a C function of type occam_code_t that is entered at
 *	  one of its labels and keeps everything in its workspace;
 *	- a code address is the address of an occam_label_t;
 *	- a kernel call returns the process that continues, and the caller
 *	  returns it to its own caller unless it is its own continuation.
 *
 *	They are linked with the real kernel and run by a small host (main.c)
 *	that does what libkrocif does for a compiled program.
 */

#ifndef KTEST_HARNESS_H
#define KTEST_HARNESS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ccsp.h>
/* what generated code includes: CCALL below is its call of a C function */
#include <occam_wasm.h>

typedef struct _sched_t sched_t;

#include "kcalls.h"

/*{{{  occam processes */
/*
 *	A process function F has the labels 0 (its entry) to OCCAM_LABELS - 1;
 *	F_L[] holds their descriptors.  Inside F, LA (k) is the code address
 *	of label k, which the function body names Lk.
 */
#define OCCAM_LABELS	24

#define OCCAM_PROC(f) \
	ccsp_kdisp_t f (sched_t *sched, word *Wptr, word lab, word depth)

#define DECLARE_PROC(f) \
	static OCCAM_PROC (f); \
	static const occam_label_t f##_L[OCCAM_LABELS] = { \
		{ f, 0 }, { f, 1 }, { f, 2 }, { f, 3 }, { f, 4 }, { f, 5 }, \
		{ f, 6 }, { f, 7 }, { f, 8 }, { f, 9 }, { f, 10 }, { f, 11 }, \
		{ f, 12 }, { f, 13 }, { f, 14 }, { f, 15 }, { f, 16 }, { f, 17 }, \
		{ f, 18 }, { f, 19 }, { f, 20 }, { f, 21 }, { f, 22 }, { f, 23 } \
	}

/* first thing in a process function */
#define PROC_BEGIN(f) \
	const occam_label_t *const proc_labels __attribute__ ((unused)) = f##_L; \
	ccsp_kdisp_t r __attribute__ ((unused))

#define LA(k)		((word) &proc_labels[k])
/* the code address of label K of another process function F */
#define LA_OF(f, k)	((word) &f##_L[k])

/* in the switch on `lab' at the start of a process function */
#define GO(k)		case k: goto L##k
#define NO_SUCH_LABEL	default: __builtin_trap ()
/*}}}*/
/*{{{  kernel calls */
/*
 *	KY: a call that can deschedule the process (names Y_...).  K is the
 *	label at which the process continues; it must follow the call.
 *	KX: a call that always returns to its caller (names X_...); its
 *	results are in KOUT (0..2).  Compiled code keeps a value in the word
 *	below the workspace pointer across some of these calls, so each of
 *	them here checks that the kernel has left that word alone.
 *	KEND: a call that never returns to its caller.
 *	The variants with 0 are for calls without inputs.
 */
#define KY0(k, fn) \
	do { \
		r = fn (sched, Wptr, LA (k)); \
		if (r != K_DISP (Wptr, LA (k))) return r; \
	} while (0)
#define KY(k, fn, ...) \
	do { \
		r = fn (__VA_ARGS__, sched, Wptr, LA (k)); \
		if (r != K_DISP (Wptr, LA (k))) return r; \
	} while (0)
#define KX0(fn) \
	do { \
		const word kx_below = Wptr[Iptr]; \
		(void) fn (sched, Wptr, 0); \
		if (Wptr[Iptr] != kx_below) host_kx_failed (#fn); \
	} while (0)
#define KX(fn, ...) \
	do { \
		const word kx_below = Wptr[Iptr]; \
		(void) fn (__VA_ARGS__, sched, Wptr, 0); \
		if (Wptr[Iptr] != kx_below) host_kx_failed (#fn); \
	} while (0)
#define KEND0(fn)	return fn (sched, Wptr, 0)
#define KEND(fn, ...)	return fn (__VA_ARGS__, sched, Wptr, 0)
#define KOUT(n)		(ccsp_occam_regs.kout[n])
/* v := the time (what "tim ? v" compiles to) */
#define LDTIMER(v) \
	do { \
		KX0 (kernel_X_ldtimer); \
		(v) = KOUT (0); \
	} while (0)

/* the timeslice check, at a place where the process can continue at label K */
#define TICK(k) \
	do { \
		if (--ccsp_occam_regs.tick <= 0) { \
			r = ccsp_wasm_tick (sched, Wptr, LA (k)); \
			if (r != K_DISP (Wptr, LA (k))) return r; \
		} \
	} while (0)
/*}}}*/
/*{{{  occam calls */
/*
 *	OCALL: call the occam procedure F and continue at label K.  The first
 *	three parameters have been stored at Wptr[-3], Wptr[-2], Wptr[-1];
 *	the procedure finds them at its Wptr[1], Wptr[2], Wptr[3] and the
 *	return address at its Wptr[0].
 */
#define OCALL(k, f) \
	do { \
		Wptr[-4] = LA (k); \
		if (depth < OCCAM_MAX_CALL_DEPTH) { \
			r = f (sched, Wptr - 4, 0, depth + 1); \
		} else { \
			r = K_DISP (Wptr - 4, LA_OF (f, 0)); \
		} \
		if (r != K_DISP (Wptr, LA (k))) return r; \
	} while (0)
#define ORET() \
	return K_DISP (Wptr + 4, Wptr[0])
/*}}}*/
/*{{{  calls of external C functions */
/*
 *	The arguments have been stored like those of an occam call.  A C.
 *	function is called directly, with the address of the first, by the
 *	macro that generated code uses (OCCAM_CCALL), which tells the kernel
 *	after as many such calls as it has set.  B. and BX. functions are
 *	called by the kernel, for the process as it is inside the call: its
 *	workspace pointer is the one after the call, and it continues in a
 *	stub that returns from the call (main.c has it).  The caller
 *	continues at label K, which need not follow.
 */
extern const occam_label_t extcall_return;

#define CCALL(f)	OCCAM_CCALL (f, &Wptr[-3])
#define BCALL(k, f) \
	do { \
		Wptr[-4] = LA (k); \
		return kernel_Y_b_dispatch ((word) (f), (word) &Wptr[-3], sched, Wptr - 4, (word) &extcall_return); \
	} while (0)
#define BXCALL(k, f) \
	do { \
		Wptr[-4] = LA (k); \
		return kernel_Y_bx_dispatch ((word) (f), (word) &Wptr[-3], sched, Wptr - 4, (word) &extcall_return); \
	} while (0)
/*}}}*/
/*{{{  parallel processes */
/*
 *	PAR_BEGIN: the calling process is about to run N processes (itself
 *	included), and continues at label JOIN when all have ended.
 *	PAR_START: start the process whose workspace is WS at label L; the
 *	caller continues at label K, which must follow.
 *	PAR_END: the end of one of the N processes; PARENT is the workspace
 *	pointer of the process that executed PAR_BEGIN.
 */
#define PAR_BEGIN(n, join) \
	do { \
		KX0 (kernel_X_getpas); \
		Wptr[SavedPriority] = KOUT (0); \
		Wptr[Count] = (n); \
		Wptr[IptrSucc] = LA (join); \
	} while (0)
#define PAR_START(k, ws, l) \
	KY (k, kernel_Y_startp, (word) (ws), LA (l) - LA (k))
#define PAR_END(parent) \
	KEND (kernel_Y_endp, (word) (parent))
/*}}}*/

/*{{{  the tests */
typedef struct _ktest_t {
	const char *name;
	const occam_label_t *entry;	/* the top-level process */
	int slice_us;			/* the time slice that the host gives the scheduler; 0: none */
	int error_mode;			/* 0: an error ends the program; 1: it stops the process */
	void (*prepare) (void);		/* host: before the kernel is started */
	int (*waiting) (void);		/* host: the scheduler waits for an event.  Signals what the
					 * test wants and returns non-zero; 0: there is nothing to signal */
	int (*sleeping) (void);		/* host: the scheduler waits for a timeout.  Non-zero: the test
					 * has signalled an event, do not sleep */
	void (*finish) (int status);	/* host: the program is about to end with STATUS */
} ktest_t;

extern const ktest_t chan_tests[], par_tests[], alt_tests[], timer_tests[];
extern const ktest_t bcall_tests[], mobile_tests[], error_tests[], sched_tests[];
/*}}}*/
/*{{{  the host (main.c) */
/* how often ccsp_wasm_run () has returned each status, and how long the host has slept */
extern int host_status_count[3];
extern long long host_slept_us;
/* how often the host has called ccsp_wasm_run (), the call in progress included */
extern int host_runs;
/* the longest time in microseconds that a call of ccsp_wasm_run () has taken since a test
 * last set host_longest_run_us to 0; host_longest_run () includes the call in progress */
extern long long host_longest_run_us;
extern long long host_longest_run (void);
/* processes to put on the run queue when the kernel is started, linked through their Link words */
extern word *host_first_processes;
/* the time in microseconds: from the clock that does not jump, and the time of day */
extern long long host_time_us (void);
extern long long host_wall_us (void);
/* ends the program: the kernel call NAME has written the word below its caller's workspace pointer */
extern void host_kx_failed (const char *name);
/* the events that the tests use */
#define EV_ONE		CCSP_WASM_EV_USER
#define EV_TWO		(CCSP_WASM_EV_USER << 1)
/*}}}*/

#endif /* !KTEST_HARNESS_H */
