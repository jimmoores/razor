/*
 *	etcwasmobj.c -- ETC to WebAssembly without a C compiler: the output of
 *	etcwasm.c as an object file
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
 *	This file is a part of etcwasm.c, which includes it: it is the second
 *	way to write out what etcwasm.c has worked out, and uses its tables.
 *	Where emit_module() writes C for a compiler to turn into WebAssembly,
 *	object_module() writes the WebAssembly itself, as an object file that
 *	is linked like the one the C compiler would have made: the same
 *	functions with the same names and types, the same label descriptors,
 *	the same data.  A program can mix modules translated either way.
 *
 *	The C says what an instruction means with a macro of the run-time
 *	system's occam_wasm_ops.h, and that header stays the definition: what
 *	is written here for an instruction has to do what its macro does.
 *
 *	Registers.  The integer stack is three locals.  Which of them is Areg
 *	changes as the stack is pushed and popped (a push makes the local that
 *	held Creg the new Areg, and so on), so that the stack moves without
 *	any value being copied.  At a place that control can reach from more
 *	than one side the assignment is fixed by the depth of the stack there
 *	(with an empty stack the next push goes to the first local), and code
 *	that arrives with another assignment moves the entries that are in use.
 *	A register that an instruction pops, or leaves undefined, does not hold
 *	what the C would leave in it: only the registers that the description
 *	of an instruction names are meaningful, as the header says.
 *
 *	Floating point.  An entry of the floating-point stack has a type that
 *	the C keeps beside its value.  Here the type is usually known when the
 *	code is written, and then the entry is a local of that type and its
 *	instructions are written in line, with calls of small functions of the
 *	run-time system for what is rare (which exception an operation raised,
 *	directed rounding).  Where a type is not known, and for the instructions
 *	that are not worth writing twice, the instruction is the call of the
 *	function that the run-time system makes of its macro (occ_rt_op_...,
 *	runtime/ccsp/common/occam_wasm_rt.c): the registers go to memory for
 *	it and come back.  See "the floating-point stack" below.
 *
 *	Control flow.  WebAssembly has blocks and loops, but no goto.  The
 *	items of a function stay in the order they have, and every jump
 *	back makes the items from its target to itself a loop (loops that
 *	would overlap are made to nest by lengthening the outer one).  A jump
 *	forwards leaves a block that ends at its target; the blocks of the
 *	targets in a loop, or outside every loop, all start where that starts.
 *	That leaves the jumps into a loop from outside it, which a function
 *	entered at one of its labels is full of: resuming a process inside a
 *	loop is one.  Such a jump sets a local to the number of its target and
 *	goes to the start of the outermost loop it has to enter; a loop with
 *	such targets inside begins by looking at that local and passes control
 *	on, inwards, until it has arrived.
 */

/*{{{  WebAssembly instructions*/
enum {
	W_UNREACHABLE = 0x00, W_BLOCK = 0x02, W_LOOP = 0x03, W_IF = 0x04, W_ELSE = 0x05, W_END = 0x0b,
	W_BR = 0x0c, W_BR_IF = 0x0d, W_BR_TABLE = 0x0e, W_RETURN = 0x0f, W_CALL = 0x10,
	W_DROP = 0x1a, W_SELECT = 0x1b,
	W_LOCAL_GET = 0x20, W_LOCAL_SET = 0x21, W_LOCAL_TEE = 0x22,
	W_I32_LOAD = 0x28, W_I64_LOAD = 0x29, W_F32_LOAD = 0x2a, W_F64_LOAD = 0x2b,
	W_I32_LOAD8_U = 0x2d, W_I32_LOAD16_U = 0x2f,
	W_I32_STORE = 0x36, W_I64_STORE = 0x37, W_F32_STORE = 0x38, W_F64_STORE = 0x39,
	W_I32_STORE8 = 0x3a, W_I32_STORE16 = 0x3b,
	W_I32_CONST = 0x41, W_I64_CONST = 0x42, W_F32_CONST = 0x43, W_F64_CONST = 0x44,
	W_I32_EQZ = 0x45, W_I32_EQ = 0x46, W_I32_NE = 0x47, W_I32_LT_S = 0x48, W_I32_LT_U = 0x49,
	W_I32_GT_S = 0x4a, W_I32_GT_U = 0x4b, W_I32_LE_S = 0x4c, W_I32_LE_U = 0x4d, W_I32_GE_S = 0x4e, W_I32_GE_U = 0x4f,
	W_I64_EQZ = 0x50, W_I64_EQ = 0x51, W_I64_NE = 0x52, W_I64_LT_S = 0x53, W_I64_GT_S = 0x55, W_I64_LE_S = 0x57, W_I64_GE_S = 0x59,
	W_F32_EQ = 0x5b, W_F32_NE = 0x5c, W_F32_LT = 0x5d, W_F32_GT = 0x5e, W_F32_LE = 0x5f, W_F32_GE = 0x60,
	W_F64_EQ = 0x61, W_F64_NE = 0x62, W_F64_LT = 0x63, W_F64_GT = 0x64, W_F64_LE = 0x65, W_F64_GE = 0x66,
	W_I32_CLZ = 0x67, W_I32_ADD = 0x6a, W_I32_SUB = 0x6b, W_I32_MUL = 0x6c, W_I32_DIV_S = 0x6d, W_I32_REM_S = 0x6f,
	W_I32_AND = 0x71, W_I32_OR = 0x72, W_I32_XOR = 0x73, W_I32_SHL = 0x74, W_I32_SHR_S = 0x75, W_I32_SHR_U = 0x76,
	W_I64_CLZ = 0x79, W_I64_ADD = 0x7c, W_I64_SUB = 0x7d, W_I64_MUL = 0x7e, W_I64_DIV_U = 0x80, W_I64_REM_U = 0x82,
	W_I64_AND = 0x83, W_I64_OR = 0x84, W_I64_SHL = 0x86, W_I64_SHR_U = 0x88,
	W_F32_ABS = 0x8b, W_F32_NEG = 0x8c, W_F32_CEIL = 0x8d, W_F32_FLOOR = 0x8e, W_F32_TRUNC = 0x8f, W_F32_NEAREST = 0x90,
	W_F32_SQRT = 0x91, W_F32_ADD = 0x92, W_F32_SUB = 0x93, W_F32_MUL = 0x94, W_F32_DIV = 0x95,
	W_F64_ABS = 0x99, W_F64_NEG = 0x9a, W_F64_CEIL = 0x9b, W_F64_FLOOR = 0x9c, W_F64_TRUNC = 0x9d, W_F64_NEAREST = 0x9e,
	W_F64_SQRT = 0x9f, W_F64_ADD = 0xa0, W_F64_SUB = 0xa1, W_F64_MUL = 0xa2, W_F64_DIV = 0xa3,
	W_I32_WRAP_I64 = 0xa7, W_I64_EXTEND_I32_S = 0xac, W_I64_EXTEND_I32_U = 0xad,
	W_F32_CONVERT_I32_S = 0xb2, W_F32_CONVERT_I64_S = 0xb4, W_F32_DEMOTE_F64 = 0xb6,
	W_F64_CONVERT_I32_S = 0xb7, W_F64_CONVERT_I32_U = 0xb8, W_F64_CONVERT_I64_S = 0xb9, W_F64_PROMOTE_F32 = 0xbb,
	W_I32_REINTERPRET_F32 = 0xbc, W_I64_REINTERPRET_F64 = 0xbd, W_F32_REINTERPRET_I32 = 0xbe, W_F64_REINTERPRET_I64 = 0xbf,
	W_I64_TRUNC_F64_S = 0xb0, W_I32_EXTEND16_S = 0xc1
};

/* block types */
#define WB_VOID		0x40
#define WB_I32		0x7f
#define WB_I64		0x7e
#define WB_F32		0x7d
#define WB_F64		0x7c
/*}}}*/
/*{{{  locals of a function*/
/*
 *	parameters: the scheduler, the workspace pointer, the label to enter at
 *	and the depth of calls, as in OCCAM_CODE of occam_wasm.h
 */
#define L_SCHED		0
#define L_W		1
#define L_LAB		2
#define L_DEPTH		3
/* every function */
#define L_R0		4	/* the integer stack: three locals */
#define L_S4		7	/* its fourth entry (OCC_STACK4_KEEP) */
#define L_PC		8	/* number of the place that a jump into a loop is going to, 0 otherwise */
#define L_T0		9	/* temporaries of an instruction */
#define L_T1		10
#define L_T2		11
#define L_E1		12	/* what an error report says about its place */
#define L_E2		13
#define L_DISP		14	/* disposition that a call gave */
#define L_X0		15	/* 64-bit temporaries */
#define L_X1		16
#define LOCALS_BASE	"iiiiiiiiiiIII"
/* functions with floating-point instructions */
#define L_FT0		17	/* types of FA, FB, FC */
#define L_FPRM		20	/* rounding mode */
#define L_FPST		21	/* status */
#define L_FI0		22	/* FA, FB, FC as 64 bits */
#define L_FS0		25	/* FA, FB, FC where they are known to be REAL32 */
#define L_FTS0		28	/* three temporaries */
#define L_FD0		31	/* FA, FB, FC where they are known to be REAL64 */
#define L_FTD0		34	/* three temporaries */
#define LOCALS_FP	"iiiiiIIIffffffFFFFFF"

/* error kinds: those of occam_wasm_ops.h */
#define OE_OVERFLOW	1
#define OE_DIVZERO	2
#define OE_RANGE	3
#define OE_FLOAT	4
#define OE_SETERR	5

/* offsets in ccsp_occam_regs (ccsp_wasm.h) and occ_rt_state (occam_wasm_rt.c); the latter checks both */
#define REGS_TICK	0
#define REGS_CCALLS	4
#define REGS_KOUT	8
#define REGS_FRES	20
#define REGS_FPTAG	32
#define REGS_FPRES	40
#define STATE_A		0
#define STATE_FAT	12
#define STATE_FPRM	24
#define STATE_FPST	28
#define STATE_FA	32

/* floating point: entry types, rounding modes and status bits of occam_wasm_ops.h */
#define OFP_NONE	0
#define OFP_SN		1
#define OFP_DB		2
#define OFP_I64		3
#define OFP_RN		0
#define OFP_RP		1
#define OFP_RM		2
#define OFP_RZ		3
#define OFP_INVALID	0x01
#define OFP_DIVZERO	0x04
#define OFP_OVERFLOW	0x08
#define OFP_UNDERFLOW	0x10
/*}}}*/
/*{{{  private types*/
/* a place in a function that control can be sent to: a label, or the continuation after a call */
typedef struct TAG_wplace {
	int boundary;		/* it is before item `boundary' of the function */
	int depth;		/* depth of the integer stack there */
	int fwd;		/* something jumps forwards to it: a block ends here */
	int did;		/* its number for L_PC (from 1), 0 if nothing jumps to it into a loop */
	int region;		/* the loop it is directly in (0: none) */
	int loop;		/* the loop that starts here, -1 if none */
	int blk;		/* its block, while that is open */
	int post;		/* words that Wptr moves by once control is here (the frame of a blocking call) */
} wplace;

/* a loop of a function; region 0 is the whole function */
typedef struct TAG_wregion {
	int start, end;		/* its items: start <= item < end */
	int parent;
	int head;		/* the place at its start */
	int dispatch;		/* something jumps into it */
	int ctl;		/* the loop, while it is open */
} wregion;

/* how a jump is made */
#define GK_FWD		0	/* leave the block that ends at the target */
#define GK_LOOP		1	/* back to the start of a loop that the jump is in */
#define GK_DISPATCH	2	/* into a loop */

typedef struct TAG_wrtfunc {
	const char *name;
	int sym;
} wrtfunc;
/*}}}*/
/*{{{  private data*/
/* symbols of the object file */
static int *osym_func;			/* by function */
static int *osym_ext;			/* by external, -1 until used */
static int *osym_kcall;			/* by kernel call, -1 until used */
static int osym_labels, osym_data, osym_proctab, osym_filetab, osym_strings;
static int osym_regs, osym_state, osym_start;
static wrtfunc *ort_funcs;
static int ort_nfuncs, ort_maxfuncs;
static int otype_code;			/* the type of occam code: OCCAM_CODE */

/* the function being written */
static int *o_seq;			/* its items */
static int o_nseq;
static int *o_itemseq;			/* where an item is in o_seq */
static wplace *o_places;
static int o_nplaces;
static int *o_bplace;			/* the place at a boundary, -1 if none */
static int *o_kplace;			/* the place after an item that is a label of ours, -1 if none */
static wregion *o_regions;
static int o_nregions;
static int *o_bloop;			/* the loop that starts at a boundary, 0 if none */
static int *o_itemreg;			/* the innermost loop an item is in */
static int *o_canonb;			/* the first item at or after a boundary that is more than a directive */
static int o_ndids;
static int o_top;			/* which of the three locals is Areg */
static int o_dead;			/* control cannot reach what is written next */
static int o_usesfp;
static int o_errblk[6];			/* the blocks that the error reports follow, by kind */
static int o_errused[6];		/* whether anything raises an error of the kind */
static int *o_ctl;			/* depth at which each block or loop was opened */
static int o_nctl, o_maxctl;
static int o_cdepth;
static int *o_labplace;			/* the place of a label (by label), -1 if none in this function */
static int *o_strings;			/* offset of the name of a PROC for DTRACE (by item) */
/*}}}*/

/*{{{  writing instructions*/
static void w_op (int op)
{
	wo_op (op);
	return;
}

static void w_const (int v)
{
	wo_op (W_I32_CONST);
	wo_s (v);
	return;
}

static void w_const64 (long long v)
{
	wo_op (W_I64_CONST);
	wo_s64 (v);
	return;
}

static void w_get (int local)
{
	wo_op (W_LOCAL_GET);
	wo_u (local);
	return;
}

static void w_set (int local)
{
	wo_op (W_LOCAL_SET);
	wo_u (local);
	return;
}

static void w_tee (int local)
{
	wo_op (W_LOCAL_TEE);
	wo_u (local);
	return;
}

/* a load or store: `align' is log2 of the alignment that the address is expected to have */
static void w_mem (int op, int align, int offset)
{
	wo_op (op);
	wo_u (align);
	wo_u ((unsigned int)offset);
	return;
}

static void w_call (int sym)
{
	wo_op (W_CALL);
	wo_reloc (WO_R_FUNCTION_INDEX_LEB, sym, 0);
	return;
}

/* the address of a data symbol, plus a number */
static void w_addr (int sym, int addend)
{
	wo_op (W_I32_CONST);
	wo_reloc (WO_R_MEMORY_ADDR_SLEB, sym, addend);
	return;
}

/* a pointer to a function */
static void w_funcptr (int sym)
{
	wo_op (W_I32_CONST);
	wo_reloc (WO_R_TABLE_INDEX_SLEB, sym, 0);
	return;
}

/* the code address that is descriptor `desc' (OCCAM_LA) */
static void w_la (int desc)
{
	w_addr (osym_labels, desc * 8);
	return;
}

/* the address of byte `off' of the module's data (OCCAM_DA) */
static void w_da (int off)
{
	w_addr (osym_data, off);
	return;
}

/* K_DISP (Wptr, OCCAM_LA (desc)) */
static void w_kdisp (int desc)
{
	w_la (desc);
	w_op (W_I64_EXTEND_I32_U);
	w_const64 (32);
	w_op (W_I64_SHL);
	w_get (L_W);
	w_op (W_I64_EXTEND_I32_U);
	w_op (W_I64_OR);
	return;
}
/*}}}*/
/*{{{  blocks, loops and branches*/
/*
 *	opens a block (W_BLOCK), loop or if; returns what to name it by in a branch
 */
static int c_open (int op, int type)
{
	if (o_nctl == o_maxctl) {
		int newmax = o_maxctl ? (o_maxctl * 2) : 256;

		o_ctl = (int *)srealloc (o_ctl, o_maxctl * sizeof (int), newmax * sizeof (int));
		o_maxctl = newmax;
	}
	wo_op (op);
	wo_op (type);
	o_ctl[o_nctl] = o_cdepth++;
	return o_nctl++;
}

static void c_else (void)
{
	wo_op (W_ELSE);
	return;
}

static void c_close (void)
{
	wo_op (W_END);
	o_cdepth--;
	return;
}

static int c_label (int ctl)
{
	return (o_cdepth - 1) - o_ctl[ctl];
}

static void c_br (int ctl)
{
	wo_op (W_BR);
	wo_u (c_label (ctl));
	return;
}

static void c_br_if (int ctl)
{
	wo_op (W_BR_IF);
	wo_u (c_label (ctl));
	return;
}
/*}}}*/
/*{{{  symbols*/
/*
 *	the symbol of a function of the run-time system, declared when it is first used
 */
static int rt_func (const char *name, const char *params, const char *results)
{
	int i;

	for (i = 0; i < ort_nfuncs; i++) {
		if (!strcmp (ort_funcs[i].name, name)) {
			return ort_funcs[i].sym;
		}
	}
	if (ort_nfuncs == ort_maxfuncs) {
		int newmax = ort_maxfuncs ? (ort_maxfuncs * 2) : 32;

		ort_funcs = (wrtfunc *)srealloc (ort_funcs, ort_maxfuncs * sizeof (wrtfunc), newmax * sizeof (wrtfunc));
		ort_maxfuncs = newmax;
	}
	ort_funcs[ort_nfuncs].name = string_dup ((char *)name);
	ort_funcs[ort_nfuncs].sym = wo_func_undefined (name, wo_type (params, results));
	return ort_funcs[ort_nfuncs++].sym;
}

/* the type of a kernel call with `n' inputs: they come first, then scheduler, workspace pointer and return address */
static const char *kcall_params (int n)
{
	static const char *params = "iiiiiiii";

	return params + (5 - n);
}

/* a kernel call by its name without "kernel_" */
static int kernel_func (const char *entrypoint, int inputs)
{
	char buf[128];

	sprintf (buf, "kernel_%.100s", entrypoint);
	return rt_func (buf, kcall_params (inputs), "I");
}

static int kcall_sym (int call)
{
	if (osym_kcall[call] < 0) {
		kif_entrytype *entry = kif_entry (call);

		osym_kcall[call] = kernel_func (entry->entrypoint, (call == K_UNSUPPORTED) ? 0 : entry->input);
	}
	return osym_kcall[call];
}

