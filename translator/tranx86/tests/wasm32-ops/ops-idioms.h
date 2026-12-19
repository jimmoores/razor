/*
 *	ops-idioms.h -- unit tests of occam_wasm_ops.h: sequences of
 *	instructions as occ21 generates them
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
 *	This file is a part of ops-test.c, which includes it: it needs the
 *	header under test, the arena and the generators of operands as they
 *	are set up there.
 *
 *	Each sequence below is what occ21 (-t8 ... -etc) generates for the
 *	line of occam in the comment above it, instruction for instruction,
 *	written the way the translator writes a C function: OCC_LOCALS, then
 *	one macro per instruction, with the parameters in the workspace from
 *	Wptr[1] on.  What a sequence stores is compared with what the line
 *	of occam means, worked out with 64-bit integers and softfp.c.
 *
 *	The single instructions are tested one by one in ops-test.c; this is
 *	about what they are for: that the stack is left as the next
 *	instruction of a sequence needs it, and that the pieces of a
 *	conversion or of an INT64 operation add up to the right answer.
 */

/* here an error simply ends the sequence */
#undef OCC_ERROR
#define OCC_ERROR(kind)		return (kind)

/* CJ: jump if Areg is zero (it stays), otherwise drop it */
#define ID_CJ(label)			\
	do {				\
		if (A == 0) {		\
			goto label;	\
		}			\
		OCC_POP ();		\
	} while (0)

/*{{{  workspace, data, bookkeeping */
#define ID_WS		16		/* the word of the arena the workspace pointer points at */
#define ID_CELL0	256		/* the byte of the arena where the 8-byte cells for data start */
#define ID_FILL		0x5a5a5a5a5a5a5a5aULL	/* in a destination before the sequence runs */
#define ID_RANDOM	4000		/* random cases per sequence, after the special ones */
#define ID_MAX		64

static struct {
	const char *name;
	unsigned long cases;
	unsigned long failures;
} id_stats[ID_MAX];
static int id_count;

static word *id_wptr (void)
{
	return (word *) &arena.w[ID_WS];
}

static void id_param (int i, tword v)
{
	arena.w[ID_WS + i] = v;
}

static tword id_cell (int k)
{
	return addr_at (ID_CELL0 + (8 * (unsigned int) k));
}

static unsigned long long peek (tword addr, unsigned int len)
{
	unsigned int off = addr - TEST_BASE;
	unsigned long long v = 0;
	unsigned int i;

	if ((off > ARENA_SIZE) || (len > (ARENA_SIZE - off))) {
		fprintf (stderr, "ops-test: peek outside the arena\n");
		abort ();
	}
	for (i = len; i > 0; i--) {
		v = (v << 8) | arena.b[off + i - 1];
	}
	return v;
}

static void id_begin (const char *name)
{
	if (id_count >= ID_MAX) {
		fprintf (stderr, "ops-test: too many sequences\n");
		abort ();
	}
	id_stats[id_count].name = name;
	id_count++;
}

/*
 *	One case of the sequence begun last: the error it ended with and
 *	what it stored, against what was expected.  fmt says that what was
 *	stored is a real (SF_32, SF_64): then any not-a-number is as good as
 *	any other; -1 otherwise.
 */
static void id_case (int gotk, unsigned long long got, int wantk, unsigned long long want, int fmt,
		unsigned long long in1, unsigned long long in2, unsigned long long in3)
{
	int ok = (gotk == wantk);

	if (ok && (got != want)) {
		ok = (fmt >= 0) && (gotk == E_NONE) && sf_isnan (fmt, got) && sf_isnan (fmt, want);
	}
	id_stats[id_count - 1].cases++;
	other_checks++;
	if (!ok) {
		id_stats[id_count - 1].failures++;
		other_failures++;
		total_failures++;
		if (id_stats[id_count - 1].failures <= 3) {
			printf ("FAILED sequence \"%s\" on #%llx, #%llx, #%llx: stored #%llx (error %d), expected #%llx (error %d)\n",
					id_stats[id_count - 1].name, in1, in2, in3, got, gotk, want, wantk);
		}
	}
}

/* the error FPCHKERR raises when an operation has set these flags */
static int id_fp_error (unsigned int flags)
{
	unsigned int keep = flags & (SF_INVALID | SF_DIVZERO | SF_OVERFLOW | SF_UNDERFLOW);

	if (flags & (SF_OVERFLOW | SF_UNDERFLOW)) {
		keep |= SF_INEXACT;
	}
	return (!config.no_checks && (keep & config.check_mask)) ? E_FLOAT : E_NONE;
}

/* operand i of a sequence: all the special values first, random ones after */
static unsigned long long id_f64 (unsigned int i)
{
	return (i < N_F64_EDGES) ? f64_edges[i] : gen_f64 ();
}

static unsigned int id_f32 (unsigned int i)
{
	return (i < N_F32_EDGES) ? f32_edges[i] : gen_f32 ();
}

static tword id_int (unsigned int i)
{
	return (i < N_INT_EDGES) ? int_edges[i] : gen_int ();
}

static unsigned long long id_i64 (unsigned int i)
{
	return (i < N_I64_EDGES) ? i64_edges[i] : gen_i64 ();
}
/*}}}*/

/*{{{  REAL to INT64 */
/* PROC p (VAL REAL64 x, INT64 r)   r := INT64 ROUND x   /   r := INT64 TRUNC x */
static int id_r64_to_i64 (word *Wptr, int trunc)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_FPLDNLDB ();
	if (trunc) {
		OCC_FPRZ ();
	}
	OCC_FPINT ();
	OCC_FPCHKI64 ();
	OCC_LDL (2);
	OCC_FPDUP ();
	OCC_DUP ();
	OCC_FPCHKERR ();
	OCC_FPSTNLI32 ();
	OCC_FPEXPDEC32 ();
	OCC_LDNLP (1);
	OCC_FPSTNLI32 ();
	return E_NONE;
}

/* PROC p (VAL REAL32 x, INT64 r)   r := INT64 ROUND x   /   r := INT64 TRUNC x */
static int id_r32_to_i64 (word *Wptr, int trunc)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	if (trunc) {
		OCC_FPRZ ();
	}
	OCC_FPINT ();
	OCC_FPCHKI64 ();
	OCC_LDL (2);
	OCC_FPDUP ();
	OCC_DUP ();
	OCC_FPCHKERR ();
	OCC_FPSTNLI32 ();
	OCC_FPEXPDEC32 ();
	OCC_LDNLP (1);
	OCC_FPSTNLI32 ();
	return E_NONE;
}

