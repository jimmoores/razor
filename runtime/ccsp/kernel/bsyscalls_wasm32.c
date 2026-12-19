/*
 *	bsyscalls_wasm32.c
 *	Blocking system calls (WebAssembly version)
 *	Copyright (C) 2000-2005 Fred Barnes <frmb@kent.ac.uk>
 *	          (C) 2007	Carl Ritson <cgr@kent.ac.uk>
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
 *	The interface is that of bsyscalls.c, which hands every call to a
 *	thread.  Here there are no threads: the function of a blocking call
 *	(a B. or BX. external) is run at once, on the scheduler's own stack,
 *	and must not block.  It either finishes, or asks to be called again
 *	when the host signals one of a set of events
 *	(ccsp_wasm_bcall_wait (), see ccsp_wasm.h); its process is parked in
 *	the meantime and the other processes run.
 *
 *	The kill word of a BX. call has the same values as in bsyscalls.c:
 *	0 when idle, the address of the job while its call is dispatched or
 *	parked, 1 when a kill was requested and no call was there to take it.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

/*{{{  includes*/
#include <stdio.h>

#include <kernel.h>
#include <arch/asm_ops.h>
#include <arch/atomics.h>
#include <rts.h>
#include <bsyscalls_if.h>
#include <process_desc.h>
/*}}}*/
/*{{{  private data*/
/* the parked calls, oldest first, linked through their `next' fields */
static bsc_batch_t	*parked_fptr;
static bsc_batch_t	*parked_bptr;
static int		parked;

/* the call whose function is being executed, if any */
static bsc_batch_t	*running;
static bool		running_again;		/* not for the first time */
static bool		running_wait;		/* it has asked to be parked */
static bool		running_killed;		/* it was killed while it ran */
/*}}}*/
/*{{{  public data*/
/* the events the host has signalled since the last delivery */
unsigned int bsyscalls_events;
/*}}}*/
/*{{{  prototypes*/
extern void schedule_batch (batch_t *);
/*}}}*/

/*{{{  int bsyscalls_create_clones (void)*/
/*
 *	initialises blocking calls (there are no clones to create)
 *	Returns 0 on success, -1 on failure
 */
int bsyscalls_create_clones (void)
{
	parked_fptr	= NULL;
	parked_bptr	= NULL;
	parked		= 0;
	running		= NULL;
	bsyscalls_events = 0;

	return 0;
}
/*}}}*/
/*{{{  void bsyscalls_destroy_clones (void)*/
void bsyscalls_destroy_clones (void)
{
	return;
}
/*}}}*/
/*{{{  static void bsc_park (bsc_batch_t *job)*/
/*
 *	adds a call to the end of the list of parked calls
 */
static void bsc_park (bsc_batch_t *job)
{
	job->next = NULL;
	if (parked_fptr == NULL) {
		parked_fptr = job;
	} else {
		parked_bptr->next = job;
	}
	parked_bptr = job;
	parked++;
}
/*}}}*/
/*{{{  static bool bsc_unpark (bsc_batch_t *job)*/
/*
 *	removes a call from the list of parked calls,
 *	returns false if it is not there
 */
static bool bsc_unpark (bsc_batch_t *job)
{
	bsc_batch_t *prev = NULL;
	bsc_batch_t *j;

	for (j = parked_fptr; j != NULL && j != job; j = j->next) {
		prev = j;
	}
	if (j == NULL) {
		return false;
	}

	if (prev == NULL) {
		parked_fptr = job->next;
	} else {
		prev->next = job->next;
	}
	if (parked_bptr == job) {
		parked_bptr = prev;
	}
	job->next = NULL;
	parked--;

	return true;
}
/*}}}*/
/*{{{  static void bsc_complete (bsc_batch_t *job)*/
/*
 *	the call is over (its function has finished, was never called, or
 *	will not be called again): makes the process runnable at its return
 *	address.  This is what bsc_cleanup_job () does in bsyscalls.c.
 */
static void bsc_complete (bsc_batch_t *job)
{
	{
		unsigned int current = (unsigned int) job->desc->priofinity;
		unsigned int cur_affinity = PHasAffinity (current) ? PAffinity (current) : 0;
		unsigned int enabled = att_val (&enabled_threads);
		if (cur_affinity != 0 && (cur_affinity & ~enabled) == 0) {
			/* Process has valid explicit affinity (e.g. from SETAFF):
			 * preserve affinity bits; only update priority. */
			job->desc->priofinity = (word) BuildPriofinity (
				cur_affinity, PPriority (job->priofinity));
		} else {
			job->desc->priofinity = job->priofinity;
		}
	}
	job->desc->iptr = job->bsc.iptr;

	if (job->bsc.adjust != 0) {
		atw_set ((word *) job->bsc.ws_arg[-1], 0);
	}

	/* through the scheduler's mail, like a call that a thread has
	 * completed: the process goes to the back of the run queue */
	schedule_batch ((batch_t *) job);
}
/*}}}*/
/*{{{  static void bsc_run (bsc_batch_t *job, bool again)*/
/*
 *	executes the function of a call, then parks or completes the call.
 *	Every call of a function, whether it is dispatched or delivered,
 *	comes through here, and the function may take any time: the
 *	scheduler is told when it has returned, and looks at the clock.
 */