static int ext_sym (int ext)
{
	wext *x = &(exts[ext]);

	if (osym_ext[ext] < 0) {
		const char *name = x->lname ? x->lname : x->cname;

		int i;

		/* two names of the compiler can be one name for the linker, which is then one symbol */
		for (i = 0; i < nexts; i++) {
			if ((osym_ext[i] >= 0) && ((exts[i].kind == WX_DYNREC) == (x->kind == WX_DYNREC)) &&
					!strcmp (exts[i].lname ? exts[i].lname : exts[i].cname, name)) {
				osym_ext[ext] = osym_ext[i];
				return osym_ext[ext];
			}
		}
		switch (x->kind) {
		case WX_OCCAM:
			osym_ext[ext] = rt_func (name, "iiii", "I");
			break;
		case WX_DYNREC:
			osym_ext[ext] = wo_data_undefined (name);
			break;
		default:
			osym_ext[ext] = rt_func (name, "i", "");
			break;
		}
	}
	return osym_ext[ext];
}

static int regs_sym (void)
{
	if (osym_regs < 0) {
		osym_regs = wo_data_undefined ("ccsp_occam_regs");
	}
	return osym_regs;
}

static int state_sym (void)
{
	if (osym_state < 0) {
		osym_state = wo_data_undefined ("occ_rt_state");
	}
	return osym_state;
}
/*}}}*/
/*{{{  the integer stack*/
#define o_A()		(L_R0 + o_top)
#define o_B()		(L_R0 + ((o_top + 1) % 3))
#define o_C()		(L_R0 + ((o_top + 2) % 3))

/* the value that the instructions just written left becomes the new Areg */
static void o_push (void)
{
	o_top = (o_top + 2) % 3;
	w_set (o_A ());
	return;
}

static void o_pop (void)
{
	o_top = (o_top + 1) % 3;
	return;
}

static void o_pops (int n)
{
	while (n-- > 0) {
		o_pop ();
	}
	return;
}

/* the local that is Areg where the stack has `depth' entries and control comes from more than one side */
static int canon_top (int depth)
{
	return (3 - (depth % 3)) % 3;
}

/*
 *	writes the moves that put the top `depth' entries of the stack where code
 *	at a place of that depth expects them, and takes that assignment
 */
static void o_canon (int depth)
{
	int want = canon_top (depth);
	int n = (depth > 3) ? 3 : depth;
	int i;

	if (o_top == want) {
		return;
	}
	for (i = 0; i < n; i++) {
		w_get (L_R0 + ((o_top + i) % 3));
	}
	for (i = n - 1; i >= 0; i--) {
		w_set (L_R0 + ((want + i) % 3));
	}
	o_top = want;
	return;
}
/*}}}*/
/*{{{  workspace*/
/* Wptr[n] */
static void o_ws_load (int n)
{
	w_get (L_W);
	if (n >= 0) {
		w_mem (W_I32_LOAD, 2, n * 4);
	} else {
		w_const (n * 4);
		w_op (W_I32_ADD);
		w_mem (W_I32_LOAD, 2, 0);
	}
	return;
}

/* Wptr[n] = the value that is written between the two halves */
static void o_ws_store_addr (int n)
{
	w_get (L_W);
	if (n < 0) {
		w_const (n * 4);
		w_op (W_I32_ADD);
	}
	return;
}

static void o_ws_store (int n)
{
	w_mem (W_I32_STORE, 2, (n >= 0) ? (n * 4) : 0);
	return;
}

/* the word at a register plus n words: the address of an access through a pointer need not be aligned */
static void o_ptr_load (int reg, int n)
{
	w_get (reg);
	if (n >= 0) {
		w_mem (W_I32_LOAD, 0, n * 4);
	} else {
		w_const (n * 4);
		w_op (W_I32_ADD);
		w_mem (W_I32_LOAD, 0, 0);
	}
	return;
}
/*}}}*/
/*{{{  errors*/
/*
 *	what an error report of `kind' says about the place it comes from (OCCAM_E,
 *	OCCAM_EINFO2 and the OCCAM_ERROR_... of occam_wasm.h); returns 0 if reports
 *	of that kind say nothing
 */
static int einfo (witem *it, int kind, int wrapped, int ecode, unsigned int *info1, unsigned int *info2)
{
	int line = -1, file = -1, proc = -1, op = 0;

	switch (kind) {
	case OE_OVERFLOW:
	case OE_DIVZERO:
		if (!(options.debug_options & DEBUG_OVERFLOW)) {
			return 0;
		}
		break;
	case OE_RANGE:
	case OE_SETERR:
		if (!(options.debug_options & DEBUG_RANGESTOP)) {
			return 0;
		}
		break;
	default:
		if (!(options.debug_options & DEBUG_FLOAT)) {
			return 0;
		}
		break;
	}
	if (wrapped && (kind == OE_FLOAT)) {
		line = it->fline;
		file = it->ffile;
		proc = it->fproc;
	} else if (wrapped) {
		line = it->line;
		file = it->file;
		proc = it->proc;
		op = ecode;
	}
	*info2 = (((unsigned int)file & 0xffff) << 16) + ((unsigned int)proc & 0xffff);
	switch (kind) {
	case OE_OVERFLOW:
		*info1 = (((unsigned int)op & 0xff) << 24) + ((unsigned int)line & 0xffff);
		break;
	case OE_RANGE:
		*info1 = (((unsigned int)op & 0xff) << 24) + (0xffU << 16) + ((unsigned int)line & 0xffff);
		break;
	case OE_SETERR:
		*info1 = (0xfb00U << 16) + ((unsigned int)line & 0xffff);
		break;
	default:
		*info1 = (unsigned int)line & 0xffff;
		break;
	}
	return 1;
}

/*
 *	raises an error of `kind' if the value that the instructions just written
 *	left is not zero (OCC_ERROR)
 */
static void o_error_if (witem *it, int kind, int wrapped, int ecode)
{
	unsigned int info1, info2;

	o_errused[kind] = 1;
	if (einfo (it, kind, wrapped, ecode, &info1, &info2)) {
		c_open (W_IF, WB_VOID);
		w_const ((int)info1);
		w_set (L_E1);
		w_const ((int)info2);
		w_set (L_E2);
		c_br (o_errblk[kind]);
		c_close ();
	} else {
		c_br_if (o_errblk[kind]);
	}
	return;
}

/* raises an error of `kind' */
static void o_error (witem *it, int kind, int wrapped, int ecode)
{
	unsigned int info1, info2;

	o_errused[kind] = 1;
	if (einfo (it, kind, wrapped, ecode, &info1, &info2)) {
		w_const ((int)info1);
		w_set (L_E1);
		w_const ((int)info2);
		w_set (L_E2);
	}
	c_br (o_errblk[kind]);
	return;
}

/* whether an instruction of the tables is one whose errors say where they are */
static int pass_wrapped (wpass *p)
{
	return (((p->flags & WP_OVERFLOW) && (options.debug_options & DEBUG_OVERFLOW)) ||
			((p->flags & WP_RANGE) && (options.debug_options & DEBUG_RANGESTOP)));
}

/* OCCAM_BADENTRY */
static void o_badentry (void)
{
	w_get (L_SCHED);
	w_get (L_W);
	w_const (0);
	w_call (kernel_func ("Y_BNSeterr", 0));
	w_op (W_RETURN);
	return;
}

/*
 *	writes what reports an error of `kind': the code that the blocks of
 *	o_errblk[] end at
 */
static void o_error_handler (int kind)
{
	int debug;
	const char *name;

	switch (kind) {
	case OE_OVERFLOW:
		debug = (options.debug_options & DEBUG_OVERFLOW);
		name = debug ? "Y_overflow" : "Y_BNSeterr";
		break;
	case OE_DIVZERO:
		debug = (options.debug_options & DEBUG_OVERFLOW);
		name = debug ? "Y_zero_div" : "Y_BNSeterr";
		break;
	case OE_RANGE:
		debug = (options.debug_options & DEBUG_RANGESTOP);
		name = debug ? "Y_RangeCheckError" : "Y_BasicRangeError";
		break;
	case OE_FLOAT:
		debug = (options.debug_options & DEBUG_FLOAT);
		name = debug ? "Y_floaterr" : "Y_BSeterr";
		break;
	default:
		debug = (options.debug_options & DEBUG_RANGESTOP);
		name = debug ? "Y_Seterr" : "Y_BNSeterr";
		break;
	}
	if (debug) {
		w_get (L_E2);
		w_get (L_E1);
		if (osym_proctab >= 0) {
			w_addr (osym_proctab, 0);
			w_addr (osym_filetab, 0);
		} else {
			w_const (0);
			w_const (0);
		}
		if (kind == OE_FLOAT) {
			if (o_usesfp) {
				w_get (L_FPST);
			} else {
				w_const (0);
			}
		}
	}
	w_get (L_SCHED);
	w_get (L_W);
	w_const (0);
	w_call (kernel_func (name, debug ? ((kind == OE_FLOAT) ? 5 : 4) : 0));
	w_op (W_RETURN);
	return;
}
/*}}}*/
/*{{{  the places of a function and its loops*/
/*
 *	whether an item is more than a directive: the kinds that emit_item() has a case for
 */
static int item_emits (witem *it)
{
	switch (it->kind) {
	case WI_PRIM:
	case WI_XSTL:
	case WI_SEC:
	case WI_SPECIAL:
	case WI_FUNCRESULTS:
	case WI_FUNCRETURN:
	case WI_REALRESULT:
	case WI_SLLIMM:
	case WI_SRLIMM:
	case WI_PROCENTRY:
	case WI_J:
	case WI_CJ:
	case WI_CALL:
	case WI_LOADLABADDR:
	case WI_LOADLABDIFF:
	case WI_LOADLABELNAME:
	case WI_LOADCODEMAPNAME:
	case WI_LEND:
	case WI_LEND3:
	case WI_LENDB:
	case WI_MOBILEINIT:
	case WI_LOADWSMAP:
	case WI_UNLOADWSMAP:
		return 1;
	default:
		return 0;
	}
}

/* whether the label that an instruction continues at is one of ours, set after it (emit_cont_label) */
static int item_has_contlabel (witem *it)
{
	return ((it->cont >= 0) && (descs[it->cont].kind == WD_INTERNAL));
}

/* whether an item is the call of a blocking external (B. or BX.), which the kernel runs */
static int item_is_blocking_call (witem *it)
{
	if (((it->kind == WI_CALL) || ((it->kind == WI_SEC) && (it->a == I_GCALL))) && (it->aux2 >= 0)) {
		return ((exts[it->aux2].kind == WX_B) || (exts[it->aux2].kind == WX_BX));
	}
	return 0;
}

/*
 *	the place at a boundary, made if there is none yet.  Places with nothing
 *	but directives between them are one place, unless `exact'.
 */
static int place_at (int boundary, int exact)
{
	int b = exact ? boundary : o_canonb[boundary];
	wplace *p;

	if (o_bplace[b] >= 0) {
		if (exact || o_places[o_bplace[b]].post) {
			/* the label of a blocking call has an instruction after it that no other label may share */
			wasm_error ("internal error: two labels where there can be one");
		}
		return o_bplace[b];
	}
	p = &(o_places[o_nplaces]);
	memset (p, 0, sizeof (wplace));
	p->boundary = b;
	p->depth = (b < o_nseq) ? items[o_seq[b]].depth : 0;
	p->loop = -1;
	p->blk = -1;
	o_bplace[b] = o_nplaces;
	return o_nplaces++;
}

/* the place that a label of this function is */
static int label_place (int lab)
{
	return o_labplace[lab];
}

/* the place that a descriptor of this function is the address of */
static int desc_place (int d)
{
	if (descs[d].kind == WD_LABEL) {
		return label_place (descs[d].ref);
	}
	/* a label of ours: after the item it was made for */
	return o_kplace[o_itemseq[descs[d].comp]];
}

static int region_has_item (int r, int k)
{
	return (!r || ((k >= o_regions[r].start) && (k < o_regions[r].end)));
}

/*
 *	how a jump from item `k' of the function (-1: from its start) gets to a
 *	place: the kind of jump, and in `q' the loop to go back to the start of
 *	(GK_LOOP) or the place whose block to leave (the others)
 */
static int plan_jump (int k, int place, int *q)
{
	wplace *p = &(o_places[place]);
	int h;

	if ((p->loop >= 0) && (k >= 0) && region_has_item (p->loop, k)) {
		*q = p->loop;
		return GK_LOOP;
	}
	if (region_has_item (p->region, k)) {
		if (p->boundary <= k) {
			wasm_error ("internal error: a jump back to a place that no loop starts at");
		}
		*q = place;
		return GK_FWD;
	}
	/* into a loop: the outermost one that the jump is not in */
	for (h = p->region; !region_has_item (o_regions[h].parent, k); h = o_regions[h].parent);
	if (o_regions[h].start <= k) {
		wasm_error ("internal error: a jump back into a loop that it is not in");
	}
	*q = o_regions[h].head;
	return GK_DISPATCH;
}

/* notes what a jump needs to be there when it is written */
static void mark_jump (int k, int place)
{
	int q, h;

	switch (plan_jump (k, place, &q)) {
	case GK_FWD:
		o_places[place].fwd = 1;
		break;
	case GK_DISPATCH:
		o_places[q].fwd = 1;
		o_places[place].fwd = 1;
		if (!o_places[place].did) {
			o_places[place].did = -1;
		}
		for (h = o_places[place].region; h && !region_has_item (h, k); h = o_regions[h].parent) {
			o_regions[h].dispatch = 1;
			o_places[o_regions[h].head].fwd = 1;
		}
		break;
	default:
		break;
	}
	return;
}

/* the targets of the jump table that starts at item `idx': calls `fcn' for each, in order */
static void table_targets (int idx, void (*fcn)(int, int, int), int arg)
{
	int j;

	for (j = idx + 1; j < nitems; j++) {
		witem *it = &(items[j]);

		if ((it->kind == WI_J) && (it->flags & WF_TABLEJUMP)) {
			fcn (arg, it->aux, label_place (it->a));
		} else if ((it->kind == WI_SETLAB) || is_code_item (it)) {
			break;
		}
	}
	return;
}

static void mark_table_target (int k, int n, int place)
{
	mark_jump (k, place);
	return;
}

/* the place that item `k' of the function jumps to, -1 if it does not jump (a table: see table_targets) */
static int jump_target (int k)
{
	witem *it = &(items[o_seq[k]]);

	switch (it->kind) {
	case WI_J:
		if (!(it->flags & WF_TABLEJUMP) && (it->aux2 < 0)) {
			return label_place (it->a);
		}
		return -1;
	case WI_CJ:
		return label_place (it->a);
	case WI_LEND:
	case WI_LEND3:
	case WI_LENDB:
		return label_place (it->c);
	case WI_SEC:
		if ((it->flags & WF_PREENABLE) && (it->aux >= 0) && find_kcall (kcall_secondary, it->a) && !(it->flags & WF_NOCODE)) {
			return label_place (it->aux);
		}
		return -1;
	default:
		return -1;
	}
}

static int *loop_ends;		/* for note_loop_table */

static void note_loop (int k, int place)
{
	int b = o_places[place].boundary;

	if ((b <= k) && (loop_ends[b] < (k + 1))) {
		loop_ends[b] = k + 1;
	}
	return;
}

static void note_loop_table (int k, int n, int place)
{
	note_loop (k, place);
	return;
}

/*
 *	works out the places and the loops of function `f'
 */
static void plan_function (int f)
{
	wfunc *fn = &(funcs[f]);
	int *stack;
	int i, k, b, e, sp;

	/*{{{  the items, in order*/
	o_nseq = 0;
	for (i = fn->first; i >= 0; i = item_next[i]) {
		o_itemseq[i] = o_nseq;
		o_seq[o_nseq++] = i;
	}
	o_canonb[o_nseq] = o_nseq;
	for (k = o_nseq - 1; k >= 0; k--) {
		o_canonb[k] = item_emits (&(items[o_seq[k]])) ? k : o_canonb[k + 1];
	}
	for (b = 0; b <= o_nseq; b++) {
		o_bplace[b] = -1;
		o_bloop[b] = 0;
		o_itemreg[b] = 0;
		loop_ends[b] = 0;
	}
	/*}}}*/
	/*{{{  places: the labels that are used, and the continuations that are labels of ours*/
	o_nplaces = 0;
	for (k = 0; k < o_nseq; k++) {
		witem *it = &(items[o_seq[k]]);

		o_kplace[k] = -1;
		if ((it->kind == WI_SETLAB) && (labels[it->a].kind == WL_CODE)) {
			o_labplace[it->a] = (labels[it->a].used || (labels[it->a].desc >= 0)) ? place_at (k, 0) : -1;
		} else if (item_has_contlabel (it)) {
			if (item_is_blocking_call (it)) {
				/* the label is before the instruction that drops the frame: a place that nothing else is */
				o_kplace[k] = place_at (k + 1, 1);
				o_places[o_kplace[k]].post = 4;
			} else {
				o_kplace[k] = place_at (k + 1, 0);
			}
		}
	}
	/*}}}*/
	/*{{{  loops: from the target of each jump back to the jump*/
	for (k = 0; k < o_nseq; k++) {
		witem *it = &(items[o_seq[k]]);
		int target = jump_target (k);

		if (target >= 0) {
			note_loop (k, target);
		} else if ((it->kind == WI_SPECIAL) && (it->a == STARTTABLE) && !(it->flags & WF_NOCODE)) {
			table_targets (o_seq[k], note_loop_table, k);
		}
	}
	o_nregions = 1;
	memset (&(o_regions[0]), 0, sizeof (wregion));
	o_regions[0].start = 0;
	o_regions[0].end = o_nseq + 1;
	o_regions[0].parent = -1;
	o_regions[0].head = -1;
	stack = (int *)smalloc ((o_nseq + 2) * sizeof (int));
	sp = 0;
	stack[sp++] = 0;
	for (b = 0; b < o_nseq; b++) {
		while ((sp > 1) && (o_regions[stack[sp - 1]].end <= b)) {
			sp--;
		}
		e = loop_ends[b];
		if (e) {
			wregion *r = &(o_regions[o_nregions]);

			/* loops nest: one that would end inside this one ends where this one does */
			for (i = 1; i < sp; i++) {
				if (o_regions[stack[i]].end < e) {
					o_regions[stack[i]].end = e;
				}
			}
			memset (r, 0, sizeof (wregion));
			r->start = b;
			r->end = e;
			r->parent = stack[sp - 1];
			r->head = o_bplace[b];
			o_places[r->head].loop = o_nregions;
			o_bloop[b] = o_nregions;
			stack[sp++] = o_nregions++;
		}
		o_itemreg[b] = stack[sp - 1];
	}
	sfree (stack);
	/*}}}*/
	/*{{{  the loop that each place is directly in*/
	for (i = 0; i < o_nplaces; i++) {
		wplace *p = &(o_places[i]);
		int r = (p->boundary < o_nseq) ? o_itemreg[p->boundary] : 0;

		/* the place at the start of a loop is outside it */
		while (r && (o_regions[r].start == p->boundary)) {
			r = o_regions[r].parent;
		}
		p->region = r;
	}
	/*}}}*/
	/*{{{  what the jumps need*/
	for (e = 0; e < fn->nentries; e++) {
		mark_jump (-1, desc_place (fn->entries[e]));
	}
	for (k = 0; k < o_nseq; k++) {
		witem *it = &(items[o_seq[k]]);
		int target = jump_target (k);

		if (target >= 0) {
			mark_jump (k, target);
		} else if ((it->kind == WI_SPECIAL) && (it->a == STARTTABLE) && !(it->flags & WF_NOCODE)) {
			table_targets (o_seq[k], mark_table_target, k);
		}
	}
	/* the places that are jumped to into a loop are numbered in their order, so that those of a loop are a range */
	o_ndids = 0;
	for (b = 0; b <= o_nseq; b++) {
		if ((o_bplace[b] >= 0) && o_places[o_bplace[b]].did) {
			o_places[o_bplace[b]].did = ++o_ndids;
		}
	}
	/*}}}*/
	return;
}
/*}}}*/
/*{{{  the floating-point stack*/
/*
 *	An entry of the floating-point stack is a type and 64 bits (occ_fpval_t
 *	of occam_wasm_ops.h), and each of the three registers has an i32 and an
 *	i64 local for those.  Between two places that control can come to, the
 *	translator usually knows the type of an entry, because the instruction
 *	that made it says so; then the entry is held in a local of that type
 *	instead (f32 for a REAL32, f64 for a REAL64), and its instructions are
 *	arithmetic on that local.
 *
 *	As with the integer stack, which local is FA changes with pushes and
 *	pops.  At a place that control can come to from more than one side all
 *	of that is undone: FA is the first register, and every entry that may be
 *	in use is in its i32 and i64 locals.  Usually that costs nothing: an
 *	entry that was pushed since the last such place and popped again is not
 *	in use, and neither is anything deeper than the stack can be.
 *
 *	The rounding mode is known here too, since an instruction that sets it
 *	does so for the next instruction only; the local for it is only kept
 *	up to date in a function where a mode can last to the end of a block.
 */
