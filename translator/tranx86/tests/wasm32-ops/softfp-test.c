/*
 *	softfp-test.c -- softfp.c against the floating point of the machine
 *	this runs on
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
 *	The tests of occam_wasm_ops.h (ops-test.c) take softfp.c for the
 *	truth about floating point.  This program checks that on a machine
 *	that has IEEE arithmetic with rounding modes and exception flags
 *	(<fenv.h>): every function of softfp.c against the machine's own
 *	result and flags, on special values and seeded random ones.
 *
 *	It is for the machine the tests are built on only: WebAssembly has
 *	neither rounding modes nor flags.  Compile without optimisation of
 *	floating-point expressions across calls (the operands go through
 *	volatile variables for that) and with -ffp-contract=off.
 *
 *	One difference is allowed for.  IEEE 754 lets a machine decide
 *	whether a result is "tiny" before or after rounding it: softfp.c and
 *	x86 do it after, ARM before.  They differ only for a result that
 *	was rounded up to the least normal number, so for such a result the
 *	underflow flag is not compared.
 */

#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "softfp.h"

#if defined (FLT_EVAL_METHOD) && (FLT_EVAL_METHOD != 0)
/*{{{  no arithmetic in float and double as such: nothing to compare with */
int main (void)
{
	printf ("softfp: not compared (this machine evaluates float and double expressions in a wider type)\n");
	return 0;
}
/*}}}*/
#else

#if defined (__clang__)
#pragma STDC FENV_ACCESS ON
#endif

/*{{{  bits and reals */
static float f32_of (sf_u64 bits)
{
	unsigned int w = (unsigned int) bits;
	float f;

	memcpy (&f, &w, sizeof (f));
	return f;
}

static sf_u64 bits_of_f32 (float f)
{
	unsigned int w;

	memcpy (&w, &f, sizeof (w));
	return w;
}

static double f64_of (sf_u64 bits)
{
	double d;

	memcpy (&d, &bits, sizeof (d));
	return d;
}

static sf_u64 bits_of_f64 (double d)
{
	sf_u64 l;

	memcpy (&l, &d, sizeof (l));
	return l;
}

/* the least normal number, either sign */
static int is_least_normal (int fmt, sf_u64 bits)
{
	if (fmt == SF_32) {
		return (bits & 0x7fffffffULL) == 0x00800000ULL;
	}
	return (bits & 0x7fffffffffffffffULL) == 0x0010000000000000ULL;
}
/*}}}*/
/*{{{  the machine's flags and rounding modes */
static const int fe_mode[4] = { FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO };	/* by SF_NEAREST .. SF_ZERO */

static unsigned int machine_flags (void)
{
	int e = fetestexcept (FE_ALL_EXCEPT);
	unsigned int flags = 0;

	if (e & FE_INVALID) {
		flags |= SF_INVALID;
	}
	if (e & FE_DIVBYZERO) {
		flags |= SF_DIVZERO;
	}
	if (e & FE_OVERFLOW) {
		flags |= SF_OVERFLOW;
	}
	if (e & FE_UNDERFLOW) {
		flags |= SF_UNDERFLOW;
	}
	if (e & FE_INEXACT) {
		flags |= SF_INEXACT;
	}
	return flags;
}
/*}}}*/
/*{{{  pseudo-random operands */
static unsigned long long rnd_state = 0x50f7f9ULL;

static unsigned long long rnd64 (void)
{
	unsigned long long z = (rnd_state += 0x9e3779b97f4a7c15ULL);

	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
	return z ^ (z >> 31);
}

static unsigned int rnd_below (unsigned int n)
{
	return (unsigned int) (((rnd64 () >> 32) * (unsigned long long) n) >> 32);
}

/* the layout of a format */
static int exp_bits (int fmt)
{
	return (fmt == SF_32) ? 8 : 11;
}

static int frac_bits (int fmt)
{
	return (fmt == SF_32) ? 23 : 52;
}

static sf_u64 make (int fmt, unsigned int sign, int exp_field, sf_u64 fraction)
{
	int max = (1 << exp_bits (fmt)) - 1;

	if (exp_field < 0) {
		exp_field = 0;
	}
	if (exp_field > max) {
		exp_field = max;
	}
	return ((sf_u64) (sign & 1) << (exp_bits (fmt) + frac_bits (fmt))) | ((sf_u64) exp_field << frac_bits (fmt))
		| (fraction & (((sf_u64) 1 << frac_bits (fmt)) - 1));
}

