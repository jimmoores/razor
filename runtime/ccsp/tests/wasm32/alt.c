/*
 *	alt.c -- tests of the CCSP kernel for WebAssembly: alternation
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

/*
 *	An ALT is compiled into an enabling sequence, a wait, a disabling
 *	sequence in the opposite order and ALTEND:
 *
 *	- an enabling call (ENBC3, ENBS3, ENBT3) is given the code address
 *	  of the disabling call of the same guard, and continues there at
 *	  once when the guard is ready;
 *	- a disabling call (NDISC, NDISS, NDIST) is given the distance from
 *	  the label after ALTEND to the guarded process, and leaves it in
 *	  word 0 of the workspace when its guard is ready;
 *	- ALTEND continues at its return address plus word 0.
 *
 *	The top-level processes here have words 0..2 for their PAR, the
 *	channel a in word 3 and the channel b in word 4, and run the
 *	alternation in a workspace 64 words below and a helper 128 words
 *	below.
 */
#define ALT_WS		64
#define HELPER_WS	128
#define CHAN_A		3
#define CHAN_B		4

/*{{{  alt-channels: an ALT over two channels */
/*
 *	PROC alt2 (CHAN INT a?, b?)
 *	  SEQ i = 0 FOR 4
 *	    INT x:
 *	    PRI ALT
 *	      a ? x
 *	        ...
 *	      b ? x
 *	        ...
 *	:
 */
DECLARE_PROC (P_alt2);
static OCCAM_PROC (P_alt2)
{
	PROC_BEGIN (P_alt2);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10); GO (11); GO (12);
		NO_SUCH_LABEL;
	}
L0:
	/* word 0: for the ALT; 1: x; 2: i; 3: the return address; 4: a; 5: b */
	Wptr -= 3;
	Wptr[2] = 0;
L1:
	if (Wptr[2] == 4) {
		goto end;
	}
	KX0 (kernel_X_alt);
	KY (2, kernel_Y_enbc3, LA (6), 1, Wptr[4]);
L2:
	KY (3, kernel_Y_enbc3, LA (5), 1, Wptr[5]);
L3:
	KY0 (4, kernel_Y_altwt);
L4:
L5:
	KX (kernel_X_ndisc, LA (9) - LA (7), 1, Wptr[5]);
L6:
	KX (kernel_X_ndisc, LA (8) - LA (7), 1, Wptr[4]);
	KY0 (7, kernel_Y_altend);
L7:
	/* (one of the guards was ready, so ALTEND has not come back here) */
	__builtin_trap ();
L8:
	KY (10, kernel_Y_in32, Wptr[4], (word) &Wptr[1]);
L10:
	printf ("alt: a ? %d\n", (int) Wptr[1]);
	goto next;
L9:
	KY (11, kernel_Y_in32, Wptr[5], (word) &Wptr[1]);
L11:
	printf ("alt: b ? %d\n", (int) Wptr[1]);
next:
	Wptr[2]++;
	TICK (12);
	goto L1;
L12:
	goto L1;
end:
	printf ("alt: four rounds done\n");
	Wptr += 3;
	ORET ();
}

/*
 *	CHAN INT a, b:
 *	PAR
 *	  SEQ
 *	    a ! 1		-- ready before the ALT starts
 *	    b ! 2		-- the ALT waits for this one
 *	    PAR			-- both are ready when the ALT wakes up
 *	      a ! 3
 *	      b ! 4		-- (and this is ready when the ALT starts again)
 *	  alt2 (a?, b?)
 */
DECLARE_PROC (P_alt_channels);
static OCCAM_PROC (P_alt_channels)
{
	PROC_BEGIN (P_alt_channels);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10); GO (11);
		NO_SUCH_LABEL;
	}
L0:
	Wptr -= 8;
	Wptr[CHAN_A] = NotProcess_p;
	Wptr[CHAN_B] = NotProcess_p;
	PAR_BEGIN (2, 11);
	PAR_START (1, &Wptr[-ALT_WS], 9);
L1:
	/* the outputs: four words down, for the inner PAR and the value */
	Wptr -= 4;
#define MAIN	4
	Wptr[3] = 1;
	printf ("drv: a ! 1\n");
	KY (2, kernel_Y_out32, (word) &Wptr[MAIN + CHAN_A], (word) &Wptr[3]);
L2:
	Wptr[3] = 2;
	printf ("drv: b ! 2\n");
	KY (3, kernel_Y_out32, (word) &Wptr[MAIN + CHAN_B], (word) &Wptr[3]);
L3:
	PAR_BEGIN (2, 8);
	PAR_START (4, &Wptr[MAIN - HELPER_WS], 6);
L4:
	Wptr[3] = 3;
	printf ("drv: a ! 3\n");
	KY (5, kernel_Y_out32, (word) &Wptr[MAIN + CHAN_A], (word) &Wptr[3]);
L5:
	PAR_END (&Wptr[0]);