static void id_real_to_i64 (void)
{
	unsigned int i;
	int trunc;

	id_begin ("r := INT64 ROUND x, INT64 TRUNC x (REAL64 x)");
	for (i = 0; i < (N_F64_EDGES + ID_RANDOM); i++) {
		unsigned long long x = id_f64 (i);

		for (trunc = 0; trunc < 2; trunc++) {
			sf_i64 v = 0;
			int fits = (sf_to_i64 (SF_64, x, trunc ? SF_ZERO : SF_NEAREST, &v) == 0);
			int gotk;

			poke (id_cell (0), x, 8);
			poke (id_cell (1), ID_FILL, 8);
			id_param (1, id_cell (0));
			id_param (2, id_cell (1));
			gotk = id_r64_to_i64 (id_wptr (), trunc);
			if (fits) {
				id_case (gotk, peek (id_cell (1), 8), E_NONE, (unsigned long long) v, -1, x, (unsigned int) trunc, 0);
			} else if (!config.no_checks) {
				id_case (gotk, peek (id_cell (1), 8), E_OVERFLOW, ID_FILL, -1, x, (unsigned int) trunc, 0);
			} else {
				/* not checked: what is stored for a value that has no INT64 is not defined */
				id_case (gotk, 0, E_NONE, 0, -1, x, (unsigned int) trunc, 0);
			}
		}
	}
	id_begin ("r := INT64 ROUND x, INT64 TRUNC x (REAL32 x)");
	for (i = 0; i < (N_F32_EDGES + ID_RANDOM); i++) {
		unsigned int x = id_f32 (i);

		for (trunc = 0; trunc < 2; trunc++) {
			sf_i64 v = 0;
			int fits = (sf_to_i64 (SF_32, x, trunc ? SF_ZERO : SF_NEAREST, &v) == 0);
			int gotk;

			poke (id_cell (1), ID_FILL, 8);
			id_param (1, x);
			id_param (2, id_cell (1));
			gotk = id_r32_to_i64 (id_wptr (), trunc);
			if (fits) {
				id_case (gotk, peek (id_cell (1), 8), E_NONE, (unsigned long long) v, -1, x, (unsigned int) trunc, 0);
			} else if (!config.no_checks) {
				id_case (gotk, peek (id_cell (1), 8), E_OVERFLOW, ID_FILL, -1, x, (unsigned int) trunc, 0);
			} else {
				id_case (gotk, 0, E_NONE, 0, -1, x, (unsigned int) trunc, 0);
			}
		}
	}
}
/*}}}*/
/*{{{  REAL to INT */
/* PROC p (VAL REAL64 x, INT r)   r := INT ROUND x   /   r := INT TRUNC x */
static int id_r64_to_int (word *Wptr, int trunc)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_FPLDNLDB ();
	if (trunc) {
		OCC_FPRZ ();
	}
	OCC_FPRTOI32 ();
	OCC_LDL (2);
	OCC_FPCHKERR ();
	OCC_FPSTNLI32 ();
	return E_NONE;
}

/* PROC p (VAL REAL32 x, INT r)   r := INT ROUND x   /   r := INT TRUNC x */
static int id_r32_to_int (word *Wptr, int trunc)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	if (trunc) {
		OCC_FPRZ ();
	}
	OCC_FPRTOI32 ();
	OCC_LDL (2);
	OCC_FPCHKERR ();
	OCC_FPSTNLI32 ();
	return E_NONE;
}

/*
 *	A value that has no INT sets "invalid operation" and is stored as
 *	MOSTNEG INT; it is an error only where that flag is one that
 *	FPCHKERR looks at.
 */
static void id_real_to_int_case (int fmt, unsigned long long x, int trunc, int gotk)
{
	sf_i64 v = 0;
	int fits = (sf_to_i64 (fmt, x, trunc ? SF_ZERO : SF_NEAREST, &v) == 0) && (v >= -2147483648LL) && (v <= 2147483647LL);

	if (fits) {
		id_case (gotk, peek (id_cell (1), 4), E_NONE, (unsigned long long) v & 0xffffffffULL, -1, x, (unsigned int) trunc, 0);
	} else if (id_fp_error (SF_INVALID) != E_NONE) {
		id_case (gotk, peek (id_cell (1), 4), E_FLOAT, ID_FILL & 0xffffffffULL, -1, x, (unsigned int) trunc, 0);
	} else {
		id_case (gotk, peek (id_cell (1), 4), E_NONE, 0x80000000ULL, -1, x, (unsigned int) trunc, 0);
	}
}

static void id_real_to_int (void)
{
	unsigned int i;
	int trunc;

	id_begin ("r := INT ROUND x, INT TRUNC x (REAL64 x)");
	for (i = 0; i < (N_F64_EDGES + ID_RANDOM); i++) {
		unsigned long long x = id_f64 (i);

		for (trunc = 0; trunc < 2; trunc++) {
			poke (id_cell (0), x, 8);
			poke (id_cell (1), ID_FILL, 8);
			id_param (1, id_cell (0));
			id_param (2, id_cell (1));
			id_real_to_int_case (SF_64, x, trunc, id_r64_to_int (id_wptr (), trunc));
		}
	}
	id_begin ("r := INT ROUND x, INT TRUNC x (REAL32 x)");
	for (i = 0; i < (N_F32_EDGES + ID_RANDOM); i++) {
		unsigned int x = id_f32 (i);

		for (trunc = 0; trunc < 2; trunc++) {
			poke (id_cell (1), ID_FILL, 8);
			id_param (1, x);
			id_param (2, id_cell (1));
			id_real_to_int_case (SF_32, x, trunc, id_r32_to_int (id_wptr (), trunc));
		}
	}
}
/*}}}*/
/*{{{  INT to REAL */
/* PROC p (VAL INT x, REAL32 r)   r := REAL32 ROUND x   /   r := REAL32 TRUNC x */
static int id_int_to_r32 (word *Wptr, int trunc)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	if (trunc) {
		OCC_FPRZ ();
	}
	OCC_FPI32TOR32 ();
	OCC_LDL (2);
	OCC_FPSTNLSN ();
	return E_NONE;
}

/* PROC p (VAL INT x, REAL64 r)   r := REAL64 ROUND x */
static int id_int_to_r64 (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	OCC_FPI32TOR64 ();
	OCC_LDL (2);
	OCC_FPSTNLDB ();
	return E_NONE;
}