static sf_u64 gen_fraction (int fmt)
{
	sf_u64 f = rnd64 ();

	if (rnd_below (3) == 0) {
		/* only a few leading bits: exact results and ties become likely */
		f &= ~(((sf_u64) 1 << (frac_bits (fmt) - 1 - (int) rnd_below (10))) - 1);
	}
	return f;
}

static int exp_of (int fmt, sf_u64 a)
{
	return (int) ((a >> frac_bits (fmt)) & (((sf_u64) 1 << exp_bits (fmt)) - 1));
}

static sf_u64 gen (int fmt)
{
	int bias = (1 << (exp_bits (fmt) - 1)) - 1;
	int max = (1 << exp_bits (fmt)) - 1;
	unsigned int sign = (unsigned int) (rnd64 () & 1);

	switch (rnd_below (16)) {
	case 0:
		return make (fmt, sign, 0, 0);					/* zero */
	case 1:
		return make (fmt, sign, max, 0);				/* infinity */
	case 2:
		return make (fmt, sign, max, gen_fraction (fmt) | 1);		/* not a number, quiet or signalling */
	case 3:
		return make (fmt, sign, (int) rnd_below (3), gen_fraction (fmt));	/* subnormal and just above */
	case 4:
		return make (fmt, sign, max - 1 - (int) rnd_below (3), gen_fraction (fmt));	/* the largest */
	case 5:
		return make (fmt, sign, (int) rnd_below ((unsigned int) max), gen_fraction (fmt));
	case 6:
		return rnd64 () & ((fmt == SF_32) ? 0xffffffffULL : ~0ULL);
	case 7:
		/* integers and halves, some large */
		return make (fmt, sign, bias + (int) rnd_below (70) - 2, gen_fraction (fmt) & ~(((sf_u64) 1 << (frac_bits (fmt) - (int) rnd_below ((unsigned int) frac_bits (fmt)))) - 1));
	case 8:
		/* about as small as a REAL32 can be, for the conversion */
		return make (fmt, sign, bias - 155 + (int) rnd_below (35), gen_fraction (fmt));
	case 9:
		/* about as large as a REAL32 can be */
		return make (fmt, sign, bias + 124 + (int) rnd_below (6), gen_fraction (fmt) | (rnd_below (2) ? ~(sf_u64) 0 << 20 : 0));
	default:
		return make (fmt, sign, bias - 40 + (int) rnd_below (80), gen_fraction (fmt));
	}
}

/* a second operand that makes the first interesting */
static sf_u64 partner (int fmt, sf_u64 a)
{
	int bias = (1 << (exp_bits (fmt) - 1)) - 1;
	int max = (1 << exp_bits (fmt)) - 1;
	int e = exp_of (fmt, a);
	int d = (int) rnd_below (6) - 3;
	unsigned int sign = (unsigned int) (rnd64 () & 1);

	switch (rnd_below (12)) {
	case 0:
		return a;
	case 1:
		return a ^ ((sf_u64) 1 << (exp_bits (fmt) + frac_bits (fmt)));
	case 2:
		return a + 1;
	case 3:
		return a - 1;
	case 4:		/* product about the least normal number */
		return make (fmt, sign, bias + 1 + d - e, gen_fraction (fmt));
	case 5:		/* product about the largest */
		return make (fmt, sign, bias + max - 1 + d - e, gen_fraction (fmt));
	case 6:		/* quotient a / b about the least normal number */
		return make (fmt, sign, e + bias - 1 + d, gen_fraction (fmt));
	case 7:		/* quotient about the largest */
		return make (fmt, sign, e - bias + 1 + d, gen_fraction (fmt));
	case 8:		/* about the same size */
		return make (fmt, sign, e + (int) rnd_below (3) - 1, gen_fraction (fmt));
	default:
		return gen (fmt);
	}
}
/*}}}*/
/*{{{  bookkeeping */
static unsigned long total_failures;
static unsigned long cases, failures;
static const char *what;

static void begin (const char *name)
{
	what = name;
	cases = 0;
	failures = 0;
}

