/*
 *	model.c -- unit tests of occam_wasm_ops.h: a second implementation of
 *	every instruction, to compare the macros with (see ops-test.h)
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
#include <math.h>

#include "ops-test.h"
#include "softfp.h"

/*
 *	Nothing here may include the header under test or copy from it:
 *	integers are computed in 64 bits and tested for their range,
 *	reals with softfp.c.
 */

typedef long long sdword;

#define MOSTNEG		0x80000000u
#define TWO31		2147483648LL

/*{{{  memory */
static unsigned char *mem_at (model_mem_t *mem, tword addr, tword len)
{
	tword off = addr - mem->base;

	if ((off > mem->size) || (len > (mem->size - off))) {
		fprintf (stderr, "model: %u bytes at #%08x are outside the test memory\n", len, addr);
		abort ();
	}
	return mem->bytes + off;
}

static tdword mem_ld (model_mem_t *mem, tword addr, int len)
{
	unsigned char *p = mem_at (mem, addr, (tword) len);
	tdword v = 0;
	int i;

	for (i = len - 1; i >= 0; i--) {
		v = (v << 8) | p[i];
	}
	return v;
}

static void mem_st (model_mem_t *mem, tword addr, int len, tdword v)
{
	unsigned char *p = mem_at (mem, addr, (tword) len);
	int i;

	for (i = 0; i < len; i++) {
		p[i] = (unsigned char) (v >> (8 * i));
	}
}
/*}}}*/
/*{{{  integer stack */
static void push (mach_t *m, tword x)
{
	m->c = m->b;
	m->b = m->a;
	m->a = x;
}

/* one operand less: the result in Areg, Creg moves up */
static unsigned int pop_to (mach_t *m, tword result)
{
	m->a = result;
	m->b = m->c;
	return U_C;
}

static int fits (sdword v)
{
	return (v >= -TWO31) && (v < TWO31);
}
/*}}}*/
/*{{{  floating-point stack */
static void fpush (mach_t *m, tword type, tdword bits)
{
	m->f[2] = m->f[1];
	m->ft[2] = m->ft[1];
	m->f[1] = m->f[0];
	m->ft[1] = m->ft[0];
	m->f[0] = bits;
	m->ft[0] = type;
}

static unsigned int fpop (mach_t *m)
{
	m->f[0] = m->f[1];
	m->ft[0] = m->ft[1];
	m->f[1] = m->f[2];
	m->ft[1] = m->ft[2];
	return U_FC;
}

/* the exceptions of one operation go into the status; "inexact" is only kept with overflow and underflow */
static void record (mach_t *m, unsigned int flags)
{
	unsigned int keep = flags & (SF_INVALID | SF_DIVZERO | SF_OVERFLOW | SF_UNDERFLOW);

	if (flags & (SF_OVERFLOW | SF_UNDERFLOW)) {
		keep |= SF_INEXACT;
	}
	m->st |= keep;
}

/* REAL32 to REAL64: exact, and no exception even for a signalling value */
static tdword widen (tdword sn)
{
	unsigned int flags = 0;

	return sf_convert (SF_32, SF_64, sn & 0xffffffffULL, SF_NEAREST, &flags);
}

/* an INT64 that has not been rounded becomes a REAL32 if that is what it meets, else a REAL64 */
static void resolve (mach_t *m, int i, tword hint)
{
	unsigned int flags = 0;

	if (m->ft[i] != T_I64) {
		return;
	}
	if (hint == T_SN) {
		m->f[i] = sf_from_i64 (SF_32, (sdword) m->f[i], SF_NEAREST, &flags);
		m->ft[i] = T_SN;
	} else {
		m->f[i] = sf_from_i64 (SF_64, (sdword) m->f[i], SF_NEAREST, &flags);
		m->ft[i] = T_DB;
	}
}

/* the value of an entry as a REAL64 */
static tdword as64 (const mach_t *m, int i)
{
	unsigned int flags = 0;

	switch (m->ft[i]) {
	case T_SN:
		return widen (m->f[i]);
	case T_I64:
		return sf_from_i64 (SF_64, (sdword) m->f[i], SF_NEAREST, &flags);
	case T_DB:
		return m->f[i];
	default:
		return 0;		/* an entry never written reads as +0.0 */
	}
}

typedef sf_u64 (*binop_t) (int fmt, sf_u64 a, sf_u64 b, unsigned int *flags);