static void id_int_to_real (void)
{
	unsigned int i;
	unsigned int flags;
	int trunc, gotk;

	id_begin ("r := REAL32 ROUND x, REAL32 TRUNC x (INT x)");
	for (i = 0; i < (N_INT_EDGES + ID_RANDOM); i++) {
		tword x = id_int (i);

		for (trunc = 0; trunc < 2; trunc++) {
			flags = 0;
			poke (id_cell (1), ID_FILL, 8);
			id_param (1, x);
			id_param (2, id_cell (1));
			gotk = id_int_to_r32 (id_wptr (), trunc);
			id_case (gotk, peek (id_cell (1), 4), E_NONE,
					sf_from_i64 (SF_32, (long long) (int) x, trunc ? SF_ZERO : SF_NEAREST, &flags), -1, x, (unsigned int) trunc, 0);
		}
	}
	id_begin ("r := REAL64 ROUND x (INT x)");
	for (i = 0; i < (N_INT_EDGES + ID_RANDOM); i++) {
		tword x = id_int (i);

		flags = 0;
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, x);
		id_param (2, id_cell (1));
		gotk = id_int_to_r64 (id_wptr ());
		id_case (gotk, peek (id_cell (1), 8), E_NONE, sf_from_i64 (SF_64, (long long) (int) x, SF_NEAREST, &flags), -1, x, 0, 0);
	}
}
/*}}}*/
/*{{{  INT64 to REAL */
/*
 *	PROC p (VAL INT64 x, REAL32 r)   r := REAL32 ROUND x
 *
 *	occ21 generates  LDL 1; .I64TOREAL; .REALRESULT 1; LDL 2; FPSTNLSN.
 *	The type of the result is only in the .REALRESULT, so there are three
 *	ways to write the pair, and all must round the integer once, to a
 *	REAL32.
 */
static int id_i64_to_r32 (word *Wptr, int how)
{
	OCC_LOCALS;

	OCC_LDL (1);
	switch (how) {
	case 0:
		/* the type taken from the .REALRESULT that follows */
		OCC_I64TOREAL (1);
		break;
	case 1:
		/* each on its own */
		OCC_I64TOREAL ();
		OCC_REALRESULT (1);
		break;
	default:
		/* no type given: the first use (here the store) decides */
		OCC_I64TOREAL (0);
		break;
	}
	OCC_LDL (2);
	OCC_FPSTNLSN ();
	return E_NONE;
}

/* PROC p (VAL INT64 x, REAL64 r)   r := REAL64 ROUND x */
static int id_i64_to_r64 (word *Wptr, int how)
{
	OCC_LOCALS;

	OCC_LDL (1);
	switch (how) {
	case 0:
		OCC_I64TOREAL (2);
		break;
	case 1:
		OCC_I64TOREAL ();
		OCC_REALRESULT (2);
		break;
	case 2:
		OCC_FPI64TOR64 ();
		break;
	default:
		OCC_I64TOREAL (0);
		break;
	}
	OCC_LDL (2);
	OCC_FPSTNLDB ();
	return E_NONE;
}

static void id_i64_to_real (void)
{
	unsigned int i;
	unsigned int flags;
	int how, gotk;

	id_begin ("r := REAL32 ROUND x (INT64 x)");
	for (i = 0; i < (N_I64_EDGES + ID_RANDOM); i++) {
		unsigned long long x = id_i64 (i);

		for (how = 0; how < 3; how++) {
			flags = 0;
			poke (id_cell (0), x, 8);
			poke (id_cell (1), ID_FILL, 8);
			id_param (1, id_cell (0));
			id_param (2, id_cell (1));
			gotk = id_i64_to_r32 (id_wptr (), how);
			id_case (gotk, peek (id_cell (1), 4), E_NONE, sf_from_i64 (SF_32, (long long) x, SF_NEAREST, &flags), -1, x, (unsigned int) how, 0);
		}
	}
	id_begin ("r := REAL64 ROUND x (INT64 x)");
	for (i = 0; i < (N_I64_EDGES + ID_RANDOM); i++) {
		unsigned long long x = id_i64 (i);

		for (how = 0; how < 4; how++) {
			flags = 0;
			poke (id_cell (0), x, 8);
			poke (id_cell (1), ID_FILL, 8);
			id_param (1, id_cell (0));
			id_param (2, id_cell (1));
			gotk = id_i64_to_r64 (id_wptr (), how);
			id_case (gotk, peek (id_cell (1), 8), E_NONE, sf_from_i64 (SF_64, (long long) x, SF_NEAREST, &flags), -1, x, (unsigned int) how, 0);
		}
	}
}
/*}}}*/
/*{{{  REAL to REAL */
/* PROC p (VAL REAL64 x, REAL32 r)   r := REAL32 ROUND x   /   r := REAL32 TRUNC x */
static int id_r64_to_r32 (word *Wptr, int trunc)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_FPLDNLDB ();
	if (trunc) {
		OCC_FPRZ ();
	}
	OCC_FPR64TOR32 ();
	OCC_LDL (2);
	OCC_FPCHKERR ();
	OCC_FPSTNLSN ();
	return E_NONE;
}

/* PROC p (VAL REAL32 x, REAL64 r)   r := REAL64 x */
static int id_r32_to_r64 (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	OCC_FPR32TOR64 ();
	OCC_LDL (2);
	OCC_FPCHKERR ();
	OCC_FPSTNLDB ();
	return E_NONE;
}

static void id_real_to_real (void)
{
	unsigned int i;
	unsigned int flags;
	unsigned long long want;
	int trunc, gotk, wantk;

	id_begin ("r := REAL32 ROUND x, REAL32 TRUNC x (REAL64 x)");
	for (i = 0; i < (N_F64_EDGES + ID_RANDOM); i++) {
		unsigned long long x = id_f64 (i);

		for (trunc = 0; trunc < 2; trunc++) {
			flags = 0;
			want = sf_convert (SF_64, SF_32, x, trunc ? SF_ZERO : SF_NEAREST, &flags);
			wantk = id_fp_error (flags);
			poke (id_cell (0), x, 8);
			poke (id_cell (1), ID_FILL, 8);
			id_param (1, id_cell (0));
			id_param (2, id_cell (1));
			gotk = id_r64_to_r32 (id_wptr (), trunc);
			id_case (gotk, peek (id_cell (1), 4), wantk, (wantk == E_NONE) ? want : (ID_FILL & 0xffffffffULL), SF_32, x, (unsigned int) trunc, 0);
		}
	}
	id_begin ("r := REAL64 x (REAL32 x)");
	for (i = 0; i < (N_F32_EDGES + ID_RANDOM); i++) {
		unsigned int x = id_f32 (i);

		flags = 0;
		want = sf_convert (SF_32, SF_64, x, SF_NEAREST, &flags);
		wantk = id_fp_error (flags);
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, x);
		id_param (2, id_cell (1));
		gotk = id_r32_to_r64 (id_wptr ());
		id_case (gotk, peek (id_cell (1), 8), wantk, (wantk == E_NONE) ? want : ID_FILL, SF_64, x, 0, 0);
	}
}
/*}}}*/
/*{{{  INT64 arithmetic */
/* PROC p (VAL INT64 a, b, INT64 r)   r := a + b */
static int id_i64_add (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDC (0);
	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_LDL (2);
	OCC_LDNL (0);
	OCC_LSUM ();
	OCC_LDL (3);
	OCC_STNL (0);
	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (2);
	OCC_LDNL (1);
	OCC_LADD ();
	OCC_LDL (3);
	OCC_STNL (1);
	return E_NONE;
}

