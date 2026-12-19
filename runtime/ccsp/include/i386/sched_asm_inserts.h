/*
 *	IA32 Architecture (GCC specific) Inserts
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
 * This file attempts to isolate as many as possible of the platform 
 * specific features of this package as possible.  The macros have been
 * designed so that it should be easy to port this kernel to a more
 * register based machine fairly easily (eg Alpha, ARM etc).  Note that
 * there are numerous functions in this file labelled such that are no
 * longer used.
 */

#ifndef I386_SCHED_ASM_INSERTS_H
#define I386_SCHED_ASM_INSERTS_H

/* CCSP_KCALL_RETURN_BUMP_BYTES is referenced by K_CALL_HEADER below. */
#include "ccsp_consts.h"

/*{{{  architecture dependent kernel call declarations */
/* No `static`: tranx86 generates direct calls (`call kernel_<name>`)
 * since Phase 1B for i386, so the kernel functions need external
 * linkage.  noinline keeps __builtin_return_address(0) reliable. */
#define _K_CALL_DEFINE(X) \
	__attribute__ ((noinline, regparm(3))) void kernel_##X (word param0, sched_t *sched, word *Wptr)
#define _K_CALL_DEFINE_O(X) \
	__attribute__ ((noinline, regparm(3))) word kernel_##X (word param0, sched_t *sched, word *Wptr)
#define K_CALL_DEFINE_0_0(X) _K_CALL_DEFINE(X)
#define K_CALL_DEFINE_1_0(X) _K_CALL_DEFINE(X)
#define K_CALL_DEFINE_2_0(X) _K_CALL_DEFINE(X)
#define K_CALL_DEFINE_3_0(X) _K_CALL_DEFINE(X)
#define K_CALL_DEFINE_4_0(X) _K_CALL_DEFINE(X)
#define K_CALL_DEFINE_5_0(X) _K_CALL_DEFINE(X)
#define K_CALL_DEFINE_0_1(X) _K_CALL_DEFINE_O(X)
#define K_CALL_DEFINE_1_1(X) _K_CALL_DEFINE_O(X)
#define K_CALL_DEFINE_2_1(X) _K_CALL_DEFINE_O(X)
#define K_CALL_DEFINE_3_1(X) _K_CALL_DEFINE_O(X)
/* i386 keeps the legacy multi-output convention: 1st output via word
 * return, additional outputs via sched->cparam[].  Phase 1D Stage 2's
 * extra_out parameter is only applied to 64-bit targets where the
 * calling convention can absorb the extra register-passed argument
 * cleanly without modifying tranx86's i386 stack-arg handling. */
#define K_CALL_DEFINE_2_3(X) _K_CALL_DEFINE_O(X)
#define K_CALL_DEFINE_3_3(X) _K_CALL_DEFINE_O(X)

