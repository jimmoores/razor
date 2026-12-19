/*
 *	ops-test.h -- unit tests of occam_wasm_ops.h: what the parts share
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

#ifndef __OPS_TEST_H
#define __OPS_TEST_H

/*
 *	How the tests work
 *
 *	ops-test.c expands every macro of occam_wasm_ops.h in a function of
 *	its own (the "executor" of the instruction) that loads the whole
 *	evaluation state from a mach_t, executes the one instruction and
 *	stores the state back.  model.c is a second implementation of every
 *	instruction, written from the instruction's definition with 64-bit
 *	and 128-bit integer arithmetic and, for the floating point, the
 *	integer-only IEEE arithmetic of softfp.c; it does not see the header
 *	under test.  Both are run on the same state and the same memory
 *	contents (the executor on the real memory of a small arena, the
 *	model on a copy), and everything they leave behind is compared:
 *	registers, floating-point stack with types, rounding mode, status,
 *	workspace pointer, the error raised, and every byte of the arena.
 *
 *	tvm-check.c is a third opinion for the integer instructions: the
 *	Transterpreter's implementations (tvm/libtvm), where they are right.
 *
 *	ops-idioms.h (a part of ops-test.c) runs the instructions in the
 *	sequences that occ21 generates for conversions, INT64 arithmetic and
 *	REAL expressions, and compares what a whole sequence leaves in memory
 *	with the value the occam means.
 *
 *	softfp-test.c is a program of its own: it checks softfp.c, on which
 *	all of the above rests for floating point, against the arithmetic
 *	of the machine it runs on.
 *
 *	run-tests.sh builds and runs everything (run-tests.sh --help).
 */

typedef unsigned int tword;		/* an occam word */
typedef unsigned long long tdword;	/* two of them */

/*{{{  the evaluation state */
/* types of floating-point stack entries (the header's numbering, checked in ops-test.c) */
#define T_NONE		0
#define T_SN		1
#define T_DB		2
#define T_I64		3

typedef struct {
	tword a, b, c;		/* integer stack */
	tdword f[3];		/* floating-point stack, FA first: the bits (a REAL32 in the low half) */
	tword ft[3];		/* and types */
	tword rm;		/* rounding mode */
	tword st;		/* floating-point status */
	tword wptr;		/* workspace pointer (an occam address) */
} mach_t;

/* what an instruction leaves undefined (bits of the model's result) */
#define U_A		0x01
#define U_B		0x02
#define U_C		0x04
#define U_FA		0x08
#define U_FB		0x10
#define U_FC		0x20
/*}}}*/
/*{{{  errors (the header's numbering, checked in ops-test.c) */
#define E_NONE		0
#define E_OVERFLOW	1
#define E_DIVZERO	2
#define E_RANGE		3
#define E_FLOAT		4
#define E_SETERR	5
/*}}}*/
/*{{{  the instructions */
/* kinds of operand */
#define OPK_NONE	0
#define OPK_INT		1	/* any integer */
#define OPK_LOCAL	2	/* a workspace offset */
#define OPK_SMALL	3	/* a small offset in words */
#define OPK_SHIFT	4	/* a shift count */
#define OPK_TYPE	5	/* 0..3 */

/* what an instruction needs before it can be run */
#define P_INT		0	/* integers in the registers */
#define P_SHIFT		1	/* a shift count in Areg */
#define P_LSHIFT	2	/* a long shift count in Areg */
#define P_A1		3	/* the address of a byte in Areg */
#define P_A2		4	/* ... of 16 bits */
#define P_A4		5	/* ... of a word */
#define P_B4		6	/* the address of a word in Breg */
#define P_C4		7	/* the address of a word in Creg */
#define P_NL		8	/* Areg + operand words is the address of a word */
#define P_MOVE		9	/* count, destination, source */
#define P_GAJW		10	/* the address of a workspace in Areg */
#define P_F		11	/* reals on the floating-point stack */
#define P_FA4		12	/* P_F and the address of a REAL32 in Areg */
#define P_FA8		13	/* P_F and the address of a REAL64 in Areg */
#define P_FI4		14	/* P_F and a REAL32 at Areg + 4 * Breg */
#define P_FI8		15	/* P_F and a REAL64 at Areg + 8 * Breg */
#define P_IA4		16	/* P_F and the address of an INT in Areg */
#define P_IA8		17	/* P_F and the address of an INT64 in Areg */
#define P_FS4		18	/* P_F and the address of 4 bytes to store to in Areg */
#define P_FS8		19	/* P_F and the address of 8 bytes to store to in Areg */
#define P_FRES		20	/* P_F and something in the result registers */
#define P_DIV		21	/* P_INT with more small divisors */
#define P_CHECK		22	/* P_INT with values near each other */