/* r := a - b */
static int id_i64_sub (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDC (0);
	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_LDL (2);
	OCC_LDNL (0);
	OCC_LDIFF ();
	OCC_LDL (3);
	OCC_STNL (0);
	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (2);
	OCC_LDNL (1);
	OCC_LSUB ();
	OCC_LDL (3);
	OCC_STNL (1);
	return E_NONE;
}

/* r := a PLUS b */
static int id_i64_plus (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDC (0);
	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_LDL (2);
	OCC_LDNL (0);
	OCC_LSUM ();
	OCC_LDL (3);
	OCC_STNL (0);
	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (2);
	OCC_LDNL (1);
	OCC_LSUM ();
	OCC_LDL (3);
	OCC_STNL (1);
	return E_NONE;
}

/* r := a MINUS b */
static int id_i64_minus (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDC (0);
	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_LDL (2);
	OCC_LDNL (0);
	OCC_LDIFF ();
	OCC_LDL (3);
	OCC_STNL (0);
	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (2);
	OCC_LDNL (1);
	OCC_LDIFF ();
	OCC_LDL (3);
	OCC_STNL (1);
	return E_NONE;
}

/* PROC p (VAL INT64 a, INT64 r)   r := -a */
static int id_i64_neg (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDC (0);
	OCC_LDC (0);
	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_LDIFF ();
	OCC_LDL (2);
	OCC_STNL (0);
	OCC_LDC (0);
	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LSUB ();
	OCC_LDL (2);
	OCC_STNL (1);
	return E_NONE;
}

/* PROC p (VAL INT64 a, b, BOOL r)   r := a > b */
static int id_i64_gt (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (2);
	OCC_LDNL (1);
	OCC_GT ();
	OCC_BOOLINVERT ();
	ID_CJ (l40);
	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (2);
	OCC_LDNL (1);
	OCC_DIFF ();
	OCC_EQC (0);
	ID_CJ (l41);
	OCC_LDC (1);
	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_LDL (2);
	OCC_LDNL (0);
	OCC_LDIFF ();
	OCC_REV ();
l40:
	OCC_BOOLINVERT ();
l41:
	OCC_LDL (3);
	OCC_SB ();
	return E_NONE;
}

/* PROC p (VAL INT64 a, b, BOOL r)   r := a = b */
static int id_i64_eq (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_LDL (2);
	OCC_LDNL (0);
	OCC_DIFF ();
	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (2);
	OCC_LDNL (1);
	OCC_DIFF ();
	OCC_OR ();
	OCC_EQC (0);
	OCC_LDL (3);
	OCC_SB ();
	return E_NONE;
}

/* PROC p (VAL INT64 a, VAL INT n, INT64 r)   r := a << n   /   r := a >> n */
static int id_i64_shift (word *Wptr, int right)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (2);
	OCC_LDC (65);
	OCC_CSUB0 ();
	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_REV ();
	if (right) {
		OCC_LSHR ();
	} else {
		OCC_LSHL ();
	}
	OCC_LDL (3);
	OCC_STNL (0);
	OCC_LDL (3);
	OCC_STNL (1);
	return E_NONE;
}

/* PROC p (VAL INT a, INT64 r)   r := INT64 a */
static int id_int_to_i64 (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_XDBLE ();
	OCC_LDL (2);
	OCC_STNL (0);
	OCC_LDL (2);
	OCC_STNL (1);
	return E_NONE;
}

/* PROC p (VAL INT64 a, INT r)   r := INT a */
static int id_i64_to_int (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDNL (1);
	OCC_LDL (1);
	OCC_LDNL (0);
	OCC_CSNGL ();
	OCC_LDL (2);
	OCC_STNL (0);
	return E_NONE;
}

static void id_i64_pair (unsigned int i, unsigned long long *a, unsigned long long *b)
{
	if (i < (N_I64_EDGES * N_I64_EDGES)) {
		*a = i64_edges[i / N_I64_EDGES];
		*b = i64_edges[i % N_I64_EDGES];
	} else {
		*a = gen_i64 ();
		*b = gen_i64 ();
		switch (rnd_below (8)) {
		case 0:
			*b = *a;
			break;
		case 1:
			*b = *a + 1;
			break;
		case 2:
			*b = *a - 1;
			break;
		case 3:
			*b = 0ULL - *a;
			break;
		case 4:
			/* the same high word */
			*b = (*a & 0xffffffff00000000ULL) | (*b & 0xffffffffULL);
			break;
		default:
			break;
		}
	}
}

static void id_i64_setup (unsigned long long a, unsigned long long b)
{
	poke (id_cell (0), a, 8);
	poke (id_cell (1), b, 8);
	poke (id_cell (2), ID_FILL, 8);
	id_param (1, id_cell (0));
	id_param (2, id_cell (1));
	id_param (3, id_cell (2));
}

