/*
 *	softfp.c -- IEEE 754 single and double arithmetic on bit patterns,
 *	done with integers (see softfp.h)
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

#include "softfp.h"

typedef unsigned __int128 sf_u128;

/*{{{  formats and unpacked numbers */
/* precision in bits (with the leading one) and width of the exponent field */
static const struct {
	int p;
	int ebits;
} sf_fmt[2] = {
	{ 24, 8 },
	{ 53, 11 }
};

#define C_ZERO		0
#define C_FINITE	1	/* and not zero */
#define C_INF		2
#define C_QNAN		3
#define C_SNAN		4

/* a number taken apart: for C_FINITE the value is m * 2^exp (m an integer) with the sign */
typedef struct {
	int cls;
	int sign;
	int exp;
	sf_u64 m;
} sf_num;

static int sf_bias (int fmt)
{
	return (1 << (sf_fmt[fmt].ebits - 1)) - 1;
}

static sf_u64 sf_signbit (int fmt, int sign)
{
	return (sf_u64) (sign & 1) << (sf_fmt[fmt].p - 1 + sf_fmt[fmt].ebits);
}

static sf_u64 sf_zero (int fmt, int sign)
{
	return sf_signbit (fmt, sign);
}

static sf_u64 sf_inf (int fmt, int sign)
{
	return sf_signbit (fmt, sign) | ((((sf_u64) 1 << sf_fmt[fmt].ebits) - 1) << (sf_fmt[fmt].p - 1));
}

/* the largest finite number */
static sf_u64 sf_huge (int fmt, int sign)
{
	return sf_inf (fmt, sign) - 1;
}

static sf_u64 sf_qnan (int fmt)
{
	return sf_inf (fmt, 0) | ((sf_u64) 1 << (sf_fmt[fmt].p - 2));
}

static void sf_unpack (int fmt, sf_u64 x, sf_num *n)
{
	int p = sf_fmt[fmt].p;
	int ebits = sf_fmt[fmt].ebits;
	int emask = (1 << ebits) - 1;
	sf_u64 frac = x & (((sf_u64) 1 << (p - 1)) - 1);
	int e = (int) (x >> (p - 1)) & emask;

	n->sign = (int) (x >> (p - 1 + ebits)) & 1;
	n->exp = 0;
	n->m = 0;
	if (e == emask) {
		if (frac == 0) {
			n->cls = C_INF;
		} else {
			n->cls = ((frac >> (p - 2)) & 1) ? C_QNAN : C_SNAN;
		}
	} else if (e == 0) {
		if (frac == 0) {
			n->cls = C_ZERO;
		} else {
			/* subnormal: no leading one, the exponent of the least normal numbers */
			n->cls = C_FINITE;
			n->m = frac;
			n->exp = 1 - sf_bias (fmt) - (p - 1);
		}
	} else {
		n->cls = C_FINITE;
		n->m = frac | ((sf_u64) 1 << (p - 1));
		n->exp = e - sf_bias (fmt) - (p - 1);
	}
}

static int sf_bitlen (sf_u128 m)
{
	sf_u64 hi = (sf_u64) (m >> 64);
	sf_u64 lo = (sf_u64) m;

	if (hi != 0) {
		return 128 - __builtin_clzll (hi);
	}
	if (lo != 0) {
		return 64 - __builtin_clzll (lo);
	}
	return 0;
}
/*}}}*/
/*{{{  rounding */
/*
 *	m / 2^shift as an integer, rounded in the given mode for a number
 *	of the given sign; *inexact says whether anything was lost
 */