/* OP (name, kind of operand, preparation) */
#define OPS_LIST(OP)				\
	OP (LDC, OPK_INT, P_INT)		\
	OP (LDL, OPK_LOCAL, P_INT)		\
	OP (STL, OPK_LOCAL, P_INT)		\
	OP (LDLP, OPK_LOCAL, P_INT)		\
	OP (LDNL, OPK_SMALL, P_NL)		\
	OP (STNL, OPK_SMALL, P_NL)		\
	OP (LDNLP, OPK_INT, P_INT)		\
	OP (ADC, OPK_INT, P_INT)		\
	OP (ADC_UNCHECKED, OPK_INT, P_INT)	\
	OP (EQC, OPK_INT, P_INT)		\
	OP (AJW, OPK_LOCAL, P_INT)		\
	OP (PUSH, OPK_INT, P_INT)		\
	OP (POP, OPK_NONE, P_INT)		\
	OP (REV, OPK_NONE, P_INT)		\
	OP (DUP, OPK_NONE, P_INT)		\
	OP (MINT, OPK_NONE, P_INT)		\
	OP (NULL, OPK_NONE, P_INT)		\
	OP (NOTPROCESS, OPK_NONE, P_INT)	\
	OP (GAJW, OPK_NONE, P_GAJW)		\
	OP (ADD, OPK_NONE, P_INT)		\
	OP (SUB, OPK_NONE, P_INT)		\
	OP (MUL, OPK_NONE, P_INT)		\
	OP (DIV, OPK_NONE, P_DIV)		\
	OP (REM, OPK_NONE, P_DIV)		\
	OP (SUM, OPK_NONE, P_INT)		\
	OP (DIFF, OPK_NONE, P_INT)		\
	OP (PROD, OPK_NONE, P_INT)		\
	OP (AND, OPK_NONE, P_INT)		\
	OP (OR, OPK_NONE, P_INT)		\
	OP (XOR, OPK_NONE, P_INT)		\
	OP (NOT, OPK_NONE, P_INT)		\
	OP (SHL, OPK_NONE, P_SHIFT)		\
	OP (SHR, OPK_NONE, P_SHIFT)		\
	OP (SLLIMM, OPK_SHIFT, P_INT)		\
	OP (SRLIMM, OPK_SHIFT, P_INT)		\
	OP (GT, OPK_NONE, P_CHECK)		\
	OP (BOOLINVERT, OPK_NONE, P_INT)	\
	OP (WIDENSHORT, OPK_NONE, P_INT)	\
	OP (NNEG, OPK_NONE, P_INT)		\
	OP (BSUB, OPK_NONE, P_INT)		\
	OP (WSUB, OPK_NONE, P_INT)		\
	OP (WSUBDB, OPK_NONE, P_INT)		\
	OP (SSUB, OPK_NONE, P_INT)		\
	OP (BCNT, OPK_NONE, P_INT)		\
	OP (WCNT, OPK_NONE, P_INT)		\
	OP (LB, OPK_NONE, P_A1)			\
	OP (SB, OPK_NONE, P_A1)			\
	OP (MOVE, OPK_NONE, P_MOVE)		\
	OP (INDIRECT_AREG, OPK_NONE, P_A4)	\
	OP (INDIRECT_BREG, OPK_NONE, P_B4)	\
	OP (INDIRECT_CREG, OPK_NONE, P_C4)	\
	OP (LW, OPK_NONE, P_A4)			\
	OP (SW, OPK_NONE, P_A4)			\
	OP (LS, OPK_NONE, P_A2)			\
	OP (LSX, OPK_NONE, P_A2)		\
	OP (LBX, OPK_NONE, P_A1)		\
	OP (SS, OPK_NONE, P_A2)			\
	OP (NLW, OPK_NONE, P_A2)		\
	OP (NSW, OPK_NONE, P_A2)		\
	OP (MB, OPK_NONE, P_INT)		\
	OP (RMB, OPK_NONE, P_INT)		\
	OP (WMB, OPK_NONE, P_INT)		\
	OP (CSUB0, OPK_NONE, P_CHECK)		\
	OP (CCNT1, OPK_NONE, P_CHECK)		\
	OP (CWORD, OPK_NONE, P_CHECK)		\
	OP (CSNGL, OPK_NONE, P_CHECK)		\
	OP (XDBLE, OPK_NONE, P_INT)		\
	OP (XWORD, OPK_NONE, P_CHECK)		\
	OP (XSWORD, OPK_NONE, P_INT)		\
	OP (XBWORD, OPK_NONE, P_INT)		\
	OP (CB, OPK_NONE, P_CHECK)		\
	OP (CBU, OPK_NONE, P_CHECK)		\
	OP (CS, OPK_NONE, P_CHECK)		\
	OP (CSU, OPK_NONE, P_CHECK)		\
	OP (CIR, OPK_NONE, P_CHECK)		\
	OP (CIRU, OPK_NONE, P_CHECK)		\
	OP (CHECKNOTNULL, OPK_NONE, P_CHECK)	\
	OP (LADD, OPK_NONE, P_INT)		\
	OP (LSUB, OPK_NONE, P_INT)		\
	OP (LSUM, OPK_NONE, P_INT)		\
	OP (LDIFF, OPK_NONE, P_INT)		\
	OP (LMUL, OPK_NONE, P_INT)		\
	OP (LDIV, OPK_NONE, P_DIV)		\
	OP (LSHL, OPK_NONE, P_LSHIFT)		\
	OP (LSHR, OPK_NONE, P_LSHIFT)		\
	OP (NORM, OPK_NONE, P_INT)		\
	OP (FMUL, OPK_NONE, P_INT)		\
	OP (FPLDNLSN, OPK_NONE, P_FA4)		\
	OP (FPLDNLDB, OPK_NONE, P_FA8)		\
	OP (FPLDNLSNI, OPK_NONE, P_FI4)		\
	OP (FPLDNLDBI, OPK_NONE, P_FI8)		\
	OP (FPLDZEROSN, OPK_NONE, P_F)		\
	OP (FPLDZERODB, OPK_NONE, P_F)		\
	OP (FPSTNLSN, OPK_NONE, P_FS4)		\
	OP (FPSTNLDB, OPK_NONE, P_FS8)		\
	OP (FPSTNLI32, OPK_NONE, P_FS4)		\
	OP (FPSTNLI64, OPK_NONE, P_FS8)		\
	OP (FPADD, OPK_NONE, P_F)		\
	OP (FPSUB, OPK_NONE, P_F)		\
	OP (FPMUL, OPK_NONE, P_F)		\
	OP (FPDIV, OPK_NONE, P_F)		\
	OP (FPREM, OPK_NONE, P_F)		\
	OP (FPLDNLADDSN, OPK_NONE, P_FA4)	\
	OP (FPLDNLADDDB, OPK_NONE, P_FA8)	\
	OP (FPLDNLMULSN, OPK_NONE, P_FA4)	\
	OP (FPLDNLMULDB, OPK_NONE, P_FA8)	\
	OP (FPMULBY2, OPK_NONE, P_F)		\
	OP (FPDIVBY2, OPK_NONE, P_F)		\
	OP (FPEXPINC32, OPK_NONE, P_F)		\
	OP (FPEXPDEC32, OPK_NONE, P_F)		\
	OP (FPSQRT, OPK_NONE, P_F)		\
	OP (FPABS, OPK_NONE, P_F)		\
	OP (FPCHS, OPK_NONE, P_F)		\
	OP (R32SIN, OPK_NONE, P_F)		\
	OP (R64SIN, OPK_NONE, P_F)		\
	OP (R32COS, OPK_NONE, P_F)		\
	OP (R64COS, OPK_NONE, P_F)		\
	OP (R32TAN, OPK_NONE, P_F)		\
	OP (R64TAN, OPK_NONE, P_F)		\
	OP (FPREV, OPK_NONE, P_F)		\
	OP (FPDUP, OPK_NONE, P_F)		\
	OP (FPPOP, OPK_NONE, P_F)		\
	OP (FPRN, OPK_NONE, P_F)		\
	OP (FPRZ, OPK_NONE, P_F)		\
	OP (FPRP, OPK_NONE, P_F)		\
	OP (FPRM, OPK_NONE, P_F)		\
	OP (FPINT, OPK_NONE, P_F)		\
	OP (FPRTOI32, OPK_NONE, P_F)		\
	OP (FPR32TOR64, OPK_NONE, P_F)		\
	OP (FPR64TOR32, OPK_NONE, P_F)		\
	OP (FPI32TOR32, OPK_NONE, P_IA4)	\
	OP (FPI32TOR64, OPK_NONE, P_IA4)	\
	OP (FPB32TOR64, OPK_NONE, P_IA4)	\
	OP (I64TOREAL, OPK_TYPE, P_IA8)		\
	OP (FPI64TOR64, OPK_NONE, P_IA8)	\
	OP (REALRESULT, OPK_TYPE, P_F)		\
	OP (FPGT, OPK_NONE, P_F)		\
	OP (FPEQ, OPK_NONE, P_F)		\
	OP (FPORDERED, OPK_NONE, P_F)		\
	OP (FPNAN, OPK_NONE, P_F)		\
	OP (FPNOTFINITE, OPK_NONE, P_F)		\
	OP (FPCHKERR, OPK_NONE, P_F)		\
	OP (FPTESTERR, OPK_NONE, P_F)		\
	OP (FPCHKI32, OPK_NONE, P_F)		\
	OP (FPCHKI64, OPK_NONE, P_F)		\
	OP (FPRESULT_SAVE, OPK_TYPE, P_FRES)	\
	OP (FPRESULT_LOAD, OPK_TYPE, P_FRES)

