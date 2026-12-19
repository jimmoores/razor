/*
 *	mobile.c -- tests of the CCSP kernel for WebAssembly: forked
 *	processes, barriers, semaphores, mobile data, and what a host
 *	allocates before it starts the kernel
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

#include "harness.h"

#define INT_ARRAY	MT_MAKE_ARRAY_TYPE (1, MT_MAKE_NUM (MT_NUM_INT32))
/* a mobile array of INTs: its elements, and its dimension */
#define ELEMENTS(a)	((word *) ((word *) (a))[0])
#define DIMENSION(a)	(((word *) (a))[1])

/*{{{  fork-sync-*: forked processes and the barrier that waits for them */
/*
 *	PROC worker (VAL INT id, MOBILE []INT data)
 *	  SEQ
 *	    ...
 *	    RESCHEDULE ()
 *	    ...
 *	:
 *
 *	as the body of a forked process: it has a workspace of its own from
 *	PROC_ALLOC, in which it runs FORK_BELOW words up, holds a reference
 *	to the barrier of the FORKING block, and releases both at its end.
 */
#define FORK_WORDS	16
#define FORK_BELOW	8

DECLARE_PROC (P_forked);
static OCCAM_PROC (P_forked)
{
	PROC_BEGIN (P_forked);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: id; 1: the fork barrier; 2: data */
	printf ("forked %d: starts\n", (int) Wptr[0]);
	if (Wptr[2] != 0) {
		printf ("forked %d: has been given an array of %d elements, the first is %d\n",
				(int) Wptr[0], (int) DIMENSION (Wptr[2]), (int) ELEMENTS (Wptr[2])[0]);
		KX (kernel_X_mt_release, Wptr[2]);
	}
	KY0 (1, kernel_Y_pause);
L1:
	printf ("forked %d: ends\n", (int) Wptr[0]);
	KX (kernel_X_mt_release, Wptr[1]);
	KEND (kernel_Y_proc_end, (word) &Wptr[-FORK_BELOW]);
}

/*
 *	FORKING
 *	  SEQ i = 1 FOR 2
 *	    FORK worker (i, empty)
 *	-- the block ends when both have ended
 */
DECLARE_PROC (P_fork_wait);
static OCCAM_PROC (P_fork_wait)
{
	PROC_BEGIN (P_fork_wait);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); NO_SUCH_LABEL; }
L0:
	/* word 0: the fork barrier; 1: the workspace of the process being forked; 2: i */
	Wptr -= 4;
	KX (kernel_X_mt_alloc, MT_MAKE_BARRIER (MT_BARRIER_FORKING), 0);
	Wptr[0] = KOUT (0);
	Wptr[2] = 1;
L1:
	KX (kernel_X_proc_alloc, 0, FORK_WORDS);
	Wptr[1] = KOUT (0);
	KX (kernel_X_proc_param, FORK_BELOW, Wptr[1], Wptr[2]);
	KX (kernel_X_proc_mt_copy, FORK_BELOW + 1, Wptr[1], Wptr[0]);
	KX (kernel_X_proc_param, FORK_BELOW + 2, Wptr[1], 0);
	KY (2, kernel_Y_proc_start, FORK_BELOW, Wptr[1], LA_OF (P_forked, 0));
L2:
	Wptr[2]++;
	if (Wptr[2] <= 2) {
		goto L1;
	}
	printf ("main: has forked two processes and waits for them\n");
	KY (3, kernel_Y_mt_sync, Wptr[0]);