#define FK_DYN		0	/* type in its i32 local, bits in its i64 local */
#define FK_SN		1	/* a REAL32, in its f32 local */
#define FK_DB		2	/* a REAL64, in its f64 local */
#define FK_I64		3	/* an INT64 not yet rounded, in its i64 local */

typedef struct TAG_wfpstate {
	int top;		/* which register is FA */
	int kind[3];		/* by register */
	int live;		/* the stack is no deeper than this */
	int mode;		/* rounding mode, -1 if only the local knows */
} wfpstate;

static wfpstate fp;
static int o_dynmode;		/* a rounding mode can last to the end of a block of this function */
static int o_fpcalls;		/* every floating-point instruction is written as a call (--wasm-fp-calls) */

#define f_reg(i)	((fp.top + (i)) % 3)

static void w_f32 (unsigned int bits)
{
	unsigned char b[4];
	int i;

	for (i = 0; i < 4; i++) {
		b[i] = (unsigned char)((bits >> (8 * i)) & 0xff);
	}
	wo_op (W_F32_CONST);
	wo_bytes (b, 4);
	return;
}

static void w_f64 (unsigned long long bits)
{
	unsigned char b[8];
	int i;

	for (i = 0; i < 8; i++) {
		b[i] = (unsigned char)((bits >> (8 * i)) & 0xff);
	}
	wo_op (W_F64_CONST);
	wo_bytes (b, 8);
	return;
}

/* what is known where control can come from more than one side */
static void f_block (void)
{
	fp.top = 0;
	fp.kind[0] = fp.kind[1] = fp.kind[2] = FK_DYN;
	fp.live = 3;
	fp.mode = o_dynmode ? -1 : OFP_RN;
	return;
}

/* the entry `i' places down the stack goes to its i32 and i64 locals */
static void f_dyn (int i)
{
	int r = f_reg (i);

	switch (fp.kind[r]) {
	case FK_SN:
		w_get (L_FS0 + r);
		w_op (W_I32_REINTERPRET_F32);
		w_op (W_I64_EXTEND_I32_U);
		w_set (L_FI0 + r);
		w_const (OFP_SN);
		w_set (L_FT0 + r);
		break;
	case FK_DB:
		w_get (L_FD0 + r);
		w_op (W_I64_REINTERPRET_F64);
		w_set (L_FI0 + r);
		w_const (OFP_DB);
		w_set (L_FT0 + r);
		break;
	case FK_I64:
		w_const (OFP_I64);
		w_set (L_FT0 + r);
		break;
	default:
		break;
	}
	fp.kind[r] = FK_DYN;
	return;
}

/* whether f_sync () would write anything */
static int f_needs_sync (void)
{
	int i;

	if (!o_usesfp) {
		return 0;
	}
	for (i = 0; i < fp.live; i++) {
		if (fp.kind[f_reg (i)] != FK_DYN) {
			return 1;
		}
	}
	return (fp.top && fp.live);
}

/* the stack as code at another place expects it */
static void f_sync (void)
{
	int i;

	if (!o_usesfp) {
		return;
	}
	for (i = 0; i < fp.live; i++) {
		f_dyn (i);
	}
	if (fp.top && fp.live) {
		for (i = 0; i < fp.live; i++) {
			w_get (L_FI0 + f_reg (i));
			w_get (L_FT0 + f_reg (i));
		}
		for (i = fp.live - 1; i >= 0; i--) {
			w_set (L_FT0 + i);
			w_set (L_FI0 + i);
		}
	}
	fp.top = 0;
	fp.kind[0] = fp.kind[1] = fp.kind[2] = FK_DYN;
	return;
}
/*}}}*/
/*{{{  jumps*/
static void o_ajw (int n);

/*
 *	writes a jump from item `k' of the function to a place.  The registers
 *	are where the place expects them already (o_canon).
 */
static void o_jump (int k, int place)
{
	int q;

	switch (plan_jump (k, place, &q)) {
	case GK_LOOP:
		c_br (o_regions[q].ctl);
		break;
	case GK_FWD:
		c_br (o_places[q].blk);
		break;
	default:
		w_const (o_places[place].did);
		w_set (L_PC);
		c_br (o_places[q].blk);
		break;
	}
	return;
}

/*
 *	writes a jump to a place that is made if the value which the instructions
 *	just written left is not zero.  The registers are as that code left them:
 *	if they have to be moved for the place, that is done on the way there only.
 */
static void o_jump_if (int k, int place)
{
	wplace *p = &(o_places[place]);
	int q;
	int kind = plan_jump (k, place, &q);
	int moves = (((p->depth > 0) && (o_top != canon_top (p->depth))) || f_needs_sync ());

	if (!moves && (kind == GK_LOOP)) {
		c_br_if (o_regions[q].ctl);
	} else if (!moves && (kind == GK_FWD)) {
		c_br_if (o_places[q].blk);
	} else {
		int top = o_top;
		wfpstate saved = fp;

		c_open (W_IF, WB_VOID);
		o_canon (p->depth);
		f_sync ();
		o_jump (k, place);
		c_close ();
		o_top = top;
		fp = saved;
	}
	return;
}

/*
 *	control is at a place: the block that ends there is closed, and the
 *	registers are where code that jumps to it leaves them
 */
static void o_arrive (int place)
{
	wplace *p = &(o_places[place]);

	if (!o_dead) {
		o_canon (p->depth);
		f_sync ();
	}
	if (p->fwd) {
		c_close ();
		p->blk = -1;
	}
	o_top = canon_top (p->depth);
	f_block ();
	o_dead = 0;
	o_ajw (p->post);
	return;
}

/*
 *	writes the start of the function: the jump to the label it was entered at
 */
static void o_entry_dispatch (int f)
{
	wfunc *fn = &(funcs[f]);
	int *stubs = (int *)smalloc ((fn->nentries + 1) * sizeof (int));
	int bad, e, q;

	bad = c_open (W_BLOCK, WB_VOID);
	for (e = fn->nentries - 1; e >= 0; e--) {
		stubs[e] = (plan_jump (-1, desc_place (fn->entries[e]), &q) == GK_DISPATCH) ? c_open (W_BLOCK, WB_VOID) : -1;
	}
	w_get (L_LAB);
	w_op (W_BR_TABLE);
	wo_u (fn->nentries);
	for (e = 0; e < fn->nentries; e++) {
		wo_u (c_label ((stubs[e] >= 0) ? stubs[e] : o_places[desc_place (fn->entries[e])].blk));
	}
	wo_u (c_label (bad));
	for (e = 0; e < fn->nentries; e++) {
		if (stubs[e] >= 0) {
			c_close ();
			o_jump (-1, desc_place (fn->entries[e]));
		}
	}
	c_close ();
	o_badentry ();
	sfree (stubs);
	o_dead = 1;
	return;
}

/*
 *	writes the start of a loop that is jumped into: if L_PC says so, control
 *	goes on to the place it names, or to the loop inside this one that has it
 */
static void o_loop_dispatch (int r)
{
	wregion *rg = &(o_regions[r]);
	int lo = 0, hi = 0;
	int *stubs;
	int normal, b, d;

	for (b = rg->start + 1; b < rg->end; b++) {
		if ((o_bplace[b] >= 0) && (o_places[o_bplace[b]].did > 0)) {
			if (!lo) {
				lo = o_places[o_bplace[b]].did;
			}
			hi = o_places[o_bplace[b]].did;
		}
	}
	if (!lo) {
		return;
	}
	stubs = (int *)smalloc ((hi - lo + 2) * sizeof (int));
	normal = c_open (W_BLOCK, WB_VOID);
	w_get (L_PC);
	w_op (W_I32_EQZ);
	c_br_if (normal);
	/* the places in this loop itself: control has arrived, and L_PC is cleared */
	for (b = rg->end - 1; b > rg->start; b--) {
		wplace *p = (o_bplace[b] >= 0) ? &(o_places[o_bplace[b]]) : NULL;

		if (p && (p->did > 0) && (p->region == r)) {
			stubs[p->did - lo] = c_open (W_BLOCK, WB_VOID);
		}
	}
	w_get (L_PC);
	if (lo != 0) {
		w_const (lo);
		w_op (W_I32_SUB);
	}
	w_op (W_BR_TABLE);
	wo_u (hi - lo + 1);
	for (d = lo, b = rg->start + 1; b < rg->end; b++) {
		wplace *p = (o_bplace[b] >= 0) ? &(o_places[o_bplace[b]]) : NULL;

		if (p && (p->did > 0)) {
			if (p->region == r) {
				wo_u (c_label (stubs[p->did - lo]));
			} else {
				/* further in: to the start of the loop of this one that it is in */
				int h;

				for (h = p->region; o_regions[h].parent != r; h = o_regions[h].parent);
				wo_u (c_label (o_places[o_regions[h].head].blk));
			}
			d++;
		}
	}
	wo_u (c_label (normal));
	for (b = rg->start + 1; b < rg->end; b++) {
		wplace *p = (o_bplace[b] >= 0) ? &(o_places[o_bplace[b]]) : NULL;

		if (p && (p->did > 0) && (p->region == r)) {
			c_close ();
			w_const (0);
			w_set (L_PC);
			c_br (p->blk);
		}
	}
	c_close ();
	sfree (stubs);
	return;
}
/*}}}*/
/*{{{  scheduling points, kernel calls, calls*/
/*
 *	the value that the call just written gave is the disposition: unless it is
 *	"go on at descriptor `cont'", it is returned (OCCAM_YCHECK)
 */
static void o_ycheck (int cont)
{
	w_tee (L_DISP);
	w_kdisp (cont);
	w_op (W_I64_NE);
	c_open (W_IF, WB_VOID);
	w_get (L_DISP);
	w_op (W_RETURN);
	c_close ();
	return;
}

/* writes the scheduling point of a jump back, loop end or PROC entry (OCCAM_TICK) */
static void o_tick (witem *it)
{
	if (!(it->flags & WF_TICK)) {
		return;
	}
	if (options.pause_at_loopend && (it->kind != WI_PROCENTRY)) {
		w_get (L_SCHED);
		w_get (L_W);
		w_la (it->cont);
		w_call (kcall_sym (K_PAUSE));
		o_ycheck (it->cont);
		return;
	}
	w_addr (regs_sym (), 0);
	w_tee (L_T1);
	w_get (L_T1);
	w_mem (W_I32_LOAD, 2, REGS_TICK);
	w_const (1);
	w_op (W_I32_SUB);
	w_tee (L_T0);
	w_mem (W_I32_STORE, 2, REGS_TICK);
	w_get (L_T0);
	w_const (0);
	w_op (W_I32_LE_S);
	c_open (W_IF, WB_VOID);
	w_get (L_SCHED);
	w_get (L_W);
	w_la (it->cont);
	w_call (rt_func ("ccsp_wasm_tick", "iii", "I"));
	o_ycheck (it->cont);
	c_close ();
	return;
}

/* the inputs of a kernel call, from the registers, then what every kernel call is given */
static void o_kcall_args (int in, int cont)
{
	if (in > 0) {
		w_get (o_A ());
	}
	if (in > 1) {
		w_get (o_B ());
	}
	if (in > 2) {
		w_get (o_C ());
	}
	w_get (L_SCHED);
	w_get (L_W);
	if (cont >= 0) {
		w_la (cont);
	} else {
		w_const (0);
	}
	return;
}

/* the results of the kernel call just made go on the stack (OCCAM_KOUT) */
static void o_kcall_results (int out)
{
	int j;

	for (j = out - 1; j >= 0; j--) {
		w_addr (regs_sym (), 0);
		w_mem (W_I32_LOAD, 2, REGS_KOUT + (j * 4));
		o_push ();
	}
	return;
}

/* writes an instruction that is a kernel call */
static void o_kcall (witem *it, wkcall *k)
{
	int call = it->aux;

	if (call == K_UNSUPPORTED) {
		o_kcall_args (0, -1);
		w_call (kcall_sym (call));
		w_op (W_RETURN);
	} else if (k->flags & WK_NORETURN) {
		o_kcall_args (k->in, -1);
		w_call (kcall_sym (call));
		w_op (W_RETURN);
	} else if (kcall_is_y (call)) {
		o_kcall_args (k->in, it->cont);
		w_call (kcall_sym (call));
		o_ycheck (it->cont);
		o_pops (it->aux2);
		o_kcall_results (k->out);
	} else {
		o_kcall_args (k->in, -1);
		w_call (kcall_sym (call));
		w_op (W_DROP);
		o_pops (it->aux2);
		o_kcall_results (k->out);
	}
	return;
}

/* the first `n' registers go into the frame of what is about to be called (OCCAM_FRAME) */
static void o_frame (int n)
{
	if (n > 0) {
		o_ws_store_addr (-3);
		w_get (o_A ());
		o_ws_store (-3);
	}
	if (n > 1) {
		o_ws_store_addr (-2);
		w_get (o_B ());
		o_ws_store (-2);
	}
	if (n > 2) {
		o_ws_store_addr (-1);
		w_get (o_C ());
		o_ws_store (-1);
	}
	return;
}

/* Wptr moves by `n' words */
static void o_ajw (int n)
{
	if (n) {
		w_get (L_W);
		w_const (n * 4);
		w_op (W_I32_ADD);
		w_set (L_W);
	}
	return;
}

/* writes the call of something that is not occam (emit_extcall) */
static void o_extcall (witem *it, int viacall)
{
	wext *x = &(exts[it->aux2]);
	int n = (it->depth > 3) ? 3 : it->depth;

	if (viacall && (n > 0)) {
		o_frame (n);
	}
	switch (x->kind) {
	case WX_C:
		/* OCCAM_CCALL: the function is given the address of its first parameter */
		w_get (L_W);
		w_const (viacall ? -12 : 4);
		w_op (W_I32_ADD);
		w_call (ext_sym (it->aux2));
		w_addr (regs_sym (), 0);
		w_tee (L_T1);
		w_get (L_T1);
		w_mem (W_I32_LOAD, 2, REGS_CCALLS);
		w_const (1);
		w_op (W_I32_SUB);
		w_tee (L_T0);
		w_mem (W_I32_STORE, 2, REGS_CCALLS);
		w_get (L_T0);
		w_const (0);
		w_op (W_I32_LE_S);
		c_open (W_IF, WB_VOID);
		w_call (rt_func ("ccsp_wasm_ccalls_returned", "", ""));
		c_close ();
		if (it->cont >= 0) {
			/* C.ccsp.suspendproc: the kernel does the suspending, with the frame gone */
			if (!viacall) {
				o_ajw (4);
			}
			w_get (L_W);
			w_const (-12);
			w_op (W_I32_ADD);
			w_get (L_SCHED);
			w_get (L_W);
			w_la (it->cont);
			w_call (kcall_sym (K_DYNPROC_SUSPEND));
			o_ycheck (it->cont);
		} else if (!viacall) {
			o_ajw (4);
		}
		break;
	case WX_B:
	case WX_BX:
		if (viacall) {
			o_ajw (-4);
		}
		w_funcptr (ext_sym (it->aux2));
		w_get (L_W);
		w_const (4);
		w_op (W_I32_ADD);
		w_get (L_SCHED);
		w_get (L_W);
		w_la (it->cont);
		w_call (kcall_sym ((x->kind == WX_B) ? K_B_DISPATCH : K_BX_DISPATCH));
		o_ycheck (it->cont);
		/* the label that the process is resumed at is here, before the frame is dropped */
		break;
	default:
		break;
	}
	return;
}
/*}}}*/
/*{{{  floating point*/
/* the status bits that the instructions just written left are recorded */
static void f_status_or (void)
{
	w_get (L_FPST);
	w_op (W_I32_OR);
	w_set (L_FPST);
	return;
}

static void f_mode_set (int mode)
{
	fp.mode = mode;
	if (o_dynmode) {
		w_const (mode);
		w_set (L_FPRM);
	}
	return;
}

/* what every floating-point instruction but the checks does to the rounding mode */
static void f_mode_reset (void)
{
	if (fp.mode != OFP_RN) {
		f_mode_set (OFP_RN);
	}
	return;
}

static void f_push (void)
{
	fp.top = (fp.top + 2) % 3;
	if (fp.live < 3) {
		fp.live++;
	}
	return;
}

static void f_pop (void)
{
	fp.top = (fp.top + 1) % 3;
	if (fp.live > 0) {
		fp.live--;
	}
	return;
}

/* the value that the instructions just written left is the REAL32 / REAL64 in register `r' */
static void f_set32 (int r)
{
	w_set (L_FS0 + r);
	fp.kind[r] = FK_SN;
	return;
}

