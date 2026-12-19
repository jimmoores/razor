/*
 *	WebAssembly (wasm32) Architecture Inserts
 *	Copyright (C) 2008  Carl Ritson <cgr@kent.ac.uk>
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
 * This file is the WebAssembly counterpart of the files of the same name
 * for the machine architectures, and it differs from them in one
 * fundamental way.
 *
 * WebAssembly has no computed jump, no access to return addresses and no
 * way to switch stacks, so neither the kernel nor occam code can "jump
 * to" a process.  Every transfer of control is a value instead, a
 * disposition (ccsp_kdisp_t, see ccsp_wasm.h): "continue the process
 * whose workspace pointer is W at code address I".  A kernel call
 * RETURNS the disposition of the process that is to run next:
 *
 *   - its caller's own continuation, K_DISP (Wptr, return_address), when
 *     the call returns "in line" (K_ZERO_OUT, K_ONE_OUT, ...);
 *   - another process's, when the caller was descheduled: whatever the
 *     scheduler function returned;
 *   - K_DISP_HOST when nothing can run, or the time slice is used up:
 *     control then goes back to whoever called ccsp_wasm_run ().
 *
 * The code that tranx86 generates compares the result with its own
 * continuation and returns anything else to its own caller, until the
 * value reaches the dispatch loop in ccsp_wasm_run (), which makes the
 * transfer.  Nothing of a process is ever kept on the C stack.
 *
 * Where the other architectures have a function that does not return
 * (the scheduler, ccsp_restore_context), this one therefore has a
 * `return', and the kernel source marks every such place with one of the
 * macros of the "dispatch" fold below.
 */

#ifndef WASM32_SCHED_ASM_INSERTS_H
#define WASM32_SCHED_ASM_INSERTS_H

#include <ccsp_wasm.h>

/*{{{  architecture dependent kernel call declarations */
/*
 * Kernel calls receive their inputs as ordinary C arguments (p0 is what
 * the other architectures take from Areg), then the scheduler, the
 * workspace pointer of the calling process and the code address at which
 * that process continues.  Outputs go through ccsp_occam_regs.kout[].
 */
#define _K_CALL_DEFINE_0(X) \
	ccsp_kdisp_t kernel_##X (sched_t *sched, word *Wptr, word return_address)
#define _K_CALL_DEFINE_1(X) \
	ccsp_kdisp_t kernel_##X (word p0, sched_t *sched, word *Wptr, word return_address)
#define _K_CALL_DEFINE_2(X) \
	ccsp_kdisp_t kernel_##X (word p0, word p1, sched_t *sched, word *Wptr, word return_address)
#define _K_CALL_DEFINE_3(X) \
	ccsp_kdisp_t kernel_##X (word p0, word p1, word p2, sched_t *sched, word *Wptr, word return_address)
#define _K_CALL_DEFINE_4(X) \
	ccsp_kdisp_t kernel_##X (word p0, word p1, word p2, word p3, sched_t *sched, word *Wptr, word return_address)
#define _K_CALL_DEFINE_5(X) \
	ccsp_kdisp_t kernel_##X (word p0, word p1, word p2, word p3, word p4, sched_t *sched, word *Wptr, word return_address)
#define K_CALL_DEFINE_0_0(X) _K_CALL_DEFINE_0(X)
#define K_CALL_DEFINE_0_1(X) _K_CALL_DEFINE_0(X)
#define K_CALL_DEFINE_1_0(X) _K_CALL_DEFINE_1(X)
#define K_CALL_DEFINE_1_1(X) _K_CALL_DEFINE_1(X)
#define K_CALL_DEFINE_2_0(X) _K_CALL_DEFINE_2(X)
#define K_CALL_DEFINE_2_1(X) _K_CALL_DEFINE_2(X)
#define K_CALL_DEFINE_2_3(X) _K_CALL_DEFINE_2(X)
#define K_CALL_DEFINE_3_0(X) _K_CALL_DEFINE_3(X)
#define K_CALL_DEFINE_3_1(X) _K_CALL_DEFINE_3(X)
#define K_CALL_DEFINE_3_3(X) _K_CALL_DEFINE_3(X)
#define K_CALL_DEFINE_4_0(X) _K_CALL_DEFINE_4(X)
#define K_CALL_DEFINE_5_0(X) _K_CALL_DEFINE_5(X)