#define OP_ENUM(NAME, OPK, PREP)	I_##NAME,
enum {
	OPS_LIST (OP_ENUM)
	I_COUNT
};
/*}}}*/
/*{{{  the model (model.c) */
/* how the header under test was configured */
typedef struct {
	tword check_mask;	/* status bits that make FPCHKERR an error */
	int check_csngl;	/* CSNGL checks */
	int no_checks;		/* the optional checks are left out */
} model_config_t;

/* the memory the model works on: a copy of the arena, which starts at occam address base */
typedef struct {
	unsigned char *bytes;
	tword base;
	tword size;
	/* results of a FUNCTION (what OCC_FPRESULT_SAVE writes) */
	tdword fpres[3];
	tword fptag[3];
	/* set by an instruction that stores a REAL: where, and how many bytes */
	tword fstore_addr;
	tword fstore_size;
} model_mem_t;

/*
 *	Executes instruction op with operand n.  Returns the error raised
 *	(the state and the memory are then untouched) or E_NONE; *undef
 *	says which parts of the state the instruction leaves undefined.
 */
extern int model_step (const model_config_t *cfg, int op, int n, mach_t *m, model_mem_t *mem, unsigned int *undef);
/*}}}*/
/*{{{  the Transterpreter's opinion (tvm-check.c) */
typedef struct {
	tword a, b, c;
	tword wptr;
	int flags;		/* error flags the instruction set */
} tvm_regs_t;

#define TVM_F_OVERFLOW	1	/* integer overflow, division by zero */
#define TVM_F_RANGE	2	/* range error */
#define TVM_F_OTHER	4

/* runs the Transterpreter's instruction of that name; 0 if it has none (or was not built in) */
extern int tvm_check_run (const char *name, tvm_regs_t *r);
extern int tvm_check_available (void);
/*}}}*/

#endif	/* !__OPS_TEST_H */