static void f_set64 (int r)
{
	w_set (L_FD0 + r);
	fp.kind[r] = FK_DB;
	return;
}

/* the entry `i' places down the stack as a REAL64 (occ_fp_get64) */
static void f_get64 (int i)
{
	int r = f_reg (i);

	switch (fp.kind[r]) {
	case FK_SN:
		w_get (L_FS0 + r);
		w_op (W_F64_PROMOTE_F32);
		break;
	case FK_DB:
		w_get (L_FD0 + r);
		break;
	case FK_I64:
		w_get (L_FI0 + r);
		w_op (W_F64_CONVERT_I64_S);
		break;
	default:
		w_get (L_FI0 + r);
		w_get (L_FT0 + r);
		w_call (rt_func ("occ_rt_get64", "Ii", "F"));
		break;
	}
	return;
}

/* the entry `i' places down the stack, a REAL32 or an INT64 that is to be one, as a REAL32 */
static void f_get32 (int i)
{
	int r = f_reg (i);

	if (fp.kind[r] == FK_SN) {
		w_get (L_FS0 + r);
	} else {
		w_get (L_FI0 + r);
		w_op (W_F32_CONVERT_I64_S);
	}
	return;
}

/* an entry in the local of its type, to and from the operand stack */
static void f_get_typed (int r, int kind)
{
	w_get ((kind == FK_SN) ? (L_FS0 + r) : ((kind == FK_DB) ? (L_FD0 + r) : (L_FI0 + r)));
	return;
}

static void f_set_typed (int r, int kind)
{
	w_set ((kind == FK_SN) ? (L_FS0 + r) : ((kind == FK_DB) ? (L_FD0 + r) : (L_FI0 + r)));
	fp.kind[r] = kind;
	return;
}

/* the status goes to occ_rt_state, where the functions that record exceptions keep it, and comes back */
static void f_status_out (void)
{
	w_addr (state_sym (), 0);
	w_get (L_FPST);
	w_mem (W_I32_STORE, 2, STATE_FPST);
	return;
}

static void f_status_in (void)
{
	w_addr (state_sym (), 0);
	w_mem (W_I32_LOAD, 2, STATE_FPST);
	w_set (L_FPST);
	return;
}

#define FA_ADD		0
#define FA_SUB		1
#define FA_MUL		2
#define FA_DIV		3

/*
 *	The operands are in the first two temporaries of their type.  Writes the
 *	operation and the test for the results that can mean an exception, as
 *	occ_fp_add32 () and the others make it; the function that then works out
 *	which exception is called only then.  The result is left in the third
 *	temporary.
 */
static void f_arith (int is32, int what)
{
	static const int ops32[4] = {W_F32_ADD, W_F32_SUB, W_F32_MUL, W_F32_DIV};
	static const int ops64[4] = {W_F64_ADD, W_F64_SUB, W_F64_MUL, W_F64_DIV};
	static const char *names32[4] = {"occ_rt_exc32", "occ_rt_exc32", "occ_rt_mulchk32", "occ_rt_divchk32"};
	static const char *names64[4] = {"occ_rt_exc64", "occ_rt_exc64", "occ_rt_mulchk64", "occ_rt_divchk64"};
	int t = is32 ? L_FTS0 : L_FTD0;
	int absop = is32 ? W_F32_ABS : W_F64_ABS;

	w_get (t);
	w_get (t + 1);
	w_op (is32 ? ops32[what] : ops64[what]);
	w_tee (t + 2);
	w_op (absop);
	if (what >= FA_MUL) {
		/* neither too small nor too large: above the least normal number, up to the largest */
		if (is32) {
			w_f32 (0x00800000U);
		} else {
			w_f64 (0x0010000000000000ULL);
		}
		w_op (is32 ? W_F32_GT : W_F64_GT);
		w_get (t + 2);
		w_op (absop);
		if (is32) {
			w_f32 (0x7f7fffffU);
		} else {
			w_f64 (0x7fefffffffffffffULL);
		}
		w_op (is32 ? W_F32_LE : W_F64_LE);
		w_op (W_I32_AND);
	} else {
		if (is32) {
			w_f32 (0x7f7fffffU);
		} else {
			w_f64 (0x7fefffffffffffffULL);
		}
		w_op (is32 ? W_F32_LE : W_F64_LE);
	}
	w_op (W_I32_EQZ);
	c_open (W_IF, WB_VOID);
	w_get (t);
	w_get (t + 1);
	w_get (t + 2);
	w_call (rt_func (is32 ? names32[what] : names64[what], is32 ? "fff" : "FFF", "i"));
	f_status_or ();
	c_close ();
	return;
}

/*
 *	the REAL64 in the first f64 temporary as a REAL32 on the operand stack,
 *	rounded in the rounding mode, which is known (occ_fp_r64tor32)
 */
static void f_r64tor32 (void)
{
	if (fp.mode == OFP_RN) {
		/* in line if it is an ordinary number as a REAL32 too */
		w_get (L_FTD0);
		w_op (W_F32_DEMOTE_F64);
		w_tee (L_FTS0 + 2);
		w_op (W_F32_ABS);
		w_f32 (0x00800000U);
		w_op (W_F32_GT);
		w_get (L_FTS0 + 2);
		w_op (W_F32_ABS);
		w_f32 (0x7f7fffffU);
		w_op (W_F32_LE);
		w_op (W_I32_AND);
		w_op (W_I32_EQZ);
		c_open (W_IF, WB_VOID);
	}
	f_status_out ();
	w_get (L_FTD0);
	w_const (fp.mode);
	w_call (rt_func ("occ_rt_r64tor32", "Fi", "f"));
	w_set (L_FTS0 + 2);
	f_status_in ();
	if (fp.mode == OFP_RN) {
		c_close ();
	}
	w_get (L_FTS0 + 2);
	return;
}

/* the instruction that rounds to an integral value in the rounding mode, which is known */
static int f_round_op (int is32)
{
	switch (fp.mode) {
	case OFP_RZ:
		return is32 ? W_F32_TRUNC : W_F64_TRUNC;
	case OFP_RP:
		return is32 ? W_F32_CEIL : W_F64_CEIL;
	case OFP_RM:
		return is32 ? W_F32_FLOOR : W_F64_FLOOR;
	default:
		return is32 ? W_F32_NEAREST : W_F64_NEAREST;
	}
}

/*
 *	The registers go to occ_rt_state, an instruction is called as a function
 *	(occ_rt_op_...), and they come back.  `delta' and `fpdiff' are how the
 *	instruction moves the two stacks, as the tables of the translator have it.
 */
static void o_state_out (void)
{
	int i;

	for (i = 0; i < 3; i++) {
		if (i < fp.live) {
			f_dyn (i);
		} else {
			fp.kind[f_reg (i)] = FK_DYN;
		}
	}
	w_addr (state_sym (), 0);
	w_set (L_T1);
	w_get (L_T1);
	w_get (o_A ());
	w_mem (W_I32_STORE, 2, STATE_A);
	w_get (L_T1);
	w_get (o_B ());
	w_mem (W_I32_STORE, 2, STATE_A + 4);
	w_get (L_T1);
	w_get (o_C ());
	w_mem (W_I32_STORE, 2, STATE_A + 8);
	for (i = 0; i < 3; i++) {
		w_get (L_T1);
		w_get (L_FT0 + f_reg (i));
		w_mem (W_I32_STORE, 2, STATE_FAT + (i * 4));
		w_get (L_T1);
		w_get (L_FI0 + f_reg (i));
		w_mem (W_I64_STORE, 3, STATE_FA + (i * 8));
	}
	w_get (L_T1);
	if (fp.mode >= 0) {
		w_const (fp.mode);
	} else {
		w_get (L_FPRM);
	}
	w_mem (W_I32_STORE, 2, STATE_FPRM);
	w_get (L_T1);
	w_get (L_FPST);
	w_mem (W_I32_STORE, 2, STATE_FPST);
	return;
}

static void o_state_in (int delta, int fpdiff)
{
	int i;

	o_top = (((o_top - delta) % 3) + 3) % 3;
	for (i = 0; i < 3; i++) {
		w_get (L_T1);
		w_mem (W_I32_LOAD, 2, STATE_A + (i * 4));
		w_set (L_R0 + ((o_top + i) % 3));
		w_get (L_T1);
		w_mem (W_I32_LOAD, 2, STATE_FAT + (i * 4));
		w_set (L_FT0 + f_reg (i));
		w_get (L_T1);
		w_mem (W_I64_LOAD, 3, STATE_FA + (i * 8));
		w_set (L_FI0 + f_reg (i));
	}
	w_get (L_T1);
	w_mem (W_I32_LOAD, 2, STATE_FPST);
	w_set (L_FPST);
	fp.live += fpdiff;
	if (fp.live > 3) {
		fp.live = 3;
	} else if (fp.live < 0) {
		fp.live = 0;
	}
	return;
}

/*
 *	writes an instruction as the call of its function; `macro' is the name of
 *	its macro ("OCC_FPADD").  If it can raise an error, `wrapped' and `ecode'
 *	say what the report has (see pass_wrapped).  `resets': it leaves the
 *	rounding mode at "nearest".
 */
static void o_rt_op (witem *it, const char *macro, int delta, int fpdiff, int canfail, int wrapped, int ecode, int resets)
{
	char buf[96];

	sprintf (buf, "occ_rt_op_%.64s", macro + 4);
	o_state_out ();
	w_call (rt_func (buf, "", "i"));
	if (canfail) {
		int kind;

		w_tee (L_T0);
		c_open (W_IF, WB_VOID);
		for (kind = OE_OVERFLOW; kind <= OE_SETERR; kind++) {
			w_get (L_T0);
			w_const (kind);
			w_op (W_I32_EQ);
			o_error_if (it, kind, wrapped, ecode);
		}
		c_close ();
	} else {
		w_op (W_DROP);
	}
	o_state_in (delta, fpdiff);
	if (resets) {
		fp.mode = -1;
		f_mode_set (OFP_RN);
	}
	return;
}

/*
 *	writes a floating-point instruction in line, if the types of its operands
 *	(and, where it matters, the rounding mode) are known; returns 0, having
 *	written nothing, if they are not, or if the instruction is one that is
 *	always called
 */