L6:
	/* the helper; main is HELPER_WS above */
	Wptr[0] = 4;
	printf ("hlp: b ! 4\n");
	KY (7, kernel_Y_out32, (word) &Wptr[HELPER_WS + CHAN_B], (word) &Wptr[0]);
L7:
	PAR_END (&Wptr[HELPER_WS - MAIN]);
L8:
	PAR_END (&Wptr[MAIN]);
#undef MAIN
L9:
	/* the alternation; main is ALT_WS above */
	Wptr[-3] = (word) &Wptr[ALT_WS + CHAN_A];
	Wptr[-2] = (word) &Wptr[ALT_WS + CHAN_B];
	OCALL (10, P_alt2);
L10:
	PAR_END (&Wptr[ALT_WS]);
L11:
	printf ("main: both have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  alt-guards: boolean guards and a SKIP guard */
/*
 *	PROC alt3 (CHAN INT a?, b?, VAL BOOL use.a, use.skip)
 *	  INT x:
 *	  PRI ALT
 *	    use.a & a ? x
 *	      ...
 *	    b ? x
 *	      ...
 *	    use.skip & SKIP
 *	      ...
 *	:
 */
DECLARE_PROC (P_alt3);
static OCCAM_PROC (P_alt3)
{
	PROC_BEGIN (P_alt3);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10); GO (11);
		GO (12); GO (13);
		NO_SUCH_LABEL;
	}
L0:
	/* word 0: for the ALT; 1: x; 2: the return address; 3: a; 4: b; 5: use.a; 6: use.skip */
	Wptr -= 2;
	KX0 (kernel_X_alt);
	/* an enabling call that comes back to its caller has the value of
	 * its guard: compiled code uses that to check that an ALT with
	 * boolean guards has a guard at all */
	KY (1, kernel_Y_enbc3, LA (7), Wptr[5], Wptr[3]);
L1:
	printf ("alt: a is not taken at once; the value of the call is %d\n", (int) KOUT (0));
	KY (2, kernel_Y_enbc3, LA (6), 1, Wptr[4]);
L2:
	printf ("alt: b is not ready; the value of the call is %d\n", (int) KOUT (0));
	KY (3, kernel_Y_enbs3, LA (5), Wptr[6]);
L3:
	printf ("alt: SKIP is not wanted; the value of the call is %d\n", (int) KOUT (0));
	KY0 (4, kernel_Y_altwt);
L4:
L5:
	KX (kernel_X_ndiss, LA (11) - LA (8), Wptr[6]);
L6:
	KX (kernel_X_ndisc, LA (10) - LA (8), 1, Wptr[4]);
L7:
	KX (kernel_X_ndisc, LA (9) - LA (8), Wptr[5], Wptr[3]);
	KY0 (8, kernel_Y_altend);
L8:
	__builtin_trap ();
L9:
	KY (12, kernel_Y_in32, Wptr[3], (word) &Wptr[1]);
L12:
	printf ("alt: a ? %d\n", (int) Wptr[1]);
	goto end;
L10:
	KY (13, kernel_Y_in32, Wptr[4], (word) &Wptr[1]);
L13:
	printf ("alt: b ? %d\n", (int) Wptr[1]);
	goto end;
L11:
	printf ("alt: SKIP\n");
end:
	Wptr += 2;
	ORET ();
}

/*
 *	CHAN INT a, b:
 *	PAR
 *	  a ! 5			-- waits until the third ALT
 *	  SEQ
 *	    alt3 (a?, b?, FALSE, TRUE)	-- a is ready, but its guard is FALSE: SKIP
 *	    alt3 (a?, b?, FALSE, FALSE)	-- waits for b
 *	    alt3 (a?, b?, TRUE, TRUE)	-- a
 *	  b ! 6
 */
DECLARE_PROC (P_alt_guards);
static OCCAM_PROC (P_alt_guards)
{
	PROC_BEGIN (P_alt_guards);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9); GO (10);
		NO_SUCH_LABEL;
	}
L0:
	Wptr -= 8;
	Wptr[CHAN_A] = NotProcess_p;
	Wptr[CHAN_B] = NotProcess_p;
	PAR_BEGIN (3, 10);
	PAR_START (1, &Wptr[-ALT_WS], 4);
L1:
	PAR_START (2, &Wptr[-HELPER_WS], 8);
L2:
	Wptr -= 1;
	Wptr[0] = 5;
	printf ("drv: a ! 5\n");
	KY (3, kernel_Y_out32, (word) &Wptr[1 + CHAN_A], (word) &Wptr[0]);
L3:
	printf ("drv: done\n");
	PAR_END (&Wptr[1]);
L4:
	Wptr[-3] = (word) &Wptr[ALT_WS + CHAN_A];
	Wptr[-2] = (word) &Wptr[ALT_WS + CHAN_B];
	Wptr[-1] = 0;
	Wptr[0] = 1;
	OCALL (5, P_alt3);
L5:
	Wptr[-3] = (word) &Wptr[ALT_WS + CHAN_A];
	Wptr[-2] = (word) &Wptr[ALT_WS + CHAN_B];
	Wptr[-1] = 0;
	Wptr[0] = 0;
	OCALL (6, P_alt3);
