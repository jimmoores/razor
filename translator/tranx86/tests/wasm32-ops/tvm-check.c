/*
 *	tvm-check.c -- unit tests of occam_wasm_ops.h: what the Transterpreter
 *	(tvm/libtvm) makes of an instruction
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
 *	The Transterpreter implements each transputer instruction as a C
 *	function on an execution context.  The files with the integer
 *	instructions (ins_sec.c, ins_t800.c, ins_t9000.c and, for FMUL,
 *	ins_float.c) need nothing else of the interpreter, so the test
 *	program is linked with them as they are and this file calls them.
 *	They are compiled with the configuration in tvm-config/tvm_config.h.
 *
 *	Without WITH_TVM this file says that there is no such opinion.
 */

#include <string.h>

#include "ops-test.h"

#ifdef WITH_TVM

#include "tvm.h"
#include "instructions.h"
#include "ins_sec.h"
#include "ins_t800.h"
#include "ins_t9000.h"
#include "ins_float.h"

/* instructions that touch memory or the workspace pointer can only be run where a word holds a pointer */
#if defined (__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 4)
#define TVM_HAVE_MEMORY 1
#endif

typedef int (*tvm_ins_t) (ECTX ectx);

static const struct {
	const char *name;
	tvm_ins_t fn;
	int stops;		/* the instruction must not go on after an error (it would divide by zero) */
} tvm_ins[] = {
	{ "REV", ins_rev, 0 },
	{ "POP", ins_pop, 0 },
	{ "DUP", ins_dup, 0 },
	{ "MINT", ins_mint, 0 },
	{ "ADD", ins_add, 0 },
	{ "SUB", ins_sub, 0 },
	{ "MUL", ins_mul, 0 },
	{ "DIV", ins_div, 1 },
	{ "REM", ins_rem, 1 },
	{ "SUM", ins_sum, 0 },
	{ "DIFF", ins_diff, 0 },
	{ "PROD", ins_prod, 0 },
	{ "AND", ins_and, 0 },
	{ "OR", ins_or, 0 },
	{ "XOR", ins_xor, 0 },
	{ "NOT", ins_not, 0 },
	{ "SHL", ins_shl, 0 },
	{ "SHR", ins_shr, 0 },
	{ "GT", ins_gt, 0 },
	{ "BSUB", ins_bsub, 0 },
	{ "WSUB", ins_wsub, 0 },
	{ "WSUBDB", ins_wsubdb, 0 },
	{ "SSUB", ins_ssub, 0 },
	{ "CSUB0", ins_csub0, 0 },
	{ "CCNT1", ins_ccnt1, 0 },
	{ "CWORD", ins_cword, 0 },
	{ "CSNGL", ins_csngl, 0 },
	{ "XDBLE", ins_xdble, 0 },
	{ "XBWORD", ins_xbword, 0 },
	/* the T9000's XSWORD (sign-extend 16 bits) is what ETC calls WIDENSHORT */
	{ "WIDENSHORT", ins_xsword, 0 },
	{ "CB", ins_cb, 0 },
	{ "CBU", ins_cbu, 0 },
	{ "CS", ins_cs, 0 },
	{ "CSU", ins_csu, 0 },
	{ "CIR", ins_cir, 0 },
	{ "CIRU", ins_ciru, 0 },
	{ "LADD", ins_ladd, 0 },
	{ "LSUB", ins_lsub, 0 },
	{ "LSUM", ins_lsum, 0 },
	{ "LDIFF", ins_ldiff, 0 },
	{ "LMUL", ins_lmul, 0 },
	{ "LDIV", ins_ldiv, 1 },
	{ "LSHL", ins_lshl, 0 },
	{ "LSHR", ins_lshr, 0 },
	{ "NORM", ins_norm, 0 },
	{ "FMUL", ins_fmul, 0 },
#ifdef TVM_HAVE_MEMORY
	{ "GAJW", ins_gajw, 0 },
	{ "LB", ins_lb, 0 },
	{ "SB", ins_sb, 0 },
	{ "MOVE", ins_move, 0 },
	{ "LBX", ins_lbx, 0 },
	{ "LS", ins_ls, 0 },
	{ "LSX", ins_lsx, 0 },
	{ "SS", ins_ss, 0 },
#endif
	{ 0, 0, 0 }
};

static int tvm_stop_on_error;

/* the context's "an error happened": remember it; an instruction that can go on does */
static int tvm_set_error_flag (ECTX ectx, WORD flag)
{
	ectx->eflags |= flag;
	return tvm_stop_on_error ? ECTX_ERROR : ECTX_CONTINUE;
}

int tvm_check_available (void)
{
	return 1;
}

int tvm_check_run (const char *name, tvm_regs_t *r)
{
	static tvm_ectx_t context;
	ECTX ectx = &context;
	int i;

	for (i = 0; tvm_ins[i].name != 0; i++) {
		if (strcmp (tvm_ins[i].name, name) == 0) {
			break;
		}
	}
	if (tvm_ins[i].name == 0) {
		return 0;
	}
	memset (ectx, 0, sizeof (*ectx));
	ectx->set_error_flag = tvm_set_error_flag;
	ectx->areg = (WORD) r->a;
	ectx->breg = (WORD) r->b;
	ectx->creg = (WORD) r->c;
#ifdef TVM_HAVE_MEMORY
	ectx->wptr = (WORDPTR) r->wptr;
#endif
	tvm_stop_on_error = tvm_ins[i].stops;
	(void) tvm_ins[i].fn (ectx);
	r->a = (tword) ectx->areg;
	r->b = (tword) ectx->breg;
	r->c = (tword) ectx->creg;
#ifdef TVM_HAVE_MEMORY
	r->wptr = (tword) ectx->wptr;
#endif
	r->flags = 0;
	if (ectx->eflags & EFLAG_INTOV) {
		r->flags |= TVM_F_OVERFLOW;
	}
	if (ectx->eflags & EFLAG_INTERR) {
		r->flags |= TVM_F_RANGE;
	}
	if (ectx->eflags & ~(EFLAG_INTOV | EFLAG_INTERR)) {
		r->flags |= TVM_F_OTHER;
	}
	return 1;
}

#else	/* !WITH_TVM */

int tvm_check_available (void)
{
	return 0;
}

int tvm_check_run (const char *name, tvm_regs_t *r)
{
	(void) name;
	(void) r;
	return 0;
}

#endif	/* !WITH_TVM */