static void id_i64_arithmetic (void)
{
	unsigned int i;
	unsigned long long a, b;
	int gotk;

	id_begin ("r := a + b, a - b (INT64)");
	for (i = 0; i < ((N_I64_EDGES * N_I64_EDGES) + ID_RANDOM); i++) {
		int sub;

		id_i64_pair (i, &a, &b);
		for (sub = 0; sub < 2; sub++) {
			__int128 exact = sub ? ((__int128) (long long) a - (__int128) (long long) b) : ((__int128) (long long) a + (__int128) (long long) b);
			unsigned long long wrapped = sub ? (a - b) : (a + b);
			int fits = (exact == (__int128) (long long) wrapped);

			id_i64_setup (a, b);
			gotk = sub ? id_i64_sub (id_wptr ()) : id_i64_add (id_wptr ());
			if (fits || config.no_checks) {
				id_case (gotk, peek (id_cell (2), 8), E_NONE, wrapped, -1, a, b, (unsigned int) sub);
			} else {
				/* the low word is stored before the high words are added and found not to fit */
				id_case (gotk, peek (id_cell (2), 8), E_OVERFLOW,
						(ID_FILL & 0xffffffff00000000ULL) | (wrapped & 0xffffffffULL), -1, a, b, (unsigned int) sub);
			}
		}
	}
	id_begin ("r := a PLUS b, a MINUS b (INT64)");
	for (i = 0; i < ((N_I64_EDGES * N_I64_EDGES) + ID_RANDOM); i++) {
		id_i64_pair (i, &a, &b);
		id_i64_setup (a, b);
		gotk = id_i64_plus (id_wptr ());
		id_case (gotk, peek (id_cell (2), 8), E_NONE, a + b, -1, a, b, 0);
		id_i64_setup (a, b);
		gotk = id_i64_minus (id_wptr ());
		id_case (gotk, peek (id_cell (2), 8), E_NONE, a - b, -1, a, b, 1);
	}
	id_begin ("r := -a (INT64)");
	for (i = 0; i < (N_I64_EDGES + ID_RANDOM); i++) {
		a = id_i64 (i);
		poke (id_cell (0), a, 8);
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, id_cell (0));
		id_param (2, id_cell (1));
		gotk = id_i64_neg (id_wptr ());
		if ((a != 0x8000000000000000ULL) || config.no_checks) {
			id_case (gotk, peek (id_cell (1), 8), E_NONE, 0ULL - a, -1, a, 0, 0);
		} else {
			id_case (gotk, peek (id_cell (1), 8), E_OVERFLOW, ID_FILL & 0xffffffff00000000ULL, -1, a, 0, 0);
		}
	}
	id_begin ("r := a > b, a = b (INT64)");
	for (i = 0; i < ((N_I64_EDGES * N_I64_EDGES) + ID_RANDOM); i++) {
		id_i64_pair (i, &a, &b);
		id_i64_setup (a, b);
		gotk = id_i64_gt (id_wptr ());
		id_case (gotk, peek (id_cell (2), 1), E_NONE, ((long long) a > (long long) b) ? 1 : 0, -1, a, b, 0);
		id_i64_setup (a, b);
		gotk = id_i64_eq (id_wptr ());
		id_case (gotk, peek (id_cell (2), 1), E_NONE, (a == b) ? 1 : 0, -1, a, b, 1);
	}
	id_begin ("r := a << n, a >> n (INT64)");
	for (i = 0; i < ((N_I64_EDGES * 70) + ID_RANDOM); i++) {
		tword n;
		int right;

		if (i < (N_I64_EDGES * 70)) {
			a = i64_edges[i / 70];
			n = (i % 70) - 2;
		} else {
			a = gen_i64 ();
			n = chance (80) ? rnd_below (66) : gen_int ();
		}
		for (right = 0; right < 2; right++) {
			unsigned long long want = (n >= 64) ? 0 : (right ? (a >> n) : (a << n));

			poke (id_cell (0), a, 8);
			poke (id_cell (2), ID_FILL, 8);
			id_param (1, id_cell (0));
			id_param (2, n);
			id_param (3, id_cell (2));
			gotk = id_i64_shift (id_wptr (), right);
			if ((n < 65) || config.no_checks) {
				id_case (gotk, peek (id_cell (2), 8), E_NONE, want, -1, a, n, (unsigned int) right);
			} else {
				id_case (gotk, peek (id_cell (2), 8), E_RANGE, ID_FILL, -1, a, n, (unsigned int) right);
			}
		}
	}
	id_begin ("r := INT64 a (INT a), r := INT a (INT64 a)");
	for (i = 0; i < (N_INT_EDGES + ID_RANDOM); i++) {
		tword x = id_int (i);

		poke (id_cell (1), ID_FILL, 8);
		id_param (1, x);
		id_param (2, id_cell (1));
		gotk = id_int_to_i64 (id_wptr ());
		id_case (gotk, peek (id_cell (1), 8), E_NONE, (unsigned long long) (long long) (int) x, -1, x, 0, 0);
	}
	for (i = 0; i < (N_I64_EDGES + ID_RANDOM); i++) {
		a = id_i64 (i);
		poke (id_cell (0), a, 8);
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, id_cell (0));
		id_param (2, id_cell (1));
		gotk = id_i64_to_int (id_wptr ());
		if (((long long) a == (long long) (int) (tword) a) || !config.check_csngl || config.no_checks) {
			id_case (gotk, peek (id_cell (1), 4), E_NONE, a & 0xffffffffULL, -1, a, 1, 0);
		} else {
			id_case (gotk, peek (id_cell (1), 4), E_RANGE, ID_FILL & 0xffffffffULL, -1, a, 1, 0);
		}
	}
}
/*}}}*/
/*{{{  REAL expressions and comparisons */
/* PROC p (VAL REAL64 a, b, c, REAL64 r)   r := ((a * b) + c) / (a - b) */
static int id_r64_expr (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_FPLDNLDB ();
	OCC_LDL (2);
	OCC_FPLDNLMULDB ();
	OCC_LDL (3);
	OCC_FPLDNLADDDB ();
	OCC_LDL (1);
	OCC_FPLDNLDB ();
	OCC_LDL (2);
	OCC_FPLDNLDB ();
	OCC_FPSUB ();
	OCC_FPDIV ();
	OCC_LDL (4);
	OCC_FPCHKERR ();
	OCC_FPSTNLDB ();
	return E_NONE;
}

/* PROC p (VAL REAL32 a, b, c, REAL32 r)   r := ((a * b) + c) / (a - b) */
static int id_r32_expr (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	OCC_LDLP (2);
	OCC_FPLDNLMULSN ();
	OCC_LDLP (3);
	OCC_FPLDNLADDSN ();
	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	OCC_LDLP (2);
	OCC_FPLDNLSN ();
	OCC_FPSUB ();
	OCC_FPDIV ();
	OCC_LDL (4);
	OCC_FPCHKERR ();
	OCC_FPSTNLSN ();
	return E_NONE;
}

/* PROC p (VAL REAL64 a, b, BOOL r)   r := a > b */
static int id_r64_gt (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_FPLDNLDB ();
	OCC_LDL (2);
	OCC_FPLDNLDB ();
	OCC_FPGT ();
	OCC_LDL (3);
	OCC_FPCHKERR ();
	OCC_SB ();
	return E_NONE;
}

/* PROC p (VAL REAL32 a, b, BOOL r)   r := a <= b */
static int id_r32_le (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	OCC_LDLP (2);
	OCC_FPLDNLSN ();
	OCC_FPGT ();
	OCC_BOOLINVERT ();
	OCC_LDL (3);
	OCC_FPCHKERR ();
	OCC_SB ();
	return E_NONE;
}

/* PROC p (VAL REAL64 a, REAL64 r)   r := DSQRT (DABS (a)) */
static int id_r64_sqrt_abs (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_FPLDNLDB ();
	OCC_FPABS ();
	OCC_REALRESULT (2);
	OCC_FPSQRT ();
	OCC_REALRESULT (2);
	OCC_LDL (2);
	OCC_FPCHKERR ();
	OCC_FPSTNLDB ();
	return E_NONE;
}

/* PROC p (VAL REAL32 a, b, REAL32 r)   r := a \ b */
static int id_r32_rem (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	OCC_LDLP (2);
	OCC_FPLDNLSN ();
	OCC_FPREM ();
	OCC_LDL (3);
	OCC_FPCHKERR ();
	OCC_FPSTNLSN ();
	return E_NONE;
}

