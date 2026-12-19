/*
 *	ops-test.c -- unit tests of occam_wasm_ops.h, the semantics of the ETC
 *	instructions for the WebAssembly back end of tranx86 (see ops-test.h)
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ops-test.h"
#include "softfp.h"

/*{{{  the arena: all the memory the instructions under test are let loose on */
#define ARENA_SIZE	512
/* workspace pointers are kept within [WS_LOW, WS_HIGH), workspace offsets within +/- LOCAL_RANGE words */
#define WS_LOW		192
#define WS_HIGH		320
#define LOCAL_RANGE	16

static union {
	unsigned char b[ARENA_SIZE];
	unsigned int w[ARENA_SIZE / 4];
	double align;
} arena;

/* the model's copy */
static unsigned char shadow[ARENA_SIZE];

#if defined (__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 4)
/* as in a WebAssembly module: an occam address is the pointer */
#define TEST_BASE	((tword) (__UINTPTR_TYPE__) arena.b)
#else
/* a host with wider pointers: the arena gets an occam address, and the header is told how to get from one to the other */
#define TEST_BASE	0x40000000u
#define OCC_ADDR_TO_PTR(a)	((void *) (arena.b + (unsigned int) ((unsigned int) (a) - TEST_BASE)))
#define OCC_PTR_TO_ADDR(p)	((unsigned int) (TEST_BASE + (unsigned int) ((unsigned char *) (p) - arena.b)))
#endif
/*}}}*/
/*{{{  the header under test */
#include <ccsp_wasm.h>

/* unless it is told otherwise, FPCHKERR is to look at "division by zero" and "overflow" */
#ifdef OCC_FP_CHECK_MASK
#define TEST_CHECK_MASK		(OCC_FP_CHECK_MASK)
#else
#define TEST_CHECK_MASK		(SF_DIVZERO | SF_OVERFLOW)
#endif

/*
 *	An error ends the executor: it stores the state as it is at that
 *	moment, so that "an error changes nothing" can be checked, and
 *	returns the kind.
 */
#define OCC_ERROR(kind)		\
	do {			\
		X_SAVE ();	\
		return (kind);	\
	} while (0)

#include <occam_wasm_ops.h>

ccsp_occam_regs_t ccsp_occam_regs;

/* the two sides of the comparison number these things separately */
_Static_assert ((OCC_ERR_OVERFLOW == E_OVERFLOW) && (OCC_ERR_DIVZERO == E_DIVZERO) && (OCC_ERR_RANGE == E_RANGE)
		&& (OCC_ERR_FLOAT == E_FLOAT) && (OCC_ERR_SETERR == E_SETERR), "error kinds");
_Static_assert ((OCC_FP_NONE == T_NONE) && (OCC_FP_SN == T_SN) && (OCC_FP_DB == T_DB) && (OCC_FP_I64 == T_I64), "entry types");
_Static_assert ((OCC_FP_RN == SF_NEAREST) && (OCC_FP_RP == SF_UP) && (OCC_FP_RM == SF_DOWN) && (OCC_FP_RZ == SF_ZERO), "rounding modes");
_Static_assert ((OCC_FP_INVALID == SF_INVALID) && (OCC_FP_DIVZERO == SF_DIVZERO) && (OCC_FP_OVERFLOW == SF_OVERFLOW)
		&& (OCC_FP_UNDERFLOW == SF_UNDERFLOW) && (OCC_FP_INEXACT == SF_INEXACT), "status bits");
_Static_assert ((OCC_FP_CHECK_MASK) == TEST_CHECK_MASK, "flags that FPCHKERR looks at");
_Static_assert (sizeof (word) == 4, "word");
/*}}}*/
/*{{{  executors: one function per macro */
#define X_LOAD()							\
	OCC_LOCALS;							\
	word *Wptr = (word *) OCC_ADDR_TO_PTR (xm->wptr);		\
									\
	A = xm->a;							\
	B = xm->b;							\
	C = xm->c;							\
	occ_fa.i = (long long) xm->f[0];				\
	occ_fb.i = (long long) xm->f[1];				\
	occ_fc.i = (long long) xm->f[2];				\
	occ_fat = xm->ft[0];						\
	occ_fbt = xm->ft[1];						\
	occ_fct = xm->ft[2];						\
	occ_fprm = xm->rm;						\
	OCC_FP_STATUS = xm->st

#define X_SAVE()							\
	do {								\
		xm->a = A;						\
		xm->b = B;						\
		xm->c = C;						\
		xm->f[0] = (tdword) occ_fa.i;				\
		xm->f[1] = (tdword) occ_fb.i;				\
		xm->f[2] = (tdword) occ_fc.i;				\
		xm->ft[0] = occ_fat;					\
		xm->ft[1] = occ_fbt;					\
		xm->ft[2] = occ_fct;					\
		xm->rm = occ_fprm;					\
		xm->st = OCC_FP_STATUS;					\
		xm->wptr = OCC_PTR_TO_ADDR (Wptr);			\
	} while (0)

/* how the macro is written: with its operand, or with none (MACRO is the whole name: one that was pasted from a
   piece like NULL would be expanded on the way) */
#define X_CALL_OPK_NONE(MACRO)	(void) n; MACRO ()
#define X_CALL_OPK_INT(MACRO)	MACRO (n)
#define X_CALL_OPK_LOCAL(MACRO)	MACRO (n)
#define X_CALL_OPK_SMALL(MACRO)	MACRO (n)
#define X_CALL_OPK_SHIFT(MACRO)	MACRO (n)
#define X_CALL_OPK_TYPE(MACRO)	MACRO (n)

#define X_EXECUTOR(NAME, OPK, PREP)			\
	static int x_##NAME (mach_t *xm, int n)		\
	{						\
		X_LOAD ();				\
		X_CALL_##OPK (OCC_##NAME);		\
		X_SAVE ();				\
		return E_NONE;				\
	}

OPS_LIST (X_EXECUTOR)

/* I64TOREAL as the ETC special is written, without an operand */
static int x_I64TOREAL_plain (mach_t *xm)
{
	X_LOAD ();
	OCC_I64TOREAL ();
	X_SAVE ();
	return E_NONE;
}

/* what a generated function starts with */
static int x_LOCALS (mach_t *xm)
{
	OCC_LOCALS;
	word *Wptr = (word *) OCC_ADDR_TO_PTR (xm->wptr);

	X_SAVE ();
	return E_NONE;
}

#define X_TABLE(NAME, OPK, PREP)	{ #NAME, x_##NAME, OPK, PREP },
static const struct {
	const char *name;
	int (*exec) (mach_t *xm, int n);
	int opk;
	int prep;
} ops[I_COUNT] = {
	OPS_LIST (X_TABLE)
};
/*}}}*/
/*{{{  bookkeeping */
static struct {
	unsigned long cases;		/* times run */
	unsigned long raised;		/* ... of which the instruction raised an error */
	unsigned long tvm;		/* ... and of which the Transterpreter was asked too */
	unsigned long failures;
} stats[I_COUNT];

static unsigned long total_failures;
static unsigned long other_checks, other_failures;

static model_config_t config;
static model_mem_t mmem;
static mach_t cur;			/* the state the next instruction starts from */

#define MAX_REPORTS_PER_OP	3
#define MAX_REPORTS		60

static void print_state (const char *what, const mach_t *m)
{
	printf ("    %-8s A=%08x B=%08x C=%08x W=%08x  FA=%u:%016llx FB=%u:%016llx FC=%u:%016llx rm=%u st=%02x\n",
			what, m->a, m->b, m->c, m->wptr, m->ft[0], m->f[0], m->ft[1], m->f[1], m->ft[2], m->f[2], m->rm, m->st);
}
/*}}}*/
/*{{{  pseudo-random numbers (always the same ones) */
static unsigned long long rnd_state;

static unsigned long long rnd64 (void)
{
	unsigned long long z = (rnd_state += 0x9e3779b97f4a7c15ULL);

	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
	return z ^ (z >> 31);
}

static unsigned int rnd32 (void)
{
	return (unsigned int) (rnd64 () >> 32);
}

/* 0 .. n-1 */
static unsigned int rnd_below (unsigned int n)
{
	return (unsigned int) (((rnd64 () >> 32) * (unsigned long long) n) >> 32);
}