static sf_u128 sf_round_shift (sf_u128 m, int shift, int sign, int mode, int *inexact)
{
	sf_u128 q, lost, half;
	int cmp;	/* what was lost against half a unit: -1 less, 0 the same, 1 more */
	int up;

	if (shift <= 0) {
		*inexact = 0;
		return m << (-shift);
	}
	if (shift > 128) {
		q = 0;
		lost = m;
		cmp = -1;
	} else {
		if (shift == 128) {
			q = 0;
			lost = m;
		} else {
			q = m >> shift;
			lost = m & (((sf_u128) 1 << shift) - 1);
		}
		half = (sf_u128) 1 << (shift - 1);
		cmp = (lost > half) ? 1 : ((lost == half) ? 0 : -1);
	}
	*inexact = (lost != 0);
	switch (mode) {
	case SF_NEAREST:
		up = (cmp > 0) || ((cmp == 0) && ((int) q & 1));
		break;
	case SF_UP:
		up = (lost != 0) && !sign;
		break;
	case SF_DOWN:
		up = (lost != 0) && sign;
		break;
	default:
		up = 0;
		break;
	}
	return q + (sf_u128) up;
}

/*
 *	The number m * 2^exp (with the sign; "sticky" says the true value is
 *	a little more than m, by less than one unit of m) as a number of the
 *	format, rounded in the given mode, with the exceptions that causes.
 *	A caller that sets sticky gives at least p + 1 bits and at most 125.
 */
static sf_u64 sf_round_pack (int fmt, int mode, int sign, sf_u128 m, int exp, int sticky, unsigned int *flags)
{
	int p = sf_fmt[fmt].p;
	int bias = sf_bias (fmt);
	int emin = 1 - bias;
	int emax = bias;
	int shift, inexact, e;
	sf_u128 r;

	if (sticky) {
		/* two more bits, the last one standing for everything below */
		m = (m << 2) | 1;
		exp -= 2;
	}
	if (m == 0) {
		return sf_zero (fmt, sign);
	}
	/* as if the exponent had no limits: p bits */
	shift = sf_bitlen (m) - p;
	r = sf_round_shift (m, shift, sign, mode, &inexact);
	if ((r >> p) != 0) {
		/* rounded up to a power of two */
		r >>= 1;
		shift++;
	}
	e = exp + shift + (p - 1);	/* the exponent of the leading bit */
	if (e > emax) {
		*flags |= SF_OVERFLOW | SF_INEXACT;
		if ((mode == SF_NEAREST) || ((mode == SF_UP) && !sign) || ((mode == SF_DOWN) && sign)) {
			return sf_inf (fmt, sign);
		}
		return sf_huge (fmt, sign);
	}
	if (e < emin) {
		/*
		 *	Tiny.  Round again, from the start, to a multiple of the
		 *	least subnormal number 2^(emin - (p - 1)).  That gives at
		 *	most 2^(p - 1) units, which is the least normal number and
		 *	also its encoding.
		 */
		r = sf_round_shift (m, (emin - (p - 1)) - exp, sign, mode, &inexact);
		if (inexact) {
			*flags |= SF_UNDERFLOW | SF_INEXACT;
		}
		return sf_signbit (fmt, sign) | (sf_u64) r;
	}
	if (inexact) {
		*flags |= SF_INEXACT;
	}
	return sf_signbit (fmt, sign) | ((sf_u64) (e + bias) << (p - 1)) | ((sf_u64) r & (((sf_u64) 1 << (p - 1)) - 1));
}
/*}}}*/
/*{{{  classification */
int sf_isnan (int fmt, sf_u64 a)
{
	sf_num x;

	sf_unpack (fmt, a, &x);
	return (x.cls == C_QNAN) || (x.cls == C_SNAN);
}

int sf_issnan (int fmt, sf_u64 a)
{
	sf_num x;

	sf_unpack (fmt, a, &x);
	return (x.cls == C_SNAN);
}

int sf_isinf (int fmt, sf_u64 a)
{
	sf_num x;

	sf_unpack (fmt, a, &x);
	return (x.cls == C_INF);
}

static int sf_num_isnan (const sf_num *x)
{
	return (x->cls == C_QNAN) || (x->cls == C_SNAN);
}

/* the result of an operation one of whose operands is not a number */
static sf_u64 sf_nan_result (int fmt, const sf_num *x, const sf_num *y, unsigned int *flags)
{
	if ((x->cls == C_SNAN) || ((y != 0) && (y->cls == C_SNAN))) {
		*flags |= SF_INVALID;
	}
	return sf_qnan (fmt);
}