static int o_fp_inline (witem *it, wpass *p, int ins, int special)
{
	int ra = f_reg (0), rb = f_reg (1);
	int ka = fp.kind[ra], kb = fp.kind[rb];
	int is32, what, r;

	if (special) {
		switch (ins) {
		case FPPOP:
			f_pop ();
			break;
		case I64TOREAL:
			f_push ();
			r = f_reg (0);
			w_get (o_A ());
			w_mem (W_I64_LOAD, 0, 0);
			if (it->aux == OFP_SN) {
				w_op (W_F32_CONVERT_I64_S);
				f_set32 (r);
			} else if (it->aux == OFP_DB) {
				w_op (W_F64_CONVERT_I64_S);
				f_set64 (r);
			} else {
				w_set (L_FI0 + r);
				fp.kind[r] = FK_I64;
			}
			o_pop ();
			break;
		default:
			/* sine, cosine, tangent */
			return 0;
		}
		f_mode_reset ();
		return 1;
	}
	switch (ins) {
		/*{{{  loads*/
	case I_FPLDNLSN:
	case I_FPLDNLDB:
		f_push ();
		w_get (o_A ());
		if (ins == I_FPLDNLSN) {
			w_mem (W_F32_LOAD, 0, 0);
			f_set32 (f_reg (0));
		} else {
			w_mem (W_F64_LOAD, 0, 0);
			f_set64 (f_reg (0));
		}
		o_pop ();
		break;
	case I_FPLDNLSNI:
	case I_FPLDNLDBI:
		f_push ();
		w_get (o_A ());
		w_get (o_B ());
		w_const ((ins == I_FPLDNLSNI) ? 2 : 3);
		w_op (W_I32_SHL);
		w_op (W_I32_ADD);
		if (ins == I_FPLDNLSNI) {
			w_mem (W_F32_LOAD, 0, 0);
			f_set32 (f_reg (0));
		} else {
			w_mem (W_F64_LOAD, 0, 0);
			f_set64 (f_reg (0));
		}
		o_pops (2);
		break;
	case I_FPLDZEROSN:
		f_push ();
		w_f32 (0);
		f_set32 (f_reg (0));
		break;
	case I_FPLDZERODB:
		f_push ();
		w_f64 (0);
		f_set64 (f_reg (0));
		break;
	case I_FPI32TOR64:
	case I_FPB32TOR64:
		f_push ();
		o_ptr_load (o_A (), 0);
		w_op ((ins == I_FPI32TOR64) ? W_F64_CONVERT_I32_S : W_F64_CONVERT_I32_U);
		f_set64 (f_reg (0));
		o_pop ();
		break;
	case I_FPI32TOR32:
		if (fp.mode < 0) {
			return 0;
		}
		f_push ();
		o_ptr_load (o_A (), 0);
		if (fp.mode == OFP_RN) {
			w_op (W_F32_CONVERT_I32_S);
		} else {
			w_const (fp.mode);
			w_call (rt_func ("occ_rt_i32tor32", "ii", "f"));
		}
		f_set32 (f_reg (0));
		o_pop ();
		break;
		/*}}}*/
		/*{{{  stores*/
	case I_FPSTNLDB:
		w_get (o_A ());
		f_get64 (0);
		w_mem (W_F64_STORE, 0, 0);
		f_pop ();
		o_pop ();
		break;
	case I_FPSTNLSN:
		if ((ka == FK_DYN) || ((ka == FK_DB) && (fp.mode < 0))) {
			return 0;
		}
		if (ka == FK_DB) {
			w_get (L_FD0 + ra);
			w_set (L_FTD0);
			f_r64tor32 ();
		} else {
			f_get32 (0);
		}
		w_set (L_FTS0 + 2);
		w_get (o_A ());
		w_get (L_FTS0 + 2);
		w_mem (W_F32_STORE, 0, 0);
		f_pop ();
		o_pop ();
		break;
	case I_FPSTNLI32:
		/* the low 32 bits of the largest integer that is not above FA (occ_fp_toi32) */
		if (ka == FK_DYN) {
			return 0;
		}
		if (ka == FK_I64) {
			w_get (o_A ());
			w_get (L_FI0 + ra);
			w_op (W_I32_WRAP_I64);
		} else {
			f_get64 (0);
			w_op (W_F64_FLOOR);
			w_set (L_FTD0);
			w_get (o_A ());
			w_get (L_FTD0);
			w_f64 (0xc3e0000000000000ULL);
			w_op (W_F64_GE);
			w_get (L_FTD0);
			w_f64 (0x43e0000000000000ULL);
			w_op (W_F64_LT);
			w_op (W_I32_AND);
			c_open (W_IF, WB_I32);
			w_get (L_FTD0);
			w_op (W_I64_TRUNC_F64_S);
			w_op (W_I32_WRAP_I64);
			c_else ();
			w_const (OFP_INVALID);
			f_status_or ();
			w_const (0x7fffffff);
			w_const ((int)WASM_MOSTNEG);
			w_get (L_FTD0);
			w_f64 (0x43e0000000000000ULL);
			w_op (W_F64_GE);
			w_op (W_SELECT);
			c_close ();
		}
		w_mem (W_I32_STORE, 0, 0);
		f_pop ();
		o_pop ();
		break;
		/*}}}*/
		/*{{{  arithmetic*/
	case I_FPADD:
	case I_FPSUB:
	case I_FPMUL:
	case I_FPDIV:
		/* in REAL32 if both are REAL32 (an INT64 not yet rounded becomes what the other is), else in REAL64 */
		if (((ka == FK_DYN) && (kb != FK_DB)) || ((kb == FK_DYN) && (ka != FK_DB))) {
			return 0;
		}
		what = (ins == I_FPADD) ? FA_ADD : ((ins == I_FPSUB) ? FA_SUB : ((ins == I_FPMUL) ? FA_MUL : FA_DIV));
		is32 = (((ka == FK_SN) || ((ka == FK_I64) && (kb == FK_SN))) && ((kb == FK_SN) || ((kb == FK_I64) && (ka == FK_SN))));
		if (is32) {
			f_get32 (1);
			w_set (L_FTS0);
			f_get32 (0);
			w_set (L_FTS0 + 1);
			f_arith (1, what);
			w_get (L_FTS0 + 2);
			f_set32 (rb);
		} else {
			f_get64 (1);
			w_set (L_FTD0);
			f_get64 (0);
			w_set (L_FTD0 + 1);
			f_arith (0, what);
			w_get (L_FTD0 + 2);
			f_set64 (rb);
		}
		f_pop ();
		break;
	case I_FPLDNLADDSN:
	case I_FPLDNLMULSN:
		if (ka == FK_DYN) {
			return 0;
		}
		what = (ins == I_FPLDNLADDSN) ? FA_ADD : FA_MUL;
		if (ka == FK_DB) {
			w_get (L_FD0 + ra);
			w_set (L_FTD0);
			w_get (o_A ());
			w_mem (W_F32_LOAD, 0, 0);
			w_op (W_F64_PROMOTE_F32);
			w_set (L_FTD0 + 1);
			f_arith (0, what);
			w_get (L_FTD0 + 2);
			f_set64 (ra);
		} else {
			f_get32 (0);
			w_set (L_FTS0);
			w_get (o_A ());
			w_mem (W_F32_LOAD, 0, 0);
			w_set (L_FTS0 + 1);
			f_arith (1, what);
			w_get (L_FTS0 + 2);
			f_set32 (ra);
		}
		o_pop ();
		break;
	case I_FPLDNLADDDB:
	case I_FPLDNLMULDB:
		what = (ins == I_FPLDNLADDDB) ? FA_ADD : FA_MUL;
		f_get64 (0);
		w_set (L_FTD0);
		w_get (o_A ());
		w_mem (W_F64_LOAD, 0, 0);
		w_set (L_FTD0 + 1);
		f_arith (0, what);
		w_get (L_FTD0 + 2);
		f_set64 (ra);
		o_pop ();
		break;
	case I_FPMULBY2:
	case I_FPDIVBY2:
	case I_FPEXPINC32:
	case I_FPEXPDEC32:
		if (ka == FK_DYN) {
			return 0;
		}
		if (ka == FK_SN) {
			w_get (L_FS0 + ra);
			w_set (L_FTS0);
			w_f32 ((ins == I_FPMULBY2) ? 0x40000000U : ((ins == I_FPDIVBY2) ? 0x3f000000U : ((ins == I_FPEXPINC32) ? 0x4f800000U : 0x2f800000U)));
			w_set (L_FTS0 + 1);
			f_arith (1, FA_MUL);
			w_get (L_FTS0 + 2);
			f_set32 (ra);
		} else {
			f_get64 (0);
			w_set (L_FTD0);
			w_f64 ((ins == I_FPMULBY2) ? 0x4000000000000000ULL : ((ins == I_FPDIVBY2) ? 0x3fe0000000000000ULL :
					((ins == I_FPEXPINC32) ? 0x41f0000000000000ULL : 0x3df0000000000000ULL)));
			w_set (L_FTD0 + 1);
			f_arith (0, FA_MUL);
			w_get (L_FTD0 + 2);
			f_set64 (ra);
		}
		break;
	case I_FPSQRT:
		if (ka == FK_DYN) {
			return 0;
		}
		if (ka == FK_SN) {
			w_get (L_FS0 + ra);
			w_tee (L_FTS0);
			w_op (W_F32_SQRT);
			w_tee (L_FTS0 + 2);
			w_get (L_FTS0 + 2);
			w_op (W_F32_NE);
			c_open (W_IF, WB_VOID);
			w_get (L_FTS0);
			w_f32 (0);
			w_get (L_FTS0 + 2);
			w_call (rt_func ("occ_rt_exc32", "fff", "i"));
			f_status_or ();
			c_close ();
			w_get (L_FTS0 + 2);
			f_set32 (ra);
		} else {
			f_get64 (0);
			w_tee (L_FTD0);
			w_op (W_F64_SQRT);
			w_tee (L_FTD0 + 2);
			w_get (L_FTD0 + 2);
			w_op (W_F64_NE);
			c_open (W_IF, WB_VOID);
			w_get (L_FTD0);
			w_f64 (0);
			w_get (L_FTD0 + 2);
			w_call (rt_func ("occ_rt_exc64", "FFF", "i"));
			f_status_or ();
			c_close ();
			w_get (L_FTD0 + 2);
			f_set64 (ra);
		}
		break;
	case I_FPABS:
	case I_FPCHS:
		if (ka == FK_DYN) {
			return 0;
		}
		if (ka == FK_SN) {
			w_get (L_FS0 + ra);
			w_op ((ins == I_FPABS) ? W_F32_ABS : W_F32_NEG);
			f_set32 (ra);
		} else {
			f_get64 (0);
			w_op ((ins == I_FPABS) ? W_F64_ABS : W_F64_NEG);
			f_set64 (ra);
		}
		break;
		/*}}}*/
		/*{{{  the stack*/
	case I_FPREV:
		if ((ka != FK_DYN) && (kb != FK_DYN)) {
			/* each value goes to the other register, into the local of its own type */
			f_get_typed (ra, ka);
			f_get_typed (rb, kb);
			f_set_typed (ra, kb);
			f_set_typed (rb, ka);
		} else {
			f_dyn (0);
			f_dyn (1);
			w_get (L_FI0 + ra);
			w_get (L_FI0 + rb);
			w_set (L_FI0 + ra);
			w_set (L_FI0 + rb);
			w_get (L_FT0 + ra);
			w_get (L_FT0 + rb);
			w_set (L_FT0 + ra);
			w_set (L_FT0 + rb);
		}
		break;
	case I_FPDUP:
		f_push ();
		r = f_reg (0);
		if (ka == FK_DYN) {
			w_get (L_FI0 + ra);
			w_set (L_FI0 + r);
			w_get (L_FT0 + ra);
			w_set (L_FT0 + r);
			fp.kind[r] = FK_DYN;
		} else {
			f_get_typed (ra, ka);
			f_set_typed (r, ka);
		}
		break;
		/*}}}*/
		/*{{{  comparisons and tests*/
	case I_FPGT:
	case I_FPEQ:
		/* both as REAL64; TRUE as well, and an invalid operation, when either is not a number (occ_fp_gt) */
		if (((ka == FK_DYN) && (kb != FK_DB)) || ((kb == FK_DYN) && (ka != FK_DB))) {
			return 0;
		}
		if ((kb == FK_I64) && (ka == FK_SN)) {
			f_get32 (1);
			w_op (W_F64_PROMOTE_F32);
		} else {
			f_get64 (1);
		}
		w_set (L_FTD0);
		if ((ka == FK_I64) && (kb == FK_SN)) {
			f_get32 (0);
			w_op (W_F64_PROMOTE_F32);
		} else {
			f_get64 (0);
		}
		w_set (L_FTD0 + 1);
		w_get (L_FTD0);
		w_get (L_FTD0 + 1);
		w_op ((ins == I_FPGT) ? W_F64_GT : W_F64_EQ);
		w_get (L_FTD0);
		w_get (L_FTD0);
		w_op (W_F64_NE);
		w_get (L_FTD0 + 1);
		w_get (L_FTD0 + 1);
		w_op (W_F64_NE);
		w_op (W_I32_OR);
		w_tee (L_T0);
		w_op (W_I32_OR);
		o_push ();
		w_get (L_T0);
		c_open (W_IF, WB_VOID);
		w_const (OFP_INVALID);
		f_status_or ();
		c_close ();
		f_pop ();
		f_pop ();
		break;
	case I_FPORDERED:
		f_get64 (0);
		w_tee (L_FTD0);
		w_get (L_FTD0);
		w_op (W_F64_EQ);
		f_get64 (1);
		w_tee (L_FTD0 + 1);
		w_get (L_FTD0 + 1);
		w_op (W_F64_EQ);
		w_op (W_I32_AND);
		o_push ();
		break;
	case I_FPNAN:
		f_get64 (0);
		w_tee (L_FTD0);
		w_get (L_FTD0);
		w_op (W_F64_NE);
		o_push ();
		break;
	case I_FPNOTFINITE:
		f_get64 (0);
		w_op (W_F64_ABS);
		w_f64 (0x7fefffffffffffffULL);
		w_op (W_F64_LE);
		w_op (W_I32_EQZ);
		o_push ();
		break;
	case I_FPCHKI32:
	case I_FPCHKI64:
		/* error unless FA is within INT / INT64; nothing moves, and the rounding mode stays */
		if (ka == FK_DYN) {
			return 0;
		}
		if (ka == FK_I64) {
			if (ins == I_FPCHKI32) {
				w_get (L_FI0 + ra);
				w_const64 (-0x80000000LL);
				w_op (W_I64_LT_S);
				w_get (L_FI0 + ra);
				w_const64 (0x7fffffffLL);
				w_op (W_I64_GT_S);
				w_op (W_I32_OR);
				o_error_if (it, OE_OVERFLOW, pass_wrapped (p), p->ecode);
			}
		} else {
			f_get64 (0);
			w_tee (L_FTD0);
			w_f64 ((ins == I_FPCHKI32) ? 0xc1e0000000000000ULL : 0xc3e0000000000000ULL);
			w_op (W_F64_GE);
			w_get (L_FTD0);
			w_f64 ((ins == I_FPCHKI32) ? 0x41e0000000000000ULL : 0x43e0000000000000ULL);
			w_op (W_F64_LT);
			w_op (W_I32_AND);
			w_op (W_I32_EQZ);
			o_error_if (it, OE_OVERFLOW, pass_wrapped (p), p->ecode);
		}
		return 1;
		/*}}}*/
		/*{{{  rounding and conversions*/
	case I_FPINT:
		if ((ka == FK_DYN) || (fp.mode < 0)) {
			return 0;
		}
		if (ka == FK_SN) {
			w_get (L_FS0 + ra);
			w_tee (L_FTS0);
			w_op (f_round_op (1));
			w_tee (L_FTS0 + 2);
			w_get (L_FTS0 + 2);
			w_op (W_F32_NE);
			c_open (W_IF, WB_VOID);
			w_get (L_FTS0);
			w_f32 (0);
			w_get (L_FTS0 + 2);
			w_call (rt_func ("occ_rt_exc32", "fff", "i"));
			f_status_or ();
			c_close ();
			w_get (L_FTS0 + 2);
			f_set32 (ra);
		} else if (ka == FK_DB) {
			w_get (L_FD0 + ra);
			w_tee (L_FTD0);
			w_op (f_round_op (0));
			w_tee (L_FTD0 + 2);
			w_get (L_FTD0 + 2);
			w_op (W_F64_NE);
			c_open (W_IF, WB_VOID);
			w_get (L_FTD0);
			w_f64 (0);
			w_get (L_FTD0 + 2);
			w_call (rt_func ("occ_rt_exc64", "FFF", "i"));
			f_status_or ();
			c_close ();
			w_get (L_FTD0 + 2);
			f_set64 (ra);
		}
		break;
	case I_FPRTOI32:
		/* as FPINT; a result that is no INT is an invalid operation and becomes the most negative INT */
		if ((ka == FK_DYN) || (fp.mode < 0)) {
			return 0;
		}
		if (ka == FK_SN) {
			w_get (L_FS0 + ra);
			w_op (f_round_op (1));
			w_tee (L_FTS0 + 2);
			w_f32 (0xcf000000U);
			w_op (W_F32_GE);
			w_get (L_FTS0 + 2);
			w_f32 (0x4f000000U);
			w_op (W_F32_LT);
			w_op (W_I32_AND);
			w_op (W_I32_EQZ);
			c_open (W_IF, WB_VOID);
			w_const (OFP_INVALID);
			f_status_or ();
			w_f32 (0xcf000000U);
			w_set (L_FTS0 + 2);
			c_close ();
			w_get (L_FTS0 + 2);
			f_set32 (ra);
		} else if (ka == FK_DB) {
			w_get (L_FD0 + ra);
			w_op (f_round_op (0));
			w_tee (L_FTD0 + 2);
			w_f64 (0xc1e0000000000000ULL);
			w_op (W_F64_GE);
			w_get (L_FTD0 + 2);
			w_f64 (0x41e0000000000000ULL);
			w_op (W_F64_LT);
			w_op (W_I32_AND);
			w_op (W_I32_EQZ);
			c_open (W_IF, WB_VOID);
			w_const (OFP_INVALID);
			f_status_or ();
			w_f64 (0xc1e0000000000000ULL);
			w_set (L_FTD0 + 2);
			c_close ();
			w_get (L_FTD0 + 2);
			f_set64 (ra);
		} else {
			w_get (L_FI0 + ra);
			w_const64 (-0x80000000LL);
			w_op (W_I64_LT_S);
			w_get (L_FI0 + ra);
			w_const64 (0x7fffffffLL);
			w_op (W_I64_GT_S);
			w_op (W_I32_OR);
			c_open (W_IF, WB_VOID);
			w_const (OFP_INVALID);
			f_status_or ();
			w_const64 (-0x80000000LL);
			w_set (L_FI0 + ra);
			c_close ();
		}
		break;
	case I_FPR32TOR64:
		if (ka == FK_DYN) {
			return 0;
		}
		if (ka != FK_DB) {
			/* exact; a signalling not-a-number is made quiet, which is an invalid operation */
			f_get32 (0);
			w_tee (L_FTS0);
			w_get (L_FTS0);
			w_op (W_F32_NE);
			c_open (W_IF, WB_VOID);
			w_get (L_FTS0);
			w_f32 (0);
			w_get (L_FTS0);
			w_call (rt_func ("occ_rt_exc32", "fff", "i"));
			f_status_or ();
			c_close ();
			w_get (L_FTS0);
			w_op (W_F64_PROMOTE_F32);
			f_set64 (ra);
		}
		break;
	case I_FPR64TOR32:
		if ((ka == FK_DYN) || ((ka != FK_SN) && (fp.mode < 0))) {
			return 0;
		}
		if (ka != FK_SN) {
			f_get64 (0);
			w_set (L_FTD0);
			f_r64tor32 ();
			f_set32 (ra);
		}
		break;
		/*}}}*/
	default:
		/* FPREM and FPSTNLI64 */
		return 0;
	}
	f_mode_reset ();
	return 1;
}

/* writes the directive that says which REAL an INT64 on the floating-point stack is to become (OCC_REALRESULT) */
static void o_realresult (witem *it)
{
	int ra = f_reg (0);
	int sn = (it->a == OFP_SN);

	if (!o_fpcalls && (fp.kind[ra] != FK_DYN)) {
		if (fp.kind[ra] == FK_I64) {
			w_get (L_FI0 + ra);
			if (sn) {
				w_op (W_F32_CONVERT_I64_S);
				f_set32 (ra);
			} else {
				w_op (W_F64_CONVERT_I64_S);
				f_set64 (ra);
			}
		}
		return;
	}
	o_rt_op (it, sn ? "OCC_REALRESULT1" : "OCC_REALRESULT2", 0, 0, 0, 0, 0, 0);
	return;
}

/*
 *	writes the load of the REAL result of the FUNCTION just called
 *	(OCC_FPRESULT_LOAD).  The directive says which type it has, and that is
 *	taken to be so: if what the FUNCTION left has another type, which code
 *	from the compiler never does, its value is converted.
 */
static void o_fpresult_load (witem *it)
{
	int r;

	if (o_fpcalls) {
		o_rt_op (it, "OCC_FPRESULT_LOAD1", 0, 1, 0, 0, 0, 1);
		return;
	}
	f_push ();
	r = f_reg (0);
	w_addr (regs_sym (), 0);
	w_tee (L_T1);
	w_mem (W_I64_LOAD, 3, REGS_FPRES);
	w_set (L_FI0 + r);
	w_get (L_T1);
	w_mem (W_I32_LOAD8_U, 0, REGS_FPTAG);
	w_set (L_FT0 + r);
	fp.kind[r] = FK_DYN;
	if (it->a == OFP_SN) {
		w_get (L_FT0 + r);
		w_const (OFP_SN);
		w_op (W_I32_EQ);
		c_open (W_IF, WB_F32);
		w_get (L_FI0 + r);
		w_op (W_I32_WRAP_I64);
		w_op (W_F32_REINTERPRET_I32);
		c_else ();
		w_get (L_FI0 + r);
		w_get (L_FT0 + r);
		w_call (rt_func ("occ_rt_get32", "Ii", "f"));
		c_close ();
		f_set32 (r);
	} else if (it->a == OFP_DB) {
		w_get (L_FT0 + r);
		w_const (OFP_DB);
		w_op (W_I32_EQ);
		c_open (W_IF, WB_F64);
		w_get (L_FI0 + r);
		w_op (W_F64_REINTERPRET_I64);
		c_else ();
		w_get (L_FI0 + r);
		w_get (L_FT0 + r);
		w_call (rt_func ("occ_rt_get64", "Ii", "F"));
		c_close ();
		f_set64 (r);
	}
	f_mode_reset ();
	return;
}
/*}}}*/
/*{{{  instructions that only compute*/
/* Areg = Breg op Areg; Breg = Creg */
static void o_binary (int op)
{
	w_get (o_B ());
	w_get (o_A ());
	w_op (op);
	w_set (o_B ());
	o_pop ();
	return;
}

/* (Creg high, Breg low) as 64 bits */
static void o_cb64 (void)
{
	w_get (o_C ());
	w_op (W_I64_EXTEND_I32_U);
	w_const64 (32);
	w_op (W_I64_SHL);
	w_get (o_B ());
	w_op (W_I64_EXTEND_I32_U);
	w_op (W_I64_OR);
	return;
}

/* the two words of L_X0, low then high, become Areg and Breg in place of three registers */
static void o_x0_results (void)
{
	w_get (L_X0);
	w_op (W_I32_WRAP_I64);
	w_get (L_X0);
	w_const64 (32);
	w_op (W_I64_SHR_U);
	w_op (W_I32_WRAP_I64);
	w_set (o_C ());
	w_set (o_B ());
	o_pop ();
	return;
}

static void o_primary (witem *it)
{
	wpass *p = find_pass (pass_primary, it->a);
	int n = it->b;
	int checked = !options.disable_checking;

	switch (it->a) {
	case I_LDC:
		w_const (n);
		o_push ();
		break;
	case I_LDL:
		o_ws_load (n);
		o_push ();
		break;
	case I_STL:
		o_ws_store_addr (n);
		w_get (o_A ());
		o_ws_store (n);
		o_pop ();
		break;
	case I_LDLP:
		w_get (L_W);
		if (n) {
			w_const (n * 4);
			w_op (W_I32_ADD);
		}
		o_push ();
		break;
	case I_LDNL:
		o_ptr_load (o_A (), n);
		w_set (o_A ());
		break;
	case I_STNL:
		w_get (o_A ());
		if (n < 0) {
			w_const (n * 4);
			w_op (W_I32_ADD);
		}
		w_get (o_B ());
		w_mem (W_I32_STORE, 0, (n >= 0) ? (n * 4) : 0);
		o_pops (2);
		break;
	case I_LDNLP:
		w_get (o_A ());
		w_const (n * 4);
		w_op (W_I32_ADD);
		w_set (o_A ());
		break;
	case I_ADC:
		w_get (o_A ());
		w_const (n);
		w_op (W_I32_ADD);
		if (!(it->flags & WF_UNCHECKED) && checked) {
			/* the sum is on the wrong side of Areg if it does not fit */
			w_tee (L_T0);
			w_get (o_A ());
			w_op ((n > 0) ? W_I32_LT_S : W_I32_GT_S);
			o_error_if (it, OE_OVERFLOW, pass_wrapped (p), p->ecode);
			w_get (L_T0);
		}
		w_set (o_A ());
		break;
	case I_EQC:
		w_get (o_A ());
		if (n) {
			w_const (n);
			w_op (W_I32_EQ);
		} else {
			w_op (W_I32_EQZ);
		}
		w_set (o_A ());
		break;
	case I_AJW:
		o_ajw (n);
		break;
	default:
		break;
	}
	return;
}

/*
 *	writes a secondary instruction or special that only computes, on the integer
 *	registers alone; returns 0 if it is not one of those
 */