static int chance (unsigned int percent)
{
	return rnd_below (100) < percent;
}
/*}}}*/
/*{{{  integers worth trying */
static const tword int_edges[] = {
	0, 1, 2, 3, 4, 5, 7, 8, 15, 16, 31, 32, 33, 34, 63, 64, 65, 127, 128, 129, 255, 256,
	0x7fff, 0x8000, 0xffff, 0x10000, 0x3fffffff, 0x40000000, 0x7ffffffe, 0x7fffffff,
	0x80000000, 0x80000001, 0xc0000000, 0xffff7fff, 0xffff8000, 0xffffff7f, 0xffffff80,
	0xfffffffe, 0xffffffff, 0x55555555, 0xaaaaaaaa
};
#define N_INT_EDGES	((unsigned int) (sizeof (int_edges) / sizeof (int_edges[0])))

static const unsigned long long i64_edges[] = {
	0, 1, 2, 0xffffffffffffffffULL, 0xfffffffffffffffeULL,
	0x7fffffffULL, 0x80000000ULL, 0x80000001ULL, 0xffffffffULL, 0x100000000ULL,
	0xffffffff80000000ULL, 0xffffffff7fffffffULL, 0xffffffff00000000ULL,
	0xffffffULL, 0x1000000ULL, 0x1000001ULL, 0x1000002ULL, 0x1000003ULL,
	0xffffffffff000000ULL, 0xfffffffffeffffffULL,
	0x1fffffffffffffULL, 0x20000000000000ULL, 0x20000000000001ULL, 0x20000000000002ULL, 0x20000000000003ULL,
	0xffe0000000000000ULL, 0xffdfffffffffffffULL,
	0x7fffffffffffffffULL, 0x7ffffffffffffc00ULL, 0x7ffffffffffffdffULL, 0x7ffffffffffffe00ULL,
	0x7fffff8000000000ULL, 0x7fffffbfffffffffULL, 0x7fffffc000000000ULL,
	0x8000000000000000ULL, 0x8000000000000001ULL, 0x8000004000000000ULL, 0x8000004000000001ULL,
	0x4000000000000000ULL, 0x123456789abcdef0ULL
};
#define N_I64_EDGES	((unsigned int) (sizeof (i64_edges) / sizeof (i64_edges[0])))

static tword gen_int (void)
{
	unsigned int k = rnd_below (100);

	if (k < 30) {
		return int_edges[rnd_below (N_INT_EDGES)];
	} else if (k < 50) {
		return (tword) ((int) rnd_below (41) - 20);
	} else if (k < 75) {
		/* some number of significant bits, either sign */
		tword v = rnd32 () >> rnd_below (32);

		return chance (50) ? (0u - v) : v;
	}
	return rnd32 ();
}

static unsigned long long gen_i64 (void)
{
	unsigned int k = rnd_below (100);

	if (k < 35) {
		return i64_edges[rnd_below (N_I64_EDGES)];
	} else if (k < 50) {
		return (unsigned long long) (long long) ((int) rnd_below (41) - 20);
	} else if (k < 85) {
		unsigned long long v = rnd64 () >> rnd_below (64);

		return chance (50) ? (0ULL - v) : v;
	}
	return rnd64 ();
}
/*}}}*/
/*{{{  reals worth trying */
static const unsigned int f32_edges[] = {
	0x00000000, 0x80000000,			/* zeros */
	0x00000001, 0x80000001, 0x00000002, 0x00400000, 0x007fffff, 0x807fffff,	/* subnormal */
	0x00800000, 0x80800000, 0x00800001, 0x00ffffff, 0x01000000,	/* the least normal numbers */
	0x3effffff, 0x3f000000, 0xbf000000, 0x3f000001,	/* around a half */
	0x3f7fffff, 0x3f800000, 0xbf800000, 0x3f800001,	/* around one */
	0x3fc00000, 0xbfc00000, 0x40000000, 0x40200000, 0xc0200000, 0x40400000, 0x40600000, 0xc0600000,	/* 1.5 2 2.5 3 3.5 */
	0x4b000000, 0x4b000001, 0x4b7fffff, 0x4b800000,	/* 2^23, 2^24: the last fractions */
	0x4effffff, 0x4f000000, 0xcf000000, 0xcf000001,	/* around 2^31 */
	0x4f7fffff, 0x4f800000,				/* around 2^32 */
	0x5effffff, 0x5f000000, 0xdf000000, 0xdf000001,	/* around 2^63 */
	0x5f800000,					/* 2^64 */
	0x2f800000, 0x1f800000, 0x0d800000,		/* 2^-32, 2^-64, 2^-100 */
	0x7f7fffff, 0xff7fffff, 0x7f000000, 0x7e800000,	/* the largest numbers */
	0x7f800000, 0xff800000,				/* infinities */
	0x7fc00000, 0xffc00000, 0x7fffffff,		/* quiet not-a-numbers */
	0x7f800001, 0x7fa00000, 0xffbfffff		/* signalling ones */
};
#define N_F32_EDGES	((unsigned int) (sizeof (f32_edges) / sizeof (f32_edges[0])))

static const unsigned long long f64_edges[] = {
	0x0000000000000000ULL, 0x8000000000000000ULL,
	0x0000000000000001ULL, 0x8000000000000001ULL, 0x0000000000000002ULL, 0x0008000000000000ULL,
	0x000fffffffffffffULL, 0x800fffffffffffffULL,
	0x0010000000000000ULL, 0x8010000000000000ULL, 0x0010000000000001ULL, 0x001fffffffffffffULL, 0x0020000000000000ULL,
	0x3fdfffffffffffffULL, 0x3fe0000000000000ULL, 0xbfe0000000000000ULL, 0x3fe0000000000001ULL,
	0x3fefffffffffffffULL, 0x3ff0000000000000ULL, 0xbff0000000000000ULL, 0x3ff0000000000001ULL,
	0x3ff8000000000000ULL, 0xbff8000000000000ULL, 0x4000000000000000ULL, 0x4004000000000000ULL, 0xc004000000000000ULL,
	0x4008000000000000ULL, 0x400c000000000000ULL, 0xc00c000000000000ULL,
	0x41dfffffff800000ULL, 0x41dfffffffc00000ULL, 0x41dfffffffdfffffULL, 0x41dfffffffe00000ULL, 0x41dfffffffffffffULL,
	0x41e0000000000000ULL,				/* 2^31 and what is just below it */
	0xc1e0000000000000ULL, 0xc1e00000000fffffULL, 0xc1e0000000100000ULL, 0xc1e0000000100001ULL, 0xc1e0000000200000ULL,
	0x41efffffffe00000ULL, 0x41f0000000000000ULL,	/* 2^32 */
	0x4330000000000000ULL, 0x4330000000000001ULL, 0x433fffffffffffffULL, 0x4340000000000000ULL,	/* 2^52, 2^53 */
	0x43dfffffffffffffULL, 0x43e0000000000000ULL, 0xc3e0000000000000ULL, 0xc3e0000000000001ULL,	/* around 2^63 */
	0x43f0000000000000ULL,				/* 2^64 */
	0x3df0000000000000ULL, 0x3bf0000000000000ULL,	/* 2^-32, 2^-64 */
	/* around the limits of REAL32 */
	0x47efffffe0000000ULL, 0x47efffffefffffffULL, 0x47effffff0000000ULL, 0x47effffff0000001ULL, 0x47f0000000000000ULL,
	0xc7efffffefffffffULL, 0xc7effffff0000000ULL,
	0x3810000000000000ULL, 0x380fffffffffffffULL, 0x380ffffff0000000ULL, 0x380fffffefffffffULL, 0x380fffffe0000000ULL,
	0x36a0000000000000ULL, 0x3690000000000000ULL, 0x3690000000000001ULL, 0x368fffffffffffffULL, 0xb690000000000001ULL,
	0x7fefffffffffffffULL, 0xffefffffffffffffULL, 0x7fe0000000000000ULL, 0x7fd0000000000000ULL,
	0x7ff0000000000000ULL, 0xfff0000000000000ULL,
	0x7ff8000000000000ULL, 0xfff8000000000000ULL, 0x7fffffffffffffffULL,
	0x7ff0000000000001ULL, 0x7ff4000000000000ULL, 0xfff7ffffffffffffULL
};
#define N_F64_EDGES	((unsigned int) (sizeof (f64_edges) / sizeof (f64_edges[0])))