static void bsc_run (bsc_batch_t *job, bool again)
{
	running		= job;
	running_again	= again;
	running_wait	= false;
	running_killed	= false;
	job->bsc.events	= 0;

	job->bsc.func ((word *) job->bsc.ws_arg);

	running = NULL;
	ccsp_wasm_bcall_returned ();

	if (running_wait && !running_killed) {
		bsc_park (job);
	} else {
		bsc_complete (job);
	}
}
/*}}}*/
/*{{{  void bsyscall_dispatch (bsc_batch_t *job)*/
/*
 *	Dispatches a blocking system call
 */
void bsyscall_dispatch (bsc_batch_t *job)
{
	job->bsc.thread = 0;
	job->bsc.events = 0;

	if (job->bsc.adjust != 0) {
		word *kill, temp;

		job->bsc.ws_arg = job->bsc.ws_arg + job->bsc.adjust;
		kill = (word *) job->bsc.ws_arg[-1];

		temp = atw_swap (kill, (word) job);
		if (!(temp == 0 || temp == 2)) {
			/* killed before it was dispatched: the function is
			 * not called and the process carries on */
			bsc_complete (job);
			return;
		}
	}

	bsc_run (job, false);
}
/*}}}*/
/*{{{  int bsyscall_kill (word *ptr)*/
/*
 *	terminates a blocking system call
 */
int bsyscall_kill (word *ptr)
{
	bsc_batch_t 	*job;
	word 		temp;
	int 		result;

	temp = atw_swap (ptr, 1);
	switch (temp) {
		case 0: /* job hasn't started yet */
			result = -1;
			break;
		case 1: /* termination already started */
			result = 0;
			break;
		case 2: /* call has already terminated */
			atw_set (ptr, 0);
			result = 1;
			break;
		default:
			job = (bsc_batch_t *) temp;
			if (job == running) {
				/* the kill comes from inside the call's own
				 * function, which cannot be interrupted: the
				 * call ends when the function returns, even
				 * if it asks to be parked */
				running_killed = true;
			} else if (bsc_unpark (job)) {
				/* the function is not called again */
				bsc_complete (job);
			}
			/* (anything else in the word is not a call: the word
			 * now says that a kill was requested, and the next
			 * call dispatched on it takes that) */
			result = 0;
			break;
	}

	return result;
}
/*}}}*/
/*{{{  void _killcall (word *w)*/
/*
 * 	Legacy support for occam:
 *	PROC C.killcall (CHAN OF INT c, INT status)
 */
void _killcall (word *w)
{
	word	*ptr 	= (word *)(w[0]);
	word	*result = (word *)(w[1]);

	*result = (word) bsyscall_kill (ptr);
}
/*}}}*/
/*{{{  int bsyscalls_pending (void)*/
/*
 *	int bsyscalls_pending (void)
 *	Returns number of calls currently parked
 */
int bsyscalls_pending (void)
{
	return parked;
}
/*}}}*/
/*{{{  void bsyscalls_deliver_events (void)*/
/*
 *	Called by the scheduler, between processes: takes the events that
 *	have been signalled and calls the function of every call again
 *	that is parked at this moment and waits for one of them.  A call
 *	that parks itself again waits for the next delivery, and so does an
 *	event that one of the functions signals.  When a parked call waits
 *	for such an event, the scheduler makes that delivery before it gives
 *	the processor back to its host, unless the time slice is over: the
 *	next run of the scheduler then makes it at its start (wasm_pause ()
 *	in sched.c).
 */
void bsyscalls_deliver_events (void)
{
	unsigned int events = bsyscalls_events;
	int n;

	bsyscalls_events = 0;

	/* once round the list: every call is taken from the front, and put
	 * back at the end unless it completes, which keeps the order */
	for (n = parked; n > 0 && parked_fptr != NULL; n--) {
		bsc_batch_t *job = parked_fptr;

		bsc_unpark (job);
		if (job->bsc.events & events) {
			bsc_run (job, true);
		} else {
			bsc_park (job);
		}
	}
}
/*}}}*/

/*{{{  void ccsp_wasm_bcall_wait (unsigned int events)*/
/*
 *	called by the function of a blocking call before it returns:
 *	park the call until one of EVENTS is signalled
 */
void ccsp_wasm_bcall_wait (unsigned int events)
{
	if (running == NULL) {
		BMESSAGE ("ccsp_wasm_bcall_wait () called outside a blocking call.\n");
		ccsp_kernel_exit (1, 0);
	}

	/* a function that asks twice waits for either */
	running->bsc.events |= events;
	running_wait = true;
}
/*}}}*/
/*{{{  int ccsp_wasm_bcall_retry (void)*/
/*
 *	non-zero when the function of a blocking call is being called again
 *	after it has been parked
 */
int ccsp_wasm_bcall_retry (void)
{
	return (running != NULL && running_again) ? 1 : 0;
}
/*}}}*/
/*{{{  void ccsp_wasm_event (unsigned int events)*/
/*
 *	called by the host, at any time: signals events.  They are only
 *	recorded here; the scheduler delivers them when no process is in
 *	the middle of a kernel call.
 */
void ccsp_wasm_event (unsigned int events)
{
	bsyscalls_events |= events;
}
/*}}}*/
/*{{{  unsigned int ccsp_wasm_waiting (void)*/
/*
 *	returns the union of the events that parked calls are waiting for
 */
unsigned int ccsp_wasm_waiting (void)
{
	unsigned int events = 0;
	bsc_batch_t *job;

	for (job = parked_fptr; job != NULL; job = job->next) {
		events |= job->bsc.events;
	}

	return events;
}
/*}}}*/
