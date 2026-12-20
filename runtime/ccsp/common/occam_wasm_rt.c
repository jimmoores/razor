/*
 *	occam_wasm_rt.c -- instructions as functions, for code that tranx86
 *	translates to WebAssembly itself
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
 *	tranx86 -mwasm32 writes C, in which every instruction that computes
 *	is a macro of occam_wasm_ops.h.  With --wasm-object it writes the
 *	WebAssembly itself (translator/tranx86/etcwasmobj.c).  That code
 *	has the common cases of the instructions in line and calls the
 *	functions of this file for the rest, so that what an instruction
 *	means is still said in one place, the header:
 *
 *	occ_rt_op_<NAME> ()	the instruction OCC_<NAME> of the header,
 *				working on the registers in occ_rt_state
 *				instead of the locals of a C function.  The
 *				caller stores the registers there, calls, and
 *				loads them again.  The result is 0, or the
 *				kind of error (OCC_ERR_...) that the
 *				instruction raised, in which case the
 *				registers are unchanged.
 *
 *	occ_rt_<what> (...)	parts of instructions that take and give
 *				values: the cases that are rare (which
 *				floating-point exception an operation
 *				raised, directed rounding) or need the C
 *				library.  Those that can raise a
 *				floating-point exception record it in
 *				occ_rt_state.fpst.
 *
 *	The layout of occ_rt_state, the names of the functions and their
 *	types are known to the translator: they change together.
 */

#include <stddef.h>

#include <ccsp_wasm.h>

/* an instruction that fails gives its caller the kind of error */
#define OCC_ERROR(kind)		return (int) (kind)

#include <occam_wasm_ops.h>

/*{{{  the registers */
typedef struct _occ_rt_state_t {
	word A, B, C;			/* the integer stack */
	word fat, fbt, fct;		/* types of the floating-point entries */
	word fprm;			/* rounding mode */
	word fpst;			/* floating-point status */
	occ_fpval_t fa, fb, fc;		/* the floating-point stack */
} occ_rt_state_t;

occ_rt_state_t occ_rt_state;

/* what the translator knows */
typedef char occ_rt_layout_state[((offsetof (occ_rt_state_t, A) == 0) && (offsetof (occ_rt_state_t, B) == 4) &&
		(offsetof (occ_rt_state_t, C) == 8) && (offsetof (occ_rt_state_t, fat) == 12) &&
		(offsetof (occ_rt_state_t, fbt) == 16) && (offsetof (occ_rt_state_t, fct) == 20) &&
		(offsetof (occ_rt_state_t, fprm) == 24) && (offsetof (occ_rt_state_t, fpst) == 28) &&
		(offsetof (occ_rt_state_t, fa) == 32) && (offsetof (occ_rt_state_t, fb) == 40) &&
		(offsetof (occ_rt_state_t, fc) == 48) && (sizeof (occ_fpval_t) == 8)) ? 1 : -1];
typedef char occ_rt_layout_regs[((offsetof (ccsp_occam_regs_t, tick) == 0) && (offsetof (ccsp_occam_regs_t, ccalls) == 4) &&
		(offsetof (ccsp_occam_regs_t, kout) == 8) && (offsetof (ccsp_occam_regs_t, fres) == 20) &&
		(offsetof (ccsp_occam_regs_t, fptag) == 32) && (offsetof (ccsp_occam_regs_t, fpres) == 40)) ? 1 : -1];
typedef char occ_rt_layout_label[((sizeof (occam_label_t) == 8) && (offsetof (occam_label_t, lab) == 4)) ? 1 : -1];
/*}}}*/
/*{{{  instructions */
#define OCC_RT_OP(NAME, STMT)							\
int occ_rt_op_##NAME (void);							\
int occ_rt_op_##NAME (void)							\
{										\
	word A = occ_rt_state.A, B = occ_rt_state.B, C = occ_rt_state.C;	\
	word occ_stack4 __attribute__ ((__unused__)) = 0;			\
	occ_fpval_t occ_fa = occ_rt_state.fa, occ_fb = occ_rt_state.fb,		\
		    occ_fc = occ_rt_state.fc;					\
	word occ_fat = occ_rt_state.fat, occ_fbt = occ_rt_state.fbt,		\
	     occ_fct = occ_rt_state.fct;					\
	word occ_fprm = occ_rt_state.fprm;					\
	word occ_fpst = occ_rt_state.fpst;					\
										\
	STMT;									\
	occ_rt_state.A = A;							\
	occ_rt_state.B = B;							\
	occ_rt_state.C = C;							\
	occ_rt_state.fa = occ_fa;						\
	occ_rt_state.fb = occ_fb;						\
	occ_rt_state.fc = occ_fc;						\
	occ_rt_state.fat = occ_fat;						\
	occ_rt_state.fbt = occ_fbt;						\
	occ_rt_state.fct = occ_fct;						\
	occ_rt_state.fprm = occ_fprm;						\
	occ_rt_state.fpst = occ_fpst;						\
	return 0;								\
}