/* the fraction field of a real: any bits, or only a few leading ones (which makes exact results likely) */
static unsigned long long gen_fraction (int bits)
{
	unsigned long long f = rnd64 () >> (64 - bits);

	if (chance (40)) {
		f &= ~(((unsigned long long) 1 << (bits - 1 - rnd_below (8))) - 1);
	}
	return f;
}

static unsigned int f32_make (unsigned int sign, int exp_field, unsigned long long fraction)
{
	if (exp_field < 0) {
		exp_field = 0;
	}
	if (exp_field > 254) {
		exp_field = 254;
	}
	return (sign << 31) | ((unsigned int) exp_field << 23) | (unsigned int) fraction;
}

static unsigned long long f64_make (unsigned int sign, int exp_field, unsigned long long fraction)
{
	if (exp_field < 0) {
		exp_field = 0;
	}
	if (exp_field > 2046) {
		exp_field = 2046;
	}
	return ((unsigned long long) sign << 63) | ((unsigned long long) exp_field << 52) | fraction;
}

static unsigned int bits_of_float (float f)
{
	unsigned int w;

	memcpy (&w, &f, sizeof (w));
	return w;
}

static unsigned long long bits_of_double (double d)
{
	unsigned long long l;

	memcpy (&l, &d, sizeof (l));
	return l;
}

/* an integer, or one with a fraction that matters for rounding, some of them at the limits of INT and INT64 */
static double gen_near_integer (void)
{
	static const double fractions[] = { 0.0, 0.5, -0.5, 0.25, -0.25, 0.75, 0.499999, -0.499999, 0.500001, 1e-9, -1e-9 };
	static const double bases[] = { 0.0, 1.0, 2.0, 3.0, 4.0, 2147483647.0, 2147483648.0, -2147483648.0, -2147483649.0,
		4294967296.0, 16777216.0, 9007199254740992.0, 9223372036854775808.0, -9223372036854775808.0, 4611686018427387904.0 };
	double base;

	if (chance (50)) {
		base = bases[rnd_below (sizeof (bases) / sizeof (bases[0]))];
	} else if (chance (50)) {
		base = (double) (int) gen_int ();
	} else {
		base = (double) (long long) gen_i64 ();
	}
	return base + fractions[rnd_below (sizeof (fractions) / sizeof (fractions[0]))];
}

static unsigned int gen_f32 (void)
{
	unsigned int k = rnd_below (100);

	if (k < 18) {
		return f32_edges[rnd_below (N_F32_EDGES)];
	} else if (k < 35) {
		return rnd32 ();
	} else if (k < 65) {
		/* ordinary numbers */
		return f32_make (rnd32 () & 1, 127 - 30 + (int) rnd_below (60), gen_fraction (23));
	} else if (k < 82) {
		return bits_of_float ((float) gen_near_integer ());
	} else if (k < 90) {
		/* small: subnormal and just above */
		return f32_make (rnd32 () & 1, (int) rnd_below (4), gen_fraction (23));
	} else if (k < 96) {
		/* large */
		return f32_make (rnd32 () & 1, 254 - (int) rnd_below (4), gen_fraction (23));
	}
	return f32_make (rnd32 () & 1, (int) rnd_below (255), gen_fraction (23));
}

static unsigned long long gen_f64 (void)
{
	unsigned int k = rnd_below (100);

	if (k < 18) {
		return f64_edges[rnd_below (N_F64_EDGES)];
	} else if (k < 30) {
		return rnd64 ();
	} else if (k < 55) {
		return f64_make (rnd32 () & 1, 1023 - 30 + (int) rnd_below (60), gen_fraction (52));
	} else if (k < 72) {
		return bits_of_double (gen_near_integer ());
	} else if (k < 80) {
		return f64_make (rnd32 () & 1, (int) rnd_below (4), gen_fraction (52));
	} else if (k < 86) {
		return f64_make (rnd32 () & 1, 2046 - (int) rnd_below (4), gen_fraction (52));
	} else if (k < 96) {
		/* around the limits of REAL32, for the conversion */
		if (chance (50)) {
			return f64_make (rnd32 () & 1, 1023 - 152 + (int) rnd_below (30), gen_fraction (52));
		}
		return f64_make (rnd32 () & 1, 1023 + 125 + (int) rnd_below (5), gen_fraction (52));
	}
	return f64_make (rnd32 () & 1, (int) rnd_below (2047), gen_fraction (52));
}

/*
 *	A second operand made to fit a first: the same, the negation, a
 *	neighbour, or one whose exponent puts the product or the quotient
 *	(other / x) near the limits of the format or the sum near
 *	cancellation.
 */
static unsigned int f32_partner (unsigned int x)
{
	int e = (int) ((x >> 23) & 0xff);
	int d = (int) rnd_below (6) - 3;

	switch (rnd_below (9)) {
	case 0:
		return x;
	case 1:
		return x ^ 0x80000000u;
	case 2:
		return x + 1;
	case 3:
		return x - 1;
	case 4:		/* product near the least normal number */
		return f32_make (rnd32 () & 1, 128 + d - e, gen_fraction (23));
	case 5:		/* product near the largest */
		return f32_make (rnd32 () & 1, 381 + d - e, gen_fraction (23));
	case 6:		/* quotient near the least normal number */
		return f32_make (rnd32 () & 1, e - 126 + d, gen_fraction (23));
	case 7:		/* quotient near the largest */
		return f32_make (rnd32 () & 1, e + 127 + d, gen_fraction (23));
	default:	/* nearly the same size */
		return f32_make (rnd32 () & 1, e + (int) rnd_below (3) - 1, gen_fraction (23));
	}
}

static unsigned long long f64_partner (unsigned long long x)
{
	int e = (int) ((x >> 52) & 0x7ff);
	int d = (int) rnd_below (6) - 3;

	switch (rnd_below (9)) {
	case 0:
		return x;
	case 1:
		return x ^ 0x8000000000000000ULL;
	case 2:
		return x + 1;
	case 3:
		return x - 1;
	case 4:
		return f64_make (rnd32 () & 1, 1024 + d - e, gen_fraction (52));
	case 5:
		return f64_make (rnd32 () & 1, 3069 + d - e, gen_fraction (52));
	case 6:
		return f64_make (rnd32 () & 1, e - 1022 + d, gen_fraction (52));
	case 7:
		return f64_make (rnd32 () & 1, e + 1023 + d, gen_fraction (52));
	default:
		return f64_make (rnd32 () & 1, e + (int) rnd_below (3) - 1, gen_fraction (52));
	}
}

/*
 *	Two operands whose product, or whose quotient second / first, is
 *	within a few units in the last place of the least normal number:
 *	there a result can be rounded up to that number, and it depends on
 *	the bits beyond whether that was an underflow.
 */
static void f32_pair_at_least_normal (unsigned int *first, unsigned int *second, int quotient)
{
	double least = 0x1p-126 * (1.0 + ((double) ((int) rnd_below (65) - 32) * 0x1p-27));
	float a, b;
	unsigned int w = f32_make (rnd32 () & 1, 127 - 40 + (int) rnd_below (80), gen_fraction (23));

	memcpy (&a, &w, sizeof (a));
	b = quotient ? (float) (least * (double) a) : (float) (least / (double) a);
	*first = w;
	*second = bits_of_float (b);
}

static void f64_pair_at_least_normal (unsigned long long *first, unsigned long long *second, int quotient)
{
	double scale = 1.0 + ((double) ((int) rnd_below (65) - 32) * 0x1p-56);
	double a, b;
	unsigned long long l = f64_make (rnd32 () & 1, 1023 - 40 + (int) rnd_below (80), gen_fraction (52));

	memcpy (&a, &l, sizeof (a));
	b = quotient ? ((0x1p-1022 * a) * scale) : ((0x1p-1022 / a) * scale);
	*first = l;
	*second = bits_of_double (b);
}
/*}}}*/
/*{{{  memory of the arena, both copies */
static tword addr_at (unsigned int offset)
{
	return TEST_BASE + offset;
}

/* the address of size bytes somewhere in the arena, aligned or not */
static tword rnd_addr (unsigned int size)
{
	return addr_at (rnd_below (ARENA_SIZE - size + 1));
}