L3:
	printf ("main: both have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}

/*
 *	MOBILE []INT data:
 *	SEQ
 *	  data := MOBILE [3]INT
 *	  data[0] := 31
 *	  FORKING
 *	    SEQ
 *	      FORK worker (1, data)		-- data moves to the process
 *	      RESCHEDULE ()
 *	      RESCHEDULE ()
 *	      -- the forked process has ended: the block ends at once
 *
 *	(the PAR is there to show that: its other process does not get to
 *	run before the block has ended)
 */
DECLARE_PROC (P_fork_last);
static OCCAM_PROC (P_fork_last)
{
	PROC_BEGIN (P_fork_last);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: the fork barrier; 4: the workspace of the forked process; 5: other; 6: data */
	Wptr -= 8;
	KX (kernel_X_mt_alloc, INT_ARRAY, 3);
	Wptr[6] = KOUT (0);
	DIMENSION (Wptr[6]) = 3;
	ELEMENTS (Wptr[6])[0] = 31;

	KX (kernel_X_mt_alloc, MT_MAKE_BARRIER (MT_BARRIER_FORKING), 0);
	Wptr[3] = KOUT (0);
	KX (kernel_X_proc_alloc, 0, FORK_WORDS);
	Wptr[4] = KOUT (0);
	KX (kernel_X_proc_param, FORK_BELOW, Wptr[4], 1);
	KX (kernel_X_proc_mt_copy, FORK_BELOW + 1, Wptr[4], Wptr[3]);
	KX (kernel_X_proc_mt_move, FORK_BELOW + 2, Wptr[4], (word) &Wptr[6]);
	printf ("main: the array has moved to the process to be forked: %s\n", (Wptr[6] == 0) ? "yes" : "NO");
	KY (1, kernel_Y_proc_start, FORK_BELOW, Wptr[4], LA_OF (P_forked, 0));
L1:
	KY0 (2, kernel_Y_pause);
L2:
	KY0 (3, kernel_Y_pause);
L3:
	Wptr[5] = 0;
	PAR_BEGIN (2, 7);
	PAR_START (4, &Wptr[-64], 6);
L4:
	printf ("main: the forked process has ended; the end of the FORKING block\n");
	KY (5, kernel_Y_mt_sync, Wptr[3]);
L5:
	printf ("main: continues at once: %s\n", (Wptr[5] == 0) ? "yes" : "NO");
	PAR_END (&Wptr[0]);
L6:
	Wptr[64 + 5] = 1;
	PAR_END (&Wptr[64]);
L7:
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  fork-malloc: a process in a workspace from MALLOC, which it releases itself */
DECLARE_PROC (P_fork_malloc);
static OCCAM_PROC (P_fork_malloc)
{
	PROC_BEGIN (P_fork_malloc);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); NO_SUCH_LABEL; }
L0:
	/* word 0: x; 1: done; 2: the workspace */
	Wptr -= 4;
	Wptr[1] = NotProcess_p;
	KX (kernel_X_malloc, 64 * sizeof (word));
	Wptr[2] = KOUT (0);
	((word *) Wptr[2])[32 + 1] = (word) &Wptr[1];
	KY (1, kernel_Y_startp, (word) &((word *) Wptr[2])[32], LA (3) - LA (1));
L1:
	KY (2, kernel_Y_in32, (word) &Wptr[1], (word) &Wptr[0]);
L2:
	printf ("main: the process has sent %d\n", (int) Wptr[0]);
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
L3:
	/* the process, 32 words up in its workspace: word 0: a value; 1: done */
	printf ("process: runs\n");
	Wptr[0] = 12;
	KY (4, kernel_Y_out32, Wptr[1], (word) &Wptr[0]);
L4:
	printf ("process: releases its workspace and ends\n");
	KEND (kernel_Y_mreleasep, (word) -32);
}
/*}}}*/
/*{{{  barrier-full: a mobile barrier */
/*
 *	MOBILE BARRIER b:
 *	SEQ
 *	  b := MOBILE BARRIER
 *	  PAR
 *	    SEQ					-- P1
 *	      SYNC b
 *	      ...  enrolls another process and resigns it again
 *	      SYNC b
 *	    SEQ					-- P2, with a reference of its own
 *	      SYNC b
 *	      SYNC b
 *	    SYNC b				-- P3, the same
 */