static sf_u64 sf_invalid (int fmt, unsigned int *flags)
{
	*flags |= SF_INVALID;
	return sf_qnan (fmt);
}
/*}}}*/
/*{{{  sf_add, sf_sub */
sf_u64 sf_add (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags)
{
	sf_num x, y, t;
	sf_u128 mx, my, m;
	int d, sign;

	sf_unpack (fmt, a, &x);
	sf_unpack (fmt, b, &y);
	if (sf_num_isnan (&x) || sf_num_isnan (&y)) {
		return sf_nan_result (fmt, &x, &y, flags);
	}
	if (x.cls == C_INF) {
		if ((y.cls == C_INF) && (x.sign != y.sign)) {
			return sf_invalid (fmt, flags);
		}
		return a;
	}
	if (y.cls == C_INF) {
		return b;
	}
	if (x.cls == C_ZERO) {
		if (y.cls == C_ZERO) {
			/* -0 only from (-0) + (-0) */
			return sf_zero (fmt, x.sign & y.sign);
		}
		return b;
	}
	if (y.cls == C_ZERO) {
		return a;
	}
	if (x.exp < y.exp) {
		t = x;
		x = y;
		y = t;
	}
	/* x has the larger exponent */
	d = x.exp - y.exp;
	if (d > 64) {
		/*
		 *	y is far below the last place of x (which is normalised, or
		 *	the exponents would be equal): it makes the result inexact
		 *	and says on which side of x the true value lies
		 */
		mx = (sf_u128) x.m << 3;
		if (x.sign != y.sign) {
			mx -= 1;
		}
		return sf_round_pack (fmt, SF_NEAREST, x.sign, mx, x.exp - 3, 1, flags);
	}
	mx = (sf_u128) x.m << d;
	my = (sf_u128) y.m;
	if (x.sign == y.sign) {
		m = mx + my;
		sign = x.sign;
	} else if (mx > my) {
		m = mx - my;
		sign = x.sign;
	} else if (mx < my) {
		m = my - mx;
		sign = y.sign;
	} else {
		/* an exact zero difference is +0 when rounding to nearest */
		return sf_zero (fmt, 0);
	}
	return sf_round_pack (fmt, SF_NEAREST, sign, m, y.exp, 0, flags);
}