/* FA = FB op FA; FB = FC */
static unsigned int fp_binop (mach_t *m, binop_t op)
{
	unsigned int flags = 0;

	resolve (m, 0, m->ft[1]);
	resolve (m, 1, m->ft[0]);
	if ((m->ft[0] == T_SN) && (m->ft[1] == T_SN)) {
		m->f[0] = op (SF_32, m->f[1] & 0xffffffffULL, m->f[0] & 0xffffffffULL, &flags);
	} else {
		m->f[0] = op (SF_64, as64 (m, 1), as64 (m, 0), &flags);
		m->ft[0] = T_DB;
	}
	record (m, flags);
	m->f[1] = m->f[2];
	m->ft[1] = m->ft[2];
	m->rm = SF_NEAREST;
	return U_FC;
}

/* FA = FA op a REAL32 from memory */
static void fp_memop32 (mach_t *m, binop_t op, tdword operand)
{
	unsigned int flags = 0;

	resolve (m, 0, T_SN);
	if (m->ft[0] == T_SN) {
		m->f[0] = op (SF_32, m->f[0] & 0xffffffffULL, operand, &flags);
	} else {
		m->f[0] = op (SF_64, as64 (m, 0), widen (operand), &flags);
		m->ft[0] = T_DB;
	}
	record (m, flags);
}

/* FA = FA op a REAL64 from memory */
static void fp_memop64 (mach_t *m, binop_t op, tdword operand)
{
	unsigned int flags = 0;

	m->f[0] = op (SF_64, as64 (m, 0), operand, &flags);
	m->ft[0] = T_DB;
	record (m, flags);
}

/* FA = FA * a power of two */
static void fp_scale (mach_t *m, tdword k32, tdword k64)
{
	unsigned int flags = 0;

	resolve (m, 0, T_DB);
	if (m->ft[0] == T_SN) {
		m->f[0] = sf_mul (SF_32, m->f[0] & 0xffffffffULL, k32, &flags);
	} else {
		m->f[0] = sf_mul (SF_64, as64 (m, 0), k64, &flags);
		m->ft[0] = T_DB;
	}
	record (m, flags);
}

/* sine, cosine, tangent: from the C library, which is all the macros can do as well */
static void fp_trig (mach_t *m, int which)
{
	resolve (m, 0, T_DB);
	if (m->ft[0] == T_SN) {
		unsigned int in = (unsigned int) m->f[0];
		unsigned int out;
		float x, y;

		memcpy (&x, &in, sizeof (x));
		y = (which == 0) ? sinf (x) : ((which == 1) ? cosf (x) : tanf (x));
		memcpy (&out, &y, sizeof (out));
		if (sf_isnan (SF_32, out) && (!sf_isnan (SF_32, in) || sf_issnan (SF_32, in))) {
			m->st |= SF_INVALID;
		}
		m->f[0] = out;
	} else {
		tdword in = as64 (m, 0);
		tdword out;
		double x, y;

		memcpy (&x, &in, sizeof (x));
		y = (which == 0) ? sin (x) : ((which == 1) ? cos (x) : tan (x));
		memcpy (&out, &y, sizeof (out));
		if (sf_isnan (SF_64, out) && (!sf_isnan (SF_64, in) || sf_issnan (SF_64, in))) {
			m->st |= SF_INVALID;
		}
		m->f[0] = out;
		m->ft[0] = T_DB;
	}
}

/* is -2^k <= FA < 2^k, for k = 31 or 63 */
static int fp_within (const mach_t *m, int k)
{
	tdword lo = (k == 31) ? 0xc1e0000000000000ULL : 0xc3e0000000000000ULL;
	tdword hi = (k == 31) ? 0x41e0000000000000ULL : 0x43e0000000000000ULL;
	tdword x;
	int c;

	if (m->ft[0] == T_I64) {
		return (k == 63) || fits ((sdword) m->f[0]);
	}
	x = as64 (m, 0);
	c = sf_compare (SF_64, x, lo);
	if ((c != 0) && (c != 1)) {
		return 0;
	}
	return (sf_compare (SF_64, x, hi) == -1);
}
/*}}}*/