/* K_CALL_PTR is not defined: a kernel call has no code address that a
 * process could be resumed at (code addresses are occam_label_t's) */

/* the return address is a parameter: there is nothing to capture */
#define K_CALL_HEADER

#define K_CALL_PARAM_0 p0
#define K_CALL_PARAM_1 p1
#define K_CALL_PARAM_2 p2
#define K_CALL_PARAM_3 p3
#define K_CALL_PARAM_4 p4
#define K_CALL_PARAM(N) K_CALL_PARAM_##N
/*}}}*/

/*{{{  debugging support */
/* the pointer of the C stack in linear memory; there is no way to find
 * out where a function was called from, so SAVE_EIP is not defined */
#define LOAD_ESP(X) \
	do { \
		(X) = (word) __builtin_frame_address (0); \
	} while (0)
/*}}}*/

/*{{{  tracing support */
#ifdef CHECKING_MODE
#define TRACE_RETURN(addr)	\
	do { 						\
		sched->mdparam[8] = (word) Wptr;	\
		sched->mdparam[9] = (word) (addr);	\
	} while (0)
#else
#define	TRACE_RETURN(addr)	do { } while (0)
#endif /* CHECKING_MODE */
/*}}}*/

/*{{{  outgoing entry-point macros*/
#define K_ZERO_OUT() \
	return K_DISP (Wptr, return_address)
#define K_ZERO_OUT_JUMP(R) \
	return K_DISP (Wptr, (R))

/* ccsp_restore_context: continue the process `_w' where it left off */
#define ccsp_restore_context(_s, _w) \
	do { \
		TRACE_RETURN (PROC_DESC(_w)->iptr); \
		return K_DISP ((_w), PROC_DESC(_w)->iptr); \
	} while (0)

#define K_ONE_OUT(A) \
	do { \
		ccsp_occam_regs.kout[0] = (word) (A);	\
		K_ZERO_OUT ();				\
	} while (0)
#define K_ONE_OUT_JUMP(R,A) \
	do { \
		ccsp_occam_regs.kout[0] = (word) (A);	\
		K_ZERO_OUT_JUMP (R);			\
	} while (0)

#define K_TWO_OUT(A,B) \
	do { \
		ccsp_occam_regs.kout[0] = (word) (A);	\
		ccsp_occam_regs.kout[1] = (word) (B);	\
		K_ZERO_OUT ();				\
	} while (0)

#define K_THREE_OUT(A,B,C) \
	do { \
		ccsp_occam_regs.kout[0] = (word) (A);	\
		ccsp_occam_regs.kout[1] = (word) (B);	\
		ccsp_occam_regs.kout[2] = (word) (C);	\
		K_ZERO_OUT ();				\
	} while (0)
/*}}}*/

/*{{{  dispatch */
/*
 * The scheduler, and the kernel functions that end by entering it or by
 * continuing a process, have the result type K_DISPATCH_T (defined in
 * ccsp_types.h): here they return a disposition, on the machine
 * architectures they are `void' and the transfer happens inside them.
 * The macros below stand at every place in the kernel source where the
 * two differ.
 */

/* the scheduler function returns */
#define K_DISPATCH_NORETURN

/* K_DISPATCH (call): CALL, a call of a K_DISPATCH_T function, decides
 * which process runs next; the calling function ends here */
#define K_DISPATCH(call) \
	return call
/* K_DISPATCH_DONE (): the `return' that follows a K_DISPATCH in a `void'
 * function on the architectures where the call is not one already */
#define K_DISPATCH_DONE()
/* K_DISPATCH_CALLER (): in a K_DISPATCH_T helper that finds nothing to
 * dispatch: the kernel call that called it carries on to its own end (a
 * plain `return' on the other architectures; here the helper returns that
 * call's disposition, the calling process at its return address) */
#define K_DISPATCH_CALLER() \
	K_ZERO_OUT ()