sf_u64 sf_sub (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags)
{
	return sf_add (fmt, a, b ^ sf_signbit (fmt, 1), flags);
}
/*}}}*/
/*{{{  sf_mul */
sf_u64 sf_mul (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags)
{
	sf_num x, y;
	int sign;

	sf_unpack (fmt, a, &x);
	sf_unpack (fmt, b, &y);
	if (sf_num_isnan (&x) || sf_num_isnan (&y)) {
		return sf_nan_result (fmt, &x, &y, flags);
	}
	sign = x.sign ^ y.sign;
	if ((x.cls == C_INF) || (y.cls == C_INF)) {
		if ((x.cls == C_ZERO) || (y.cls == C_ZERO)) {
			return sf_invalid (fmt, flags);
		}
		return sf_inf (fmt, sign);
	}
	if ((x.cls == C_ZERO) || (y.cls == C_ZERO)) {
		return sf_zero (fmt, sign);
	}
	return sf_round_pack (fmt, SF_NEAREST, sign, (sf_u128) x.m * (sf_u128) y.m, x.exp + y.exp, 0, flags);
}
/*}}}*/
/*{{{  sf_div */
sf_u64 sf_div (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags)
{
	sf_num x, y;
	sf_u128 n, d, q;
	int sign, sx, sy;

	sf_unpack (fmt, a, &x);
	sf_unpack (fmt, b, &y);
	if (sf_num_isnan (&x) || sf_num_isnan (&y)) {
		return sf_nan_result (fmt, &x, &y, flags);
	}
	sign = x.sign ^ y.sign;
	if (x.cls == C_INF) {
		if (y.cls == C_INF) {
			return sf_invalid (fmt, flags);
		}
		return sf_inf (fmt, sign);
	}
	if (y.cls == C_INF) {
		return sf_zero (fmt, sign);
	}
	if (y.cls == C_ZERO) {
		if (x.cls == C_ZERO) {
			return sf_invalid (fmt, flags);
		}
		*flags |= SF_DIVZERO;
		return sf_inf (fmt, sign);
	}
	if (x.cls == C_ZERO) {
		return sf_zero (fmt, sign);
	}
	/* both to 64 significant bits, then a quotient of 63 or 64 bits and whether there is a remainder */
	sx = 64 - sf_bitlen (x.m);
	sy = 64 - sf_bitlen (y.m);
	n = (sf_u128) (x.m << sx) << 63;
	d = (sf_u128) (y.m << sy);
	q = n / d;
	return sf_round_pack (fmt, SF_NEAREST, sign, q, (x.exp - sx) - (y.exp - sy) - 63, (n % d) != 0, flags);
}
/*}}}*/
/*{{{  sf_rem */
sf_u64 sf_rem (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags)
{
	sf_num x, y;
	sf_u128 my, r;
	int e, i, d, qodd, sign;

	sf_unpack (fmt, a, &x);
	sf_unpack (fmt, b, &y);
	if (sf_num_isnan (&x) || sf_num_isnan (&y)) {
		return sf_nan_result (fmt, &x, &y, flags);
	}
	if ((x.cls == C_INF) || (y.cls == C_ZERO)) {
		return sf_invalid (fmt, flags);
	}
	if ((y.cls == C_INF) || (x.cls == C_ZERO)) {
		return a;
	}
	/*
	 *	first the remainder r of the quotient rounded towards zero, in
	 *	units of the smaller of the two exponents, and the last bit of
	 *	that quotient
	 */
	if (x.exp < y.exp) {
		d = y.exp - x.exp;
		if (d > 64) {
			/* |x| is less than half of |y| */
			return a;
		}
		my = (sf_u128) y.m << d;
		e = x.exp;
		r = (sf_u128) x.m % my;
		qodd = (int) ((sf_u128) x.m / my) & 1;
	} else {
		my = (sf_u128) y.m;
		e = y.exp;
		r = (sf_u128) x.m % my;
		qodd = (int) ((sf_u128) x.m / my) & 1;
		for (i = x.exp - y.exp; i > 0; i--) {
			r <<= 1;
			qodd = 0;
			if (r >= my) {
				r -= my;
				qodd = 1;
			}
		}
	}
	/* then to the nearest quotient, the even one of two */
	sign = x.sign;
	if (((r << 1) > my) || (((r << 1) == my) && qodd)) {
		r = my - r;
		sign = !sign;
	}
	if (r == 0) {
		return sf_zero (fmt, x.sign);
	}
	return sf_round_pack (fmt, SF_NEAREST, sign, r, e, 0, flags);
}
/*}}}*/
/*{{{  sf_sqrt */
/* the integer part of the square root */
static sf_u128 sf_isqrt (sf_u128 n)
{
	sf_u128 r = 0;
	sf_u128 bit = (sf_u128) 1 << 126;

	while (bit > n) {
		bit >>= 2;
	}
	while (bit != 0) {
		if (n >= r + bit) {
			n -= r + bit;
			r = (r >> 1) + bit;
		} else {
			r >>= 1;
		}
		bit >>= 2;
	}
	return r;
}