static int o_integer_op (witem *it, wpass *p, int ins, int special)
{
	int checked = !options.disable_checking;
	int wrapped = pass_wrapped (p);

	if (special) {
		switch (ins) {
		case BOOLINVERT:
			w_get (o_A ());
			w_op (W_I32_EQZ);
			w_set (o_A ());
			return 1;
		case WIDENSHORT:
			w_get (o_A ());
			w_op (W_I32_EXTEND16_S);
			w_set (o_A ());
			return 1;
		case NOTPROCESS:
			w_const (0);
			o_push ();
			return 1;
		case CHECKNOTNULL:
			if (checked) {
				w_get (o_A ());
				w_op (W_I32_EQZ);
				o_error_if (it, OE_SETERR, (options.debug_options & DEBUG_RANGESTOP), 0);
			}
			return 1;
		case INDIRECT_AREG:
			o_ptr_load (o_A (), 0);
			w_set (o_A ());
			return 1;
		case INDIRECT_BREG:
			o_ptr_load (o_B (), 0);
			w_set (o_B ());
			return 1;
		case INDIRECT_CREG:
			o_ptr_load (o_C (), 0);
			w_set (o_C ());
			return 1;
		default:
			return 0;
		}
	}
	switch (ins) {
		/*{{{  stack and constants*/
	case I_REV:
		w_get (o_A ());
		w_get (o_B ());
		w_set (o_A ());
		w_set (o_B ());
		break;
	case I_POP:
		o_pop ();
		break;
	case I_DUP:
		w_get (o_A ());
		o_push ();
		break;
	case I_MINT:
		w_const ((int)WASM_MOSTNEG);
		o_push ();
		break;
	case I_NULL:
		w_const (0);
		o_push ();
		break;
	case I_GAJW:
		w_get (o_A ());
		w_get (L_W);
		w_set (o_A ());
		w_set (L_W);
		break;
		/*}}}*/
		/*{{{  arithmetic and logic*/
	case I_ADD:
		if (checked) {
			/* it fits unless the sum is on the wrong side of Breg for the sign of Areg */
			w_get (o_A ());
			w_const (0);
			w_op (W_I32_LT_S);
			w_get (o_B ());
			w_get (o_A ());
			w_op (W_I32_ADD);
			w_tee (L_T0);
			w_get (o_B ());
			w_op (W_I32_LT_S);
			w_op (W_I32_NE);
			o_error_if (it, OE_OVERFLOW, wrapped, p->ecode);
			w_get (L_T0);
			w_set (o_B ());
			o_pop ();
		} else {
			o_binary (W_I32_ADD);
		}
		break;
	case I_SUB:
		if (checked) {
			w_get (o_A ());
			w_const (0);
			w_op (W_I32_GT_S);
			w_get (o_B ());
			w_get (o_A ());
			w_op (W_I32_SUB);
			w_tee (L_T0);
			w_get (o_B ());
			w_op (W_I32_LT_S);
			w_op (W_I32_NE);
			o_error_if (it, OE_OVERFLOW, wrapped, p->ecode);
			w_get (L_T0);
			w_set (o_B ());
			o_pop ();
		} else {
			o_binary (W_I32_SUB);
		}
		break;
	case I_MUL:
		if (checked) {
			/* it fits if the 64-bit product is the sign extension of its low word */
			w_get (o_B ());
			w_op (W_I64_EXTEND_I32_S);
			w_get (o_A ());
			w_op (W_I64_EXTEND_I32_S);
			w_op (W_I64_MUL);
			w_tee (L_X0);
			w_op (W_I32_WRAP_I64);
			w_tee (L_T0);
			w_op (W_I64_EXTEND_I32_S);
			w_get (L_X0);
			w_op (W_I64_NE);
			o_error_if (it, OE_OVERFLOW, wrapped, p->ecode);
			w_get (L_T0);
			w_set (o_B ());
			o_pop ();
		} else {
			o_binary (W_I32_MUL);
		}
		break;
	case I_DIV:
	case I_REM:
		w_get (o_A ());
		w_op (W_I32_EQZ);
		o_error_if (it, OE_DIVZERO, wrapped, p->ecode);
		w_get (o_A ());
		w_const (-1);
		w_op (W_I32_EQ);
		w_get (o_B ());
		w_const ((int)WASM_MOSTNEG);
		w_op (W_I32_EQ);
		w_op (W_I32_AND);
		o_error_if (it, OE_OVERFLOW, wrapped, p->ecode);
		o_binary ((ins == I_DIV) ? W_I32_DIV_S : W_I32_REM_S);
		break;
	case I_SUM:
		o_binary (W_I32_ADD);
		break;
	case I_DIFF:
		o_binary (W_I32_SUB);
		break;
	case I_PROD:
		o_binary (W_I32_MUL);
		break;
	case I_AND:
		o_binary (W_I32_AND);
		break;
	case I_OR:
		o_binary (W_I32_OR);
		break;
	case I_XOR:
		o_binary (W_I32_XOR);
		break;
	case I_NOT:
		w_get (o_A ());
		w_const (-1);
		w_op (W_I32_XOR);
		w_set (o_A ());
		break;
	case I_SHL:
	case I_SHR:
		w_get (o_A ());
		w_const (32);
		w_op (W_I32_GT_U);
		o_error_if (it, OE_RANGE, wrapped, p->ecode);
		/* a count of 32 gives zero, which the shift itself (count modulo 32) does not */
		w_const (0);
		w_get (o_B ());
		w_get (o_A ());
		w_op ((ins == I_SHL) ? W_I32_SHL : W_I32_SHR_U);
		w_get (o_A ());
		w_const (32);
		w_op (W_I32_EQ);
		w_op (W_SELECT);
		w_set (o_B ());
		o_pop ();
		break;
	case I_GT:
		o_binary (W_I32_GT_S);
		break;
		/*}}}*/
		/*{{{  addresses, bytes, block move*/
	case I_BSUB:
		o_binary (W_I32_ADD);
		break;
	case I_WSUB:
	case I_WSUBDB:
		w_get (o_A ());
		w_get (o_B ());
		w_const ((ins == I_WSUB) ? 2 : 3);
		w_op (W_I32_SHL);
		w_op (W_I32_ADD);
		w_set (o_B ());
		o_pop ();
		break;
	case I_BCNT:
		w_get (o_A ());
		w_const (2);
		w_op (W_I32_SHL);
		w_set (o_A ());
		break;
	case I_WCNT:
		/* Areg = Areg / 4, Breg = Areg mod 4, Creg = Breg: a push */
		w_get (o_A ());
		w_const (2);
		w_op (W_I32_SHR_U);
		w_set (o_C ());
		w_get (o_A ());
		w_const (3);
		w_op (W_I32_AND);
		w_set (o_A ());
		o_top = (o_top + 2) % 3;
		break;
	case I_LB:
		w_get (o_A ());
		w_mem (W_I32_LOAD8_U, 0, 0);
		w_set (o_A ());
		break;
	case I_SB:
		w_get (o_A ());
		w_get (o_B ());
		w_mem (W_I32_STORE8, 0, 0);
		o_pops (2);
		break;
	case I_LW:
		o_ptr_load (o_A (), 0);
		w_set (o_A ());
		break;
	case I_SW:
		w_get (o_A ());
		w_get (o_B ());
		w_mem (W_I32_STORE, 0, 0);
		o_pops (2);
		break;
	case I_MOVE:
		/* Areg bytes from Creg to Breg; they may overlap */
		w_get (o_A ());
		c_open (W_IF, WB_VOID);
		w_get (o_B ());
		w_get (o_C ());
		w_get (o_A ());
		w_op (0xfc);
		wo_u (10);
		wo_u (0);
		wo_u (0);
		c_close ();
		o_pops (3);
		break;
	case I_MB:
	case I_RMB:
	case I_WMB:
	case I_XSWORD:
		break;
		/*}}}*/
		/*{{{  checks and conversions between integer sizes*/
	case I_CSUB0:
		if (checked) {
			w_get (o_B ());
			w_get (o_A ());
			w_op (W_I32_GE_U);
			o_error_if (it, OE_RANGE, wrapped, p->ecode);
		}
		o_pop ();
		break;
	case I_CCNT1:
		if (checked) {
			w_get (o_B ());
			w_const (1);
			w_op (W_I32_SUB);
			w_get (o_A ());
			w_op (W_I32_GE_U);
			o_error_if (it, OE_RANGE, wrapped, p->ecode);
		}
		o_pop ();
		break;
	case I_CWORD:
		w_get (o_B ());
		w_get (o_A ());
		w_op (W_I32_ADD);
		w_get (o_A ());
		w_const (1);
		w_op (W_I32_SHL);
		w_op (W_I32_GE_U);
		o_error_if (it, OE_RANGE, wrapped, p->ecode);
		o_pop ();
		break;
	case I_CSNGL:
		/* the low word stays Areg; Breg = Creg */
		w_get (o_A ());
		w_set (o_B ());
		o_pop ();
		break;
	case I_XDBLE:
		/* Creg = Breg; Breg = the sign of Areg: a push under Areg */
		w_get (o_A ());
		w_set (o_C ());
		w_get (o_A ());
		w_const (31);
		w_op (W_I32_SHR_S);
		w_set (o_A ());
		o_top = (o_top + 2) % 3;
		break;
	case I_XWORD:
		w_get (o_B ());
		w_get (o_B ());
		w_get (o_A ());
		w_const (1);
		w_op (W_I32_SHL);
		w_op (W_I32_SUB);
		w_get (o_B ());
		w_get (o_A ());
		w_op (W_I32_LT_U);
		w_op (W_SELECT);
		w_set (o_B ());
		o_pop ();
		break;
		/*}}}*/
		/*{{{  long arithmetic*/
	case I_LADD:
	case I_LSUB:
		/* Areg = Breg +/- Areg +/- carry, checked: one result in place of three registers */
		w_get (o_B ());
		w_op (W_I64_EXTEND_I32_S);
		w_get (o_A ());
		w_op (W_I64_EXTEND_I32_S);
		w_op ((ins == I_LADD) ? W_I64_ADD : W_I64_SUB);
		w_get (o_C ());
		w_const (1);
		w_op (W_I32_AND);
		w_op (W_I64_EXTEND_I32_U);
		w_op ((ins == I_LADD) ? W_I64_ADD : W_I64_SUB);
		if (checked) {
			w_tee (L_X0);
			w_op (W_I32_WRAP_I64);
			w_tee (L_T0);
			w_op (W_I64_EXTEND_I32_S);
			w_get (L_X0);
			w_op (W_I64_NE);
			o_error_if (it, OE_OVERFLOW, wrapped, p->ecode);
			w_get (L_T0);
		} else {
			w_op (W_I32_WRAP_I64);
		}
		w_set (o_C ());
		o_pops (2);
		break;
	case I_LSUM:
	case I_LDIFF:
		/* Areg = low word, Breg = carry or borrow */
		w_get (o_B ());
		w_op (W_I64_EXTEND_I32_U);
		w_get (o_A ());
		w_op (W_I64_EXTEND_I32_U);
		w_op ((ins == I_LSUM) ? W_I64_ADD : W_I64_SUB);
		w_get (o_C ());
		w_const (1);
		w_op (W_I32_AND);
		w_op (W_I64_EXTEND_I32_U);
		w_op ((ins == I_LSUM) ? W_I64_ADD : W_I64_SUB);
		w_tee (L_X0);
		w_op (W_I32_WRAP_I64);
		w_get (L_X0);
		w_const64 (32);
		w_op (W_I64_SHR_U);
		w_op (W_I32_WRAP_I64);
		w_const (1);
		w_op (W_I32_AND);
		w_set (o_C ());
		w_set (o_B ());
		o_pop ();
		break;
	case I_LMUL:
		w_get (o_B ());
		w_op (W_I64_EXTEND_I32_U);
		w_get (o_A ());
		w_op (W_I64_EXTEND_I32_U);
		w_op (W_I64_MUL);
		w_get (o_C ());
		w_op (W_I64_EXTEND_I32_U);
		w_op (W_I64_ADD);
		w_set (L_X0);
		o_x0_results ();
		break;
	case I_LDIV:
		w_get (o_C ());
		w_get (o_A ());
		w_op (W_I32_GE_U);
		o_error_if (it, OE_OVERFLOW, wrapped, p->ecode);
		o_cb64 ();
		w_tee (L_X0);
		w_get (o_A ());
		w_op (W_I64_EXTEND_I32_U);
		w_tee (L_X1);
		w_op (W_I64_DIV_U);
		w_op (W_I32_WRAP_I64);
		w_get (L_X0);
		w_get (L_X1);
		w_op (W_I64_REM_U);
		w_op (W_I32_WRAP_I64);
		w_set (o_C ());
		w_set (o_B ());
		o_pop ();
		break;
	case I_LSHL:
	case I_LSHR:
		/* counts of 64 and above give zero, which the shift itself (count modulo 64) does not */
		o_cb64 ();
		w_get (o_A ());
		w_op (W_I64_EXTEND_I32_U);
		w_op ((ins == I_LSHL) ? W_I64_SHL : W_I64_SHR_U);
		w_const64 (0);
		w_get (o_A ());
		w_const (64);
		w_op (W_I32_LT_U);
		w_op (W_SELECT);
		w_set (L_X0);
		o_x0_results ();
		break;
	case I_NORM:
		/* (Breg high, Areg low) shifted left until its top bit is set; Creg = the places: a push */
		w_get (o_B ());
		w_op (W_I64_EXTEND_I32_U);
		w_const64 (32);
		w_op (W_I64_SHL);
		w_get (o_A ());
		w_op (W_I64_EXTEND_I32_U);
		w_op (W_I64_OR);
		w_tee (L_X0);
		w_op (W_I64_CLZ);
		w_set (L_X1);
		w_get (L_X0);
		w_get (L_X1);
		w_op (W_I64_SHL);
		w_tee (L_X0);
		w_op (W_I32_WRAP_I64);
		w_get (L_X0);
		w_const64 (32);
		w_op (W_I64_SHR_U);
		w_op (W_I32_WRAP_I64);
		w_get (L_X1);
		w_op (W_I32_WRAP_I64);
		w_set (o_B ());
		w_set (o_A ());
		w_set (o_C ());
		o_top = (o_top + 2) % 3;
		break;
	case I_FMUL:
		if (checked) {
			w_get (o_A ());
			w_const ((int)WASM_MOSTNEG);
			w_op (W_I32_EQ);
			w_get (o_B ());
			w_const ((int)WASM_MOSTNEG);
			w_op (W_I32_EQ);
			w_op (W_I32_AND);
			o_error_if (it, OE_OVERFLOW, wrapped, p->ecode);
		}
		w_get (o_A ());
		w_get (o_B ());
		w_call (rt_func ("occ_rt_fmul", "ii", "i"));
		w_set (o_B ());
		o_pop ();
		break;
		/*}}}*/
	default:
		return 0;
	}
	return 1;
}

/*
 *	writes a floating-point instruction of the tables
 */
static void o_fp_op (witem *it, wpass *p, int ins, int special)
{
	static const char *i64names[3] = {"OCC_I64TOREAL0", "OCC_I64TOREAL1", "OCC_I64TOREAL2"};
	const char *macro = p->macro;
	int delta = 0;
	int canfail = 0;
	int resets = 1;
	int mask = options.underflow_error ? (OFP_DIVZERO | OFP_OVERFLOW | OFP_UNDERFLOW) : (OFP_DIVZERO | OFP_OVERFLOW);

	if (!special) {
		switch (ins) {
		case I_FPRN:
			f_mode_set (OFP_RN);
			return;
		case I_FPRZ:
			f_mode_set (OFP_RZ);
			return;
		case I_FPRP:
			f_mode_set (OFP_RP);
			return;
		case I_FPRM:
			f_mode_set (OFP_RM);
			return;
		case I_FPCHKERR:
			if (!options.disable_checking) {
				w_get (L_FPST);
				w_const (mask);
				w_op (W_I32_AND);
				o_error_if (it, OE_FLOAT, (options.debug_options & DEBUG_FLOAT), 0);
			}
			return;
		case I_FPTESTERR:
			w_get (L_FPST);
			w_const (mask);
			w_op (W_I32_AND);
			w_op (W_I32_EQZ);
			o_push ();
			w_const (0);
			w_set (L_FPST);
			f_mode_reset ();
			return;
		case I_FPCHKI32:
		case I_FPCHKI64:
			if (options.disable_checking) {
				return;
			}
			canfail = 1;
			resets = 0;
			break;
		default:
			break;
		}
	}
	if (!o_fpcalls && o_fp_inline (it, p, ins, special)) {
		return;
	}
	if (special) {
		if (ins == I64TOREAL) {
			macro = i64names[((it->aux == OFP_SN) || (it->aux == OFP_DB)) ? it->aux : 0];
			delta = -1;
		}
	} else {
		tstack_secdiff (ins, &delta);
		if ((delta > 3) || (delta < -3)) {
			delta = 0;
		}
	}
	o_rt_op (it, macro, delta, p->fpdiff, canfail, pass_wrapped (p), p->ecode, resets);
	return;
}
/*}}}*/
/*{{{  the other items*/
/* writes a jump table: the jumps that follow the STARTTABLE at item `k', chosen by Areg (emit_table) */
static int *table_stubs;
static int table_count;
static int table_k;

static void table_count_target (int arg, int n, int place)
{
	if (n >= table_count) {
		table_count = n + 1;
	}
	return;
}

static void table_open_stub (int arg, int n, int place)
{
	int q;
	int kind = plan_jump (table_k, place, &q);

	/* a jump that needs nothing but a branch is made by the table itself */
	if ((kind == GK_DISPATCH) || ((o_places[place].depth > 0) && (o_top != canon_top (o_places[place].depth)))) {
		table_stubs[n] = -2;
	} else {
		table_stubs[n] = -1;
	}
	return;
}

static void table_entry (int arg, int n, int place)
{
	int q;
	int kind = plan_jump (table_k, place, &q);

	if (table_stubs[n] >= 0) {
		wo_u (c_label (table_stubs[n]));
	} else if (kind == GK_LOOP) {
		wo_u (c_label (o_regions[q].ctl));
	} else {
		wo_u (c_label (o_places[q].blk));
	}
	return;
}

static void table_stub (int arg, int n, int place)
{
	if (table_stubs[n] >= 0) {
		int top = o_top;

		c_close ();
		o_canon (o_places[place].depth);
		o_jump (table_k, place);
		o_top = top;
	}
	return;
}

static void o_table (int k)
{
	int idx = o_seq[k];
	int bad, n;

	f_sync ();
	table_count = 0;
	table_k = k;
	table_targets (idx, table_count_target, 0);
	table_stubs = (int *)smalloc ((table_count + 1) * sizeof (int));
	for (n = 0; n < table_count; n++) {
		table_stubs[n] = -1;
	}
	table_targets (idx, table_open_stub, 0);
	bad = c_open (W_BLOCK, WB_VOID);
	for (n = table_count - 1; n >= 0; n--) {
		if (table_stubs[n] == -2) {
			table_stubs[n] = c_open (W_BLOCK, WB_VOID);
		}
	}
	w_get (o_A ());
	w_op (W_BR_TABLE);
	wo_u (table_count);
	table_targets (idx, table_entry, 0);
	wo_u (c_label (bad));
	table_targets (idx, table_stub, 0);
	c_close ();
	o_badentry ();
	sfree (table_stubs);
	table_stubs = NULL;
	return;
}