static void id_real_expressions (void)
{
	unsigned int i;
	unsigned int flags;
	unsigned long long want;
	int gotk, wantk, c;

	id_begin ("r := ((a * b) + c) / (a - b) (REAL64)");
	for (i = 0; i < ((N_F64_EDGES * N_F64_EDGES) + (4 * ID_RANDOM)); i++) {
		unsigned long long x, y, z;

		if (i < (N_F64_EDGES * N_F64_EDGES)) {
			x = f64_edges[i / N_F64_EDGES];
			y = f64_edges[i % N_F64_EDGES];
			z = f64_edges[(i * 7) % N_F64_EDGES];
		} else {
			x = gen_f64 ();
			y = chance (40) ? f64_partner (x) : gen_f64 ();
			z = chance (30) ? f64_partner (y) : gen_f64 ();
		}
		flags = 0;
		want = sf_mul (SF_64, x, y, &flags);
		want = sf_add (SF_64, want, z, &flags);
		want = sf_div (SF_64, want, sf_sub (SF_64, x, y, &flags), &flags);
		wantk = id_fp_error (flags);
		poke (id_cell (0), x, 8);
		poke (id_cell (1), y, 8);
		poke (id_cell (2), z, 8);
		poke (id_cell (3), ID_FILL, 8);
		id_param (1, id_cell (0));
		id_param (2, id_cell (1));
		id_param (3, id_cell (2));
		id_param (4, id_cell (3));
		gotk = id_r64_expr (id_wptr ());
		id_case (gotk, peek (id_cell (3), 8), wantk, (wantk == E_NONE) ? want : ID_FILL, SF_64, x, y, z);
	}
	id_begin ("r := ((a * b) + c) / (a - b) (REAL32)");
	for (i = 0; i < ((N_F32_EDGES * N_F32_EDGES) + (4 * ID_RANDOM)); i++) {
		unsigned int x, y, z;

		if (i < (N_F32_EDGES * N_F32_EDGES)) {
			x = f32_edges[i / N_F32_EDGES];
			y = f32_edges[i % N_F32_EDGES];
			z = f32_edges[(i * 7) % N_F32_EDGES];
		} else {
			x = gen_f32 ();
			y = chance (40) ? f32_partner (x) : gen_f32 ();
			z = chance (30) ? f32_partner (y) : gen_f32 ();
		}
		flags = 0;
		want = sf_mul (SF_32, x, y, &flags);
		want = sf_add (SF_32, want, z, &flags);
		want = sf_div (SF_32, want, sf_sub (SF_32, x, y, &flags), &flags);
		wantk = id_fp_error (flags);
		poke (id_cell (3), ID_FILL, 8);
		id_param (1, x);
		id_param (2, y);
		id_param (3, z);
		id_param (4, id_cell (3));
		gotk = id_r32_expr (id_wptr ());
		id_case (gotk, peek (id_cell (3), 4), wantk, (wantk == E_NONE) ? want : (ID_FILL & 0xffffffffULL), SF_32, x, y, z);
	}
	/* a comparison with a not-a-number is "true" for > and sets "invalid operation" */
	id_begin ("r := a > b (REAL64)");
	for (i = 0; i < ((N_F64_EDGES * N_F64_EDGES) + ID_RANDOM); i++) {
		unsigned long long x, y;

		if (i < (N_F64_EDGES * N_F64_EDGES)) {
			x = f64_edges[i / N_F64_EDGES];
			y = f64_edges[i % N_F64_EDGES];
		} else {
			x = gen_f64 ();
			y = chance (50) ? f64_partner (x) : gen_f64 ();
		}
		c = sf_compare (SF_64, x, y);
		wantk = id_fp_error ((c == 2) ? SF_INVALID : 0);
		poke (id_cell (0), x, 8);
		poke (id_cell (1), y, 8);
		poke (id_cell (2), ID_FILL, 8);
		id_param (1, id_cell (0));
		id_param (2, id_cell (1));
		id_param (3, id_cell (2));
		gotk = id_r64_gt (id_wptr ());
		id_case (gotk, peek (id_cell (2), 1), wantk, (wantk == E_NONE) ? (((c == 1) || (c == 2)) ? 1 : 0) : (ID_FILL & 0xff), -1, x, y, 0);
	}
	id_begin ("r := a <= b (REAL32)");
	for (i = 0; i < ((N_F32_EDGES * N_F32_EDGES) + ID_RANDOM); i++) {
		unsigned int x, y;

		if (i < (N_F32_EDGES * N_F32_EDGES)) {
			x = f32_edges[i / N_F32_EDGES];
			y = f32_edges[i % N_F32_EDGES];
		} else {
			x = gen_f32 ();
			y = chance (50) ? f32_partner (x) : gen_f32 ();
		}
		c = sf_compare (SF_32, x, y);
		wantk = id_fp_error ((c == 2) ? SF_INVALID : 0);
		poke (id_cell (2), ID_FILL, 8);
		id_param (1, x);
		id_param (2, y);
		id_param (3, id_cell (2));
		gotk = id_r32_le (id_wptr ());
		id_case (gotk, peek (id_cell (2), 1), wantk, (wantk == E_NONE) ? (((c == 1) || (c == 2)) ? 0 : 1) : (ID_FILL & 0xff), -1, x, y, 0);
	}
	id_begin ("r := DSQRT (DABS (a)) (REAL64)");
	for (i = 0; i < (N_F64_EDGES + ID_RANDOM); i++) {
		unsigned long long x = id_f64 (i);

		flags = 0;
		want = sf_sqrt (SF_64, x & 0x7fffffffffffffffULL, &flags);
		wantk = id_fp_error (flags);
		poke (id_cell (0), x, 8);
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, id_cell (0));
		id_param (2, id_cell (1));
		gotk = id_r64_sqrt_abs (id_wptr ());
		id_case (gotk, peek (id_cell (1), 8), wantk, (wantk == E_NONE) ? want : ID_FILL, SF_64, x, 0, 0);
	}
	id_begin ("r := a \\ b (REAL32)");
	for (i = 0; i < ((N_F32_EDGES * N_F32_EDGES) + ID_RANDOM); i++) {
		unsigned int x, y;

		if (i < (N_F32_EDGES * N_F32_EDGES)) {
			x = f32_edges[i / N_F32_EDGES];
			y = f32_edges[i % N_F32_EDGES];
		} else {
			x = gen_f32 ();
			y = chance (50) ? f32_partner (x) : gen_f32 ();
		}
		flags = 0;
		want = sf_rem (SF_32, x, y, &flags);
		wantk = id_fp_error (flags);
		poke (id_cell (2), ID_FILL, 8);
		id_param (1, x);
		id_param (2, y);
		id_param (3, id_cell (2));
		gotk = id_r32_rem (id_wptr ());
		id_case (gotk, peek (id_cell (2), 4), wantk, (wantk == E_NONE) ? want : (ID_FILL & 0xffffffffULL), SF_32, x, y, 0);
	}
}
/*}}}*/
/*{{{  INT, BYTE, INT16, arrays */
/* PROC p (VAL INT a, BYTE r)   r := BYTE a */
static int id_int_to_byte (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDC (256);
	OCC_CSUB0 ();
	OCC_LDL (2);
	OCC_SB ();
	return E_NONE;
}