static void end (void)
{
	printf ("softfp %-28s %9lu cases %6lu failures\n", what, cases, failures);
}

/*
 *	One comparison.  mask says which flags are compared; a result that
 *	is not a number matches any other not-a-number.
 */
static void compare (int fmt, sf_u64 soft, unsigned int soft_flags, sf_u64 hard, unsigned int hard_flags, unsigned int mask,
		sf_u64 a, sf_u64 b, int mode)
{
	int ok = (soft == hard) || (sf_isnan (fmt, soft) && sf_isnan (fmt, hard));

	if (is_least_normal (fmt, soft)) {
		mask &= ~(unsigned int) SF_UNDERFLOW;
	}
	if ((soft_flags & mask) != (hard_flags & mask)) {
		ok = 0;
	}
	cases++;
	if (!ok) {
		failures++;
		total_failures++;
		if (failures <= 5) {
			printf ("FAILED softfp %s (#%llx, #%llx, mode %d): #%llx flags #%02x, this machine #%llx flags #%02x\n",
					what, a, b, mode, soft, soft_flags & mask, hard, hard_flags & mask);
		}
	}
}
/*}}}*/
/*{{{  the operations */
#define ALL_FLAGS	(SF_INVALID | SF_DIVZERO | SF_OVERFLOW | SF_UNDERFLOW | SF_INEXACT)

typedef sf_u64 (*soft2_t) (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags);

/* the machine's a op b, with its flags */
static sf_u64 machine2 (int fmt, int op, sf_u64 a, sf_u64 b, unsigned int *flags)
{
	sf_u64 r;

	if (fmt == SF_32) {
		volatile float x = f32_of (a), y = f32_of (b), z;

		feclearexcept (FE_ALL_EXCEPT);
		switch (op) {
		case 0:
			z = x + y;
			break;
		case 1:
			z = x - y;
			break;
		case 2:
			z = x * y;
			break;
		case 3:
			z = x / y;
			break;
		default:
			z = remainderf (x, y);
			break;
		}
		*flags = machine_flags ();
		r = bits_of_f32 (z);
	} else {
		volatile double x = f64_of (a), y = f64_of (b), z;

		feclearexcept (FE_ALL_EXCEPT);
		switch (op) {
		case 0:
			z = x + y;
			break;
		case 1:
			z = x - y;
			break;
		case 2:
			z = x * y;
			break;
		case 3:
			z = x / y;
			break;
		default:
			z = remainder (x, y);
			break;
		}
		*flags = machine_flags ();
		r = bits_of_f64 (z);
	}
	return r;
}

static void test_arithmetic (unsigned long count)
{
	static const char *const names[2][5] = {
		{ "add REAL32", "sub REAL32", "mul REAL32", "div REAL32", "rem REAL32" },
		{ "add REAL64", "sub REAL64", "mul REAL64", "div REAL64", "rem REAL64" }
	};
	static const soft2_t soft[5] = { sf_add, sf_sub, sf_mul, sf_div, sf_rem };
	unsigned long i;
	int fmt, op;

	for (fmt = SF_32; fmt <= SF_64; fmt++) {
		for (op = 0; op < 5; op++) {
			begin (names[fmt][op]);
			for (i = 0; i < count; i++) {
				sf_u64 a = gen (fmt);
				sf_u64 b = partner (fmt, a);
				unsigned int sflags = 0, hflags = 0;
				sf_u64 s = soft[op] (fmt, a, b, &sflags);
				sf_u64 h = machine2 (fmt, op, a, b, &hflags);

				if ((op == 4) && (sf_issnan (fmt, a) || sf_issnan (fmt, b))) {
					/* C libraries exist that hand a signalling operand of remainderf () back as it is */
					continue;
				}
				/* the C library's remainder is only trusted for "invalid" */
				compare (fmt, s, sflags, h, hflags, (op == 4) ? SF_INVALID : ALL_FLAGS, a, b, 0);
			}
			end ();
		}
	}
}