/*
 * Helpers that have a result of their own (the ALT enabling functions are
 * `bool', the two rescheduling helpers return a workspace pointer) cannot
 * return a disposition.  They report the transfer to their caller, which
 * makes it:
 *
 * K_DEFER_RESTORE (s, w), in a `bool' helper that would continue the
 * process W: the helper returns true instead (it returns true on no
 * other path when it was asked to jump), and the call is written
 * K_RESTORE_IF (s, w, call).
 *
 * K_DEFER_SCHEDULE (s), in a helper that would enter the scheduler: the
 * helper returns NotProcess_p instead (never a process), and the
 * assignment of its result is written K_SCHEDULE_IF_NONE (s, assignment).
 */
#define K_DEFER_RESTORE(s, w) \
	return true
#define K_RESTORE_IF(s, w, call) \
	do { \
		if (call) { \
			ccsp_restore_context ((s), (w)); \
		} \
	} while (0)
#define K_DEFER_SCHEDULE(s) \
	return NotProcess_p
#define K_SCHEDULE_IF_NONE(s, assignment) \
	do { \
		if ((assignment) == NotProcess_p) { \
			return kernel_scheduler (s); \
		} \
	} while (0)

/* K_X_CALL_MAY_STOP: may a kernel call whose name starts with X_ take its
 * caller off the processor when it hits an error in STOP mode?  Not here:
 * the caller of an X_ call ignores the disposition, so the process would
 * simply carry on.  Such errors always end the program. */
#define K_X_CALL_MAY_STOP	false
/*}}}*/

/*{{{  scheduler */
/*
 * The scheduler never blocks and never runs for longer than its host
 * allows.  The functions used here are at the end of kernel/sched.c.
 */

/* K_SCHED_POLL (s, call): top of the scheduler loop, no process selected.
 * Deliver the events the host has signalled, count the scheduling
 * decision, and from time to time look at the clock: timers may have
 * expired, and the time slice may be over, in which case the scheduler
 * returns to the host once the run has continued a process (every
 * process is on some queue at this point).  The functions of the calls
 * delivered here can take any time: when they have taken long enough,
 * the count runs down at once (ccsp_wasm_bcall_returned ()). */
#define K_SCHED_POLL(s, call) \
	do { \
		call; \
		if (unlikely (bsyscalls_events != 0)) { \
			bsyscalls_deliver_events (); \
		} \
		if (unlikely (--ccsp_occam_regs.tick <= 0) && wasm_look_at_clock (s)) { \
			wasm_status = CCSP_WASM_RUNNABLE; \
			return K_DISP_HOST; \
		} \
	} while (0)

/* K_SCHED_PAUSE (s): the scheduler has nothing to run.  Where the other
 * architectures block until a signal arrives, this one returns to the
 * host, unless an event or an expired timer has made something runnable
 * in the meantime, or events that parked calls wait for are still to be
 * delivered and the time slice is not over.  When the program has asked
 * to end, it ends it. */
#define K_SCHED_PAUSE(s) \
	do { \
		if (wasm_pause (s)) { \
			return K_DISP_HOST; \
		} \
	} while (0)

/* K_SHUTDOWN_REQUESTED (s): the program has asked to end (the shutdown
 * flag is set).  The requesting process is taken off the processor for
 * good and the others run on until none can: the processes that carry
 * the program's output empty their channels that way.  The program then
 * ends, without waiting for processes that wait for a timeout or an
 * event (K_SHUTDOWN_IDLE, K_SCHED_PAUSE). */
#define K_SHUTDOWN_REQUESTED(s) \
	return kernel_scheduler (s)
/* K_SHUTDOWN_IDLE (): nothing can run and shutdown was requested: end the
 * program through the exit handler (which flushes buffered output) */
#define K_SHUTDOWN_IDLE() \
	ccsp_kernel_exit (0, 0)
/*}}}*/

/*{{{  entry and label functions */
/* K_ENTRY: kernel boot.  There is no stack to switch to: the
 * initialisation call INIT (kernel_Y_rtthreadinit) is an ordinary call,
 * which returns the disposition of the first process, and
 * ccsp_wasm_boot () keeps that for the first ccsp_wasm_run ().  STACK is
 * the memory for the scheduler structure. */
extern void ccsp_wasm_boot (ccsp_kdisp_t first);
#define K_ENTRY(init,stack,Wptr,Fptr) \
	ccsp_wasm_boot ((init) ((word) (stack), (sched_t *) (Fptr), (word *) (Wptr), 0))
/*}}}*/

#endif /* WASM32_SCHED_ASM_INSERTS */