static void poke (tword addr, unsigned long long v, unsigned int len)
{
	unsigned int off = addr - TEST_BASE;
	unsigned int i;

	if ((off > ARENA_SIZE) || (len > (ARENA_SIZE - off))) {
		fprintf (stderr, "ops-test: poke outside the arena\n");
		abort ();
	}
	for (i = 0; i < len; i++) {
		arena.b[off + i] = (unsigned char) (v >> (8 * i));
		shadow[off + i] = arena.b[off + i];
	}
}

static void scramble_arena (void)
{
	unsigned int i;

	for (i = 0; i < ARENA_SIZE; i++) {
		arena.b[i] = (unsigned char) rnd32 ();
	}
	memcpy (shadow, arena.b, ARENA_SIZE);
}
/*}}}*/
/*{{{  preparing the state for an instruction */
static void set_entry (int i, tword type, unsigned long long bits)
{
	cur.ft[i] = type;
	cur.f[i] = (type == T_NONE) ? 0 : ((type == T_SN) ? (bits & 0xffffffffULL) : bits);
}

static void gen_entry (int i, tword type)
{
	switch (type) {
	case T_SN:
		set_entry (i, T_SN, gen_f32 ());
		break;
	case T_DB:
		set_entry (i, T_DB, gen_f64 ());
		break;
	case T_I64:
		set_entry (i, T_I64, gen_i64 ());
		break;
	default:
		set_entry (i, T_NONE, 0);
		break;
	}
}

/* mostly the type asked for, sometimes any */
static tword gen_type (tword usual)
{
	unsigned int k = rnd_below (100);

	if (k < 86) {
		return usual;
	} else if (k < 91) {
		return T_SN;
	} else if (k < 96) {
		return T_DB;
	} else if (k < 99) {
		return T_I64;
	}
	return T_NONE;
}

static void prep_ints (void)
{
	cur.a = gen_int ();
	cur.b = gen_int ();
	cur.c = gen_int ();
	if (chance (20)) {
		switch (rnd_below (5)) {
		case 0:
			cur.b = cur.a;
			break;
		case 1:
			cur.b = cur.a + 1;
			break;
		case 2:
			cur.b = cur.a - 1;
			break;
		case 3:
			cur.b = 0u - cur.a;
			break;
		default:
			cur.b = ~cur.a;
			break;
		}
	}
}

/*
 *	Two operands of different types made to be the same number, or as
 *	near to it as the types allow, and sometimes one step beside that:
 *	what an operation makes of such a pair shows which of the two it
 *	converted, and how often it rounded.
 */
static void mixed_pair (void)
{
	int from = (cur.ft[0] == T_I64) ? 0 : ((cur.ft[1] == T_I64) ? 1 : (int) rnd_below (2));
	int to = 1 - from;
	int to_fmt = (cur.ft[to] == T_SN) ? SF_32 : SF_64;
	unsigned int flags = 0;
	sf_u64 v;

	if (cur.ft[from] == T_I64) {
		v = sf_from_i64 (to_fmt, (sf_i64) cur.f[from], SF_NEAREST, &flags);
	} else {
		v = sf_convert ((cur.ft[from] == T_SN) ? SF_32 : SF_64, to_fmt, cur.f[from], SF_NEAREST, &flags);
	}
	switch (rnd_below (4)) {
	case 0:
		v++;
		break;
	case 1:
		v--;
		break;
	default:
		break;
	}
	set_entry (to, cur.ft[to], v);
}

static void prep_fp (void)
{
	tword usual = chance (50) ? T_SN : T_DB;

	gen_entry (0, gen_type (usual));
	gen_entry (1, gen_type (usual));
	if (chance (50)) {
		gen_entry (2, gen_type (usual));
	}
	if ((cur.ft[0] == cur.ft[1]) && chance (50)) {
		int at_least_normal = chance (20);

		if (cur.ft[0] == T_SN) {
			unsigned int x = (unsigned int) cur.f[0], y;

			if (at_least_normal) {
				f32_pair_at_least_normal (&x, &y, chance (50));
			} else {
				y = f32_partner (x);
			}
			set_entry (0, T_SN, x);
			set_entry (1, T_SN, y);
		} else if (cur.ft[0] == T_DB) {
			unsigned long long x = cur.f[0], y;

			if (at_least_normal) {
				f64_pair_at_least_normal (&x, &y, chance (50));
			} else {
				y = f64_partner (x);
			}
			set_entry (0, T_DB, x);
			set_entry (1, T_DB, y);
		} else if (cur.ft[0] == T_I64) {
			/* two integers that have not been rounded: the same, the negation, nearly the same */
			set_entry (1, T_I64, chance (25) ? (0ULL - cur.f[0]) : (cur.f[0] + (unsigned long long) (long long) ((int) rnd_below (5) - 2)));
		}
	} else if ((cur.ft[0] != cur.ft[1]) && (cur.ft[0] != T_NONE) && (cur.ft[1] != T_NONE) && chance (50)) {
		mixed_pair ();
	}
	cur.rm = chance (50) ? rnd_below (4) : 0;
	/* mostly no exception recorded yet (one that is hides the same one being raised), sometimes any, sometimes what there is */
	if (chance (70)) {
		cur.st = 0;
	} else if (chance (50)) {
		cur.st = rnd32 () & 0x3d;
	}
}

/*
 *	Makes the state fit for instruction op: operands worth trying when
 *	"fresh" (otherwise whatever earlier instructions left), and always
 *	the addresses the instruction is going to use.  Returns the operand.
 */