/*{{{  int model_step (...) */
int model_step (const model_config_t *cfg, int op, int n, mach_t *m, model_mem_t *mem, unsigned int *undef)
{
	const tword a = m->a, b = m->b, c = m->c;
	const sdword sa = (sdword) (int) a, sb = (sdword) (int) b, sc = (sdword) (int) c;
	unsigned int u = 0;
	unsigned int flags = 0;
	sdword r;
	tdword d;
	sf_i64 iv;
	int i;

	mem->fstore_addr = 0;
	mem->fstore_size = 0;
	switch (op) {
		/*{{{  primaries */
	case I_LDC:
	case I_PUSH:
		push (m, (tword) n);
		break;
	case I_LDL:
		push (m, (tword) mem_ld (mem, m->wptr + ((tword) n * 4), 4));
		break;
	case I_STL:
		mem_st (mem, m->wptr + ((tword) n * 4), 4, a);
		m->a = b;
		m->b = c;
		u = U_C;
		break;
	case I_LDLP:
		push (m, m->wptr + ((tword) n * 4));
		break;
	case I_LDNL:
		m->a = (tword) mem_ld (mem, a + ((tword) n * 4), 4);
		break;
	case I_STNL:
		mem_st (mem, a + ((tword) n * 4), 4, b);
		m->a = c;
		u = U_B | U_C;
		break;
	case I_LDNLP:
		m->a = a + ((tword) n * 4);
		break;
	case I_ADC:
		r = sa + (sdword) n;
		if (!fits (r) && !cfg->no_checks) {
			return E_OVERFLOW;
		}
		m->a = (tword) (tdword) r;
		break;
	case I_ADC_UNCHECKED:
		m->a = (tword) (tdword) (sa + (sdword) n);
		break;
	case I_EQC:
		m->a = (a == (tword) n) ? 1 : 0;
		break;
	case I_AJW:
		m->wptr += (tword) n * 4;
		break;
		/*}}}*/
		/*{{{  stack and constants */
	case I_POP:
		m->a = b;
		m->b = c;
		u = U_C;
		break;
	case I_REV:
		m->a = b;
		m->b = a;
		break;
	case I_DUP:
		push (m, a);
		break;
	case I_MINT:
		push (m, MOSTNEG);
		break;
	case I_NULL:
	case I_NOTPROCESS:
		push (m, 0);
		break;
	case I_GAJW:
		m->a = m->wptr;
		m->wptr = a;
		break;
		/*}}}*/
		/*{{{  arithmetic and logic */
	case I_ADD:
	case I_SUB:
	case I_MUL:
		r = (op == I_ADD) ? (sb + sa) : ((op == I_SUB) ? (sb - sa) : (sb * sa));
		if (!fits (r) && !cfg->no_checks) {
			return E_OVERFLOW;
		}
		u = pop_to (m, (tword) (tdword) r);
		break;
	case I_DIV:
	case I_REM:
		if (sa == 0) {
			return E_DIVZERO;
		}
		if ((sa == -1) && (b == MOSTNEG)) {
			return E_OVERFLOW;
		}
		/* C division of 64-bit integers rounds towards zero, as the instruction does */
		r = (op == I_DIV) ? (sb / sa) : (sb % sa);
		u = pop_to (m, (tword) (tdword) r);
		break;
	case I_SUM:
		u = pop_to (m, (tword) ((tdword) b + (tdword) a));
		break;
	case I_DIFF:
		u = pop_to (m, (tword) ((tdword) b - (tdword) a));
		break;
	case I_PROD:
		u = pop_to (m, (tword) ((tdword) b * (tdword) a));
		break;
	case I_AND:
		u = pop_to (m, b & a);
		break;
	case I_OR:
		u = pop_to (m, b | a);
		break;
	case I_XOR:
		u = pop_to (m, b ^ a);
		break;
	case I_NOT:
		m->a = a ^ 0xffffffffu;
		break;
	case I_SHL:
	case I_SHR:
		if (a > 32) {
			return E_RANGE;
		}
		d = (op == I_SHL) ? ((tdword) b << a) : ((tdword) b >> a);
		u = pop_to (m, (tword) d);
		break;
	case I_SLLIMM:
		m->a = ((tword) n < 32) ? (tword) ((tdword) a << (tword) n) : 0;
		break;
	case I_SRLIMM:
		m->a = ((tword) n < 32) ? (tword) ((tdword) a >> (tword) n) : 0;
		break;
	case I_GT:
		u = pop_to (m, (sb > sa) ? 1 : 0);
		break;
	case I_BOOLINVERT:
		m->a = (a == 0) ? 1 : 0;
		break;
	case I_WIDENSHORT:
		m->a = (a & 0x8000u) ? (a | 0xffff0000u) : (a & 0xffffu);
		break;
	case I_NNEG:
		r = -sa;
		if (!fits (r) && !cfg->no_checks) {
			return E_OVERFLOW;
		}
		m->a = (tword) (tdword) r;
		break;
		/*}}}*/
		/*{{{  addresses, bytes, block move */
	case I_BSUB:
		u = pop_to (m, a + b);
		break;
	case I_SSUB:
		u = pop_to (m, a + (b * 2));
		break;
	case I_WSUB:
		u = pop_to (m, a + (b * 4));
		break;
	case I_WSUBDB:
		u = pop_to (m, a + (b * 8));
		break;
	case I_BCNT:
		m->a = a * 4;
		break;
	case I_WCNT:
		m->c = b;
		m->b = a % 4;
		m->a = a / 4;
		break;
	case I_LB:
		m->a = (tword) mem_ld (mem, a, 1);
		break;
	case I_LBX:
		m->a = (tword) mem_ld (mem, a, 1);
		if (m->a & 0x80u) {
			m->a |= 0xffffff00u;
		}
		break;
	case I_LS:
	case I_NLW:
		m->a = (tword) mem_ld (mem, a, 2);
		break;
	case I_LSX:
		m->a = (tword) mem_ld (mem, a, 2);
		if (m->a & 0x8000u) {
			m->a |= 0xffff0000u;
		}
		break;
	case I_LW:
	case I_INDIRECT_AREG:
		m->a = (tword) mem_ld (mem, a, 4);
		break;
	case I_INDIRECT_BREG:
		m->b = (tword) mem_ld (mem, b, 4);
		break;
	case I_INDIRECT_CREG:
		m->c = (tword) mem_ld (mem, c, 4);
		break;
	case I_SB:
	case I_SS:
	case I_NSW:
	case I_SW:
		mem_st (mem, a, (op == I_SB) ? 1 : ((op == I_SW) ? 4 : 2), b);
		m->a = c;
		u = U_B | U_C;
		break;
	case I_MOVE:
		if (a != 0) {
			unsigned char *tmp = (unsigned char *) malloc (a);

			if (tmp == NULL) {
				abort ();
			}
			memcpy (tmp, mem_at (mem, c, a), a);
			memcpy (mem_at (mem, b, a), tmp, a);
			free (tmp);
		}
		u = U_A | U_B | U_C;
		break;
	case I_MB:
	case I_RMB:
	case I_WMB:
	case I_XSWORD:
		break;
		/*}}}*/
		/*{{{  checks and conversions between integer sizes */
	case I_CSUB0:
		if ((b >= a) && !cfg->no_checks) {
			return E_RANGE;
		}
		u = pop_to (m, b);
		break;
	case I_CCNT1:
		if (((b == 0) || (b > a)) && !cfg->no_checks) {
			return E_RANGE;
		}
		u = pop_to (m, b);
		break;
	case I_CWORD:
		/* -a <= b < a, as the i386 code generator tests it: (b + a) below 2 * a, both modulo 2^32 */
		if ((((tdword) b + (tdword) a) & 0xffffffffULL) >= (((tdword) a * 2) & 0xffffffffULL)) {
			return E_RANGE;
		}
		u = pop_to (m, b);
		break;
	case I_CSNGL:
		if (cfg->check_csngl && !cfg->no_checks && (b != ((sa < 0) ? 0xffffffffu : 0))) {
			return E_RANGE;
		}
		m->b = c;
		u = U_C;
		break;
	case I_XDBLE:
		m->c = b;
		m->b = (sa < 0) ? 0xffffffffu : 0;
		break;
	case I_XWORD:
		u = pop_to (m, (b < a) ? b : (tword) ((tdword) b - ((tdword) a * 2)));
		break;
	case I_XBWORD:
		m->a = (a & 0x80u) ? (a | 0xffffff00u) : (a & 0xffu);
		break;
	case I_CB:
		if ((sa < -128) || (sa > 127)) {
			return E_RANGE;
		}
		break;
	case I_CBU:
		if (a > 255) {
			return E_RANGE;
		}
		break;
	case I_CS:
		if ((sa < -32768) || (sa > 32767)) {
			return E_RANGE;
		}
		break;
	case I_CSU:
		if (a > 65535) {
			return E_RANGE;
		}
		break;
	case I_CIR:
		if ((sc < sa) || (sc > sb)) {
			return E_RANGE;
		}
		m->a = c;
		u = U_B | U_C;
		break;
	case I_CIRU:
		if ((c < a) || (c > b)) {
			return E_RANGE;
		}
		m->a = c;
		u = U_B | U_C;
		break;
	case I_CHECKNOTNULL:
		if ((a == 0) && !cfg->no_checks) {
			return E_SETERR;
		}
		break;
		/*}}}*/
		/*{{{  long arithmetic */
	case I_LADD:
	case I_LSUB:
		r = (op == I_LADD) ? (sb + sa + (sdword) (c & 1)) : (sb - sa - (sdword) (c & 1));
		if (!fits (r) && !cfg->no_checks) {
			return E_OVERFLOW;
		}
		m->a = (tword) (tdword) r;
		u = U_B | U_C;
		break;
	case I_LSUM:
		d = (tdword) b + (tdword) a + (tdword) (c & 1);
		m->a = (tword) d;
		m->b = (d > 0xffffffffULL) ? 1 : 0;
		u = U_C;
		break;
	case I_LDIFF:
		r = (sdword) (tdword) b - (sdword) (tdword) a - (sdword) (c & 1);
		m->a = (tword) (tdword) r;
		m->b = (r < 0) ? 1 : 0;
		u = U_C;
		break;
	case I_LMUL:
		d = ((tdword) b * (tdword) a) + (tdword) c;
		m->a = (tword) d;
		m->b = (tword) (d >> 32);
		u = U_C;
		break;
	case I_LDIV:
		if (c >= a) {
			return E_OVERFLOW;
		}
		d = ((tdword) c << 32) | (tdword) b;
		m->a = (tword) (d / a);
		m->b = (tword) (d % a);
		u = U_C;
		break;
	case I_LSHL:
	case I_LSHR:
		d = ((tdword) c << 32) | (tdword) b;
		if (a >= 64) {
			d = 0;
		} else if (op == I_LSHL) {
			d <<= a;
		} else {
			d >>= a;
		}
		m->a = (tword) d;
		m->b = (tword) (d >> 32);
		u = U_C;
		break;
	case I_NORM:
		d = ((tdword) b << 32) | (tdword) a;
		if (d == 0) {
			m->c = 64;
		} else {
			m->c = 0;
			while ((d >> 63) == 0) {
				d <<= 1;
				m->c++;
			}
		}
		m->a = (tword) d;
		m->b = (tword) (d >> 32);
		break;
	case I_FMUL:
		/* signed fractions scaled by 2^31: the product over 2^31, to the nearest integer, halves to the even one */
		if ((a == MOSTNEG) && (b == MOSTNEG) && !cfg->no_checks) {
			return E_OVERFLOW;
		}
		r = sa * sb;
		{
			sdword q = r / TWO31;
			sdword rest = r % TWO31;

			if (rest < 0) {
				rest += TWO31;
				q -= 1;
			}
			if ((rest > (TWO31 / 2)) || ((rest == (TWO31 / 2)) && (q & 1))) {
				q += 1;
			}
			u = pop_to (m, (tword) (tdword) q);
		}
		break;
		/*}}}*/
		/*{{{  floating point: loads and stores */
	case I_FPLDNLSN:
		fpush (m, T_SN, mem_ld (mem, a, 4));
		m->a = b;
		m->b = c;
		u = U_C;
		m->rm = SF_NEAREST;
		break;
	case I_FPLDNLDB:
		fpush (m, T_DB, mem_ld (mem, a, 8));
		m->a = b;
		m->b = c;
		u = U_C;
		m->rm = SF_NEAREST;
		break;
	case I_FPLDNLSNI:
		fpush (m, T_SN, mem_ld (mem, a + (b * 4), 4));
		m->a = c;
		u = U_B | U_C;
		m->rm = SF_NEAREST;
		break;
	case I_FPLDNLDBI:
		fpush (m, T_DB, mem_ld (mem, a + (b * 8), 8));
		m->a = c;
		u = U_B | U_C;
		m->rm = SF_NEAREST;
		break;
	case I_FPLDZEROSN:
		fpush (m, T_SN, 0);
		m->rm = SF_NEAREST;
		break;
	case I_FPLDZERODB:
		fpush (m, T_DB, 0);
		m->rm = SF_NEAREST;
		break;
	case I_FPSTNLSN:
		if (m->ft[0] == T_SN) {
			d = m->f[0] & 0xffffffffULL;
		} else if (m->ft[0] == T_I64) {
			d = sf_from_i64 (SF_32, (sdword) m->f[0], SF_NEAREST, &flags);
			flags = 0;
		} else {
			d = sf_convert (SF_64, SF_32, as64 (m, 0), (int) m->rm, &flags);
		}
		record (m, flags);
		mem_st (mem, a, 4, d);
		mem->fstore_addr = a;
		mem->fstore_size = 4;
		u = fpop (m) | U_C;
		m->a = b;
		m->b = c;
		m->rm = SF_NEAREST;
		break;
	case I_FPSTNLDB:
		mem_st (mem, a, 8, as64 (m, 0));
		mem->fstore_addr = a;
		mem->fstore_size = 8;
		u = fpop (m) | U_C;
		m->a = b;
		m->b = c;
		m->rm = SF_NEAREST;
		break;
	case I_FPSTNLI32:
		/* the low word of the value rounded down; beyond INT64 the nearest INT, MOSTNEG for a not-a-number */
		if (m->ft[0] == T_I64) {
			d = m->f[0] & 0xffffffffULL;
		} else {
			i = sf_to_i64 (SF_64, as64 (m, 0), SF_DOWN, &iv);
			if (i == 0) {
				d = (tdword) iv & 0xffffffffULL;
			} else {
				m->st |= SF_INVALID;
				d = (i == 1) ? 0x7fffffffu : MOSTNEG;
			}
		}
		mem_st (mem, a, 4, d);
		u = fpop (m) | U_C;
		m->a = b;
		m->b = c;
		m->rm = SF_NEAREST;
		break;
	case I_FPSTNLI64:
		/* rounded in the current mode; beyond INT64 the nearest INT64, zero for a not-a-number */
		if (m->ft[0] == T_I64) {
			d = m->f[0];
		} else {
			i = sf_to_i64 (SF_64, as64 (m, 0), (int) m->rm, &iv);
			if (i == 0) {
				d = (tdword) iv;
			} else {
				m->st |= SF_INVALID;
				d = (i == 2) ? 0 : ((i == 1) ? 0x7fffffffffffffffULL : 0x8000000000000000ULL);
			}
		}
		mem_st (mem, a, 8, d);
		u = fpop (m) | U_C;
		m->a = b;
		m->b = c;
		m->rm = SF_NEAREST;
		break;
		/*}}}*/
		/*{{{  floating point: arithmetic */
	case I_FPADD:
		u = fp_binop (m, sf_add);
		break;
	case I_FPSUB:
		u = fp_binop (m, sf_sub);
		break;
	case I_FPMUL:
		u = fp_binop (m, sf_mul);
		break;
	case I_FPDIV:
		u = fp_binop (m, sf_div);
		break;
	case I_FPREM:
		u = fp_binop (m, sf_rem);
		break;
	case I_FPLDNLADDSN:
	case I_FPLDNLMULSN:
		fp_memop32 (m, (op == I_FPLDNLADDSN) ? sf_add : sf_mul, mem_ld (mem, a, 4));
		m->a = b;
		m->b = c;
		u = U_C;
		m->rm = SF_NEAREST;
		break;
	case I_FPLDNLADDDB:
	case I_FPLDNLMULDB:
		fp_memop64 (m, (op == I_FPLDNLADDDB) ? sf_add : sf_mul, mem_ld (mem, a, 8));
		m->a = b;
		m->b = c;
		u = U_C;
		m->rm = SF_NEAREST;
		break;
	case I_FPMULBY2:
		fp_scale (m, 0x40000000u, 0x4000000000000000ULL);
		m->rm = SF_NEAREST;
		break;
	case I_FPDIVBY2:
		fp_scale (m, 0x3f000000u, 0x3fe0000000000000ULL);
		m->rm = SF_NEAREST;
		break;
	case I_FPEXPINC32:
		fp_scale (m, 0x4f800000u, 0x41f0000000000000ULL);
		m->rm = SF_NEAREST;
		break;
	case I_FPEXPDEC32:
		fp_scale (m, 0x2f800000u, 0x3df0000000000000ULL);
		m->rm = SF_NEAREST;
		break;
	case I_FPSQRT:
		resolve (m, 0, T_DB);
		if (m->ft[0] == T_SN) {
			m->f[0] = sf_sqrt (SF_32, m->f[0] & 0xffffffffULL, &flags);
		} else {
			m->f[0] = sf_sqrt (SF_64, as64 (m, 0), &flags);
			m->ft[0] = T_DB;
		}
		record (m, flags);
		m->rm = SF_NEAREST;
		break;
	case I_FPABS:
	case I_FPCHS:
		resolve (m, 0, T_DB);
		d = (m->ft[0] == T_SN) ? 0x80000000ULL : 0x8000000000000000ULL;
		if (m->ft[0] != T_SN) {
			m->f[0] = as64 (m, 0);
			m->ft[0] = T_DB;
		}
		if (op == I_FPABS) {
			m->f[0] &= ~d;
		} else {
			m->f[0] ^= d;
		}
		m->rm = SF_NEAREST;
		break;
	case I_R32SIN:
	case I_R64SIN:
		fp_trig (m, 0);
		m->rm = SF_NEAREST;
		break;
	case I_R32COS:
	case I_R64COS:
		fp_trig (m, 1);
		m->rm = SF_NEAREST;
		break;
	case I_R32TAN:
	case I_R64TAN:
		fp_trig (m, 2);
		m->rm = SF_NEAREST;
		break;
		/*}}}*/
		/*{{{  floating point: stack and rounding mode */
	case I_FPREV:
		d = m->f[0];
		i = (int) m->ft[0];
		m->f[0] = m->f[1];
		m->ft[0] = m->ft[1];
		m->f[1] = d;
		m->ft[1] = (tword) i;
		m->rm = SF_NEAREST;
		break;
	case I_FPDUP:
		fpush (m, m->ft[0], m->f[0]);
		m->rm = SF_NEAREST;
		break;
	case I_FPPOP:
		u = fpop (m);
		m->rm = SF_NEAREST;
		break;
	case I_FPRN:
		m->rm = SF_NEAREST;
		break;
	case I_FPRZ:
		m->rm = SF_ZERO;
		break;
	case I_FPRP:
		m->rm = SF_UP;
		break;
	case I_FPRM:
		m->rm = SF_DOWN;
		break;
		/*}}}*/
		/*{{{  floating point: conversions */
	case I_FPINT:
	case I_FPRTOI32:
		if (m->ft[0] == T_SN) {
			m->f[0] = sf_rint (SF_32, m->f[0] & 0xffffffffULL, (int) m->rm, &flags);
			record (m, flags);
			if (op == I_FPRTOI32) {
				i = sf_compare (SF_32, m->f[0], 0xcf000000u);
				if (((i != 0) && (i != 1)) || (sf_compare (SF_32, m->f[0], 0x4f000000u) != -1)) {
					m->st |= SF_INVALID;
					m->f[0] = 0xcf000000u;
				}
			}
		} else if (m->ft[0] == T_I64) {
			if ((op == I_FPRTOI32) && !fits ((sdword) m->f[0])) {
				m->st |= SF_INVALID;
				m->f[0] = (tdword) (-TWO31);
			}
		} else {
			m->f[0] = sf_rint (SF_64, as64 (m, 0), (int) m->rm, &flags);
			m->ft[0] = T_DB;
			record (m, flags);
			if (op == I_FPRTOI32) {
				i = sf_compare (SF_64, m->f[0], 0xc1e0000000000000ULL);
				if (((i != 0) && (i != 1)) || (sf_compare (SF_64, m->f[0], 0x41e0000000000000ULL) != -1)) {
					m->st |= SF_INVALID;
					m->f[0] = 0xc1e0000000000000ULL;
				}
			}
		}
		m->rm = SF_NEAREST;
		break;
	case I_FPR32TOR64:
		resolve (m, 0, T_SN);
		if (m->ft[0] == T_SN) {
			m->f[0] = sf_convert (SF_32, SF_64, m->f[0] & 0xffffffffULL, SF_NEAREST, &flags);
			m->ft[0] = T_DB;
			record (m, flags);
		}
		m->rm = SF_NEAREST;
		break;
	case I_FPR64TOR32:
		resolve (m, 0, T_DB);
		if (m->ft[0] != T_SN) {
			m->f[0] = sf_convert (SF_64, SF_32, as64 (m, 0), (int) m->rm, &flags);
			m->ft[0] = T_SN;
			record (m, flags);
		}
		m->rm = SF_NEAREST;
		break;
	case I_FPI32TOR32:
		fpush (m, T_SN, sf_from_i64 (SF_32, (sdword) (int) (tword) mem_ld (mem, a, 4), (int) m->rm, &flags));
		m->a = b;
		m->b = c;
		u = U_C;
		m->rm = SF_NEAREST;
		break;
	case I_FPI32TOR64:
		fpush (m, T_DB, sf_from_i64 (SF_64, (sdword) (int) (tword) mem_ld (mem, a, 4), SF_NEAREST, &flags));
		m->a = b;
		m->b = c;
		u = U_C;
		m->rm = SF_NEAREST;
		break;
	case I_FPB32TOR64:
		fpush (m, T_DB, sf_from_i64 (SF_64, (sdword) mem_ld (mem, a, 4), SF_NEAREST, &flags));
		m->a = b;
		m->b = c;
		u = U_C;
		m->rm = SF_NEAREST;
		break;
	case I_I64TOREAL:
	case I_FPI64TOR64:
		fpush (m, T_I64, mem_ld (mem, a, 8));
		if (op == I_FPI64TOR64) {
			resolve (m, 0, T_DB);
		} else if ((n == T_SN) || (n == T_DB)) {
			resolve (m, 0, (tword) n);
		}
		m->a = b;
		m->b = c;
		u = U_C;
		m->rm = SF_NEAREST;
		break;
	case I_REALRESULT:
		resolve (m, 0, (n == T_SN) ? T_SN : T_DB);
		break;
		/*}}}*/
		/*{{{  floating point: comparisons, tests and checks */
	case I_FPGT:
	case I_FPEQ:
		resolve (m, 0, m->ft[1]);
		resolve (m, 1, m->ft[0]);
		i = sf_compare (SF_64, as64 (m, 1), as64 (m, 0));
		if (i == 2) {
			/* not ordered: both are "true", as the i386 code generator's tests of the x87 flags give */
			m->st |= SF_INVALID;
			i = 1;
		} else if (op == I_FPGT) {
			i = (i == 1);
		} else {
			i = (i == 0);
		}
		m->f[0] = m->f[2];
		m->ft[0] = m->ft[2];
		u = U_FB | U_FC;
		push (m, (tword) i);
		m->rm = SF_NEAREST;
		break;
	case I_FPORDERED:
		push (m, (sf_isnan (SF_64, as64 (m, 0)) || sf_isnan (SF_64, as64 (m, 1))) ? 0 : 1);
		m->rm = SF_NEAREST;
		break;
	case I_FPNAN:
		push (m, sf_isnan (SF_64, as64 (m, 0)) ? 1 : 0);
		m->rm = SF_NEAREST;
		break;
	case I_FPNOTFINITE:
		d = as64 (m, 0);
		push (m, (sf_isnan (SF_64, d) || sf_isinf (SF_64, d)) ? 1 : 0);
		m->rm = SF_NEAREST;
		break;
	case I_FPCHKERR:
		if ((m->st & cfg->check_mask) && !cfg->no_checks) {
			return E_FLOAT;
		}
		break;
	case I_FPTESTERR:
		push (m, (m->st & cfg->check_mask) ? 0 : 1);
		m->st = 0;
		m->rm = SF_NEAREST;
		break;
	case I_FPCHKI32:
		if (!fp_within (m, 31) && !cfg->no_checks) {
			return E_OVERFLOW;
		}
		break;
	case I_FPCHKI64:
		if (!fp_within (m, 63) && !cfg->no_checks) {
			return E_OVERFLOW;
		}
		break;
		/*}}}*/
		/*{{{  floating point: results of a FUNCTION */
	case I_FPRESULT_SAVE:
		for (i = 0; (i < n) && (i < 3); i++) {
			mem->fpres[i] = m->f[i];
			mem->fptag[i] = m->ft[i];
		}
		break;
	case I_FPRESULT_LOAD:
		for (i = ((n < 3) ? n : 3) - 1; i >= 0; i--) {
			fpush (m, mem->fptag[i], mem->fpres[i]);
		}
		m->rm = SF_NEAREST;
		break;
		/*}}}*/
	default:
		fprintf (stderr, "model: no instruction %d\n", op);
		abort ();
	}
	*undef = u;
	return E_NONE;
}
/*}}}*/