static void test_sqrt (unsigned long count)
{
	unsigned long i;
	int fmt;

	for (fmt = SF_32; fmt <= SF_64; fmt++) {
		begin ((fmt == SF_32) ? "sqrt REAL32" : "sqrt REAL64");
		for (i = 0; i < count; i++) {
			sf_u64 a = gen (fmt);
			unsigned int sflags = 0, hflags;
			sf_u64 s = sf_sqrt (fmt, a, &sflags);
			sf_u64 h;

			if (fmt == SF_32) {
				volatile float x = f32_of (a), z;

				feclearexcept (FE_ALL_EXCEPT);
				z = sqrtf (x);
				hflags = machine_flags ();
				h = bits_of_f32 (z);
			} else {
				volatile double x = f64_of (a), z;

				feclearexcept (FE_ALL_EXCEPT);
				z = sqrt (x);
				hflags = machine_flags ();
				h = bits_of_f64 (z);
			}
			compare (fmt, s, sflags, h, hflags, ALL_FLAGS, a, 0, 0);
		}
		end ();
	}
}

static void test_rint (unsigned long count)
{
	unsigned long i;
	int fmt, mode;

	for (fmt = SF_32; fmt <= SF_64; fmt++) {
		begin ((fmt == SF_32) ? "rint REAL32, four modes" : "rint REAL64, four modes");
		for (i = 0; i < count; i++) {
			sf_u64 a = gen (fmt);

			for (mode = 0; mode < 4; mode++) {
				unsigned int sflags = 0, hflags;
				sf_u64 s = sf_rint (fmt, a, mode, &sflags);
				sf_u64 h;

				fesetround (fe_mode[mode]);
				if (fmt == SF_32) {
					volatile float x = f32_of (a), z;

					feclearexcept (FE_ALL_EXCEPT);
					z = rintf (x);
					hflags = machine_flags ();
					h = bits_of_f32 (z);
				} else {
					volatile double x = f64_of (a), z;

					feclearexcept (FE_ALL_EXCEPT);
					z = rint (x);
					hflags = machine_flags ();
					h = bits_of_f64 (z);
				}
				fesetround (FE_TONEAREST);
				compare (fmt, s, sflags, h, hflags, SF_INVALID | SF_INEXACT, a, 0, mode);
			}
		}
		end ();
	}
}

static void test_convert (unsigned long count)
{
	unsigned long i;
	int mode;

	begin ("REAL64 to REAL32, four modes");
	for (i = 0; i < count; i++) {
		sf_u64 a = gen (SF_64);

		for (mode = 0; mode < 4; mode++) {
			unsigned int sflags = 0, hflags;
			sf_u64 s = sf_convert (SF_64, SF_32, a, mode, &sflags);
			volatile double x = f64_of (a);
			volatile float z;

			fesetround (fe_mode[mode]);
			feclearexcept (FE_ALL_EXCEPT);
			z = (float) x;
			hflags = machine_flags ();
			fesetround (FE_TONEAREST);
			compare (SF_32, s, sflags, bits_of_f32 (z), hflags, ALL_FLAGS, a, 0, mode);
		}
	}
	end ();
	begin ("REAL32 to REAL64");
	for (i = 0; i < count; i++) {
		sf_u64 a = gen (SF_32);
		unsigned int sflags = 0, hflags;
		sf_u64 s = sf_convert (SF_32, SF_64, a, SF_NEAREST, &sflags);
		volatile float x = f32_of (a);
		volatile double z;

		feclearexcept (FE_ALL_EXCEPT);
		z = (double) x;
		hflags = machine_flags ();
		compare (SF_64, s, sflags, bits_of_f64 (z), hflags, ALL_FLAGS, a, 0, 0);
	}
	end ();
}

static sf_i64 gen_integer (void)
{
	sf_u64 v = rnd64 ();

	switch (rnd_below (6)) {
	case 0:
		return (sf_i64) rnd_below (64) - 32;
	case 1:
		/* around a power of two */
		return (sf_i64) (((sf_u64) 1 << rnd_below (64)) + rnd_below (5) - 2);
	case 2:
		return (sf_i64) (0 - (((sf_u64) 1 << rnd_below (64)) + rnd_below (5) - 2));
	case 3:
		return (sf_i64) v;
	default:
		/* some number of significant bits, either sign */
		v >>= rnd_below (64);
		return (sf_i64) ((rnd64 () & 1) ? (0 - v) : v);
	}
}