/* PROC p (VAL INT a, INT16 r)   r := INT16 a   (workspace word 3 is a temporary) */
static int id_int_to_i16 (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDC (32768);
	OCC_CWORD ();
	OCC_STL (3);
	OCC_LDLP (3);
	OCC_LDL (2);
	OCC_LDC (2);
	OCC_MOVE ();
	return E_NONE;
}

/* PROC p (VAL INT16 a, INT r)   r := INT a */
static int id_i16_to_int (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDC (65535);
	OCC_AND ();
	OCC_WIDENSHORT ();
	OCC_LDL (2);
	OCC_STNL (0);
	return E_NONE;
}

/* PROC p (VAL []INT a, VAL INT i, INT r)   r := a[i]   (the size of a is the second parameter) */
static int id_subscript (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (3);
	OCC_LDL (2);
	OCC_CSUB0 ();
	OCC_LDL (1);
	OCC_WSUB ();
	OCC_LDNL (0);
	OCC_LDL (4);
	OCC_STNL (0);
	return E_NONE;
}

/* PROC p (VAL INT a, b, INT q, r)   q := a / b   then   r := a \ b */
static int id_divrem (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDL (2);
	OCC_DIV ();
	OCC_LDL (3);
	OCC_STNL (0);
	OCC_LDL (1);
	OCC_LDL (2);
	OCC_REM ();
	OCC_LDL (4);
	OCC_STNL (0);
	return E_NONE;
}

/* PROC p (VAL INT a, b, INT r)   r := a * b   /   r := a TIMES b */
static int id_multiply (word *Wptr, int times)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_LDL (2);
	if (times) {
		OCC_PROD ();
	} else {
		OCC_MUL ();
	}
	OCC_LDL (3);
	OCC_STNL (0);
	return E_NONE;
}

static void id_small_integers (void)
{
	unsigned int i;
	int gotk;

	id_begin ("r := BYTE a, r := INT16 a (INT a), r := INT a (INT16 a)");
	for (i = 0; i < (N_INT_EDGES + ID_RANDOM); i++) {
		tword x = id_int (i);

		poke (id_cell (1), ID_FILL, 8);
		id_param (1, x);
		id_param (2, id_cell (1));
		gotk = id_int_to_byte (id_wptr ());
		if ((x < 256) || config.no_checks) {
			id_case (gotk, peek (id_cell (1), 8), E_NONE, (ID_FILL & ~0xffULL) | (x & 0xff), -1, x, 0, 0);
		} else {
			id_case (gotk, peek (id_cell (1), 8), E_RANGE, ID_FILL, -1, x, 0, 0);
		}

		poke (id_cell (1), ID_FILL, 8);
		id_param (1, x);
		id_param (2, id_cell (1));
		gotk = id_int_to_i16 (id_wptr ());
		if (((int) x >= -32768) && ((int) x <= 32767)) {
			id_case (gotk, peek (id_cell (1), 8), E_NONE, (ID_FILL & ~0xffffULL) | (x & 0xffff), -1, x, 1, 0);
		} else {
			id_case (gotk, peek (id_cell (1), 8), E_RANGE, ID_FILL, -1, x, 1, 0);
		}

		poke (id_cell (1), ID_FILL, 8);
		id_param (1, x);
		id_param (2, id_cell (1));
		gotk = id_i16_to_int (id_wptr ());
		id_case (gotk, peek (id_cell (1), 4), E_NONE, (x & 0x8000u) ? (x | 0xffff0000u) : (x & 0xffffu), -1, x, 2, 0);
	}
	id_begin ("r := a[i] (VAL []INT a)");
	for (i = 0; i < (N_INT_EDGES + ID_RANDOM); i++) {
		tword size = 1 + rnd_below (8);
		tword n = (i < N_INT_EDGES) ? int_edges[i] : (chance (80) ? rnd_below (10) : gen_int ());
		unsigned int k;

		for (k = 0; k < 8; k++) {
			poke (id_cell (4) + (4 * k), 0x1000 + k, 4);
		}
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, id_cell (4));
		id_param (2, size);
		id_param (3, n);
		id_param (4, id_cell (1));
		if ((n >= size) && config.no_checks) {
			/* unchecked, the sequence reads whatever the subscript leads to */
			continue;
		}
		gotk = id_subscript (id_wptr ());
		if (n < size) {
			id_case (gotk, peek (id_cell (1), 4), E_NONE, 0x1000 + n, -1, n, size, 0);
		} else {
			id_case (gotk, peek (id_cell (1), 4), E_RANGE, ID_FILL & 0xffffffffULL, -1, n, size, 0);
		}
	}
	id_begin ("q := a / b, r := a \\ b (INT)");
	for (i = 0; i < ((N_INT_EDGES * N_INT_EDGES) + ID_RANDOM); i++) {
		tword x, y;
		long long sx, sy;

		if (i < (N_INT_EDGES * N_INT_EDGES)) {
			x = int_edges[i / N_INT_EDGES];
			y = int_edges[i % N_INT_EDGES];
		} else {
			x = gen_int ();
			y = chance (40) ? (tword) ((int) rnd_below (9) - 4) : gen_int ();
		}
		sx = (long long) (int) x;
		sy = (long long) (int) y;
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, x);
		id_param (2, y);
		id_param (3, id_cell (1));
		id_param (4, id_cell (1) + 4);
		gotk = id_divrem (id_wptr ());
		if (y == 0) {
			id_case (gotk, peek (id_cell (1), 8), E_DIVZERO, ID_FILL, -1, x, y, 0);
		} else if ((x == 0x80000000u) && (y == 0xffffffffu)) {
			id_case (gotk, peek (id_cell (1), 8), E_OVERFLOW, ID_FILL, -1, x, y, 0);
		} else {
			id_case (gotk, peek (id_cell (1), 8), E_NONE,
					(((unsigned long long) (sx % sy) & 0xffffffffULL) << 32) | ((unsigned long long) (sx / sy) & 0xffffffffULL), -1, x, y, 0);
		}
	}
	id_begin ("r := a * b, a TIMES b (INT)");
	for (i = 0; i < ((N_INT_EDGES * N_INT_EDGES) + ID_RANDOM); i++) {
		tword x, y;
		long long exact;

		if (i < (N_INT_EDGES * N_INT_EDGES)) {
			x = int_edges[i / N_INT_EDGES];
			y = int_edges[i % N_INT_EDGES];
		} else {
			x = gen_int ();
			y = gen_int ();
		}
		exact = (long long) (int) x * (long long) (int) y;
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, x);
		id_param (2, y);
		id_param (3, id_cell (1));
		gotk = id_multiply (id_wptr (), 0);
		if (((exact >= -2147483648LL) && (exact <= 2147483647LL)) || config.no_checks) {
			id_case (gotk, peek (id_cell (1), 4), E_NONE, (unsigned long long) exact & 0xffffffffULL, -1, x, y, 0);
		} else {
			id_case (gotk, peek (id_cell (1), 4), E_OVERFLOW, ID_FILL & 0xffffffffULL, -1, x, y, 0);
		}
		poke (id_cell (1), ID_FILL, 8);
		gotk = id_multiply (id_wptr (), 1);
		id_case (gotk, peek (id_cell (1), 4), E_NONE, (unsigned long long) exact & 0xffffffffULL, -1, x, y, 1);
	}
}
/*}}}*/
/*{{{  results of a REAL FUNCTION */
/*
 *	The reals a FUNCTION returns are on the floating-point stack when it
 *	executes RET, and its caller finds them there.  In C the stack is
 *	local to a function, so the one that returns saves them with
 *	OCC_FPRESULT_SAVE just before it returns and the one that called
 *	fetches them with OCC_FPRESULT_LOAD just after the call.
 */