static int prepare (int op, int fresh)
{
	int n = 0;
	unsigned int size;
	tword t;

	/* a workspace pointer that the instructions on locals can use */
	if ((cur.wptr - addr_at (WS_LOW) >= (WS_HIGH - WS_LOW)) || ((cur.wptr - TEST_BASE) & 3)) {
		cur.wptr = addr_at (WS_LOW + 4 * rnd_below ((WS_HIGH - WS_LOW) / 4));
	}
	if (chance (1)) {
		scramble_arena ();
	}
	switch (ops[op].opk) {
	case OPK_INT:
		n = (int) gen_int ();
		break;
	case OPK_LOCAL:
		n = (int) rnd_below (2 * LOCAL_RANGE) - LOCAL_RANGE;
		break;
	case OPK_SMALL:
		n = (int) rnd_below (9) - 4;
		break;
	case OPK_SHIFT:
		n = chance (75) ? (int) rnd_below (34) : (int) gen_int ();
		break;
	case OPK_TYPE:
		n = (int) rnd_below (4);
		break;
	default:
		break;
	}
	if (fresh) {
		prep_ints ();
	}
	switch (ops[op].prep) {
	case P_SHIFT:
		if (fresh && chance (75)) {
			cur.a = rnd_below (36);
		}
		break;
	case P_LSHIFT:
		if (fresh && chance (75)) {
			cur.a = rnd_below (68);
		}
		break;
	case P_DIV:
		if (fresh) {
			if (chance (30)) {
				cur.a = (tword) ((int) rnd_below (7) - 3);
			}
			if (chance (5)) {
				cur.a = 0xffffffffu;
				cur.b = 0x80000000u;
			}
			if ((op == I_LDIV) && (cur.a != 0) && chance (60)) {
				cur.c %= cur.a;
			}
		}
		break;
	case P_CHECK:
		if (fresh) {
			if (chance (40)) {
				/* limits of the smaller integer types, as a limit or as a value */
				static const tword limits[] = { 0x80, 0x100, 0x8000, 0x10000, 0x80000000u, 0xffffff80u, 0xffff8000u, 1, 0 };

				cur.a = limits[rnd_below (sizeof (limits) / sizeof (limits[0]))] + rnd_below (3) - 1;
			}
			if (chance (60)) {
				cur.b = (chance (50) ? cur.a : (0u - cur.a)) + rnd_below (5) - 2;
			}
			if (chance (40)) {
				cur.c = (chance (50) ? cur.a : cur.b) + rnd_below (5) - 2;
			}
			if ((op == I_CSNGL) && chance (50)) {
				cur.b = (cur.a & 0x80000000u) ? 0xffffffffu : 0;
			}
			if ((op == I_CWORD) && chance (60)) {
				cur.a = (tword) 1 << rnd_below (32);
				cur.b = (chance (50) ? cur.a : (0u - cur.a)) + rnd_below (5) - 2;
			}
		}
		break;
	case P_A1:
		cur.a = rnd_addr (1);
		break;
	case P_A2:
		cur.a = rnd_addr (2);
		break;
	case P_A4:
		cur.a = rnd_addr (4);
		break;
	case P_B4:
		cur.b = rnd_addr (4);
		break;
	case P_C4:
		cur.c = rnd_addr (4);
		break;
	case P_NL:
		cur.a = rnd_addr (4) - ((tword) n * 4);
		break;
	case P_MOVE:
		cur.a = chance (10) ? 0 : rnd_below (48);
		cur.b = rnd_addr (cur.a);
		if (chance (40)) {
			/* overlapping */
			int from = (int) (cur.b - TEST_BASE) + (int) rnd_below (2 * cur.a + 1) - (int) cur.a;

			if (from < 0) {
				from = 0;
			}
			if (from > (int) (ARENA_SIZE - cur.a)) {
				from = (int) (ARENA_SIZE - cur.a);
			}
			cur.c = addr_at ((unsigned int) from);
		} else {
			cur.c = rnd_addr (cur.a);
		}
		break;
	case P_GAJW:
		cur.a = addr_at (WS_LOW + 4 * rnd_below ((WS_HIGH - WS_LOW) / 4));
		break;
	case P_F:
		if (fresh) {
			prep_fp ();
		}
		break;
	case P_FA4:
	case P_FA8:
	case P_FI4:
	case P_FI8:
		if (fresh) {
			prep_fp ();
		}
		size = ((ops[op].prep == P_FA4) || (ops[op].prep == P_FI4)) ? 4 : 8;
		t = rnd_addr (size);
		if (size == 4) {
			poke (t, ((cur.ft[0] == T_SN) && chance (40)) ? f32_partner ((unsigned int) cur.f[0]) : gen_f32 (), 4);
		} else {
			poke (t, ((cur.ft[0] == T_DB) && chance (40)) ? f64_partner (cur.f[0]) : gen_f64 (), 8);
		}
		if ((ops[op].prep == P_FA4) || (ops[op].prep == P_FA8)) {
			cur.a = t;
		} else {
			/* an index: small, or anything (addresses are computed modulo 2^32) */
			cur.b = chance (80) ? (tword) ((int) rnd_below (17) - 8) : gen_int ();
			cur.a = t - (cur.b * size);
		}
		break;
	case P_IA4:
		if (fresh) {
			prep_fp ();
		}
		cur.a = rnd_addr (4);
		poke (cur.a, gen_int (), 4);
		break;
	case P_IA8:
		if (fresh) {
			prep_fp ();
		}
		cur.a = rnd_addr (8);
		poke (cur.a, gen_i64 (), 8);
		break;
	case P_FS4:
	case P_FS8:
		if (fresh) {
			prep_fp ();
		}
		cur.a = rnd_addr ((ops[op].prep == P_FS4) ? 4 : 8);
		break;
	case P_FRES:
		if (fresh) {
			int i;

			prep_fp ();
			for (i = 0; i < 3; i++) {
				mach_t keep = cur;

				gen_entry (0, gen_type (chance (50) ? T_SN : T_DB));
				mmem.fpres[i] = cur.f[0];
				mmem.fptag[i] = cur.ft[0];
				memcpy (&ccsp_occam_regs.fpres[i], &cur.f[0], sizeof (double));
				ccsp_occam_regs.fptag[i] = (unsigned char) cur.ft[0];
				cur = keep;
			}
		}
		break;
	default:
		break;
	}
	return n;
}
/*}}}*/
/*{{{  comparing */
static int entry_is_nan (tword type, unsigned long long bits)
{
	if (type == T_SN) {
		return sf_isnan (SF_32, bits & 0xffffffffULL);
	}
	return (type == T_DB) && sf_isnan (SF_64, bits);
}

/*
 *	Instructions that compute a real.  If the result is not a number,
 *	which one it is (sign, payload) is not defined by the header and
 *	depends on the machine, so any other one will do.  Everything else
 *	moves reals about, and must keep every bit.
 */
static int computes_reals (int op)
{
	switch (op) {
	case I_FPADD: case I_FPSUB: case I_FPMUL: case I_FPDIV: case I_FPREM:
	case I_FPLDNLADDSN: case I_FPLDNLADDDB: case I_FPLDNLMULSN: case I_FPLDNLMULDB:
	case I_FPMULBY2: case I_FPDIVBY2: case I_FPEXPINC32: case I_FPEXPDEC32:
	case I_FPSQRT: case I_FPINT: case I_FPRTOI32: case I_FPR32TOR64: case I_FPR64TOR32:
	case I_R32SIN: case I_R64SIN: case I_R32COS: case I_R64COS: case I_R32TAN: case I_R64TAN:
	case I_FPSTNLSN: case I_FPSTNLDB:
		return 1;
	default:
		return 0;
	}
}

static int same_entry (int op, tword xt, unsigned long long xb, tword mt, unsigned long long mb)
{
	if (xt != mt) {
		return 0;
	}
	switch (xt) {
	case T_SN:
		xb &= 0xffffffffULL;
		mb &= 0xffffffffULL;
		break;
	case T_NONE:
		return 1;
	default:
		break;
	}
	if (xb == mb) {
		return 1;
	}
	/* a not-a-number that was computed: any, but a quiet one */
	return computes_reals (op) && entry_is_nan (xt, xb) && entry_is_nan (mt, mb)
		&& !sf_issnan ((xt == T_SN) ? SF_32 : SF_64, xb);
}

/* everything but the memory; fills in why not */
static int same_state (int op, const mach_t *x, const mach_t *m, unsigned int undef, const char **why)
{
	static const unsigned int ubit[3] = { U_FA, U_FB, U_FC };
	int i;

	if (!(undef & U_A) && (x->a != m->a)) {
		*why = "Areg";
		return 0;
	}
	if (!(undef & U_B) && (x->b != m->b)) {
		*why = "Breg";
		return 0;
	}
	if (!(undef & U_C) && (x->c != m->c)) {
		*why = "Creg";
		return 0;
	}
	for (i = 0; i < 3; i++) {
		if (!(undef & ubit[i]) && !same_entry (op, x->ft[i], x->f[i], m->ft[i], m->f[i])) {
			*why = "floating-point stack";
			return 0;
		}
	}
	if (x->rm != m->rm) {
		*why = "rounding mode";
		return 0;
	}
	if (x->st != m->st) {
		*why = "floating-point status";
		return 0;
	}
	if (x->wptr != m->wptr) {
		*why = "workspace pointer";
		return 0;
	}
	return 1;
}

/* the arena against the model's copy */
static int same_memory (int op)
{
	unsigned int off, len;

	if (memcmp (arena.b, shadow, ARENA_SIZE) == 0) {
		return 1;
	}
	/* a not-a-number stored by an instruction that computed it may differ */
	len = mmem.fstore_size;
	if ((len == 0) || !computes_reals (op)) {
		return 0;
	}
	off = mmem.fstore_addr - TEST_BASE;
	if (len == 4) {
		unsigned int xv, mv;

		memcpy (&xv, arena.b + off, 4);
		memcpy (&mv, shadow + off, 4);
		if (!sf_isnan (SF_32, xv) || !sf_isnan (SF_32, mv) || sf_issnan (SF_32, xv)) {
			return 0;
		}
	} else {
		unsigned long long xv, mv;

		memcpy (&xv, arena.b + off, 8);
		memcpy (&mv, shadow + off, 8);
		if (!sf_isnan (SF_64, xv) || !sf_isnan (SF_64, mv) || sf_issnan (SF_64, xv)) {
			return 0;
		}
	}
	memcpy (shadow + off, arena.b + off, len);
	return (memcmp (arena.b, shadow, ARENA_SIZE) == 0);
}

/* the results of a FUNCTION, as the macros left them and as the model has them */
static int same_results (void)
{
	int i;

	for (i = 0; i < 3; i++) {
		unsigned long long bits;

		memcpy (&bits, &ccsp_occam_regs.fpres[i], sizeof (bits));
		if ((tword) ccsp_occam_regs.fptag[i] != mmem.fptag[i]) {
			return 0;
		}
		if (mmem.fptag[i] == T_SN) {
			if ((bits & 0xffffffffULL) != (mmem.fpres[i] & 0xffffffffULL)) {
				return 0;
			}
		} else if ((mmem.fptag[i] != T_NONE) && (bits != mmem.fpres[i])) {
			return 0;
		}
	}
	return 1;
}