static void o_secondary (int k)
{
	witem *it = &(items[o_seq[k]]);
	int sec = it->a;
	wpass *p;
	wkcall *kc;

	if (it->flags & WF_NOCODE) {
		return;
	}
	if ((p = find_pass (pass_secondary, sec)) != NULL) {
		if (!o_integer_op (it, p, sec, 0)) {
			o_fp_op (it, p, sec, 0);
		}
	} else if ((kc = find_kcall (kcall_secondary, sec)) != NULL) {
		if (it->flags & WF_PREENABLE) {
			/*{{{  guard of a pre-enabled ALT, tested in line (OCCAM_PRE_ENBC and the like)*/
			int diff = 0;
			int npop = (tstack_secdiff (sec, &diff) && (diff <= 0) && (diff >= -3)) ? -diff : (kc->in - kc->out);

			if (sec == I_ENBC3) {
				/* the channel is only looked at if the guard is true */
				w_get (o_B ());
				c_open (W_IF, WB_VOID);
				o_ptr_load (o_C (), 0);
				w_const (0);
				w_op (W_I32_NE);
			} else {
				w_get (o_B ());
				w_const (0);
				w_op (W_I32_NE);
				if (sec == I_ENBT3) {
					w_get (o_C ());
					o_ws_load (WASM_W_TIME);
					w_op (W_I32_SUB);
					w_const (0);
					w_op (W_I32_LT_S);
					w_op (W_I32_AND);
				}
			}
			if (it->aux >= 0) {
				o_jump_if (k, label_place (it->aux));
			} else {
				/* return K_DISP (Wptr, A) */
				c_open (W_IF, WB_VOID);
				w_get (o_A ());
				w_op (W_I64_EXTEND_I32_U);
				w_const64 (32);
				w_op (W_I64_SHL);
				w_get (L_W);
				w_op (W_I64_EXTEND_I32_U);
				w_op (W_I64_OR);
				w_op (W_RETURN);
				c_close ();
			}
			if (sec == I_ENBC3) {
				c_close ();
			}
			o_pops (npop);
			/*}}}*/
		} else {
			o_kcall (it, kc);
		}
	} else {
		switch (sec) {
		case I_RET:
			/* return K_DISP (Wptr + 4, Wptr[0]) */
			o_ws_load (0);
			w_op (W_I64_EXTEND_I32_U);
			w_const64 (32);
			w_op (W_I64_SHL);
			w_get (L_W);
			w_const (16);
			w_op (W_I32_ADD);
			w_op (W_I64_EXTEND_I32_U);
			w_op (W_I64_OR);
			w_op (W_RETURN);
			break;
		case I_SETERR:
			o_error (it, OE_SETERR, (options.debug_options & DEBUG_RANGESTOP), 0);
			break;
		case I_STOPERR:
			o_error (it, OE_OVERFLOW, (options.debug_options & DEBUG_OVERFLOW), PMOP_STOP);
			break;
		case I_LDINF:
			w_const ((int)CONST_INFINITY);
			o_push ();
			break;
		case I_GCALL:
			if (it->aux2 >= 0) {
				o_extcall (it, 0);
			} else {
				/* Wptr[0] = the return address; return K_DISP (Wptr, A) */
				o_ws_store_addr (0);
				w_la (it->cont);
				o_ws_store (0);
				w_get (o_A ());
				w_op (W_I64_EXTEND_I32_U);
				w_const64 (32);
				w_op (W_I64_SHL);
				w_get (L_W);
				w_op (W_I64_EXTEND_I32_U);
				w_op (W_I64_OR);
				w_op (W_RETURN);
			}
			break;
		case I_LDPI:
			w_get (o_A ());
			w_la (it->cont);
			w_op (W_I32_ADD);
			w_set (o_A ());
			break;
		case I_PROC_PARAM:
			/* OCCAM_PTR (B)[A] = C */
			w_get (o_B ());
			w_get (o_A ());
			w_const (2);
			w_op (W_I32_SHL);
			w_op (W_I32_ADD);
			w_get (o_C ());
			w_mem (W_I32_STORE, 0, 0);
			o_pops (3);
			break;
		default:
			break;
		}
	}
	return;
}

static void o_special (int k)
{
	witem *it = &(items[o_seq[k]]);
	wpass *p;
	wkcall *kc;

	if (it->flags & WF_NOCODE) {
		return;
	}
	if ((p = find_pass (pass_special, it->a)) != NULL) {
		if (!o_integer_op (it, p, it->a, 1)) {
			o_fp_op (it, p, it->a, 1);
		}
	} else if ((kc = find_kcall (kcall_special, it->a)) != NULL) {
		o_kcall (it, kc);
	} else if (it->a == STARTTABLE) {
		o_table (k);
	} else if (it->a == LOADCODEMAP) {
		w_const (0);
		o_push ();
	}
	return;
}

/* writes the address of a label as a number (emit_address) */
static void o_address (int lab)
{
	switch (labels[lab].kind) {
	case WL_DATA:
		w_da (labels[lab].doff);
		break;
	case WL_STUB:
		w_la (exts[labels[lab].ext].desc);
		break;
	default:
		w_la (labels[lab].desc);
		break;
	}
	return;
}

/*
 *	writes item `k' of the function (emit_item)
 */
static void o_item (int k)
{
	witem *it = &(items[o_seq[k]]);
	int j, n;

	switch (it->kind) {
		/*{{{  WI_PRIM, WI_XSTL*/
	case WI_PRIM:
		if (!(it->flags & WF_NOCODE)) {
			o_primary (it);
		}
		break;
	case WI_XSTL:
		/* store that keeps what it stores on the stack */
		o_ws_store_addr (it->b);
		w_get (o_A ());
		o_ws_store (it->b);
		break;
		/*}}}*/
		/*{{{  WI_SEC, WI_SPECIAL*/
	case WI_SEC:
		o_secondary (k);
		break;
	case WI_SPECIAL:
		o_special (k);
		break;
		/*}}}*/
		/*{{{  WI_FUNCRESULTS, WI_FUNCRETURN, WI_REALRESULT*/
	case WI_FUNCRESULTS:
		/* the results that are in registers come from ccsp_occam_regs: they are pushed, the first last */
		for (j = it->a - 1; j >= 0; j--) {
			w_addr (regs_sym (), 0);
			w_mem (W_I32_LOAD, 2, REGS_FRES + (j * 4));
			o_push ();
		}
		break;
	case WI_FUNCRETURN:
		for (j = 0; j < it->a; j++) {
			w_addr (regs_sym (), 0);
			w_get ((j == 0) ? o_A () : ((j == 1) ? o_B () : o_C ()));
			w_mem (W_I32_STORE, 2, REGS_FRES + (j * 4));
		}
		/* ETC does not say whether there is a REAL result: if there is one, it is the top of the floating-point stack */
		if (o_usesfp) {
			f_dyn (0);
			w_addr (regs_sym (), 0);
			w_tee (L_T1);
			w_get (L_FI0 + f_reg (0));
			w_mem (W_I64_STORE, 3, REGS_FPRES);
			w_get (L_T1);
			w_get (L_FT0 + f_reg (0));
			w_mem (W_I32_STORE8, 0, REGS_FPTAG);
		} else {
			/* an entry that was never written: a REAL64 zero */
			w_addr (regs_sym (), 0);
			w_tee (L_T1);
			w_const64 (0);
			w_mem (W_I64_STORE, 3, REGS_FPRES);
			w_get (L_T1);
			w_const (OFP_NONE);
			w_mem (W_I32_STORE8, 0, REGS_FPTAG);
		}
		break;
	case WI_REALRESULT:
		if (it->flags & WF_ABSORBED) {
			break;
		}
		if (it->flags & WF_AFTERCALL) {
			o_fpresult_load (it);
		} else {
			o_realresult (it);
		}
		break;
		/*}}}*/
		/*{{{  WI_SLLIMM, WI_SRLIMM*/
	case WI_SLLIMM:
	case WI_SRLIMM:
		if ((unsigned int)it->a < 32) {
			w_get (o_A ());
			w_const (it->a);
			w_op ((it->kind == WI_SLLIMM) ? W_I32_SHL : W_I32_SHR_U);
		} else {
			w_const (0);
		}
		w_set (o_A ());
		break;
		/*}}}*/
		/*{{{  WI_PROCENTRY*/
	case WI_PROCENTRY:
		if (options.debug_options & DEBUG_DTRACES) {
			w_const (1);
			w_addr (osym_strings, o_strings[o_seq[k]]);
			w_get (L_SCHED);
			w_get (L_W);
			w_const (0);
			w_call (kcall_sym (K_DTRACE));
			w_op (W_DROP);
		}
		o_tick (it);
		break;
		/*}}}*/
		/*{{{  WI_J*/
	case WI_J:
		if (it->flags & WF_TABLEJUMP) {
			/* written with its table */
			break;
		}
		if (it->aux2 >= 0) {
			/* OCCAM_JUMPOUT */
			w_kdisp (it->aux2);
			w_op (W_RETURN);
			break;
		}
		o_tick (it);
		o_canon (o_places[label_place (it->a)].depth);
		f_sync ();
		o_jump (k, label_place (it->a));
		break;
		/*}}}*/
		/*{{{  WI_CJ*/
	case WI_CJ:
		/* jump if Areg is zero, keeping it; otherwise drop it */
		w_get (o_A ());
		w_op (W_I32_EQZ);
		o_jump_if (k, label_place (it->a));
		o_pop ();
		break;
		/*}}}*/
		/*{{{  WI_CALL*/
	case WI_CALL:
		if (it->aux2 >= 0) {
			o_extcall (it, 1);
			break;
		}
		n = (it->depth > 3) ? 3 : it->depth;
		o_frame (n);
		/* OCCAM_CALL: the return address, then the callee as a function while the nesting allows, else through the dispatch loop */
		o_ws_store_addr (-4);
		w_la (it->cont);
		o_ws_store (-4);
		w_get (L_DEPTH);
		w_const (64);
		w_op (W_I32_LT_U);
		c_open (W_IF, WB_I64);
		w_get (L_SCHED);
		w_get (L_W);
		w_const (-16);
		w_op (W_I32_ADD);
		if (descs[it->aux].kind == WD_EXTERN) {
			w_const (0);
		} else {
			w_const (descs[it->aux].entry);
		}
		w_get (L_DEPTH);
		w_const (1);
		w_op (W_I32_ADD);
		if (descs[it->aux].kind == WD_EXTERN) {
			w_call (ext_sym (descs[it->aux].ref));
		} else {
			w_call (osym_func[descs[it->aux].func]);
		}
		c_else ();
		w_la (it->aux);
		w_op (W_I64_EXTEND_I32_U);
		w_const64 (32);
		w_op (W_I64_SHL);
		w_get (L_W);
		w_const (-16);
		w_op (W_I32_ADD);
		w_op (W_I64_EXTEND_I32_U);
		w_op (W_I64_OR);
		c_close ();
		o_ycheck (it->cont);
		break;
		/*}}}*/
		/*{{{  WI_LOADLABADDR, WI_LOADLABDIFF, WI_LOADLABELNAME, WI_LOADCODEMAPNAME*/
	case WI_LOADLABADDR:
		if (it->aux2 >= 0) {
			/* the GCALL that follows knows what to call */
			w_const (0);
		} else {
			o_address (it->a);
		}
		o_push ();
		break;
	case WI_LOADLABDIFF:
		if ((labels[it->a].kind != WL_DATA) && (labels[it->b].kind != WL_DATA)) {
			/* two code addresses: their difference is known here (OCCAM_LADIFF) */
			w_const ((label_desc (it->a) - label_desc (it->b)) * 8);
		} else if ((labels[it->a].kind == WL_DATA) && (labels[it->b].kind == WL_DATA)) {
			w_const (labels[it->a].doff - labels[it->b].doff);
		} else {
			o_address (it->a);
			o_address (it->b);
			w_op (W_I32_SUB);
		}
		o_push ();
		break;
	case WI_LOADLABELNAME:
		if (it->b) {
			w_addr (ext_sym (it->aux), 0);
		} else {
			w_la (it->aux);
		}
		o_push ();
		break;
	case WI_LOADCODEMAPNAME:
		w_const (0);
		o_push ();
		break;
		/*}}}*/
		/*{{{  WI_LEND, WI_LEND3, WI_LENDB*/
	case WI_LEND:
	case WI_LEND3:
	case WI_LENDB:
		/* count down; unless that was the last time round, step the index and go back */
		o_ws_store_addr (it->a + 1);
		o_ws_load (it->a + 1);
		w_const (1);
		w_op (W_I32_SUB);
		w_tee (L_T0);
		o_ws_store (it->a + 1);
		w_get (L_T0);
		c_open (W_IF, WB_VOID);
		if (it->kind == WI_LEND3) {
			o_ws_store_addr (it->a);
			o_ws_load (it->a);
			o_ws_load (it->a + 2);
			w_op (W_I32_ADD);
			o_ws_store (it->a);
		} else if ((it->kind == WI_LENDB) || !(it->flags & WF_UNUSEDLOOP)) {
			o_ws_store_addr (it->a);
			o_ws_load (it->a);
			w_const ((it->kind == WI_LENDB) ? -1 : 1);
			w_op (W_I32_ADD);
			o_ws_store (it->a);
		}
		o_tick (it);
		{
			int top = o_top;
			wfpstate saved = fp;

			o_canon (o_places[label_place (it->c)].depth);
			f_sync ();
			o_jump (k, label_place (it->c));
			o_top = top;
			fp = saved;
		}
		c_close ();
		break;
		/*}}}*/
		/*{{{  WI_MOBILEINIT*/
	case WI_MOBILEINIT:
		/* first use of the mobilespace of a PROC: set up the slots it has there */
		o_ws_load (it->a);
		w_tee (L_T1);
		w_mem (W_I32_LOAD, 0, 0);
		w_const ((int)WASM_MOSTNEG);
		w_op (W_I32_EQ);
		c_open (W_IF, WB_VOID);
		for (j = 0; j < it->b; j++) {
			int slot = it->ivals[2 * j];
			int data = it->ivals[(2 * j) + 1];

			if (slot < 0) {
				w_get (L_T1);
				w_const ((int)WASM_MOSTNEG);
				w_mem (W_I32_STORE, 0, data * 4);
			} else if (data > 0) {
				w_get (L_T1);
				w_get (L_T1);
				w_const (data * 4);
				w_op (W_I32_ADD);
				w_mem (W_I32_STORE, 0, slot * 4);
			} else if (data < 0) {
				w_get (L_T1);
				w_const (0);
				w_mem (W_I32_STORE, 0, slot * 4);
			} else {
				w_get (L_T1);
				w_const ((int)WASM_MOSTNEG);
				w_mem (W_I32_STORE, 0, slot * 4);
				w_get (L_T1);
				w_const (0);
				w_mem (W_I32_STORE, 0, (slot + 1) * 4);
			}
		}
		c_close ();
		break;
		/*}}}*/
		/*{{{  WI_LOADWSMAP, WI_UNLOADWSMAP*/
	case WI_LOADWSMAP:
	case WI_UNLOADWSMAP:
		if (it->a == (int)OCC21_NO_SLOT) {
			w_const (0);
		} else {
			o_ws_load (it->a);
		}
		o_address (it->b);
		w_get (L_SCHED);
		w_get (L_W);
		w_const (0);
		w_call (kcall_sym ((it->kind == WI_LOADWSMAP) ? K_LDWSMAP : K_ULWSMAP));
		w_op (W_DROP);
		break;
		/*}}}*/
	default:
		break;
	}
	return;
}
/*}}}*/
/*{{{  functions*/
/*
 *	writes a loop of the function with everything in it (0: the function itself)
 */
static void o_region (int f, int r)
{
	wregion *rg = &(o_regions[r]);
	int last = r ? (rg->end - 1) : o_nseq;
	int b;

	if (r) {
		rg->ctl = c_open (W_LOOP, WB_VOID);
	}
	/* the blocks that end at the places in it which are jumped to forwards */
	for (b = last; b > (r ? rg->start : -1); b--) {
		wplace *p = (o_bplace[b] >= 0) ? &(o_places[o_bplace[b]]) : NULL;

		if (p && p->fwd && (p->region == r)) {
			p->blk = c_open (W_BLOCK, WB_VOID);
		}
	}
	if (!r) {
		o_entry_dispatch (f);
	} else if (rg->dispatch) {
		o_loop_dispatch (r);
	}
	for (b = rg->start; b <= last; ) {
		witem *it;

		if ((o_bplace[b] >= 0) && ((o_places[o_bplace[b]].region == r) && (!r || (b > rg->start)))) {
			o_arrive (o_bplace[b]);
		}
		if (b == o_nseq) {
			break;
		}
		if (o_bloop[b] && (o_bloop[b] != r)) {
			o_region (f, o_bloop[b]);
			b = o_regions[o_bloop[b]].end;
			continue;
		}
		it = &(items[o_seq[b]]);
		/* the stack is four deep between these two: the registers hold three entries */
		if (it->keep4) {
			w_get ((it->keep4 == 1) ? o_A () : ((it->keep4 == 2) ? o_B () : o_C ()));
			w_set (L_S4);
		}
		o_item (b);
		if (it->back4) {
			w_get (L_S4);
			w_set ((it->back4 == 1) ? o_A () : ((it->back4 == 2) ? o_B () : o_C ()));
		}
		if (is_code_item (it)) {
			o_dead = (it->flags & WF_TERM) ? 1 : 0;
		}
		b++;
	}
	if (r) {
		c_close ();
	}
	return;
}

/* whether a function has floating-point instructions, or anything else that uses the locals of the floating-point stack */
static int function_uses_fp (int f)
{
	int i;

	for (i = funcs[f].first; i >= 0; i = item_next[i]) {
		witem *it = &(items[i]);
		wpass *p;

		switch (it->kind) {
		case WI_SEC:
			if ((p = find_pass (pass_secondary, it->a)) != NULL) {
				if (!strncmp (p->macro, "OCC_FP", 6)) {
					return 1;
				}
			}
			break;
		case WI_SPECIAL:
			if ((p = find_pass (pass_special, it->a)) != NULL) {
				switch (it->a) {
				case FPPOP:
				case I64TOREAL:
				case R32SIN:
				case R64SIN:
				case R32COS:
				case R64COS:
				case R32TAN:
				case R64TAN:
					return 1;
				}
			}
			break;
		case WI_REALRESULT:
			if (!(it->flags & WF_ABSORBED)) {
				return 1;
			}
			break;
		default:
			break;
		}
	}
	return 0;
}

/*
 *	whether a rounding mode that an instruction of the function sets can still
 *	be set where control leaves the straight line (which code from the
 *	compiler never does: it sets the mode for the instruction that follows)
 */
