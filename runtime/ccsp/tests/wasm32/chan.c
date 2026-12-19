/*
 *	chan.c -- tests of the CCSP kernel for WebAssembly: channels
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
 *	In all of these the top-level process runs two processes in
 *	parallel: A in its own workspace, B in a workspace 64 words below.
 *	Its own words are: 0..2 for the PAR, 3 the channel.
 */
#define B_WS		64
#define CHAN		3

/*{{{  chan-out-first: the output is there before the input */
/*
 *	CHAN INT c:
 *	PAR
 *	  c ! 41
 *	  INT x:
 *	  c ? x
 */
DECLARE_PROC (P_out_first);
static OCCAM_PROC (P_out_first)
{
	PROC_BEGIN (P_out_first);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	Wptr -= 8;
	Wptr[CHAN] = NotProcess_p;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-B_WS], 3);
L1:
	/* A */
	Wptr -= 1;
	Wptr[0] = 41;
	printf ("A: c ! 41\n");
	KY (2, kernel_Y_out32, (word) &Wptr[1 + CHAN], (word) &Wptr[0]);
L2:
	printf ("A: done\n");
	PAR_END (&Wptr[1]);
L3:
	/* B */
	printf ("B: c ? x\n");
	KY (4, kernel_Y_in32, (word) &Wptr[B_WS + CHAN], (word) &Wptr[0]);
L4:
	printf ("B: x = %d\n", (int) Wptr[0]);
	PAR_END (&Wptr[B_WS]);
L5:
	printf ("main: both have ended, the channel word is %d\n", (int) Wptr[CHAN]);
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  chan-in-first: the input is there before the output */
/*
 *	CHAN INT c:
 *	PAR
 *	  INT x:
 *	  c ? x
 *	  c ! 42
 */
DECLARE_PROC (P_in_first);
static OCCAM_PROC (P_in_first)
{
	PROC_BEGIN (P_in_first);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); NO_SUCH_LABEL; }
L0:
	Wptr -= 8;
	Wptr[CHAN] = NotProcess_p;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-B_WS], 3);
L1:
	/* A */
	Wptr -= 1;
	printf ("A: c ? x\n");
	KY (2, kernel_Y_in32, (word) &Wptr[1 + CHAN], (word) &Wptr[0]);
L2:
	printf ("A: x = %d\n", (int) Wptr[0]);
	PAR_END (&Wptr[1]);
L3:
	/* B */
	Wptr[0] = 42;
	printf ("B: c ! 42\n");
	KY (4, kernel_Y_out32, (word) &Wptr[B_WS + CHAN], (word) &Wptr[0]);
L4:
	printf ("B: done\n");
	PAR_END (&Wptr[B_WS]);
L5:
	printf ("main: both have ended, the channel word is %d\n", (int) Wptr[CHAN]);
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  chan-kinds: every kind of input and output */
/*
 *	A sends eight messages, B receives them; who gets to the channel
 *	first alternates.  A: words 1.. hold what it sends (word 0 is the
 *	temporary of OUTBYTE and OUTWORD); B: words 0.. hold what it receives.
 */