#define K_CALL_PTR(X) \
	((void *) (kernel_##X))

#define K_CALL_HEADER \
	__attribute__ ((unused)) \
	unsigned int return_address = ((unsigned int) __builtin_return_address (0)) \
		+ CCSP_KCALL_RETURN_BUMP_BYTES;
#define K_CALL_PARAM(N) \
	((N) == 0 ? param0 : sched->cparam[(N) - 1])
/*}}}*/

/*{{{  debugging support */
#define LOAD_ESP(X) \
	__asm__ __volatile__ ("		\n"	\
		"	movl %%esp, %0	\n" 	\
		: "=g" (X)			\
	)
#define SAVE_EIP(X) \
	__asm__ __volatile__ ("		\n"	\
		"	call $0f	\n"	\
		"0:	popl %0		\n"	\
		: "=g" (X)			\
	)
/*}}}*/

/*{{{  tracing support */
#ifdef CHECKING_MODE
#define TRACE_RETURN(addr)	\
	do { 						\
		sched->mdparam[8] = (word) Wptr;	\
		sched->mdparam[9] = (word) (addr);	\
		SAVE_EIP (sched->mdparam[11]);		\
	} while (0)
#else
#define	TRACE_RETURN(addr)	do { } while (0)
#endif /* CHECKING_MODE */
/*}}}*/

/*{{{  _K_SETGLABEL - internal global label define for inside asm blocks */
#define LABEL_ALIGN ".p2align 4	\n"
#ifndef NO_ASM_TYPE_DIRECTIVE
#define LABEL_TYPE(P,X) ".type "#P""#X", @function \n"
#else
#define LABEL_TYPE(P,X) 
#endif

#define _K_SETGLABEL(X) \
	LABEL_ALIGN \
	LABEL_TYPE(_,X) \
	".globl _"#X"	\n" \
	"	_"#X":	\n" \
	"	"#X":	\n"

#define _K_SETGGLABEL(X) \
	LABEL_ALIGN \
	LABEL_TYPE(_,X) \
	".globl _"#X"	\n" \
	"	_"#X":	\n" \
	LABEL_TYPE( ,X) \
	".globl "#X"	\n" \
	"	"#X":	\n"
/*}}}*/

/*{{{  outgoing entry-point macros*/
#define _SET_RETURN_ADDRESS(R) \
	((word *) sched->stack)[-1] = (word) (R)

#define K_ZERO_OUT() \
	return
#define K_ZERO_OUT_JUMP(R) \
	do { \
		_SET_RETURN_ADDRESS (R);\
		K_ZERO_OUT ();		\
	} while (0)
/* ccsp_restore_context: kernel->user transition (Phase 2.5B).
 *
 * Loads the runtime registers from the saved per-process context
 * `_w` and jumps to its resume Iptr, never returning.  Internally
 * dispatches via ccsp_dispatch_process (extracted in Phase 2 to
 * i386_cif.S), which sets ebp=Wptr, esi=sched (via the cdecl arg
 * pop), restores esp from sched->stack and jumps to PROC_DESC(_w)->iptr.
 *
 * Stage 3D will move the resume Iptr out of PROC_DESC(_w)->iptr
 * (currently aliased onto _w[-1]) and into a separately-allocated
 * per-process descriptor, but the API stays the same.
 *
 * Replaces the legacy K_ZERO_OUT_JRET() macro at all reschedule
 * sites in sched.c.  Takes its arguments explicitly rather than
 * capturing `sched`/`Wptr` from the surrounding scope.
 */
extern void ccsp_dispatch_process (sched_t *sched, word *Wptr) __attribute__((noreturn));
#define ccsp_restore_context(_s, _w) \
	do { \
		TRACE_RETURN (PROC_DESC(_w)->iptr); \
		ccsp_dispatch_process ((_s), (_w)); \
	} while (0)

#define K_ONE_OUT(A) \
	return ((word) (A))
#define K_ONE_OUT_JUMP(R,A) \
	do { \
		_SET_RETURN_ADDRESS (R);\
		K_ONE_OUT (A);		\
	} while (0)

/* i386 keeps the legacy K_TWO_OUT / K_THREE_OUT convention: 1st
 * output via return value, additional outputs via sched->cparam[]. */
#define K_TWO_OUT(A,B) \
	do { \
		sched->cparam[0] = (word) (B);	\
		K_ONE_OUT (A);			\
	} while (0)

#define K_THREE_OUT(A,B,C) \
	do { \
		sched->cparam[0] = (word) (B); 	\
		sched->cparam[1] = (word) (C); 	\
		K_ONE_OUT (A);			\
	} while (0)
/*}}}*/

/*{{{  dispatch */
/*
 * On this architecture the scheduler and ccsp_restore_context () do not
 * return: they switch to the next process themselves.  An architecture
 * that cannot do that (WebAssembly) makes them return a value that says
 * which process continues, and its versions of the following macros pass
 * that value down to the code that called the kernel.  Here each of them
 * is just the statement it stands for; wasm32/sched_asm_inserts.h
 * describes them one by one.
 */
#define K_DISPATCH_NORETURN			NO_RETURN
#define K_DISPATCH(call)			call
#define K_DISPATCH_DONE()			return
#define K_DISPATCH_CALLER()			return
#define K_DEFER_RESTORE(s, w)			ccsp_restore_context (s, w)
#define K_RESTORE_IF(s, w, call)		call
#define K_DEFER_SCHEDULE(s)			kernel_scheduler (s)
#define K_SCHEDULE_IF_NONE(s, assignment)	assignment
#define K_X_CALL_MAY_STOP			ccsp_ignore_errors
/*}}}*/

/*{{{  scheduler */
/* what the scheduler does at the top of its loop, when it has nothing to
 * run, and when the program has asked to end */
#define K_SCHED_POLL(s, call)			call
#define K_SCHED_PAUSE(s)			ccsp_safe_pause (s)
#define K_SHUTDOWN_REQUESTED(s)			ccsp_kernel_exit (0, 0)
#define K_SHUTDOWN_IDLE()			_exit (0)
/*}}}*/

/*{{{  entry and label functions */
/* K_ENTRY: kernel boot dispatch (Phase 2).
 * Calls the noreturn ccsp_kernel_enter helper in i386_cif.S, which
 * switches esp to the kernel stack and tail-jumps to `init` with the
 * regparm(3) runtime convention init(stack, Fptr, Wptr). */
extern void ccsp_kernel_enter (void *init, void *stack, word *Wptr, word *Fptr) __attribute__((noreturn));
#define K_ENTRY(init,stack,Wptr,Fptr) \
	ccsp_kernel_enter ((void *)(init), (void *)(stack), (word *)(Wptr), (word *)(Fptr))
/*}}}*/

/*{{{  CIF helpers */
/* K_CIF_BCALLN removed in Phase 2: ccsp_cif_bcalln_stub in entry.c
 * now does the dispatch in C using a switch on argc with typed
 * function pointers. */
/* K_CIF_ENDP_RESUME removed in Phase 2: kernel_CIF_endp_resume_stub
 * now returns &ccsp_cif_endp_resume_label directly (defined in
 * i386_cif.S).  No inline-asm dance needed. */
/* K_CIF_PROC / K_CIF_PROC_IND removed in Phase 2.
 * kernel_CIF_proc_stub and kernel_CIF_light_proc_stub now return the
 * addresses of ccsp_cif_proc_stub_label / ccsp_cif_light_proc_stub_label
 * directly (defined in i386_cif.S).  No inline-asm dance needed. */
/*}}}*/

#endif /* I386_SCHED_ASM_INSERTS */