/* every instruction of the floating-point stack that the translator's tables have */
OCC_RT_OP (FPCHKI32, OCC_FPCHKI32 ())
OCC_RT_OP (FPCHKI64, OCC_FPCHKI64 ())
OCC_RT_OP (FPREV, OCC_FPREV ())
OCC_RT_OP (FPDUP, OCC_FPDUP ())
OCC_RT_OP (FPPOP, OCC_FPPOP ())
OCC_RT_OP (FPLDNLDB, OCC_FPLDNLDB ())
OCC_RT_OP (FPLDNLSN, OCC_FPLDNLSN ())
OCC_RT_OP (FPLDNLADDDB, OCC_FPLDNLADDDB ())
OCC_RT_OP (FPLDNLADDSN, OCC_FPLDNLADDSN ())
OCC_RT_OP (FPLDNLMULDB, OCC_FPLDNLMULDB ())
OCC_RT_OP (FPLDNLMULSN, OCC_FPLDNLMULSN ())
OCC_RT_OP (FPLDNLDBI, OCC_FPLDNLDBI ())
OCC_RT_OP (FPLDNLSNI, OCC_FPLDNLSNI ())
OCC_RT_OP (FPSTNLDB, OCC_FPSTNLDB ())
OCC_RT_OP (FPSTNLSN, OCC_FPSTNLSN ())
OCC_RT_OP (FPSTNLI32, OCC_FPSTNLI32 ())
OCC_RT_OP (FPSTNLI64, OCC_FPSTNLI64 ())
OCC_RT_OP (FPLDZEROSN, OCC_FPLDZEROSN ())
OCC_RT_OP (FPLDZERODB, OCC_FPLDZERODB ())
OCC_RT_OP (FPADD, OCC_FPADD ())
OCC_RT_OP (FPSUB, OCC_FPSUB ())
OCC_RT_OP (FPMUL, OCC_FPMUL ())
OCC_RT_OP (FPDIV, OCC_FPDIV ())
OCC_RT_OP (FPREM, OCC_FPREM ())
OCC_RT_OP (FPSQRT, OCC_FPSQRT ())
OCC_RT_OP (FPABS, OCC_FPABS ())
OCC_RT_OP (FPCHS, OCC_FPCHS ())
OCC_RT_OP (FPNAN, OCC_FPNAN ())
OCC_RT_OP (FPNOTFINITE, OCC_FPNOTFINITE ())
OCC_RT_OP (FPORDERED, OCC_FPORDERED ())
OCC_RT_OP (FPGT, OCC_FPGT ())
OCC_RT_OP (FPEQ, OCC_FPEQ ())
OCC_RT_OP (FPI32TOR64, OCC_FPI32TOR64 ())
OCC_RT_OP (FPI32TOR32, OCC_FPI32TOR32 ())
OCC_RT_OP (FPB32TOR64, OCC_FPB32TOR64 ())
OCC_RT_OP (FPINT, OCC_FPINT ())
OCC_RT_OP (FPRTOI32, OCC_FPRTOI32 ())
OCC_RT_OP (FPEXPDEC32, OCC_FPEXPDEC32 ())
OCC_RT_OP (FPEXPINC32, OCC_FPEXPINC32 ())
OCC_RT_OP (FPMULBY2, OCC_FPMULBY2 ())
OCC_RT_OP (FPDIVBY2, OCC_FPDIVBY2 ())
OCC_RT_OP (FPR32TOR64, OCC_FPR32TOR64 ())
OCC_RT_OP (FPR64TOR32, OCC_FPR64TOR32 ())
OCC_RT_OP (R32SIN, OCC_R32SIN ())
OCC_RT_OP (R64SIN, OCC_R64SIN ())
OCC_RT_OP (R32COS, OCC_R32COS ())
OCC_RT_OP (R64COS, OCC_R64COS ())
OCC_RT_OP (R32TAN, OCC_R32TAN ())
OCC_RT_OP (R64TAN, OCC_R64TAN ())
/* I64TOREAL with the type that the directive after it gives (0: none), and that directive on its own */
OCC_RT_OP (I64TOREAL0, OCC_I64TOREAL (0))
OCC_RT_OP (I64TOREAL1, OCC_I64TOREAL (1))
OCC_RT_OP (I64TOREAL2, OCC_I64TOREAL (2))
OCC_RT_OP (REALRESULT1, OCC_REALRESULT (1))
OCC_RT_OP (REALRESULT2, OCC_REALRESULT (2))
/* the REAL result of a FUNCTION, before its return and after the call */
OCC_RT_OP (FPRESULT_SAVE1, OCC_FPRESULT_SAVE (1))
OCC_RT_OP (FPRESULT_LOAD1, OCC_FPRESULT_LOAD (1))
/*}}}*/
/*{{{  parts of instructions */
/* FMUL without its check */
word occ_rt_fmul (word a, word b);
word occ_rt_fmul (word a, word b)
{
	return occ_fmul (a, b);
}