static int function_dynmode (int f)
{
	int pending = 0;
	int i;

	for (i = funcs[f].first; i >= 0; i = item_next[i]) {
		witem *it = &(items[i]);
		wpass *p;

		switch (it->kind) {
		case WI_SETLAB:
			if ((labels[it->a].kind == WL_CODE) && labels[it->a].used && pending) {
				return 1;
			}
			break;
		case WI_PRIM:
		case WI_XSTL:
		case WI_SLLIMM:
		case WI_SRLIMM:
		case WI_LOADLABADDR:
		case WI_LOADLABDIFF:
		case WI_LOADLABELNAME:
		case WI_LOADCODEMAPNAME:
			break;
		case WI_REALRESULT:
			if (it->flags & WF_AFTERCALL) {
				pending = 0;
			}
			break;
		case WI_SEC:
			if ((p = find_pass (pass_secondary, it->a)) == NULL) {
				if (pending) {
					return 1;
				}
				break;
			}
			switch (it->a) {
			case I_FPRZ:
			case I_FPRP:
			case I_FPRM:
				pending = 1;
				break;
			case I_FPCHKERR:
			case I_FPCHKI32:
			case I_FPCHKI64:
				break;
			default:
				if (!strncmp (p->macro, "OCC_FP", 6)) {
					pending = 0;
				}
				break;
			}
			break;
		case WI_SPECIAL:
			if (find_pass (pass_special, it->a) != NULL) {
				switch (it->a) {
				case FPPOP:
				case I64TOREAL:
				case R32SIN:
				case R64SIN:
				case R32COS:
				case R64COS:
				case R32TAN:
				case R64TAN:
					pending = 0;
					break;
				}
			} else if (pending && is_code_item (it)) {
				return 1;
			}
			break;
		default:
			if (pending && item_emits (it)) {
				return 1;
			}
			break;
		}
	}
	return 0;
}

/*
 *	writes one function (emit_function)
 */
static void o_function (int f)
{
	int kind;

	plan_function (f);
	o_usesfp = function_uses_fp (f);
	o_dynmode = o_usesfp ? function_dynmode (f) : 0;
	o_fpcalls = options.wasm_fpcalls;
	f_block ();
	o_nctl = 0;
	o_cdepth = 0;
	o_top = 0;
	o_dead = 0;
	wo_body_begin (osym_func[f], o_usesfp ? (LOCALS_BASE LOCALS_FP) : LOCALS_BASE);
	for (kind = OE_SETERR; kind >= OE_OVERFLOW; kind--) {
		o_errblk[kind] = c_open (W_BLOCK, WB_VOID);
		o_errused[kind] = 0;
	}
	o_region (f, 0);
	if (!o_dead) {
		o_badentry ();
	}
	w_op (W_UNREACHABLE);
	/* what reports each kind of error that something in the function raises */
	for (kind = OE_OVERFLOW; kind <= OE_SETERR; kind++) {
		c_close ();
		if (o_errused[kind]) {
			o_error_handler (kind);
		}
	}
	w_op (W_UNREACHABLE);
	wo_body_end ();
	return;
}

/*
 *	writes a function that is a second name of other code: it passes on to
 *	the function `target', entered at `entry' in place of 0
 */
static void o_wrapper (int sym, int target, int entry)
{
	wo_body_begin (sym, "");
	w_get (L_SCHED);
	w_get (L_W);
	if (entry) {
		w_const (entry);
		w_get (L_LAB);
		w_get (L_LAB);
		w_op (W_I32_EQZ);
		w_op (W_SELECT);
	} else {
		w_get (L_LAB);
	}
	w_get (L_DEPTH);
	w_call (target);
	wo_body_end ();
	return;
}

/*
 *	writes what makes a module the main one of a program (emit_main): the
 *	code that starts the top-level PROC and the code that it returns to
 */
static void o_main (void)
{
	int fboffset, scr_offset;
	int bad, g[5], i;

	glue_offsets (&fboffset, &scr_offset);
	o_usesfp = 0;
	o_dynmode = 0;
	f_block ();
	o_nctl = 0;
	o_cdepth = 0;
	o_top = 0;
	wo_body_begin (osym_start, LOCALS_BASE);
	bad = c_open (W_BLOCK, WB_VOID);
	for (i = 4; i >= 0; i--) {
		g[i] = c_open (W_BLOCK, WB_VOID);
	}
	w_get (L_LAB);
	w_op (W_BR_TABLE);
	wo_u (5);
	for (i = 0; i < 5; i++) {
		wo_u (c_label (g[i]));
	}
	wo_u (c_label (bad));
	c_close ();
	/* let whatever else is ready start first, then enter the PROC as if it had been called from the third label */
	w_get (L_SCHED);
	w_get (L_W);
	w_la (glue_desc[1]);
	w_call (kcall_sym (K_PAUSE));
	o_ycheck (glue_desc[1]);
	c_close ();
	o_ws_store_addr (0);
	w_la (glue_desc[2]);
	o_ws_store (0);
	w_kdisp (main_desc);
	w_op (W_RETURN);
	c_close ();
	/* the PROC has returned: its frame, with its parameters, is still below */
	o_ajw (-4);
	if (fboffset) {
		/* wait for the processes it FORKed */
		o_ws_load (fboffset);
		w_get (L_SCHED);
		w_get (L_W);
		w_la (glue_desc[3]);
		w_call (kcall_sym (K_MT_SYNC));
		o_ycheck (glue_desc[3]);
	}
	c_close ();
	if (scr_offset) {
		/* send the screen process the byte that makes it flush its output */
		w_get (L_W);
		w_const (0xff);
		w_mem (W_I32_STORE8, 0, 0);
		o_ws_load (scr_offset);
		if (tlp_iface & TLP_MPP_BARRIER) {
			w_mem (W_I32_LOAD, 0, 0);
		}
		w_get (L_W);
		w_get (L_SCHED);
		w_get (L_W);
		w_la (glue_desc[4]);
		w_call (kcall_sym (K_OUT8));
		o_ycheck (glue_desc[4]);
	}
	c_close ();
	o_ajw (4);
	w_get (L_SCHED);
	w_get (L_W);
	w_const (0);
	w_call (kcall_sym (K_SHUTDOWN));
	w_op (W_RETURN);
	c_close ();
	o_badentry ();
	wo_body_end ();
	return;
}
/*}}}*/
/*{{{  data*/
/* a word of data with a name that other files see */
static void o_global_word (const char *name, int rodata, unsigned int value)
{
	char buf[192];
	int seg;

	sprintf (buf, "%s.%.160s", rodata ? ".rodata" : ".data", name);
	seg = wo_segment (buf, 2, 4);
	wo_segment_word (seg, 0, value);
	wo_data_defined (name, seg, 0, 4, 0);
	return;
}

/* writes a table of names for the kernel's error messages (emit_nametable); returns its symbol */
static int o_nametable (const char *name, char **list, int count)
{
	char buf[64];
	int size = (count + 1) * 4;
	int i, off, seg;

	for (i = 0; i < count; i++) {
		int len = strlen (list[i]);

		size += len + (4 - (len % 4));
	}
	sprintf (buf, ".rodata.%s", name);
	seg = wo_segment (buf, 2, size);
	wo_segment_word (seg, 0, (unsigned int)count);
	off = (count + 1) * 4;
	for (i = 0; i < count; i++) {
		int len = strlen (list[i]);

		wo_segment_word (seg, (i + 1) * 4, (unsigned int)off);
		memcpy (wo_segment_bytes (seg) + off, list[i], len);
		off += len + (4 - (len % 4));
	}
	return wo_data_defined (name, seg, 0, size, 1);
}

/* the table of label descriptors (emit_labels) */
static void o_labels (int seg)
{
	int i;

	for (i = 0; i < ndescs; i++) {
		wdesc *d = &(descs[i]);

		switch (d->kind) {
		case WD_LABEL:
		case WD_INTERNAL:
			wo_segment_reloc (seg, i * 8, WO_R_TABLE_INDEX_I32, osym_func[d->func], 0);
			wo_segment_word (seg, (i * 8) + 4, (unsigned int)d->entry);
			break;
		case WD_EXTERN:
			wo_segment_reloc (seg, i * 8, WO_R_TABLE_INDEX_I32, ext_sym (d->ref), 0);
			break;
		default:
			wo_segment_reloc (seg, i * 8, WO_R_TABLE_INDEX_I32, osym_start, 0);
			wo_segment_word (seg, (i * 8) + 4, (unsigned int)d->ref);
			break;
		}
	}
	return;
}

/* the constant data of the module (emit_data) */
static void o_data (int seg)
{
	int i;

	for (i = 0; i < nitems; i++) {
		if (items[i].kind == WI_DATABYTES) {
			memcpy (wo_segment_bytes (seg) + items[i].a, items[i].str, items[i].slen);
		}
	}
	for (i = 0; i < nfixups; i++) {
		wlabel *lab = &(labels[fixups[i].label]);

		wo_segment_word (seg, fixups[i].doff, 0);
		if (lab->kind == WL_DATA) {
			wo_segment_reloc (seg, fixups[i].doff, WO_R_MEMORY_ADDR_I32, osym_data, lab->doff);
		} else {
			wo_segment_reloc (seg, fixups[i].doff, WO_R_MEMORY_ADDR_I32, osym_labels,
					((lab->kind == WL_STUB) ? exts[lab->ext].desc : lab->desc) * 8);
		}
	}
	return;
}
/*}}}*/
/*{{{  static int object_module (const char *outfile)*/
/*
 *	writes the whole object file (emit_module); returns 0 or -1
 */
static int object_module (const char *outfile)
{
	int i, j, r;
	int maxseq = 0;
	int nstrings = 0;
	int labseg = -1, dataseg = -1;

	wo_begin ();
	/*{{{  symbols that the code refers to*/
	otype_code = wo_type ("iiii", "I");
	osym_func = (int *)smalloc ((nfuncs + 1) * sizeof (int));
	osym_ext = (int *)smalloc ((nexts + 1) * sizeof (int));
	osym_kcall = (int *)smalloc ((K_MAX_SUPPORTED + 1) * sizeof (int));
	for (i = 0; i < nexts; i++) {
		osym_ext[i] = -1;
	}
	for (i = 0; i <= K_MAX_SUPPORTED; i++) {
		osym_kcall[i] = -1;
	}
	ort_funcs = NULL;
	ort_nfuncs = ort_maxfuncs = 0;
	osym_regs = osym_state = osym_start = -1;
	osym_labels = osym_data = osym_proctab = osym_filetab = osym_strings = -1;
	for (i = 0; i < nfuncs; i++) {
		osym_func[i] = wo_func_defined ((funcs[i].exported && funcs[i].lname) ? funcs[i].lname : funcs[i].cname, otype_code, !funcs[i].exported);
		if (funcs[i].nitems > maxseq) {
			maxseq = funcs[i].nitems;
		}
	}
	if (main_desc >= 0) {
		osym_start = wo_func_defined ("occam_start_code", otype_code, 1);
	}
	/* the tables are symbols of their own, so that an address is a symbol and a number */
	if (ndescs) {
		labseg = wo_segment (".rodata.occam_labels", 2, ndescs * 8);
		osym_labels = wo_data_defined ("occam_labels", labseg, 0, ndescs * 8, 1);
	}
	if (data_size) {
		dataseg = wo_segment (".data.occam_data", (data_align > 2) ? data_align : 2, data_size);
		osym_data = wo_data_defined ("occam_data", dataseg, 0, data_size, 1);
	}
	if (ndescs) {
		o_labels (labseg);
	}
	if (data_size) {
		o_data (dataseg);
	}
	if (debug_any) {
		osym_proctab = o_nametable ("occam_proctab", proc_list, proc_cur);
		osym_filetab = o_nametable ("occam_filetab", file_list, file_cur);
	}
	/* the records that describe PROCs of this module to dynamic calls are data of this module */
	for (i = 0; i < nitems; i++) {
		witem *it = &(items[i]);

		if ((it->kind == WI_MAGIC) && (it->a == WM_DYNCALL) && it->ivals && (osym_ext[it->aux] < 0)) {
			wext *x = &(exts[it->aux]);
			const char *name = x->lname ? x->lname : x->cname;
			char buf[192];
			int seg;

			sprintf (buf, ".rodata.%.160s", name);
			seg = wo_segment (buf, 2, 16);
			wo_segment_reloc (seg, 0, WO_R_MEMORY_ADDR_I32, osym_labels, it->aux2 * 8);
			wo_segment_word (seg, 4, (unsigned int)it->ivals[0]);
			wo_segment_word (seg, 8, (unsigned int)it->ivals[1]);
			wo_segment_word (seg, 12, (unsigned int)it->ivals[2]);
			osym_ext[it->aux] = wo_data_defined (name, seg, 0, 16, 0);
		}
	}
	/* the names of PROCs, for the traces of -dt */
	o_strings = (int *)smalloc ((nitems + 1) * sizeof (int));
	if (options.debug_options & DEBUG_DTRACES) {
		int seg;

		for (i = 0; i < nitems; i++) {
			if (items[i].kind == WI_PROCENTRY) {
				o_strings[i] = nstrings;
				nstrings += items[i].slen + 1;
			}
		}
		if (nstrings) {
			seg = wo_segment (".rodata.occam_strings", 0, nstrings);
			for (i = 0; i < nitems; i++) {
				if (items[i].kind == WI_PROCENTRY) {
					memcpy (wo_segment_bytes (seg) + o_strings[i], items[i].str, items[i].slen);
				}
			}
			osym_strings = wo_data_defined ("occam_strings", seg, 0, nstrings, 1);
		}
	}
	/*}}}*/
	/*{{{  the functions*/
	o_seq = (int *)smalloc ((maxseq + 2) * sizeof (int));
	o_itemseq = (int *)smalloc ((nitems + 2) * sizeof (int));
	o_places = (wplace *)smalloc ((maxseq + 2) * sizeof (wplace));
	o_bplace = (int *)smalloc ((maxseq + 2) * sizeof (int));
	o_kplace = (int *)smalloc ((maxseq + 2) * sizeof (int));
	o_regions = (wregion *)smalloc ((maxseq + 2) * sizeof (wregion));
	o_bloop = (int *)smalloc ((maxseq + 2) * sizeof (int));
	o_itemreg = (int *)smalloc ((maxseq + 2) * sizeof (int));
	o_canonb = (int *)smalloc ((maxseq + 2) * sizeof (int));
	loop_ends = (int *)smalloc ((maxseq + 2) * sizeof (int));
	o_labplace = (int *)smalloc ((nlabels + 2) * sizeof (int));
	for (i = 0; i < nlabels; i++) {
		o_labplace[i] = -1;
	}
	o_ctl = NULL;
	o_nctl = o_maxctl = 0;
	for (i = 0; (i < nfuncs) && !n_errors; i++) {
		o_function (i);
	}
	/*}}}*/
	/*{{{  second names of code that has one already*/
	for (i = 0; (i < nglobals) && !n_errors; i++) {
		const char *name = globals[i].lname ? globals[i].lname : globals[i].cname;

		if (globals[i].wrapper && (globals[i].label < 0)) {
			/* the code is in another module, which has all its labels */
			o_wrapper (wo_func_defined (name, otype_code, 0), ext_sym (globals[i].ext), 0);
		} else if (globals[i].wrapper) {
			wdesc *d = &(descs[labels[globals[i].label].desc]);

			o_wrapper (wo_func_defined (name, otype_code, 0), osym_func[d->func], d->entry);
		}
	}
	/*}}}*/
	if ((main_desc >= 0) && !n_errors) {
		/*{{{  the main module: its start, and what the run-time system needs to know*/
		int seg;

		o_main ();
		seg = wo_segment (".rodata._occam_start", 2, 8);
		wo_segment_reloc (seg, 0, WO_R_TABLE_INDEX_I32, osym_start, 0);
		wo_data_defined ("_occam_start", seg, 0, 8, 0);
		o_global_word ("_wsbytes", 0, (unsigned int)(mod_ws * WASM_WORD_BYTES));
		o_global_word ("_vsbytes", 0, (unsigned int)(mod_vs * WASM_WORD_BYTES));
		o_global_word ("_msbytes", 0, (unsigned int)(mod_ms * WASM_WORD_BYTES));
		o_global_word ("_occam_errormode", 0, (unsigned int)(options.debug_options & DEBUG_STOPMODE));
		if (tlp_iface != TLP_INVALID) {
			o_global_word ("_occam_tlp_iface", 0, (unsigned int)tlp_iface);
		}
		/*}}}*/
	}
	/*{{{  sizes of the PROCs of a library, for whoever loads it*/
	if (options.is_library && !n_errors) {
		for (i = 0; i < nglobals; i++) {
			char *name;
			char buf[256];

			if (!globals[i].havesizes) {
				continue;
			}
			name = mangle_name (items[globals[i].item].str, items[globals[i].item].slen, 0, NULL);
			for (j = 0; j < i; j++) {
				char *other = mangle_name (items[globals[j].item].str, items[globals[j].item].slen, 0, NULL);
				int same = !strcmp (name, other);

				sfree (other);
				if (same) {
					break;
				}
			}
			if ((j == i) && (strlen (name) < 200)) {
				sprintf (buf, "_%s_wsbytes", name);
				o_global_word (buf, 0, (unsigned int)((globals[i].ws + 6) * WASM_WORD_BYTES));
				sprintf (buf, "_%s_wsadjust", name);
				o_global_word (buf, 0, (unsigned int)(4 * WASM_WORD_BYTES));
				sprintf (buf, "_%s_vsbytes", name);
				o_global_word (buf, 0, (unsigned int)(globals[i].vs * WASM_WORD_BYTES));
				sprintf (buf, "_%s_msbytes", name);
				o_global_word (buf, 0, (unsigned int)(globals[i].ms * WASM_WORD_BYTES));
			}
			sfree (name);
		}
	}
	/*}}}*/
	r = n_errors ? -1 : wo_write (outfile);
	/*{{{  tidy up*/
	wo_end ();
	for (i = 0; i < ort_nfuncs; i++) {
		sfree ((char *)ort_funcs[i].name);
	}
	if (ort_funcs) {
		sfree (ort_funcs);
	}
	if (o_ctl) {
		sfree (o_ctl);
	}
	sfree (osym_func);
	sfree (osym_ext);
	sfree (osym_kcall);
	sfree (o_strings);
	sfree (o_seq);
	sfree (o_itemseq);
	sfree (o_places);
	sfree (o_bplace);
	sfree (o_kplace);
	sfree (o_regions);
	sfree (o_bloop);
	sfree (o_itemreg);
	sfree (o_canonb);
	sfree (loop_ends);
	sfree (o_labplace);
	/*}}}*/
	return r;
}
/*}}}*/