L6:
	Wptr[-3] = (word) &Wptr[ALT_WS + CHAN_A];
	Wptr[-2] = (word) &Wptr[ALT_WS + CHAN_B];
	Wptr[-1] = 1;
	Wptr[0] = 1;
	OCALL (7, P_alt3);
L7:
	PAR_END (&Wptr[ALT_WS]);
L8:
	Wptr[0] = 6;
	printf ("hlp: b ! 6\n");
	KY (9, kernel_Y_out32, (word) &Wptr[HELPER_WS + CHAN_B], (word) &Wptr[0]);
L9:
	printf ("hlp: done\n");
	PAR_END (&Wptr[HELPER_WS]);
L10:
	printf ("main: all three have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  alt-classic: the enabling and disabling calls without code addresses */
/*
 *	The same alternation as alt2, twice, with the calls that the
 *	transputer has (ENBC, ENBS, DISC, DISS): enabling never jumps, and
 *	the first guard that is found ready while disabling is taken.
 *
 *	PROC alt.classic (CHAN INT a?, b?)
 *	  SEQ i = 0 FOR 2
 *	    INT x:
 *	    PRI ALT
 *	      a ? x
 *	        ...
 *	      b ? x
 *	        ...
 *	      FALSE & SKIP
 *	        ...
 *	:
 */
DECLARE_PROC (P_alt_classic);
static OCCAM_PROC (P_alt_classic)
{
	PROC_BEGIN (P_alt_classic);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9);
		NO_SUCH_LABEL;
	}
L0:
	/* word 0: for the ALT; 1: x; 2: i; 3: the return address; 4: a; 5: b */
	Wptr -= 3;
	Wptr[2] = 0;
L1:
	if (Wptr[2] == 2) {
		goto end;
	}
	KX0 (kernel_X_alt);
	KX (kernel_X_enbc, 1, Wptr[4]);
	KX (kernel_X_enbc, 1, Wptr[5]);
	KX (kernel_X_enbs, 0);
	KY0 (2, kernel_Y_altwt);
L2:
	KX (kernel_X_disc, LA (4) - LA (3), 1, Wptr[4]);
	KX (kernel_X_disc, LA (5) - LA (3), 1, Wptr[5]);
	KX (kernel_X_diss, LA (6) - LA (3), 0);
	KY0 (3, kernel_Y_altend);
L3:
	__builtin_trap ();
L4:
	KY (7, kernel_Y_in32, Wptr[4], (word) &Wptr[1]);
L7:
	printf ("alt: a ? %d\n", (int) Wptr[1]);
	goto next;
L5:
	KY (8, kernel_Y_in32, Wptr[5], (word) &Wptr[1]);
L8:
	printf ("alt: b ? %d\n", (int) Wptr[1]);
	goto next;
L6:
	printf ("alt: SKIP\n");
next:
	Wptr[2]++;
	TICK (9);
	goto L1;
L9:
	goto L1;
end:
	Wptr += 3;
	ORET ();
}

/*
 *	CHAN INT a, b:
 *	PAR
 *	  SEQ
 *	    a ! 7		-- ready before the ALT starts
 *	    b ! 8		-- the ALT waits for this one
 *	  alt.classic (a?, b?)
 */
DECLARE_PROC (P_alt_classic_main);
static OCCAM_PROC (P_alt_classic_main)
{
	PROC_BEGIN (P_alt_classic_main);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); NO_SUCH_LABEL; }
L0:
	Wptr -= 8;
	Wptr[CHAN_A] = NotProcess_p;
	Wptr[CHAN_B] = NotProcess_p;
	PAR_BEGIN (2, 6);
	PAR_START (1, &Wptr[-ALT_WS], 4);
L1:
	Wptr -= 1;
	Wptr[0] = 7;
	printf ("drv: a ! 7\n");
	KY (2, kernel_Y_out32, (word) &Wptr[1 + CHAN_A], (word) &Wptr[0]);
L2:
	Wptr[0] = 8;
	printf ("drv: b ! 8\n");
	KY (3, kernel_Y_out32, (word) &Wptr[1 + CHAN_B], (word) &Wptr[0]);
L3:
	printf ("drv: done\n");
	PAR_END (&Wptr[1]);
L4:
	Wptr[-3] = (word) &Wptr[ALT_WS + CHAN_A];
	Wptr[-2] = (word) &Wptr[ALT_WS + CHAN_B];
	OCALL (5, P_alt_classic);
L5:
	PAR_END (&Wptr[ALT_WS]);
L6:
	printf ("main: both have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/

const ktest_t alt_tests[] = {
	{ .name = "alt-channels", .entry = &P_alt_channels_L[0] },
	{ .name = "alt-guards", .entry = &P_alt_guards_L[0] },
	{ .name = "alt-classic", .entry = &P_alt_classic_main_L[0] },
	{ .name = NULL }
};