sf_u64 sf_sqrt (int fmt, sf_u64 a, unsigned int *flags)
{
	sf_num x;
	sf_u128 m, r;
	int e, k;

	sf_unpack (fmt, a, &x);
	if (sf_num_isnan (&x)) {
		return sf_nan_result (fmt, &x, 0, flags);
	}
	if (x.cls == C_ZERO) {
		return a;
	}
	if (x.sign) {
		return sf_invalid (fmt, flags);
	}
	if (x.cls == C_INF) {
		return a;
	}
	/* an even exponent, and enough bits for a root of 63 */
	m = (sf_u128) x.m;
	e = x.exp;
	if (e & 1) {
		m <<= 1;
		e -= 1;
	}
	k = (126 - sf_bitlen (m)) / 2;
	m <<= 2 * k;
	e -= 2 * k;
	r = sf_isqrt (m);
	return sf_round_pack (fmt, SF_NEAREST, 0, r, e / 2, (r * r) != m, flags);
}
/*}}}*/
/*{{{  sf_rint */
sf_u64 sf_rint (int fmt, sf_u64 a, int mode, unsigned int *flags)
{
	sf_num x;
	sf_u128 r;
	unsigned int none = 0;
	int inexact;

	sf_unpack (fmt, a, &x);
	if (sf_num_isnan (&x)) {
		return sf_nan_result (fmt, &x, 0, flags);
	}
	if ((x.cls != C_FINITE) || (x.exp >= 0)) {
		return a;
	}
	r = sf_round_shift ((sf_u128) x.m, -x.exp, x.sign, mode, &inexact);
	if (inexact) {
		*flags |= SF_INEXACT;
	}
	if (r == 0) {
		return sf_zero (fmt, x.sign);
	}
	return sf_round_pack (fmt, SF_NEAREST, x.sign, r, 0, 0, &none);
}
/*}}}*/
/*{{{  sf_convert */
sf_u64 sf_convert (int from, int to, sf_u64 a, int mode, unsigned int *flags)
{
	sf_num x;

	sf_unpack (from, a, &x);
	if (sf_num_isnan (&x)) {
		return sf_nan_result (to, &x, 0, flags);
	}
	if (x.cls == C_INF) {
		return sf_inf (to, x.sign);
	}
	if (x.cls == C_ZERO) {
		return sf_zero (to, x.sign);
	}
	return sf_round_pack (to, mode, x.sign, (sf_u128) x.m, x.exp, 0, flags);
}
/*}}}*/
/*{{{  sf_from_i64, sf_to_i64 */
sf_u64 sf_from_i64 (int fmt, sf_i64 v, int mode, unsigned int *flags)
{
	sf_u64 mag = (v < 0) ? ((sf_u64) 0 - (sf_u64) v) : (sf_u64) v;

	return sf_round_pack (fmt, mode, (v < 0), (sf_u128) mag, 0, 0, flags);
}

int sf_to_i64 (int fmt, sf_u64 a, int mode, sf_i64 *v)
{
	sf_num x;
	sf_u128 mag;
	int inexact;

	sf_unpack (fmt, a, &x);
	if (sf_num_isnan (&x)) {
		return 2;
	}
	if (x.cls == C_INF) {
		return x.sign ? -1 : 1;
	}
	if (x.cls == C_ZERO) {
		*v = 0;
		return 0;
	}
	if (x.exp > 64) {
		return x.sign ? -1 : 1;
	}
	if (x.exp >= 0) {
		mag = (sf_u128) x.m << x.exp;
	} else {
		mag = sf_round_shift ((sf_u128) x.m, -x.exp, x.sign, mode, &inexact);
	}
	if (x.sign) {
		if (mag > ((sf_u128) 1 << 63)) {
			return -1;
		}
		*v = (sf_i64) ((sf_u64) 0 - (sf_u64) mag);
	} else {
		if (mag >= ((sf_u128) 1 << 63)) {
			return 1;
		}
		*v = (sf_i64) (sf_u64) mag;
	}
	return 0;
}
/*}}}*/
/*{{{  sf_compare */
int sf_compare (int fmt, sf_u64 a, sf_u64 b)
{
	sf_num x, y;
	sf_u64 ma, mb;
	int c;

	sf_unpack (fmt, a, &x);
	sf_unpack (fmt, b, &y);
	if (sf_num_isnan (&x) || sf_num_isnan (&y)) {
		return 2;
	}
	if ((x.cls == C_ZERO) && (y.cls == C_ZERO)) {
		return 0;
	}
	if (x.sign != y.sign) {
		return x.sign ? -1 : 1;
	}
	/* same sign: the encodings without the sign are ordered as the magnitudes are */
	ma = a & ~sf_signbit (fmt, 1);
	mb = b & ~sf_signbit (fmt, 1);
	c = (ma > mb) ? 1 : ((ma < mb) ? -1 : 0);
	return x.sign ? -c : c;
}
/*}}}*/