/* REAL64 FUNCTION f (VAL REAL64 x) IS x + x : */
static int id_f_r64 (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_FPLDNLDB ();
	OCC_FPDUP ();
	OCC_FPADD ();
	OCC_FPRESULT_SAVE (1);
	return E_NONE;
}

/* REAL32 FUNCTION f (VAL REAL32 x) IS x + x : */
static int id_f_r32 (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	OCC_FPDUP ();
	OCC_FPADD ();
	OCC_FPRESULT_SAVE (1);
	return E_NONE;
}

/* REAL32, REAL64 FUNCTION f (VAL REAL32 x, VAL REAL64 y) IS x, y :   (the first result is the top of the stack) */
static int id_f_two (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (2);
	OCC_FPLDNLDB ();
	OCC_LDLP (1);
	OCC_FPLDNLSN ();
	OCC_FPRESULT_SAVE (2);
	return E_NONE;
}

/* a function that returns an INT64 converted to a real without having said which */
static int id_f_i64 (word *Wptr)
{
	OCC_LOCALS;

	OCC_LDL (1);
	OCC_I64TOREAL (0);
	OCC_FPRESULT_SAVE (1);
	return E_NONE;
}

/* r := f (...) with one REAL64 result, the address of r in workspace word 2 */
static int id_call_r64 (word *Wptr)
{
	OCC_LOCALS;

	OCC_FPRESULT_LOAD (1);
	OCC_LDL (2);
	OCC_FPCHKERR ();
	OCC_FPSTNLDB ();
	return E_NONE;
}

/* the same with a REAL32 result */
static int id_call_r32 (word *Wptr)
{
	OCC_LOCALS;

	OCC_FPRESULT_LOAD (1);
	OCC_LDL (2);
	OCC_FPCHKERR ();
	OCC_FPSTNLSN ();
	return E_NONE;
}

/* r1, r2 := f (...): a REAL32 to the address in workspace word 3, a REAL64 to that in word 4 */
static int id_call_two (word *Wptr)
{
	OCC_LOCALS;

	OCC_FPRESULT_LOAD (2);
	OCC_LDL (3);
	OCC_FPSTNLSN ();
	OCC_LDL (4);
	OCC_FPSTNLDB ();
	return E_NONE;
}

static void id_function_results (void)
{
	unsigned int i;
	unsigned int flags;
	unsigned long long want;
	int gotk;

	id_begin ("r := f (x) (REAL FUNCTION f)");
	for (i = 0; i < (N_F64_EDGES + ID_RANDOM); i++) {
		unsigned long long x = id_f64 (i);
		unsigned int y = id_f32 (i);

		/* a REAL64: the flags of the function are its own, the caller starts without any */
		flags = 0;
		want = sf_add (SF_64, x, x, &flags);
		poke (id_cell (0), x, 8);
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, id_cell (0));
		id_param (2, id_cell (1));
		gotk = id_f_r64 (id_wptr ());
		if (gotk == E_NONE) {
			gotk = id_call_r64 (id_wptr ());
		}
		id_case (gotk, peek (id_cell (1), 8), E_NONE, want, SF_64, x, 0, 0);

		/* a REAL32 */
		flags = 0;
		want = sf_add (SF_32, y, y, &flags);
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, y);
		id_param (2, id_cell (1));
		gotk = id_f_r32 (id_wptr ());
		if (gotk == E_NONE) {
			gotk = id_call_r32 (id_wptr ());
		}
		id_case (gotk, peek (id_cell (1), 4), E_NONE, want, SF_32, y, 1, 0);

		/* two results */
		poke (id_cell (0), x, 8);
		poke (id_cell (1), ID_FILL, 8);
		poke (id_cell (2), ID_FILL, 8);
		id_param (1, y);
		id_param (2, id_cell (0));
		id_param (3, id_cell (1));
		id_param (4, id_cell (2));
		gotk = id_f_two (id_wptr ());
		if (gotk == E_NONE) {
			gotk = id_call_two (id_wptr ());
		}
		id_case (gotk, peek (id_cell (1), 4), E_NONE, y, -1, y, x, 2);
		id_case (gotk, peek (id_cell (2), 8), E_NONE, x, -1, y, x, 3);
	}
	for (i = 0; i < (N_I64_EDGES + ID_RANDOM); i++) {
		unsigned long long x = id_i64 (i);

		/* an integer still to be rounded passes through a return as it is, and is rounded once, by the store */
		flags = 0;
		poke (id_cell (0), x, 8);
		poke (id_cell (1), ID_FILL, 8);
		id_param (1, id_cell (0));
		id_param (2, id_cell (1));
		gotk = id_f_i64 (id_wptr ());
		if (gotk == E_NONE) {
			gotk = id_call_r32 (id_wptr ());
		}
		id_case (gotk, peek (id_cell (1), 4), E_NONE, sf_from_i64 (SF_32, (long long) x, SF_NEAREST, &flags), -1, x, 4, 0);
	}
}
/*}}}*/

static void idioms (void)
{
	id_real_to_i64 ();
	id_real_to_int ();
	id_int_to_real ();
	id_i64_to_real ();
	id_real_to_real ();
	id_i64_arithmetic ();
	id_real_expressions ();
	id_small_integers ();
	id_function_results ();
}