DECLARE_PROC (P_barrier);
static OCCAM_PROC (P_barrier)
{
	PROC_BEGIN (P_barrier);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: b */
	Wptr -= 4;
	KX (kernel_X_mt_alloc, MT_MAKE_BARRIER (MT_BARRIER_FULL), 0);
	Wptr[3] = KOUT (0);
	PAR_BEGIN (3, 8);
	/* the other two: word 0: which; 1: b (a clone, which enrols the process); 2: the workspace of main */
	KX (kernel_X_mt_clone, Wptr[3]);
	Wptr[-64 + 0] = 2;
	Wptr[-64 + 1] = KOUT (0);
	Wptr[-64 + 2] = (word) Wptr;
	PAR_START (1, &Wptr[-64], 5);
L1:
	KX (kernel_X_mt_clone, Wptr[3]);
	Wptr[-128 + 0] = 3;
	Wptr[-128 + 1] = KOUT (0);
	Wptr[-128 + 2] = (word) Wptr;
	PAR_START (2, &Wptr[-128], 5);
L2:
	printf ("P1: SYNC\n");
	KY (3, kernel_Y_mt_sync, Wptr[3]);
L3:
	printf ("P1: past the barrier\n");
	KX (kernel_X_mt_enroll, 1, Wptr[3]);
	KX (kernel_X_mt_resign, 1, Wptr[3]);
	printf ("P1: SYNC\n");
	KY (4, kernel_Y_mt_sync, Wptr[3]);
L4:
	printf ("P1: past the barrier again\n");
	KX (kernel_X_mt_release, Wptr[3]);
	PAR_END (&Wptr[0]);
L5:
	printf ("P%d: SYNC\n", (int) Wptr[0]);
	KY (6, kernel_Y_mt_sync, Wptr[1]);
L6:
	printf ("P%d: past the barrier\n", (int) Wptr[0]);
	if (Wptr[0] == 3) {
		printf ("P3: gives up its reference\n");
		KX (kernel_X_mt_release, Wptr[1]);
		KEND (kernel_Y_endp, Wptr[2]);
	}
	printf ("P2: SYNC\n");
	KY (7, kernel_Y_mt_sync, Wptr[1]);
L7:
	printf ("P2: past the barrier again\n");
	KX (kernel_X_mt_release, Wptr[1]);
	KEND (kernel_Y_endp, Wptr[2]);
L8:
	printf ("main: all three have ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  fbar: the barrier that lives in a workspace */
/*
 *	Three processes are enrolled.  All three synchronise; P3 resigns;
 *	P1 and P2 synchronise; P1 synchronises once more and P2 resigns.
 */
DECLARE_PROC (P_fbar);
static OCCAM_PROC (P_fbar)
{
	PROC_BEGIN (P_fbar);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10);
		NO_SUCH_LABEL;
	}
L0:
	/* words 0..2: the PAR; 3..6: the barrier */
	Wptr -= 8;
	KX (kernel_X_fbar_init, (word) &Wptr[3]);
	KX (kernel_X_fbar_enroll, 3, (word) &Wptr[3]);
	PAR_BEGIN (3, 10);
	/* the other two: word 0: which; 1: the barrier; 2: the workspace of main */
	Wptr[-64 + 0] = 2;
	Wptr[-64 + 1] = (word) &Wptr[3];
	Wptr[-64 + 2] = (word) Wptr;
	PAR_START (1, &Wptr[-64], 6);
L1:
	Wptr[-128 + 0] = 3;
	Wptr[-128 + 1] = (word) &Wptr[3];
	Wptr[-128 + 2] = (word) Wptr;
	PAR_START (2, &Wptr[-128], 6);
L2:
	printf ("P1: SYNC\n");
	KY (3, kernel_Y_fbar_sync, (word) &Wptr[3]);
L3:
	printf ("P1: past the barrier\n");
	printf ("P1: SYNC\n");
	KY (4, kernel_Y_fbar_sync, (word) &Wptr[3]);
L4:
	printf ("P1: past the barrier again\n");
	printf ("P1: SYNC\n");
	KY (5, kernel_Y_fbar_sync, (word) &Wptr[3]);
L5:
	printf ("P1: past the barrier a third time\n");
	PAR_END (&Wptr[0]);
L6:
	printf ("P%d: SYNC\n", (int) Wptr[0]);
	KY (7, kernel_Y_fbar_sync, Wptr[1]);
L7:
	printf ("P%d: past the barrier\n", (int) Wptr[0]);
	if (Wptr[0] == 3) {
		printf ("P3: resigns\n");
		KX (kernel_X_fbar_resign, 1, Wptr[1]);
		KEND (kernel_Y_endp, Wptr[2]);
	}
	printf ("P2: SYNC\n");
	KY (8, kernel_Y_fbar_sync, Wptr[1]);
L8:
	printf ("P2: past the barrier again\n");
	KY0 (9, kernel_Y_pause);
L9:
	printf ("P2: resigns\n");
	KX (kernel_X_fbar_resign, 1, Wptr[1]);
	KEND (kernel_Y_endp, Wptr[2]);
L10:
	printf ("main: all three have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  sem: a semaphore */
/*
 *	A claims the semaphore when nobody has it, and again when B and C
 *	are waiting for it.
 */
DECLARE_PROC (P_sem);
static OCCAM_PROC (P_sem)
{
	PROC_BEGIN (P_sem);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3, 4: the semaphore */
	Wptr -= 8;
	KX (kernel_X_sem_init, (word) &Wptr[3]);
	PAR_BEGIN (3, 8);
	/* the other two: word 0: the name; 1: the semaphore; 2: the workspace of main */
	Wptr[-64 + 0] = 'B';
	Wptr[-64 + 1] = (word) &Wptr[3];
	Wptr[-64 + 2] = (word) Wptr;
	PAR_START (1, &Wptr[-64], 6);
L1:
	Wptr[-128 + 0] = 'C';
	Wptr[-128 + 1] = (word) &Wptr[3];
	Wptr[-128 + 2] = (word) Wptr;
	PAR_START (2, &Wptr[-128], 6);
L2:
	KY (3, kernel_Y_sem_claim, (word) &Wptr[3]);
L3:
	printf ("A: has the semaphore\n");
	KY0 (4, kernel_Y_pause);
L4:
	printf ("A: releases it and claims it again\n");
	KX (kernel_X_sem_release, (word) &Wptr[3]);
	KY (5, kernel_Y_sem_claim, (word) &Wptr[3]);
L5:
	printf ("A: has the semaphore\n");
	KX (kernel_X_sem_release, (word) &Wptr[3]);
	PAR_END (&Wptr[0]);
L6:
	printf ("%c: claims the semaphore\n", (int) Wptr[0]);
	KY (7, kernel_Y_sem_claim, Wptr[1]);
L7:
	printf ("%c: has the semaphore\n", (int) Wptr[0]);
	KX (kernel_X_sem_release, Wptr[1]);
	KEND (kernel_Y_endp, Wptr[2]);
L8:
	printf ("main: all three have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  mt-lock: the two ends of a shared channel bundle */
/*
 *	A and B are clients: each claims the client end, sends, and
 *	releases it.  S claims the server end and receives twice.
 */
DECLARE_PROC (P_lock);
static OCCAM_PROC (P_lock)
{
	PROC_BEGIN (P_lock);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10); GO (11);
		GO (12); GO (13);
		NO_SUCH_LABEL;
	}
L0:
	/* words 0..2: the PAR; 3: the bundle (the address of its one channel); 4: a value */
	Wptr -= 8;
	KX (kernel_X_mt_alloc, MT_SIMPLE | MT_MAKE_TYPE (MT_CB) | MT_CB_SHARED, 1);
	Wptr[3] = KOUT (0);
	PAR_BEGIN (3, 13);
	/* the other two: word 0: a value; 1: the bundle; 2: the workspace of main */
	Wptr[-64 + 1] = Wptr[3];
	Wptr[-64 + 2] = (word) Wptr;
	PAR_START (1, &Wptr[-64], 6);
L1:
	Wptr[-128 + 1] = Wptr[3];
	Wptr[-128 + 2] = (word) Wptr;
	PAR_START (2, &Wptr[-128], 9);
L2:
	KY (3, kernel_Y_mt_lock, MT_CB_CLIENT, Wptr[3]);
L3:
	printf ("A: has the client end\n");
	KY0 (4, kernel_Y_pause);
L4:
	Wptr[4] = 5;
	KY (5, kernel_Y_out32, Wptr[3], (word) &Wptr[4]);
L5:
	printf ("A: has sent 5 and releases the client end\n");
	KX (kernel_X_mt_unlock, MT_CB_CLIENT, Wptr[3]);
	PAR_END (&Wptr[0]);
L6:
	printf ("B: claims the client end\n");
	KY (7, kernel_Y_mt_lock, MT_CB_CLIENT, Wptr[1]);
L7:
	printf ("B: has the client end\n");
	Wptr[0] = 6;
	KY (8, kernel_Y_out32, Wptr[1], (word) &Wptr[0]);
L8:
	KX (kernel_X_mt_unlock, MT_CB_CLIENT, Wptr[1]);
	KEND (kernel_Y_endp, Wptr[2]);
L9:
	KY (10, kernel_Y_mt_lock, MT_CB_SERVER, Wptr[1]);
L10:
	printf ("S: has the server end\n");
	KY (11, kernel_Y_in32, Wptr[1], (word) &Wptr[0]);
L11:
	printf ("S: has received %d\n", (int) Wptr[0]);
	KY (12, kernel_Y_in32, Wptr[1], (word) &Wptr[0]);
L12:
	printf ("S: has received %d\n", (int) Wptr[0]);
	KX (kernel_X_mt_unlock, MT_CB_SERVER, Wptr[1]);
	KEND (kernel_Y_endp, Wptr[2]);
L13:
	/* a bundle starts with two references, one for each end */
	KX (kernel_X_mt_release, Wptr[3]);
	KX (kernel_X_mt_release, Wptr[3]);
	printf ("main: all three have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  mobile-data: mobile arrays over channels, clones, plain memory */
/*
 *	CHAN MOBILE []INT c:
 *	PAR
 *	  MOBILE []INT a:
 *	  SEQ
 *	    a := [10, 20, 30, 40]
 *	    c ! a				-- a is gone
 *	    a := [111]
 *	    ...  exchanges a with the other side's array
 *	  MOBILE []INT b:
 *	  SEQ
 *	    c ? b
 *	    ...  CLONE b
 *	    b := [221, 222]
 *	    ...  exchanges b with the other side's array
 */
DECLARE_PROC (P_mobile);
static OCCAM_PROC (P_mobile)
{
	PROC_BEGIN (P_mobile);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); NO_SUCH_LABEL; }
L0:
	/* words 0..2: the PAR; 3: c; 4: a; 5: plain memory */
	Wptr -= 8;
	Wptr[3] = NotProcess_p;
	PAR_BEGIN (2, 7);
	PAR_START (1, &Wptr[-64], 4);
L1:
	KX (kernel_X_mt_alloc, INT_ARRAY, 4);
	Wptr[4] = KOUT (0);
	DIMENSION (Wptr[4]) = 4;
	ELEMENTS (Wptr[4])[0] = 10;
	ELEMENTS (Wptr[4])[1] = 20;
	ELEMENTS (Wptr[4])[2] = 30;
	ELEMENTS (Wptr[4])[3] = 40;
	printf ("A: c ! a\n");
	KY (2, kernel_Y_mt_out, (word) &Wptr[3], (word) &Wptr[4]);
L2:
	printf ("A: a is gone: %s\n", (Wptr[4] == 0) ? "yes" : "NO");

	KX (kernel_X_mt_alloc, INT_ARRAY, 1);
	Wptr[4] = KOUT (0);
	DIMENSION (Wptr[4]) = 1;
	ELEMENTS (Wptr[4])[0] = 111;
	KY (3, kernel_Y_mt_xchg, (word) &Wptr[3], (word) &Wptr[4]);
L3:
	printf ("A: after the exchange a has %d elements, the first is %d\n", (int) DIMENSION (Wptr[4]), (int) ELEMENTS (Wptr[4])[0]);
	KX (kernel_X_mt_release, Wptr[4]);

	KX (kernel_X_malloc, 100);
	Wptr[5] = KOUT (0);
	memset ((void *) Wptr[5], 0x55, 100);
	printf ("A: MALLOC of 100 bytes gives memory: %s\n", (Wptr[5] != 0) ? "yes" : "NO");
	KX (kernel_X_mrelease, Wptr[5]);
	KX (kernel_X_malloc, 0);
	printf ("A: MALLOC of 0 bytes gives none: %s\n", (KOUT (0) == 0) ? "yes" : "NO");
	PAR_END (&Wptr[0]);
L4:
	/* word 0: b; 1: its clone, then a copy of some bytes */
	Wptr[0] = 0;
	KY (5, kernel_Y_mt_in, (word) &Wptr[64 + 3], (word) &Wptr[0]);
L5:
	printf ("B: c ? b; b has %d elements: %d %d %d %d\n", (int) DIMENSION (Wptr[0]),
			(int) ELEMENTS (Wptr[0])[0], (int) ELEMENTS (Wptr[0])[1],
			(int) ELEMENTS (Wptr[0])[2], (int) ELEMENTS (Wptr[0])[3]);
	KX (kernel_X_mt_clone, Wptr[0]);
	Wptr[1] = KOUT (0);
	ELEMENTS (Wptr[1])[0] = 99;
	printf ("B: its clone is another array: %s; with %d elements: %d %d %d %d\n",
			(Wptr[1] != Wptr[0] && ELEMENTS (Wptr[1]) != ELEMENTS (Wptr[0])) ? "yes" : "NO",
			(int) DIMENSION (Wptr[1]),
			(int) ELEMENTS (Wptr[1])[0], (int) ELEMENTS (Wptr[1])[1],
			(int) ELEMENTS (Wptr[1])[2], (int) ELEMENTS (Wptr[1])[3]);
	printf ("B: the first element of b is still %d\n", (int) ELEMENTS (Wptr[0])[0]);
	KX (kernel_X_mt_release, Wptr[1]);
	KX (kernel_X_mt_release, Wptr[0]);

	KX (kernel_X_mt_alloc, INT_ARRAY, 2);
	Wptr[0] = KOUT (0);
	DIMENSION (Wptr[0]) = 2;
	ELEMENTS (Wptr[0])[0] = 221;
	ELEMENTS (Wptr[0])[1] = 222;
	KY (6, kernel_Y_mt_xchg, (word) &Wptr[64 + 3], (word) &Wptr[0]);
L6:
	printf ("B: after the exchange b has %d elements, the first is %d\n", (int) DIMENSION (Wptr[0]), (int) ELEMENTS (Wptr[0])[0]);
	KX (kernel_X_mt_release, Wptr[0]);

	KX (kernel_X_mt_dclone, MT_SIMPLE | MT_MAKE_TYPE (MT_DATA), 6, (word) "hello");
	Wptr[1] = KOUT (0);
	printf ("B: a mobile copy of six bytes: %s\n", (char *) Wptr[1]);
	KX (kernel_X_mt_release, Wptr[1]);
	PAR_END (&Wptr[64]);
L7:
	printf ("main: both have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/

/*{{{  host-mobiles: what the host makes before there is a scheduler */
/*
 *	The host of an occam program makes the surroundings of the program in
 *	C, before it starts the kernel: workspaces for the processes behind
 *	the screen, error and keyboard channels (dmem_alloc), those channels
 *	as shared channel bundles with a state word of the host's own
 *	(ccsp_mt_alloc), and the barrier of a top-level process that forks
 *	(ccsp_mt_alloc).  Here the service process and the program are
 *
 *	PROC service (CHAN BYTE in?)
 *	  WHILE TRUE
 *	    BYTE ch:
 *	    SEQ
 *	      in ? ch
 *	      ...  print ch
 *	:
 *	PROC main (SHARED CHAN BYTE scr!)
 *	  SEQ
 *	    CLAIM scr!
 *	      scr ! 'k'
 *	    FORK worker (1, empty)
 *	:					-- ends when the worker has ended
 */
#define HOST_WS_WORDS		64
/* "the client end is shared and not claimed, the server end is not shared" */
#define HOST_BUNDLE_STATE	0x00010002

static word *host_bundle;
static word *host_barrier;

DECLARE_PROC (P_host_service);
static OCCAM_PROC (P_host_service)
{
	PROC_BEGIN (P_host_service);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: ch; 1: in */
	KY (1, kernel_Y_in8, Wptr[1], (word) &Wptr[0]);
L1:
	printf ("service: %c\n", (int) *((byte *) &Wptr[0]));
	goto L0;
}

DECLARE_PROC (P_host_mobiles);
static OCCAM_PROC (P_host_mobiles)
{
	PROC_BEGIN (P_host_mobiles);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); NO_SUCH_LABEL; }
L0:
	/* word 0: the workspace of the process being forked; 1: a byte */
	Wptr -= 4;
	printf ("main: claims the client end of the bundle that the host has made\n");
	KY (1, kernel_Y_mt_lock, MT_CB_CLIENT, (word) host_bundle);
L1:
	*((byte *) &Wptr[1]) = 'k';
	KY (2, kernel_Y_out8, (word) host_bundle, (word) &Wptr[1]);
L2:
	KX (kernel_X_mt_unlock, MT_CB_CLIENT, (word) host_bundle);
	printf ("main: the bundle still has the state word that the host has stored: %s\n",
			(mt_cb_get_pony_state ((mt_cb_t *) host_bundle)->state == HOST_BUNDLE_STATE) ? "yes" : "NO");

	KX (kernel_X_proc_alloc, 0, FORK_WORDS);
	Wptr[0] = KOUT (0);
	KX (kernel_X_proc_param, FORK_BELOW, Wptr[0], 1);
	KX (kernel_X_proc_mt_copy, FORK_BELOW + 1, Wptr[0], (word) host_barrier);
	KX (kernel_X_proc_param, FORK_BELOW + 2, Wptr[0], 0);
	KY (3, kernel_Y_proc_start, FORK_BELOW, Wptr[0], LA_OF (P_forked, 0));
L3:
	printf ("main: has forked a process and waits for it at the barrier that the host has made\n");
	KY (4, kernel_Y_mt_sync, (word) host_barrier);
L4:
	printf ("main: it has ended\n");
	Wptr += 4;
	KEND0 (kernel_Y_shutdown);
}

static void prepare_host_mobiles (void)
{
	word *bottom = (word *) dmem_alloc (HOST_WS_WORDS * sizeof (word));
	word *ws = &bottom[HOST_WS_WORDS - 4];
	int i;

	for (i = 0; i < HOST_WS_WORDS; i++) {
		bottom[i] = 0;
	}

	host_bundle = (word *) ccsp_mt_alloc (MT_SIMPLE | MT_MAKE_TYPE (MT_CB) | MT_CB_SHARED | MT_CB_STATE_SPACE, 1);
	mt_cb_get_pony_state ((mt_cb_t *) host_bundle)->state = HOST_BUNDLE_STATE;
	host_barrier = (word *) ccsp_mt_alloc (MT_MAKE_BARRIER (MT_BARRIER_FORKING), 0);

	ws[Iptr] = LA_OF (P_host_service, 0);
	ws[Link] = NotProcess_p;
	ws[Priofinity] = 0;
	ws[1] = (word) host_bundle;
	host_first_processes = ws;
}
/*}}}*/

const ktest_t mobile_tests[] = {
	{ .name = "fork-sync-wait", .entry = &P_fork_wait_L[0] },
	{ .name = "fork-sync-last", .entry = &P_fork_last_L[0] },
	{ .name = "fork-malloc", .entry = &P_fork_malloc_L[0] },
	{ .name = "barrier-full", .entry = &P_barrier_L[0] },
	{ .name = "fbar", .entry = &P_fbar_L[0] },
	{ .name = "sem", .entry = &P_sem_L[0] },
	{ .name = "mt-lock", .entry = &P_lock_L[0] },
	{ .name = "mobile-data", .entry = &P_mobile_L[0] },
	{ .name = "host-mobiles", .entry = &P_host_mobiles_L[0], .prepare = prepare_host_mobiles },
	{ .name = NULL }
};