/* which exceptions an operation on a and b raised that gave r: an infinity or not a number */
word occ_rt_exc32 (float a, float b, float r);
word occ_rt_exc32 (float a, float b, float r)
{
	return occ_fp_exc32 (a, b, r);
}

word occ_rt_exc64 (double a, double b, double r);
word occ_rt_exc64 (double a, double b, double r)
{
	return occ_fp_exc64 (a, b, r);
}

/*
 *	the same for a product and a quotient r that is not an ordinary number:
 *	the tests that occ_fp_mul32 () and the like make once they have seen that
 */
word occ_rt_mulchk32 (float a, float b, float r);
word occ_rt_mulchk32 (float a, float b, float r)
{
	return ((r != 0.0f) || ((a != 0.0f) && (b != 0.0f))) ? occ_fp_mulexc32 (a, b, r) : 0;
}

word occ_rt_mulchk64 (double a, double b, double r);
word occ_rt_mulchk64 (double a, double b, double r)
{
	return ((r != 0.0) || ((a != 0.0) && (b != 0.0))) ? occ_fp_mulexc64 (a, b, r) : 0;
}

word occ_rt_divchk32 (float a, float b, float r);
word occ_rt_divchk32 (float a, float b, float r)
{
	return ((r != 0.0f) || ((a != 0.0f) && (__builtin_fabsf (b) <= __FLT_MAX__))) ? occ_fp_divexc32 (a, b, r) : 0;
}

word occ_rt_divchk64 (double a, double b, double r);
word occ_rt_divchk64 (double a, double b, double r)
{
	return ((r != 0.0) || ((a != 0.0) && (__builtin_fabs (b) <= __DBL_MAX__))) ? occ_fp_divexc64 (a, b, r) : 0;
}

/* the value of an entry of the floating-point stack, given as its 64 bits and its type, as a REAL64 (occ_fp_get64) */
double occ_rt_get64 (unsigned long long bits, word tag);
double occ_rt_get64 (unsigned long long bits, word tag)
{
	occ_fpval_t v;

	v.i = (long long) bits;
	return occ_fp_get64 (v, tag);
}

/*
 *	... and as a REAL32: a REAL64 is rounded to nearest and nothing is
 *	recorded.  For the REAL32 result of a FUNCTION, when what was left for
 *	it is not a REAL32 (which code from the compiler never does).
 */
float occ_rt_get32 (unsigned long long bits, word tag);
float occ_rt_get32 (unsigned long long bits, word tag)
{
	occ_fpval_t v;

	v.i = (long long) bits;
	if (tag == OCC_FP_SN) {
		return v.s;
	}
	if (tag == OCC_FP_I64) {
		return (float) v.i;
	}
	return (float) v.d;
}

/* INT to REAL32 in a rounding mode */
float occ_rt_i32tor32 (word n, word mode);
float occ_rt_i32tor32 (word n, word mode)
{
	return occ_fp_i32tor32 ((int) n, mode);
}

/* REAL64 to REAL32 in a rounding mode, with its exceptions recorded */
float occ_rt_r64tor32 (double d, word mode);
float occ_rt_r64tor32 (double d, word mode)
{
	return occ_fp_r64tor32 (d, mode, &occ_rt_state.fpst);
}
/*}}}*/