static int same_fields (const mach_t *x, const mach_t *y)
{
	int i;

	if ((x->a != y->a) || (x->b != y->b) || (x->c != y->c) || (x->rm != y->rm) || (x->st != y->st) || (x->wptr != y->wptr)) {
		return 0;
	}
	for (i = 0; i < 3; i++) {
		if ((x->f[i] != y->f[i]) || (x->ft[i] != y->ft[i])) {
			return 0;
		}
	}
	return 1;
}

static void failure (int op, int n, const char *why, const mach_t *pre, const mach_t *x, int xk, const mach_t *m, int mk)
{
	stats[op].failures++;
	total_failures++;
	if ((stats[op].failures <= MAX_REPORTS_PER_OP) && (total_failures <= MAX_REPORTS)) {
		printf ("FAILED %s (%d): %s\n", ops[op].name, n, why);
		print_state ("before", pre);
		print_state ("macro", x);
		if (m != NULL) {
			print_state ("model", m);
		}
		printf ("    error raised: macro %d, model %d\n", xk, mk);
	}
}
/*}}}*/
/*{{{  the Transterpreter's opinion */
/* checks that OCC_NO_CHECKS leaves out */
static int optional_check (int op)
{
	switch (op) {
	case I_ADD: case I_SUB: case I_MUL: case I_LADD: case I_LSUB:
	case I_CSUB0: case I_CCNT1: case I_CSNGL: case I_FMUL:
		return 1;
	default:
		return 0;
	}
}

static int touches_memory (int op)
{
	switch (op) {
	case I_LB: case I_SB: case I_MOVE: case I_LBX: case I_LS: case I_LSX: case I_SS:
		return 1;
	default:
		return 0;
	}
}

/*
 *	Asks the Transterpreter about the instruction that was just run:
 *	pre is the state before, x and xk what the macro made of it.
 *	before is the arena as it was before (the Transterpreter's
 *	instructions work on the real memory).
 */
static void tvm_opinion (int op, int n, const mach_t *pre, const mach_t *x, int xk, unsigned int undef, const unsigned char *before)
{
	static unsigned char after[ARENA_SIZE];
	tvm_regs_t r;
	const char *why = NULL;
	int want;

	/*
	 *	Where the Transterpreter is known to differ, it is not asked:
	 */
	switch (op) {
	case I_MUL:
		/* ins_mul does not detect overflow */
		if (xk == E_OVERFLOW) {
			return;
		}
		break;
	case I_SHL:
	case I_SHR:
		/* no range error: every count of 32 and above gives zero */
		if (pre->a > 32) {
			return;
		}
		break;
	case I_LSHL:
	case I_LSHR:
		/* the count is compared as a signed number, and a "negative" one does not shift */
		if (pre->a > 64) {
			return;
		}
		break;
	case I_LSUM:
		/* the carry out is computed without the carry in */
		if (((pre->b + pre->a) == 0xffffffffu) && (pre->c & 1)) {
			return;
		}
		break;
	case I_FMUL:
		/* no error for the one product that does not fit */
		if ((pre->a == 0x80000000u) && (pre->b == 0x80000000u)) {
			return;
		}
		break;
	case I_CWORD:
		/* tests against the negated limit, which is something else for limits that are not positive */
		if ((int) pre->a <= 0) {
			return;
		}
		break;
	case I_MOVE:
		/* copies with memcpy: nothing is promised when the blocks overlap */
		if (((pre->b - pre->c) < pre->a) || ((pre->c - pre->b) < pre->a)) {
			return;
		}
		break;
	default:
		break;
	}
	r.a = pre->a;
	r.b = pre->b;
	r.c = pre->c;
	r.wptr = pre->wptr;
	r.flags = 0;
	if (touches_memory (op)) {
		memcpy (after, arena.b, ARENA_SIZE);
		memcpy (arena.b, before, ARENA_SIZE);
	}
	if (!tvm_check_run (ops[op].name, &r)) {
		/* not an instruction it has (here) */
		if (touches_memory (op)) {
			memcpy (arena.b, after, ARENA_SIZE);
		}
		return;
	}
	stats[op].tvm++;
	if (touches_memory (op)) {
		if (memcmp (arena.b, after, ARENA_SIZE) != 0) {
			why = "Transterpreter: memory";
		}
		memcpy (arena.b, after, ARENA_SIZE);
	}
	want = ((xk == E_OVERFLOW) || (xk == E_DIVZERO)) ? TVM_F_OVERFLOW : ((xk == E_RANGE) ? TVM_F_RANGE : 0);
	if (xk != E_NONE) {
		if (r.flags != want) {
			why = "Transterpreter: error";
		}
	} else {
		if ((r.flags != 0) && !(config.no_checks && optional_check (op)) && !((op == I_CSNGL) && !config.check_csngl)) {
			why = "Transterpreter: error";
		} else if (!(undef & U_A) && (r.a != x->a)) {
			why = "Transterpreter: Areg";
		} else if (!(undef & U_B) && (r.b != x->b)) {
			why = "Transterpreter: Breg";
		} else if (!(undef & U_C) && (r.c != x->c)) {
			why = "Transterpreter: Creg";
		} else if ((op == I_GAJW) && (r.wptr != x->wptr)) {
			why = "Transterpreter: workspace pointer";
		}
	}
	if (why != NULL) {
		mach_t t = *pre;

		t.a = r.a;
		t.b = r.b;
		t.c = r.c;
		t.wptr = r.wptr;
		failure (op, n, why, pre, x, xk, &t, r.flags);
	}
}
/*}}}*/
/*{{{  running one instruction */
/*
 *	Runs instruction op with operand n on the current state, in the
 *	macro and in the model, and compares.  The macro's result is the
 *	state the next instruction starts from.
 */
static void run_step (int op, int n)
{
	static unsigned char before[ARENA_SIZE];
	mach_t pre, x, m;
	unsigned int undef = 0;
	const char *why = NULL;
	int xk, mk;

	if (cur.ft[0] == T_NONE) {
		cur.f[0] = 0;
	}
	if (cur.ft[1] == T_NONE) {
		cur.f[1] = 0;
	}
	if (cur.ft[2] == T_NONE) {
		cur.f[2] = 0;
	}
	pre = cur;
	x = cur;
	m = cur;
	memcpy (before, arena.b, ARENA_SIZE);
	stats[op].cases++;

	if ((op == I_I64TOREAL) && (n == 3)) {
		xk = x_I64TOREAL_plain (&x);
	} else {
		xk = ops[op].exec (&x, n);
	}
	mk = model_step (&config, op, n, &m, &mmem, &undef);

	if (xk != mk) {
		why = "error raised";
	} else if (xk != E_NONE) {
		stats[op].raised++;
		if (!same_fields (&x, &pre)) {
			why = "state changed by an instruction that raised an error";
		} else if (memcmp (arena.b, before, ARENA_SIZE) != 0) {
			why = "memory changed by an instruction that raised an error";
		}
	} else if (!same_state (op, &x, &m, undef, &why)) {
		/* why is set */
	} else if (!same_memory (op)) {
		why = "memory";
	} else if (!same_results ()) {
		why = "results of a FUNCTION (ccsp_occam_regs)";
	}
	if (why != NULL) {
		int i;

		failure (op, n, why, &pre, &x, xk, &m, mk);
		/* carry on from what the macro did */
		memcpy (shadow, arena.b, ARENA_SIZE);
		for (i = 0; i < 3; i++) {
			memcpy (&mmem.fpres[i], &ccsp_occam_regs.fpres[i], sizeof (double));
			mmem.fptag[i] = (tword) ccsp_occam_regs.fptag[i];
		}
	} else if (tvm_check_available ()) {
		tvm_opinion (op, n, &pre, &x, xk, undef, before);
	}
	cur = (xk == E_NONE) ? x : pre;
}
/*}}}*/
/*{{{  the tests: every instruction on operands made for it */
static void random_cases (unsigned long count)
{
	unsigned long i;
	int op;

	for (op = 0; op < I_COUNT; op++) {
		for (i = 0; i < count; i++) {
			int n = prepare (op, 1);

			run_step (op, n);
		}
	}
}
/*}}}*/
/*{{{  the tests: random programs */
/*
 *	Instructions in any order, each starting from what the ones before
 *	it left: types on the floating-point stack, rounding mode and status
 *	then take every combination, which fresh operands do not.
 */