DECLARE_PROC (P_kinds);
static OCCAM_PROC (P_kinds)
{
	PROC_BEGIN (P_kinds);

	switch (lab) {
		GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (6); GO (7); GO (8); GO (9);
		GO (10); GO (11); GO (12); GO (13); GO (14); GO (15); GO (16); GO (17); GO (18); GO (19);
		NO_SUCH_LABEL;
	}
L0:
	Wptr -= 8;
	Wptr[CHAN] = NotProcess_p;
	PAR_BEGIN (2, 18);
	PAR_START (1, &Wptr[-B_WS], 10);
L1:
	/* A */
	Wptr -= 8;
#define A_CHAN	((word) &Wptr[8 + CHAN])
	*((byte *) &Wptr[1]) = 'a';
	KY (2, kernel_Y_out8, A_CHAN, (word) &Wptr[1]);
L2:
	KY (3, kernel_Y_outbyte, (word) 'b', A_CHAN);
L3:
	Wptr[1] = 0x12345678;
	KY (4, kernel_Y_out32, A_CHAN, (word) &Wptr[1]);
L4:
	KY (5, kernel_Y_outword, 0x9abcdef0, A_CHAN);
L5:
	memcpy (&Wptr[1], "sixteen bytes..", 16);
	KY (6, kernel_Y_out, 16, A_CHAN, (word) &Wptr[1]);
L6:
	Wptr[1] = 0x89abcdef;
	Wptr[2] = 0x01234567;
	KY (7, kernel_Y_out, 8, A_CHAN, (word) &Wptr[1]);
L7:
	memcpy (&Wptr[1], "xyz", 3);
	KY (8, kernel_Y_out, 3, A_CHAN, (word) &Wptr[1]);
L8:
	KY (9, kernel_Y_out, 0, A_CHAN, (word) &Wptr[1]);
L9:
	printf ("A: all sent\n");
	PAR_END (&Wptr[8]);
#undef A_CHAN
L10:
	/* B */
#define B_CHAN	((word) &Wptr[B_WS + CHAN])
	Wptr[0] = 0;
	KY (11, kernel_Y_in8, B_CHAN, (word) &Wptr[0]);
L11:
	printf ("B: IN8 '%c' (the word is 0x%x)\n", (int) *((byte *) &Wptr[0]), (unsigned int) Wptr[0]);
	Wptr[0] = 0;
	KY (12, kernel_Y_in8, B_CHAN, (word) &Wptr[0]);
L12:
	printf ("B: IN8 '%c' from OUTBYTE\n", (int) *((byte *) &Wptr[0]));
	KY (13, kernel_Y_in32, B_CHAN, (word) &Wptr[0]);
L13:
	printf ("B: IN32 0x%x\n", (unsigned int) Wptr[0]);
	KY (14, kernel_Y_in32, B_CHAN, (word) &Wptr[0]);
L14:
	printf ("B: IN32 0x%x from OUTWORD\n", (unsigned int) Wptr[0]);
	KY (15, kernel_Y_in, 16, B_CHAN, (word) &Wptr[0]);
L15:
	printf ("B: IN 16 bytes \"%s\"\n", (char *) &Wptr[0]);
	KY (16, kernel_Y_in, 8, B_CHAN, (word) &Wptr[0]);
L16:
	printf ("B: IN 8 bytes 0x%08x%08x\n", (unsigned int) Wptr[1], (unsigned int) Wptr[0]);
	Wptr[0] = 0;
	KY (17, kernel_Y_in, 3, B_CHAN, (word) &Wptr[0]);
L17:
	printf ("B: IN 3 bytes \"%s\"\n", (char *) &Wptr[0]);
	Wptr[0] = 0x55555555;
	KY (19, kernel_Y_in, 0, B_CHAN, (word) &Wptr[0]);
L19:
	printf ("B: IN 0 bytes, the word is still 0x%x\n", (unsigned int) Wptr[0]);
	PAR_END (&Wptr[B_WS]);
#undef B_CHAN
L18:
	printf ("main: both have ended\n");
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/
/*{{{  chan-extended-*: extended input */
/*
 *	PROC xin (CHAN INT c?)
 *	  INT x:
 *	  SEQ
 *	    c ?? x
 *	      ... the outputting process is still waiting here
 *	    ...
 *	:
 *	PROC xout (CHAN INT c!)
 *	  c ! 43
 *	:
 *	CHAN INT c:
 *	PAR
 *	  xout (c!)
 *	  xin (c?)
 *
 *	Entered at label 0, main runs xout itself and xin in the workspace
 *	below (the output is there first); entered at label 10 it is the
 *	other way round.
 */
DECLARE_PROC (P_xin);
static OCCAM_PROC (P_xin)
{
	PROC_BEGIN (P_xin);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); NO_SUCH_LABEL; }
L0:
	/* word 1: x; word 2: the return address; word 3: c */
	Wptr -= 2;
	printf ("in: c ?? x\n");
	KY (1, kernel_Y_xable, Wptr[3]);
L1:
	KY (2, kernel_Y_xin, 4, Wptr[3], (word) &Wptr[1]);
L2:
	printf ("in: x = %d, the output has not finished yet\n", (int) Wptr[1]);
	KY0 (3, kernel_Y_pause);
L3:
	printf ("in: end of the extended input\n");
	KX (kernel_X_xend, Wptr[3]);
	printf ("in: done\n");
	Wptr += 2;
	ORET ();
}

DECLARE_PROC (P_xout);
static OCCAM_PROC (P_xout)
{
	PROC_BEGIN (P_xout);

	switch (lab) { GO (0); GO (1); NO_SUCH_LABEL; }
L0:
	/* word 0: the value; word 1: the return address; word 2: c */
	Wptr -= 1;
	Wptr[0] = 43;
	printf ("out: c ! 43\n");
	KY (1, kernel_Y_out32, Wptr[2], (word) &Wptr[0]);
L1:
	printf ("out: done\n");
	Wptr += 1;
	ORET ();
}

DECLARE_PROC (P_extended);
static OCCAM_PROC (P_extended)
{
	PROC_BEGIN (P_extended);

	switch (lab) { GO (0); GO (1); GO (2); GO (3); GO (4); GO (5); GO (10); NO_SUCH_LABEL; }
L0:
	Wptr -= 8;
	Wptr[4] = 0;
	goto start;
L10:
	Wptr -= 8;
	Wptr[4] = 1;
start:
	Wptr[CHAN] = NotProcess_p;
	PAR_BEGIN (2, 5);
	PAR_START (1, &Wptr[-B_WS], 3);
L1:
	/* in this workspace */
	Wptr[-3] = (word) &Wptr[CHAN];
	if (Wptr[4]) {
		OCALL (2, P_xin);
	} else {
		OCALL (2, P_xout);
	}
L2:
	PAR_END (&Wptr[0]);
L3:
	/* in the workspace below */
	Wptr[-3] = (word) &Wptr[B_WS + CHAN];
	if (Wptr[B_WS + 4]) {
		OCALL (4, P_xout);
	} else {
		OCALL (4, P_xin);
	}
L4:
	PAR_END (&Wptr[B_WS]);
L5:
	printf ("main: both have ended, the channel word is %d\n", (int) Wptr[CHAN]);
	Wptr += 8;
	KEND0 (kernel_Y_shutdown);
}
/*}}}*/

const ktest_t chan_tests[] = {
	{ .name = "chan-out-first", .entry = &P_out_first_L[0] },
	{ .name = "chan-in-first", .entry = &P_in_first_L[0] },
	{ .name = "chan-kinds", .entry = &P_kinds_L[0] },
	{ .name = "chan-extended-out-first", .entry = &P_extended_L[0] },
	{ .name = "chan-extended-in-first", .entry = &P_extended_L[10] },
	{ .name = NULL }
};