static void test_integers (unsigned long count)
{
	unsigned long i;
	int fmt, mode;

	for (fmt = SF_32; fmt <= SF_64; fmt++) {
		begin ((fmt == SF_32) ? "INT64 to REAL32, four modes" : "INT64 to REAL64, four modes");
		for (i = 0; i < count; i++) {
			sf_i64 v = gen_integer ();

			for (mode = 0; mode < 4; mode++) {
				unsigned int sflags = 0, hflags;
				sf_u64 s = sf_from_i64 (fmt, v, mode, &sflags);
				volatile long long x = v;
				sf_u64 h;

				fesetround (fe_mode[mode]);
				feclearexcept (FE_ALL_EXCEPT);
				if (fmt == SF_32) {
					volatile float z = (float) x;

					hflags = machine_flags ();
					h = bits_of_f32 (z);
				} else {
					volatile double z = (double) x;

					hflags = machine_flags ();
					h = bits_of_f64 (z);
				}
				fesetround (FE_TONEAREST);
				compare (fmt, s, sflags, h, hflags, ALL_FLAGS, (sf_u64) v, 0, mode);
			}
		}
		end ();
	}
	for (fmt = SF_32; fmt <= SF_64; fmt++) {
		begin ((fmt == SF_32) ? "REAL32 to INT64, four modes" : "REAL64 to INT64, four modes");
		for (i = 0; i < count; i++) {
			sf_u64 a = gen (fmt);

			for (mode = 0; mode < 4; mode++) {
				sf_i64 sv = 0;
				int code = sf_to_i64 (fmt, a, mode, &sv);
				volatile double x = (fmt == SF_32) ? (double) f32_of (a) : f64_of (a);
				volatile double r;
				int want;
				sf_i64 hv = 0;

				/* the machine's way: round to an integral value, which is exact to compare and to convert if it fits */
				fesetround (fe_mode[mode]);
				r = rint (x);
				fesetround (FE_TONEAREST);
				if (r != r) {
					want = 2;
				} else if (r >= 9223372036854775808.0) {
					want = 1;
				} else if (r < -9223372036854775808.0) {
					want = -1;
				} else {
					want = 0;
					hv = (sf_i64) r;
				}
				cases++;
				if ((code != want) || ((code == 0) && (sv != hv))) {
					failures++;
					total_failures++;
					if (failures <= 5) {
						printf ("FAILED softfp %s (#%llx, mode %d): %d, %lld; this machine %d, %lld\n", what, a, mode, code, sv, want, hv);
					}
				}
			}
		}
		end ();
	}
}

static void test_compare (unsigned long count)
{
	unsigned long i;
	int fmt;

	for (fmt = SF_32; fmt <= SF_64; fmt++) {
		begin ((fmt == SF_32) ? "compare, classify REAL32" : "compare, classify REAL64");
		for (i = 0; i < count; i++) {
			sf_u64 a = gen (fmt);
			sf_u64 b = partner (fmt, a);
			volatile double x = (fmt == SF_32) ? (double) f32_of (a) : f64_of (a);
			volatile double y = (fmt == SF_32) ? (double) f32_of (b) : f64_of (b);
			int want = isunordered (x, y) ? 2 : ((x < y) ? -1 : ((x > y) ? 1 : 0));
			int ok = (sf_compare (fmt, a, b) == want) && ((sf_isnan (fmt, a) != 0) == (isnan (x) != 0)) && ((sf_isinf (fmt, a) != 0) == (isinf (x) != 0));

			/* signalling: not a number, with the first bit of the fraction clear */
			if (sf_issnan (fmt, a) != (sf_isnan (fmt, a) && !((a >> (frac_bits (fmt) - 1)) & 1))) {
				ok = 0;
			}
			cases++;
			if (!ok) {
				failures++;
				total_failures++;
				if (failures <= 5) {
					printf ("FAILED softfp %s (#%llx, #%llx)\n", what, a, b);
				}
			}
		}
		end ();
	}
}
/*}}}*/

int main (int argc, char **argv)
{
	unsigned long count = 200000;

	if (argc > 1) {
		count = strtoul (argv[1], NULL, 10);
	}
	test_arithmetic (count);
	test_sqrt (count);
	test_rint (count);
	test_convert (count);
	test_integers (count);
	test_compare (count);
	printf ("%s\n", (total_failures == 0) ? "PASSED" : "FAILED");
	return (total_failures == 0) ? 0 : 1;
}

#endif	/* arithmetic in float and double */