static void random_programs (unsigned long count)
{
	unsigned long i;

	for (i = 0; i < count; i++) {
		int op = (int) rnd_below (I_COUNT);
		int n = prepare (op, chance (30));

		run_step (op, n);
	}
}
/*}}}*/
/*{{{  the tests: all combinations of the special values */
static void directed_cases (void)
{
	static const tword third[] = { 0, 1, 2, 0x80000000u, 0xffffffffu };
	static const tword modes[4] = { SF_NEAREST, SF_ZERO, SF_UP, SF_DOWN };
	unsigned int i, j, k;
	int op, n;

	for (op = 0; op < I_COUNT; op++) {
		int prep = ops[op].prep;
		int opk = ops[op].opk;

		if ((prep == P_INT) || (prep == P_DIV) || (prep == P_CHECK) || (prep == P_SHIFT) || (prep == P_LSHIFT)) {
			/*{{{  integers: all pairs, with a few third operands or all operands */
			if (opk == OPK_LOCAL) {
				for (n = -LOCAL_RANGE; n < LOCAL_RANGE; n++) {
					(void) prepare (op, 1);
					run_step (op, n);
				}
			} else if (opk == OPK_SHIFT) {
				for (i = 0; i < N_INT_EDGES; i++) {
					for (n = -2; n <= 40; n++) {
						(void) prepare (op, 1);
						cur.a = int_edges[i];
						run_step (op, n);
					}
				}
			} else if (opk != OPK_NONE) {
				for (i = 0; i < N_INT_EDGES; i++) {
					for (j = 0; j < N_INT_EDGES; j++) {
						(void) prepare (op, 1);
						cur.a = int_edges[i];
						run_step (op, (int) int_edges[j]);
					}
				}
			} else if ((prep == P_SHIFT) || (prep == P_LSHIFT)) {
				for (i = 0; i <= 70; i++) {
					for (j = 0; j < N_INT_EDGES; j++) {
						for (k = 0; k < 5; k++) {
							(void) prepare (op, 1);
							cur.a = i;
							cur.b = int_edges[j];
							cur.c = (prep == P_LSHIFT) ? int_edges[(j * 7 + k * 11) % N_INT_EDGES] : third[k];
							run_step (op, 0);
						}
					}
				}
			} else {
				for (i = 0; i < N_INT_EDGES; i++) {
					for (j = 0; j < N_INT_EDGES; j++) {
						for (k = 0; k < 5; k++) {
							(void) prepare (op, 1);
							cur.a = int_edges[i];
							cur.b = int_edges[j];
							cur.c = third[k];
							run_step (op, 0);
						}
					}
				}
				if ((op == I_CIR) || (op == I_CIRU) || (op == I_LDIV) || (op == I_LMUL)) {
					/* three real operands */
					for (i = 0; i < N_INT_EDGES; i++) {
						for (j = 0; j < N_INT_EDGES; j++) {
							for (k = 0; k < N_INT_EDGES; k++) {
								(void) prepare (op, 1);
								cur.a = int_edges[i];
								cur.b = int_edges[j];
								cur.c = int_edges[k];
								run_step (op, 0);
							}
						}
					}
				}
			}
			/*}}}*/
		} else if ((prep == P_F) || (prep == P_FS4) || (prep == P_FS8) || (prep == P_FRES)) {
			/*{{{  reals on the stack: all pairs in each format, every rounding mode */
			for (i = 0; i < N_F32_EDGES; i++) {
				for (j = 0; j < N_F32_EDGES; j++) {
					n = prepare (op, 1);
					set_entry (0, T_SN, f32_edges[i]);
					set_entry (1, T_SN, f32_edges[j]);
					cur.rm = modes[(i + j) % 4];
					cur.st = 0;
					run_step (op, n);
				}
			}
			for (i = 0; i < N_F64_EDGES; i++) {
				for (j = 0; j < N_F64_EDGES; j++) {
					n = prepare (op, 1);
					set_entry (0, T_DB, f64_edges[i]);
					set_entry (1, T_DB, f64_edges[j]);
					cur.rm = modes[(i + j) % 4];
					cur.st = 0;
					run_step (op, n);
				}
			}
			/* one of each, and integers that have not been rounded */
			for (i = 0; i < N_F32_EDGES; i++) {
				for (j = 0; j < N_F64_EDGES; j += 3) {
					n = prepare (op, 1);
					set_entry (0, T_SN, f32_edges[i]);
					set_entry (1, T_DB, f64_edges[j]);
					cur.rm = modes[(i + j) % 4];
					cur.st = 0;
					run_step (op, n);
					n = prepare (op, 1);
					set_entry (0, T_DB, f64_edges[j]);
					set_entry (1, T_SN, f32_edges[i]);
					cur.rm = modes[(i + j) % 4];
					cur.st = 0;
					run_step (op, n);
				}
			}
			for (i = 0; i < N_I64_EDGES; i++) {
				for (k = 0; k < 4; k++) {
					n = prepare (op, 1);
					set_entry (0, T_I64, i64_edges[i]);
					cur.rm = modes[k];
					cur.st = 0;
					run_step (op, n);
					n = prepare (op, 1);
					set_entry (1, T_I64, i64_edges[i]);
					cur.rm = modes[k];
					cur.st = 0;
					run_step (op, n);
				}
			}
			/* ... against the real that such an integer rounds to, and the reals next to it */
			for (i = 0; i < N_I64_EDGES; i++) {
				for (j = 0; j < 2; j++) {
					for (k = 0; k < 6; k++) {
						unsigned int flags = 0;
						sf_u64 v = sf_from_i64 (j ? SF_64 : SF_32, (sf_i64) i64_edges[i], SF_NEAREST, &flags);
						int at = (int) (k & 1);

						v += (sf_u64) (long long) ((int) (k >> 1) - 1);
						n = prepare (op, 1);
						set_entry (at, T_I64, i64_edges[i]);
						set_entry (1 - at, j ? T_DB : T_SN, v);
						cur.rm = modes[(i + k) % 4];
						cur.st = 0;
						run_step (op, n);
					}
				}
				n = prepare (op, 1);
				set_entry (0, T_I64, i64_edges[i]);
				set_entry (1, T_I64, i64_edges[(i * 5 + 3) % N_I64_EDGES]);
				cur.st = 0;
				run_step (op, n);
				n = prepare (op, 1);
				set_entry (0, T_I64, i64_edges[i]);
				set_entry (1, T_I64, i64_edges[i] + 1);
				cur.st = 0;
				run_step (op, n);
			}
			/* nothing loaded yet */
			for (k = 0; k < 4; k++) {
				n = prepare (op, 1);
				set_entry (0, T_NONE, 0);
				set_entry (1, T_NONE, 0);
				set_entry (2, T_NONE, 0);
				cur.rm = modes[k];
				cur.st = 0;
				run_step (op, n);
			}
			/*}}}*/
		} else if ((prep == P_FA4) || (prep == P_FI4)) {
			/*{{{  a REAL32 in memory against one on the stack */
			for (i = 0; i < N_F32_EDGES; i++) {
				for (j = 0; j < N_F32_EDGES; j++) {
					n = prepare (op, 1);
					set_entry (0, T_SN, f32_edges[i]);
					poke ((prep == P_FA4) ? cur.a : (cur.a + cur.b * 4), f32_edges[j], 4);
					cur.st = 0;
					run_step (op, n);
				}
			}
			/*}}}*/
		} else if ((prep == P_FA8) || (prep == P_FI8)) {
			/*{{{  a REAL64 in memory against one on the stack */
			for (i = 0; i < N_F64_EDGES; i++) {
				for (j = 0; j < N_F64_EDGES; j++) {
					n = prepare (op, 1);
					set_entry (0, T_DB, f64_edges[i]);
					poke ((prep == P_FA8) ? cur.a : (cur.a + cur.b * 8), f64_edges[j], 8);
					cur.st = 0;
					run_step (op, n);
				}
			}
			/*}}}*/
		} else if (prep == P_IA4) {
			/*{{{  INT to REAL */
			for (i = 0; i < N_INT_EDGES; i++) {
				for (k = 0; k < 4; k++) {
					n = prepare (op, 1);
					poke (cur.a, int_edges[i], 4);
					cur.rm = modes[k];
					cur.st = 0;
					run_step (op, n);
					/* and neighbours of 2^24 .. 2^31, where a REAL32 has to round */
					n = prepare (op, 1);
					poke (cur.a, ((tword) 1 << (24 + (i % 8))) + (tword) (i * 5) - 100, 4);
					cur.rm = modes[k];
					cur.st = 0;
					run_step (op, n);
				}
			}
			/*}}}*/
		} else if (prep == P_IA8) {
			/*{{{  INT64 to REAL */
			for (i = 0; i < N_I64_EDGES; i++) {
				for (n = 0; n < 4; n++) {
					for (k = 0; k < 4; k++) {
						(void) prepare (op, 1);
						poke (cur.a, i64_edges[i], 8);
						cur.rm = modes[k];
						cur.st = 0;
						run_step (op, n);
					}
				}
			}
			/*}}}*/
		}
	}
}
/*}}}*/
/*{{{  the tests: a function's first state */
static unsigned long locals_cases, locals_failures;

static void check_locals (int ok, const char *what)
{
	locals_cases++;
	if (!ok) {
		locals_failures++;
		total_failures++;
		printf ("FAILED OCC_LOCALS: %s\n", what);
	}
}

static void initial_state (void)
{
	mach_t m;

	memset (&m, 0xa5, sizeof (m));
	m.wptr = addr_at (WS_LOW);
	(void) x_LOCALS (&m);
	check_locals ((m.a == 0) && (m.b == 0) && (m.c == 0), "the registers start as zero");
	check_locals ((m.ft[0] == T_NONE) && (m.ft[1] == T_NONE) && (m.ft[2] == T_NONE)
			&& (m.f[0] == 0) && (m.f[1] == 0) && (m.f[2] == 0), "the floating-point stack starts empty");
	check_locals ((m.rm == SF_NEAREST) && (m.st == 0), "rounding starts as to nearest, with no exception recorded");
	check_locals (m.wptr == addr_at (WS_LOW), "the workspace pointer is not touched");
}
/*}}}*/
/*{{{  the tests: the fourth entry of the evaluation stack */
static unsigned long stack4_cases, stack4_failures;

static void check_stack4 (int ok, const char *what)
{
	stack4_cases++;
	if (!ok) {
		stack4_failures++;
		total_failures++;
		printf ("FAILED OCC_STACK4_KEEP, OCC_STACK4_BACK: %s\n", what);
	}
}

/*
 *	As the translator writes it: OCC_STACK4_KEEP names the register whose
 *	value drops out when `pushes' entries are pushed onto a stack of
 *	three, OCC_STACK4_BACK the register it comes back into when as many
 *	have been popped.  What is left has to be the three entries from
 *	before, less those that the pops pushed out of reach.
 */
static void stack4_once (const word *v, int pushes, word *out)
{
	OCC_LOCALS;

	OCC_PUSH (v[0]);
	OCC_PUSH (v[1]);
	OCC_PUSH (v[2]);
	switch (pushes) {
	case 1:
		OCC_STACK4_KEEP (C);
		OCC_PUSH (v[3]);
		OCC_POP ();
		OCC_STACK4_BACK (C);
		break;
	case 2:
		OCC_STACK4_KEEP (B);
		OCC_PUSH (v[3]);
		OCC_PUSH (v[4]);
		OCC_POP ();
		OCC_POP ();
		OCC_STACK4_BACK (B);
		break;
	default:
		OCC_STACK4_KEEP (A);
		OCC_PUSH (v[3]);
		OCC_PUSH (v[4]);
		OCC_PUSH (v[5]);
		OCC_POP ();
		OCC_POP ();
		OCC_POP ();
		OCC_STACK4_BACK (A);
		break;
	}
	out[0] = A;
	out[1] = B;
	out[2] = C;
}

static void fourth_entry (void)
{
	int i;

	for (i = 0; i < 1000; i++) {
		word v[6], out[3];
		int j;

		/* values of its own making: the random cases after this keep their sequence */
		for (j = 0; j < 6; j++) {
			v[j] = (word) (0x9e3779b9U * (unsigned int) ((i * 6) + j + 1));
		}
		/* one push: the entry at the bottom comes back, the others never left */
		stack4_once (v, 1, out);
		check_stack4 ((out[0] == v[2]) && (out[1] == v[1]) && (out[2] == v[0]), "one push and one pop leave the three entries as they were");
		/* two pushes: the bottom entry is lost (as on the other targets), the middle one comes back */
		stack4_once (v, 2, out);
		check_stack4 ((out[0] == v[2]) && (out[1] == v[1]), "two pushes and two pops leave the upper two entries as they were");
		/* three pushes: only the top entry comes back */
		stack4_once (v, 3, out);
		check_stack4 (out[0] == v[2], "three pushes and three pops leave the top entry as it was");
	}
}
/*}}}*/

#include "ops-idioms.h"

/*{{{  main */
int main (int argc, char **argv)
{
	unsigned long per_op = 4000;
	unsigned long program = 400000;
	unsigned long cases = 0, raised = 0, tvm = 0, failures = 0;
	int op;

	if (argc > 1) {
		per_op = strtoul (argv[1], NULL, 10);
	}
	if (argc > 2) {
		program = strtoul (argv[2], NULL, 10);
	}

	config.check_mask = TEST_CHECK_MASK;
#ifdef OCC_CHECK_CSNGL
	config.check_csngl = 1;
#endif
#ifdef OCC_NO_CHECKS
	config.no_checks = 1;
#endif
	mmem.bytes = shadow;
	mmem.base = TEST_BASE;
	mmem.size = ARENA_SIZE;

	rnd_state = 0x0cca3ULL;
	scramble_arena ();
	memset (&cur, 0, sizeof (cur));
	cur.wptr = addr_at (WS_LOW);

	initial_state ();
	fourth_entry ();
	directed_cases ();
	random_cases (per_op);
	random_programs (program);
	idioms ();

	printf ("%-18s %10s %10s %10s %10s\n", "instruction", "cases", "errors", "tvm", "failures");
	for (op = 0; op < I_COUNT; op++) {
		char name[32];

		snprintf (name, sizeof (name), "OCC_%s", ops[op].name);
		printf ("%-18s %10lu %10lu %10lu %10lu\n", name, stats[op].cases, stats[op].raised, stats[op].tvm, stats[op].failures);
		cases += stats[op].cases;
		raised += stats[op].raised;
		tvm += stats[op].tvm;
		failures += stats[op].failures;
	}
	printf ("%-18s %10lu %10lu %10lu %10lu\n", "OCC_LOCALS", locals_cases, 0UL, 0UL, locals_failures);
	printf ("%-18s %10lu %10lu %10lu %10lu\n", "OCC_STACK4_KEEP", stack4_cases, 0UL, 0UL, stack4_failures);
	printf ("%-18s %10lu %10lu %10lu %10lu\n", "OCC_STACK4_BACK", stack4_cases, 0UL, 0UL, stack4_failures);
	printf ("%-18s %10lu %10lu %10lu %10lu\n", "(all instructions)", cases + locals_cases + (2 * stack4_cases), raised, tvm,
			failures + locals_failures + (2 * stack4_failures));
	printf ("\n%10s %10s  %s\n", "cases", "failures", "sequence of instructions, as generated for");
	for (op = 0; op < id_count; op++) {
		printf ("%10lu %10lu  %s\n", id_stats[op].cases, id_stats[op].failures, id_stats[op].name);
	}
	printf ("%10lu %10lu  (all sequences)\n\n", other_checks, other_failures);
	printf ("configuration: FPCHKERR mask #%02x, CSNGL %s, optional checks %s, second opinion of the Transterpreter %s, %u-bit pointers\n",
			(unsigned int) config.check_mask, config.check_csngl ? "checked" : "unchecked",
			config.no_checks ? "left out" : "made",
			tvm_check_available () ? "taken" : "not built in", (unsigned int) (8 * sizeof (void *)));
	printf ("%s\n", (total_failures == 0) ? "PASSED" : "FAILED");
	return (total_failures == 0) ? 0 : 1;
}
/*}}}*/
