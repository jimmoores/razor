/*
 *	etcwasm.c -- ETC to C translation for WebAssembly targets (32-bit)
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
 *	WebAssembly has no computed jumps, no access to return addresses and no
 *	way to switch stacks, so occam processes cannot be translated to it the
 *	way they are for real processors.  This back end writes C instead, which
 *	a WebAssembly C compiler then compiles:
 *
 *	- the code of a module is cut into C functions, one for each connected
 *	  piece of its control-flow graph (in practice: one for each PROC, each
 *	  branch of a PAR, ...).  Every function has the same type and starts
 *	  with a switch on its `lab' argument, through which it can be entered at
 *	  any of its labels that something needs the address of;
 *	- a code address (return address, process instruction pointer, ALT
 *	  branch, ...) is the address of a "label descriptor": the function and
 *	  the number of the label in it.  All descriptors of a module are in one
 *	  table, so the difference of two code addresses is still a number that
 *	  can be added to a third;
 *	- a function returns the workspace pointer and code address at which the
 *	  process (or another process) is to continue.  A call of the run-time
 *	  kernel or of an occam PROC compares what comes back with the place the
 *	  code itself would continue at, and returns it to its own caller if it
 *	  is anything else;
 *	- the evaluation stack is three local variables, and the instructions
 *	  that only compute are written as one macro call each: what they do is
 *	  defined in a header of the run-time system (occam_wasm_ops.h), not here.
 *	  What is defined here, and in occam_wasm.h, is control flow, calls, the
 *	  kernel interface, data and the linkage of a module.
 *
 *	The translation mirrors what etcrtl.c does for the other targets (with
 *	the i386 code generator as the reference for 32-bit ETC), including its
 *	static account of the evaluation stack depth, which decides how many
 *	registers a CALL stores in the new frame.
 *
 *	This file is used by a tranx86 built for any host and target: it must
 *	not use the word size, workspace offsets or types of the configured
 *	target (WSH, BytesPerWord, W_..., word), only the constants below.
 */

/*{{{  includes/defines/etc.*/
#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdio.h>
#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#endif
#ifdef HAVE_STRING_H
#include <string.h>
#endif
#include <sys/types.h>
#include <unistd.h>
#include <errno.h>
#ifdef HAVE_STDARG_H
#include <stdarg.h>
#endif

#include "main.h"
#include "support.h"
#include "structs.h"
#include "transputer.h"
#include "trancomm.h"
#include "tstack.h"
#include "postmortem.h"
#include "etcdump.h"
#include "tstate.h"
#include "archdef.h"
#include "machine.h"
#include "tcoff.h"
#include "etcrtl.h"
#include "kif.h"
#include "etcwasm.h"
#include "wasmobj.h"

/* the target: 4-byte words, time slot of an ALT at workspace offset -6 */
#define WASM_WORD_BYTES 4
#define WASM_W_TIME (-6)
#define WASM_MOSTNEG 0x80000000U
/*}}}*/
/*{{{  private types*/
/*{{{  items: the decoded ETC stream*/
typedef enum {
	WI_NONE = 0,
	WI_PRIM,		/* primary instruction: a = function, b = operand */
	WI_SEC,			/* secondary instruction: a = operation */
	WI_XSTL,		/* store local keeping the stack: b = workspace offset */
	WI_SPECIAL,		/* ETC0 special: a = sub-code (trancomm.h), b = label of LOADCODEMAP */
	WI_TSDEPTH,		/* a = depth */
	WI_FUNCRESULTS,		/* a = number of results */
	WI_FUNCRETURN,		/* a = number of results */
	WI_REALRESULT,		/* a = type */
	WI_SETLAB,		/* a = label */
	WI_ALIGN,		/* a = log2 of the alignment */
	WI_LINE,		/* a = source line */
	WI_SETWS,		/* a = words */
	WI_SETVS,		/* a = words */
	WI_SETMS,		/* a = words */
	WI_SLLIMM,		/* a = shift */
	WI_SRLIMM,		/* a = shift */
	WI_STUBNAME,		/* str = name */
	WI_GLOBNAME,		/* str = name */
	WI_GLOBNAMEEND,		/* str = name */
	WI_JENTRY,		/* str = name */
	WI_PROCENTRY,		/* str = name */
	WI_SOURCEFILE,		/* str = name */
	WI_COMMENT,		/* str = text */
	WI_MAGIC,		/* a = WM_..., str = arguments */
	WI_CODEMAP,		/* str = name */
	WI_DATABYTES,		/* str = bytes */
	WI_MESSAGEBYTES,	/* str = bytes */
	WI_LOADLABELNAME,	/* str = name */
	WI_LOADCODEMAPNAME,	/* str = name */
	WI_J,			/* a = label */
	WI_CJ,			/* a = label */
	WI_CALL,		/* a = label */
	WI_LOADLABADDR,		/* a = label */
	WI_LOADLABDIFF,		/* a - b: labels */
	WI_LEND,		/* a = workspace offset, b = end label, c = start label */
	WI_LEND3,
	WI_LENDB,
	WI_MOBILEINIT,		/* a = mobile-space offset, b = count, ivals = (slot, data) pairs */
	WI_TCOFF,		/* a = tag, str = record */
	WI_LOADWSMAP,		/* a = workspace offset of the process, b = label of the map */
	WI_UNLOADWSMAP,
	WI_END
} witem_kind;

typedef enum {
	WM_UNKNOWN = 0,
	WM_IOSPACE,
	WM_UNUSED_LOOPVAR,
	WM_PREENABLE,
	WM_UNCHECKED,
	WM_EXTENDS_RESIGN,
	WM_JOINLAB,
	WM_DOSUBCODEMAP,
	WM_CODEMAP,
	WM_TYPEDESC,
	WM_FIXUP,		/* ivals = this label, offset, other label */
	WM_DYNCALL,		/* ivals = workspace words, vectorspace words, type hash; b = start of the name in str, c = its length */
	WM_MAINDYNCALL,
	WM_EXPORT
} wmagic_kind;

#define WF_TERM		0x0001	/* control does not pass to the next item */
#define WF_TABLEJUMP	0x0002	/* J that is an entry of a jump table */
#define WF_PREENABLE	0x0004	/* ENBC3/ENBT3/ENBS3 that only tests its guard */
#define WF_UNUSEDLOOP	0x0008	/* loop end whose index is never read */
#define WF_TICK		0x0010	/* scheduling point: backward jump, loop end or PROC entry with empty stacks */
#define WF_ABSORBED	0x0020	/* REALRESULT that only told the preceding I64TOREAL its type */
#define WF_AFTERCALL	0x0040	/* REALRESULT, FUNCRESULTS: results of the call before it */
#define WF_FPSAVE	0x0080	/* FUNCRETURN with a result on the floating-point stack */
#define WF_SYNTH	0x0100	/* label set by the loop end before it */
#define WF_NOCODE	0x0200	/* instruction for which nothing is emitted */
#define WF_GLOBAL	0x0400	/* label of an exported PROC */
#define WF_UNCHECKED	0x0800	/* ADC that is not to be checked for overflow */

typedef struct TAG_witem {
	int kind;
	int a, b, c;
	char *str;
	int slen;
	int *ivals;
	int flags;
	int depth;			/* integer stack depth before the item, as the other back ends count it */
	int cont;			/* descriptor of the code address the item needs (continuation, resume point), -1 if none */
	int aux, aux2;			/* per kind: callee descriptor, external, static label, table size, ... */
	int line, file, proc;		/* source position for run-time error reports */
	int fline, ffile, fproc;	/* same, of the last floating-point operation */
	int keep4, back4;		/* fourth stack entry: register (1 = Areg ..) that drops out before, comes back after the item */
} witem;
/*}}}*/
/*{{{  labels, descriptors, functions, externals*/
typedef enum {
	WL_UNSET = 0,
	WL_CODE,
	WL_DATA,
	WL_STUB
} wlabel_kind;

typedef struct TAG_wlabel {
	int kind;
	int item;			/* where it is set, -1 if nowhere */
	int doff;			/* WL_DATA: offset in the module data */
	int ext;			/* WL_STUB: the external it stands for */
	int desc;			/* descriptor, -1 if nothing needs the address */
	int used;			/* non-zero if a goto or the entry switch needs the C label */
} wlabel;

typedef enum {
	WD_LABEL = 0,			/* an ETC label: ref = label */
	WD_INTERNAL,			/* a label of this translation: ref = its number */
	WD_EXTERN,			/* entry of an occam PROC in another module: ref = external */
	WD_GLUE				/* a label of the top-level glue: ref = its number */
} wdesc_kind;

typedef struct TAG_wdesc {
	int kind;
	int ref;
	int comp;			/* item that represents the function (WD_LABEL, WD_INTERNAL) */
	int func;			/* function, once those are numbered */
	int entry;			/* case number in the function */
} wdesc;

typedef enum {
	WX_OCCAM = 0,			/* occam PROC or FUNCTION */
	WX_C,				/* C function called in line */
	WX_B,				/* C function run by the kernel as a blocking call */
	WX_BX,				/* same, killable */
	WX_KR,				/* started by the kernel as a dynamically loaded process: cannot be called from this target */
	WX_CIF,				/* CIF process: cannot be called from this target */
	WX_DYNREC			/* record that describes a PROC to dynamic calls (a data object) */
} wext_kind;

typedef struct TAG_wext {
	int kind;
	char *name;			/* name in ETC */
	int nlen;
	char *cname;			/* C identifier */
	char *lname;			/* linker name if that is not the C identifier, else NULL */
	int desc;			/* WX_OCCAM: descriptor of its entry, -1 if not needed */
	int used;
} wext;

typedef struct TAG_wfunc {
	int comp;			/* item that represents the component */
	int first, last;		/* first and last item of the component */
	char *cname;
	char *lname;			/* linker name if it differs */
	int exported;
	int nentries;
	int *entries;			/* descriptors, by case number */
	int nitems;
} wfunc;

typedef struct TAG_wglobal {
	int item;			/* the WI_GLOBNAME item */
	int label;			/* label it names; -1 if its code is in another module (ext) */
	int rename;			/* the WI_JENTRY item if it is a second name of another PROC, else -1 */
	int ext;			/* the external it is a second name of, else -1 */
	char *cname;
	char *lname;
	int ws, vs, ms;			/* sizes that followed it */
	int havesizes;
	int func;			/* the function that has its code */
	int wrapper;			/* non-zero if that function has another name already */
} wglobal;

typedef struct TAG_wfixup {
	int doff;			/* offset in the module data */
	int label;			/* label whose address goes there */
} wfixup;
/*}}}*/
/*{{{  how an instruction that only computes is written*/
#define WP_CTOFP	0x01	/* floating-point operation: becomes the position reported for a later FPCHKERR */
#define WP_OVERFLOW	0x02	/* may report an arithmetic error: ecode is a PMOP_ constant */
#define WP_RANGE	0x04	/* may report a range error: ecode is a REOP_ constant */

typedef struct TAG_wpass {
	int ins;
	char *macro;
	int fpdiff;		/* change of the floating-point stack depth */
	int ecode;
	int flags;
} wpass;
/*}}}*/
/*{{{  kernel calls of instructions*/
#define WK_DYNMEM	0x01	/* not allowed when dynamic memory is disabled */
#define WK_NORETURN	0x02	/* never comes back */
#define WK_NEEDLABEL	0x04	/* the kernel does arithmetic on the return address: a label must follow */
#define WK_UNDEFINE	0x10	/* the other back ends forget the stack afterwards */
#define WK_KEEP		0x20	/* the inputs stay on the stack */

typedef struct TAG_wkcall {
	int ins;
	int call;		/* K_... */
	int in, out;
	int flags;
} wkcall;
/*}}}*/
/*}}}*/
/*{{{  private data*/
static witem *items = NULL;
static int nitems = 0, maxitems = 0;
static wlabel *labels = NULL;
static int nlabels = 0;
static wdesc *descs = NULL;
static int ndescs = 0, maxdescs = 0;
static wext *exts = NULL;
static int nexts = 0, maxexts = 0;
static wfunc *funcs = NULL;
static int nfuncs = 0;
static wglobal *globals = NULL;
static int nglobals = 0, maxglobals = 0;
static wfixup *fixups = NULL;
static int nfixups = 0, maxfixups = 0;
static int *uf_parent = NULL;		/* union-find over items */
static int *comp_func = NULL;		/* function of a component (indexed by its representative), -1 if none */
static int *item_next = NULL;		/* next item of the same function, -1 at its end */
static unsigned char *kcall_used = NULL;
static char **file_list = NULL;
static int file_cur = 0, file_max = 0;
static char **proc_list = NULL;
static int proc_cur = 0, proc_max = 0;

static int n_errors;
static int n_internals;			/* internal C labels handed out */
static int data_size;			/* bytes of module data */
static int data_align;			/* log2 of its alignment */
static int mod_ws, mod_vs, mod_ms;	/* last SETWS/SETVS/SETMS */
static char *jentry_name;		/* top-level PROC of a main module */
static int jentry_item;
static int tlp_iface;			/* interface of the top-level PROC, TLP_INVALID if not seen */
static int glue_desc[5];		/* start, after pause, epilogue, after barrier, after screen flush */
static int main_desc;			/* entry of the top-level PROC */
static int debug_any;			/* run-time errors are reported with their source position */
static int err_line, err_file;		/* position for translation-time messages */

static FILE *outf;
/*}}}*/

/*{{{  static void wasm_error (const char *fmt, ...)*/
/*
 *	reports something that makes the translation fail
 */
static void wasm_error (const char *fmt, ...)
{
	va_list ap;

	fprintf (stderr, "%s: error: ", progname);
	va_start (ap, fmt);
	vfprintf (stderr, fmt, ap);
	va_end (ap);
	if ((err_file >= 0) && (err_file < file_cur)) {
		fprintf (stderr, " (near %s:%d)", file_list[err_file], err_line);
	}
	fprintf (stderr, "\n");
	n_errors++;
	return;
}
/*}}}*/
/*{{{  static char *secondary_name (int sec)*/
/*
 *	name of a secondary instruction, for messages
 */
static char *secondary_name (int sec)
{
	static tstack dummy;
	char *str, *ch;

	str = string_of_secondary (&dummy, sec);
	ch = strstr (str, " [tsd=");
	if (ch) {
		*ch = '\0';
	}
	/* the dumper's text begins with a tab */
	while ((*str == '\t') || (*str == ' ')) {
		str++;
	}
	if (!strncmp (str, "Unsupported ", 12)) {
		/* not even the dumper knows it: say which operate code it is */
		static char unknown[48];

		sprintf (unknown, "with operate code 0x%x", sec);
		return unknown;
	}
	return str;
}
/*}}}*/
/*{{{  static char *primary_name (int prim, int operand)*/
/*
 *	text of a primary instruction, for messages
 */
static char *primary_name (int prim, int operand)
{
	static tstack dummy;
	char *str, *ch;

	str = string_of_primary (&dummy, prim, operand);
	ch = strstr (str, " [tsd=");
	if (ch) {
		*ch = '\0';
	}
	while ((*str == '\t') || (*str == ' ')) {
		str++;
	}
	return str;
}
/*}}}*/
/*{{{  static witem *new_item (int kind, int a, int b, int c)*/
/*
 *	adds an item to the decoded stream
 */
static witem *new_item (int kind, int a, int b, int c)
{
	witem *it;

	if (nitems == maxitems) {
		int newmax = maxitems ? (maxitems * 2) : 4096;

		items = (witem *)srealloc (items, maxitems * sizeof (witem), newmax * sizeof (witem));
		maxitems = newmax;
	}
	it = &(items[nitems++]);
	memset (it, 0, sizeof (witem));
	it->kind = kind;
	it->a = a;
	it->b = b;
	it->c = c;
	it->cont = -1;
	it->aux = -1;
	it->aux2 = -1;
	it->line = -1;
	it->file = -1;
	it->proc = -1;
	it->fline = -1;
	it->ffile = -1;
	it->fproc = -1;
	return it;
}
/*}}}*/
/*{{{  static void note_label (int lab)*/
/*
 *	makes sure the label table covers a label
 */
static void note_label (int lab)
{
	if (lab < 0) {
		wasm_error ("negative label number %d in ETC", lab);
		return;
	}
	if (lab >= nlabels) {
		int newmax = nlabels ? nlabels : 256;
		int i;

		while (newmax <= lab) {
			newmax *= 2;
		}
		labels = (wlabel *)srealloc (labels, nlabels * sizeof (wlabel), newmax * sizeof (wlabel));
		for (i = nlabels; i < newmax; i++) {
			labels[i].kind = WL_UNSET;
			labels[i].item = -1;
			labels[i].doff = 0;
			labels[i].ext = -1;
			labels[i].desc = -1;
			labels[i].used = 0;
		}
		nlabels = newmax;
	}
	return;
}
/*}}}*/
/*{{{  static int new_desc (int kind, int ref, int comp)*/
/*
 *	adds a label descriptor
 */
static int new_desc (int kind, int ref, int comp)
{
	wdesc *d;

	if (ndescs == maxdescs) {
		int newmax = maxdescs ? (maxdescs * 2) : 1024;

		descs = (wdesc *)srealloc (descs, maxdescs * sizeof (wdesc), newmax * sizeof (wdesc));
		maxdescs = newmax;
	}
	d = &(descs[ndescs]);
	d->kind = kind;
	d->ref = ref;
	d->comp = comp;
	d->func = -1;
	d->entry = 0;
	return ndescs++;
}
/*}}}*/
/*{{{  static int find_string (char ***listp, int *curp, int *maxp, char *str, int len)*/
/*
 *	index of a name in a list of names, added if it is not there
 */
static int find_string (char ***listp, int *curp, int *maxp, char *str, int len)
{
	int i;

	for (i = 0; i < *curp; i++) {
		if (((int)strlen ((*listp)[i]) == len) && !strncmp ((*listp)[i], str, len)) {
			return i;
		}
	}
	if (*curp == *maxp) {
		int newmax = *maxp ? (*maxp * 2) : 16;

		*listp = (char **)srealloc (*listp, *maxp * sizeof (char *), newmax * sizeof (char *));
		*maxp = newmax;
	}
	(*listp)[*curp] = string_ndup (str, len);
	return (*curp)++;
}
/*}}}*/
/*{{{  static char *mangle_name (char *name, int len, int addprefix, char **lnamep)*/
/*
 *	turns an occam (or external) name into the symbol the other back ends give it:
 *	'.' becomes '_', the characters $ ^ * @ & are dropped, the name ends at '%',
 *	and occam names get the prefix O_ (see modify_name() in asm386.c).
 *	If the result is not a C identifier, a C identifier is returned and the
 *	symbol is left in `lnamep' (else that is set to NULL).
 */
static char *mangle_name (char *name, int len, int addprefix, char **lnamep)
{
	char *lname = (char *)smalloc (len + 4);
	char *cname;
	int i, j = 0;
	int isident = 1;

	if (addprefix && !((len >= 1) && (name[0] == '_')) && !((len >= 2) && (name[0] == 'O') && (name[1] == '_')) &&
			!((len >= 4) && !strncmp (name, "DCR_", 4))) {
		lname[j++] = 'O';
		lname[j++] = '_';
	}
	for (i = 0; i < len; i++) {
		char ch = name[i];

		if (ch == '%') {
			break;
		} else if (ch == '.') {
			lname[j++] = '_';
		} else if ((ch == '$') || (ch == '^') || (ch == '*') || (ch == '@') || (ch == '&')) {
			/* dropped */
		} else {
			lname[j++] = ch;
		}
	}
	lname[j] = '\0';
	cname = string_dup (lname);
	for (i = 0; cname[i] != '\0'; i++) {
		char ch = cname[i];

		if (!(((ch >= 'a') && (ch <= 'z')) || ((ch >= 'A') && (ch <= 'Z')) || (ch == '_') || (i && (ch >= '0') && (ch <= '9')))) {
			cname[i] = '_';
			isident = 0;
		}
	}
	if (cname[0] == '\0') {
		isident = 0;
	}
	if (lnamep) {
		*lnamep = isident ? NULL : lname;
	}
	if (isident) {
		sfree (lname);
	}
	return cname;
}
/*}}}*/
/*{{{  static int find_ext (char *name, int len)*/
/*
 *	finds or adds an external by its name in ETC
 */
static int find_ext (char *name, int len)
{
	wext *x;
	int i, skip;

	for (i = 0; i < nexts; i++) {
		if ((exts[i].nlen == len) && !memcmp (exts[i].name, name, len)) {
			return i;
		}
	}
	if (nexts == maxexts) {
		int newmax = maxexts ? (maxexts * 2) : 64;

		exts = (wext *)srealloc (exts, maxexts * sizeof (wext), newmax * sizeof (wext));
		maxexts = newmax;
	}
	x = &(exts[nexts]);
	x->name = string_ndup (name, len);
	x->nlen = len;
	x->desc = -1;
	x->used = 0;
	/* the classes of external, as generate_call() in etcrtl.c tells them apart */
	x->kind = WX_OCCAM;
	skip = 0;
	if ((len >= 3) && (name[0] == 'B') && (name[1] == 'X') && (name[2] == '.')) {
		x->kind = WX_BX;
		skip = 2;
	} else if ((len >= 2) && (name[0] == 'B') && (name[1] == '.')) {
		x->kind = WX_B;
		skip = 1;
	} else if ((len >= 5) && !strncmp (name, "CIF.", 4)) {
		x->kind = WX_CIF;
		skip = 1;
	} else if ((len >= 2) && (name[0] == 'C') && (name[1] == '.')) {
		x->kind = WX_C;
		skip = 1;
	} else if ((len >= 3) && (name[0] == 'K') && (name[1] == 'R') && (name[2] == '.')) {
		x->kind = WX_KR;
		skip = 2;
	} else if ((len >= 5) && !strncmp (name, "DCR_", 4)) {
		/* not a name occam can have: the compiler makes it from the name of a PROC that is called dynamically */
		x->kind = WX_DYNREC;
	}
	/* C functions are named by what follows the prefix letters: C.foo.bar is _foo_bar */
	x->cname = mangle_name (name + skip, len - skip, (x->kind == WX_OCCAM), &(x->lname));
	return nexts++;
}
/*}}}*/
/*{{{  static int ext_desc (int ext)*/
/*
 *	descriptor of the entry of an external occam PROC
 */
static int ext_desc (int ext)
{
	if (exts[ext].desc < 0) {
		exts[ext].desc = new_desc (WD_EXTERN, ext, -1);
	}
	exts[ext].used = 1;
	return exts[ext].desc;
}
/*}}}*/

/*{{{  static int decode_operand_fn (etc_chain **ecp, int *val, int fn, const char *what)*/
/*
 *	takes the operand that follows a special in the chain; it is encoded
 *	as the operand of the primary `fn'
 */
static int decode_operand_fn (etc_chain **ecp, int *val, int fn, const char *what)
{
	etc_chain *ec = (*ecp)->next;

	if (!ec || (ec->fn != fn)) {
		wasm_error ("broken ETC: %s without its operand", what);
		return -1;
	}
	*val = ec->opd;
	*ecp = ec;
	return 0;
}
/*}}}*/
/*{{{  static int decode_operand (etc_chain **ecp, int *val, const char *what)*/
/*
 *	takes the operand that follows a special in the chain (the usual
 *	encoding: the operand of an LDC)
 */
static int decode_operand (etc_chain **ecp, int *val, const char *what)
{
	return decode_operand_fn (ecp, val, I_LDC, what);
}
/*}}}*/
/*{{{  static void decode_magic (witem *it, char *arg, int arglen)*/
/*
 *	works out which ".MAGIC" comment this is (tests and their order as in etcrtl.c)
 */
static void decode_magic (witem *it, char *arg, int arglen)
{
	it->kind = WI_MAGIC;
	it->str = arg;
	it->slen = arglen;
	if (!strncmp (arg, "IOSPACE", (arglen < 7) ? arglen : 7)) {
		it->a = WM_IOSPACE;
	} else if (!strncmp (arg, "UNUSED LOOPVAR", (arglen < 14) ? arglen : 14)) {
		it->a = WM_UNUSED_LOOPVAR;
	} else if (!strncmp (arg, "PREENABLE", (arglen < 9) ? arglen : 9)) {
		it->a = WM_PREENABLE;
	} else if (!strncmp (arg, "UNCHECKED", (arglen < 9) ? arglen : 9)) {
		it->a = WM_UNCHECKED;
	} else if (!strncmp (arg, "EXTENDS RESIGN", (arglen < 14) ? arglen : 14)) {
		it->a = WM_EXTENDS_RESIGN;
	} else if (!strncmp (arg, "JOINLAB", (arglen < 7) ? arglen : 7)) {
		it->a = WM_JOINLAB;
	} else if (!strncmp (arg, "DOSUBCODEMAP", (arglen < 12) ? arglen : 12)) {
		it->a = WM_DOSUBCODEMAP;
	} else if (!strncmp (arg, "CODEMAP", (arglen < 7) ? arglen : 7)) {
		it->a = WM_CODEMAP;
	} else if (!strncmp (arg, "TYPEDESC", (arglen < 8) ? arglen : 8)) {
		it->a = WM_TYPEDESC;
	} else if (!strncmp (arg, "FIXUP", (arglen < 5) ? arglen : 5)) {
		char *copy = string_ndup (arg, arglen);
		int xlab, xoffs, xolab;

		it->a = WM_FIXUP;
		if (sscanf (copy, "FIXUP %d %d %d", &xlab, &xoffs, &xolab) == 3) {
			it->ivals = (int *)smalloc (3 * sizeof (int));
			it->ivals[0] = xlab;
			it->ivals[1] = xoffs;
			it->ivals[2] = xolab;
			note_label (xlab);
			note_label (xolab);
		} else {
			wasm_error ("broken fixup data: %s", copy);
		}
		sfree (copy);
	} else if (!strncmp (arg, "DYNCALL", (arglen < 7) ? arglen : 7)) {
		/* name of a PROC of this module, its workspace and vectorspace words and the hash of its parameter types (in hexadecimal) */
		char *copy = string_ndup (arg, arglen);
		char *ch = copy + ((arglen < 8) ? arglen : 8);
		char *pname = ch;
		unsigned int ws, vs, thash;

		it->a = WM_DYNCALL;
		for (; (*ch != '\0') && (*ch != ' '); ch++);
		if ((ch > pname) && (sscanf (ch, "%u %u %x", &ws, &vs, &thash) == 3)) {
			it->ivals = (int *)smalloc (3 * sizeof (int));
			it->ivals[0] = (int)ws;
			it->ivals[1] = (int)vs;
			it->ivals[2] = (int)thash;
			it->b = (int)(pname - copy);
			it->c = (int)(ch - pname);
		} else {
			wasm_error ("broken DYNCALL data: %s", copy);
		}
		sfree (copy);
	} else if (!strncmp (arg, "MAINDYNCALL", (arglen < 11) ? arglen : 11)) {
		it->a = WM_MAINDYNCALL;
	} else if (!strncmp (arg, "EXPORT", (arglen < 6) ? arglen : 6)) {
		it->a = WM_EXPORT;
	} else {
		it->a = WM_UNKNOWN;
	}
	return;
}
/*}}}*/
/*{{{  static void decode_etc (etc_chain *etc_code)*/
/*
 *	turns the ETC chain into the array of items.  The encoding is that of
 *	the main loop of etc_to_rtl(): primaries have fn < I_OPR; the specials are
 *	operations ETC0.. whose operands follow as LDC elements; everything else
 *	is a secondary instruction, of which XSTL/XSTLN carry an operand in fn.
 */
static void decode_etc (etc_chain *etc_code)
{
	etc_chain *ec;
	witem *it;
	int v, w, x;

	for (ec = etc_code; ec; ec = ec->next) {
		int fn = ec->fn;
		int opd = ec->opd;

		if (fn < I_OPR) {
			new_item (WI_PRIM, fn, opd, 0);
		} else if (opd < (signed int)ETC_MAX) {
			switch (opd) {
				/*{{{  ETC0 -- specials without an operand*/
			case ETC0:
				if (decode_operand (&ec, &v, "ETC0") < 0) {
					break;
				}
				if (v == FINISH_OP) {
					new_item (WI_END, 0, 0, 0);
				} else if (v == LOADCODEMAP) {
					if (decode_operand (&ec, &w, ".LOADCODEMAP") < 0) {
						break;
					}
					new_item (WI_SPECIAL, v, w, 0);
				} else {
					new_item (WI_SPECIAL, v, 0, 0);
				}
				break;
				/*}}}*/
				/*{{{  ETC6, ETC7 -- labels*/
			case ETC6:
			case ETC7:
				if (decode_operand (&ec, &v, "label") < 0) {
					break;
				}
				note_label (v);
				new_item (WI_SETLAB, v, 0, 0);
				break;
				/*}}}*/
				/*{{{  ETC1-5, ETC8-15 -- specials with one operand*/
			case ETC1:
			case ETC2:
			case ETC3:
			case ETC4:
			case ETC5:
			case ETC8:
			case ETC9:
			case ETC10:
			case ETC11:
			case ETC12:
			case ETC13:
			case ETC14:
			case ETC15:
				if (decode_operand (&ec, &v, "ETC special") < 0) {
					break;
				}
				switch (opd - ETC0) {
				case TSDEPTH:
					new_item (WI_TSDEPTH, v, 0, 0);
					break;
				case FUNCRESULTS:
					new_item (WI_FUNCRESULTS, v, 0, 0);
					break;
				case FUNCRETURN:
					new_item (WI_FUNCRETURN, v, 0, 0);
					break;
				case REALRESULT:
					new_item (WI_REALRESULT, v, 0, 0);
					break;
				case ALIGN:
					new_item (WI_ALIGN, v, 0, 0);
					break;
				case LINENUM:
				case DEBUGLINE:
					new_item (WI_LINE, v, 0, 0);
					break;
				case SETWS:
					new_item (WI_SETWS, v, 0, 0);
					break;
				case SETVS:
					new_item (WI_SETVS, v, 0, 0);
					break;
				case SLLIMM:
					new_item (WI_SLLIMM, v, 0, 0);
					break;
				case SRLIMM:
					new_item (WI_SRLIMM, v, 0, 0);
					break;
				default:
					/* ENDWS, LOOPHEADTOP: nothing produces them and nothing says what they should do */
					wasm_error ("ETC special %d (operand %d) is not supported for this target", opd - ETC0, v);
					break;
				}
				break;
				/*}}}*/
				/*{{{  ETCS1-12 -- specials with a string*/
			case ETCS1:
				it = new_item (WI_STUBNAME, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS2:
				it = new_item (WI_GLOBNAME, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS3:
				it = new_item (WI_JENTRY, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS4:
				it = new_item (WI_PROCENTRY, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS5:
				it = new_item (WI_SOURCEFILE, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS6:
				it = new_item (WI_COMMENT, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				if (!strncmp (ec->o_bytes, ".MAGIC ", (ec->o_len < 7) ? ec->o_len : 7)) {
					decode_magic (it, ec->o_bytes + 7, ec->o_len - 7);
					it = &(items[nitems - 1]);
				}
				break;
			case ETCS7:
				it = new_item (WI_CODEMAP, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS8:
				it = new_item (WI_DATABYTES, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS9:
				it = new_item (WI_MESSAGEBYTES, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS10:
				it = new_item (WI_LOADLABELNAME, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS11:
				it = new_item (WI_LOADCODEMAPNAME, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
			case ETCS12:
				it = new_item (WI_GLOBNAMEEND, 0, 0, 0);
				it->str = ec->o_bytes;
				it->slen = ec->o_len;
				break;
				/*}}}*/
				/*{{{  ETCL0 -- instructions that refer to labels*/
			case ETCL0:
				ec = ec->next;
				if (!ec) {
					wasm_error ("broken ETC: label reference at the end of the code");
					return;
				}
				switch (ec->fn) {
				case I_J:
					note_label (ec->opd);
					new_item (WI_J, ec->opd, 0, 0);
					break;
				case I_CJ:
					note_label (ec->opd);
					new_item (WI_CJ, ec->opd, 0, 0);
					break;
				case I_CALL:
					note_label (ec->opd);
					new_item (WI_CALL, ec->opd, 0, 0);
					break;
				case I_LDC:
					v = ec->opd;
					if (decode_operand (&ec, &w, "label address") < 0) {
						break;
					}
					note_label (v);
					if (w < 0) {
						new_item (WI_LOADLABADDR, v, 0, 0);
					} else {
						note_label (w);
						new_item (WI_LOADLABDIFF, v, w, 0);
					}
					break;
				default:
					wasm_error ("broken ETC: label reference with function %d", ec->fn);
					break;
				}
				break;
				/*}}}*/
				/*{{{  ETCL1-3 -- loop ends*/
			case ETCL1:
			case ETCL2:
			case ETCL3:
				/* workspace offset of the loop block (as an LDLP), end label, start label */
				if ((decode_operand_fn (&ec, &v, I_LDLP, "loop end") < 0) || (decode_operand (&ec, &w, "loop end") < 0) ||
						(decode_operand (&ec, &x, "loop end") < 0)) {
					break;
				}
				note_label (w);
				note_label (x);
				new_item ((opd == ETCL1) ? WI_LEND : ((opd == ETCL2) ? WI_LEND3 : WI_LENDB), v, w, x);
				/* the instruction sets its own end label */
				it = new_item (WI_SETLAB, w, 0, 0);
				it->flags |= WF_SYNTH;
				break;
				/*}}}*/
				/*{{{  ETCL4 -- mobile-space size*/
			case ETCL4:
				if (decode_operand (&ec, &v, ".SETMS") < 0) {
					break;
				}
				new_item (WI_SETMS, v, 0, 0);
				break;
				/*}}}*/
				/*{{{  ETCL5 -- mobile-space initialisation*/
			case ETCL5:
				if ((decode_operand (&ec, &v, ".MOBILEINIT") < 0) || (decode_operand (&ec, &w, ".MOBILEINIT") < 0)) {
					break;
				}
				it = new_item (WI_MOBILEINIT, v, w, 0);
				if (w > 0) {
					int *vals = (int *)smalloc (2 * w * sizeof (int));
					int z;

					for (z = 0; z < (2 * w); z++) {
						if (decode_operand (&ec, &(vals[z]), ".MOBILEINIT") < 0) {
							break;
						}
					}
					items[nitems - 1].ivals = vals;
				}
				break;
				/*}}}*/
				/*{{{  ETCL6 -- TCOFF record*/
			case ETCL6:
				if (ec->o_len < (int)sizeof (int)) {
					wasm_error ("broken ETC: short TCOFF record");
					break;
				}
				memcpy (&v, ec->o_bytes, sizeof (int));
				it = new_item (WI_TCOFF, v, 0, 0);
				it->str = ec->o_bytes + sizeof (int);
				it->slen = ec->o_len - sizeof (int);
				break;
				/*}}}*/
				/*{{{  ETCL7, ETCL8 -- workspace maps*/
			case ETCL7:
			case ETCL8:
				if ((decode_operand (&ec, &v, "workspace map") < 0) || (decode_operand (&ec, &w, "workspace map") < 0)) {
					break;
				}
				note_label (w);
				new_item ((opd == ETCL7) ? WI_LOADWSMAP : WI_UNLOADWSMAP, v, w, 0);
				break;
				/*}}}*/
			default:
				wasm_error ("bad/inconsistent ETC (0x%8.8x)", (unsigned int)opd);
				break;
			}
		} else {
			switch (opd) {
			case I_XSTL:
				new_item (WI_XSTL, 0, fn - I_OPR, 0);
				break;
			case I_XSTLN:
				new_item (WI_XSTL, 0, -(fn - I_OPR), 0);
				break;
			default:
				new_item (WI_SEC, opd, 0, 0);
				break;
			}
		}
		if (!ec) {
			break;
		}
	}
	return;
}
/*}}}*/

/*{{{  instruction tables*/
/*{{{  secondary instructions that only compute*/
/*
 *	These are written as one macro call each; the macros are defined by the
 *	run-time system's occam_wasm_ops.h.  The table holds the macro names in
 *	full so that the list of macros a generated file can need is easy to
 *	extract from this source.  The stack effect on the integer stack comes
 *	from the tables in tstack.c; the effect on the floating-point stack and
 *	which operations "become the floating-point position" are those of
 *	compose_fpop_i386() in arch386.c; the error codes are the ones the i386
 *	code generator reports for the instruction (postmortem.h).
 */
static wpass pass_secondary[] = {
	{I_REV,		"OCC_REV",		0, 0, 0},
	{I_POP,		"OCC_POP",		0, 0, 0},
	{I_DUP,		"OCC_DUP",		0, 0, 0},
	{I_MINT,	"OCC_MINT",		0, 0, 0},
	{I_NULL,	"OCC_NULL",		0, 0, 0},
	{I_GAJW,	"OCC_GAJW",		0, 0, 0},
	{I_ADD,		"OCC_ADD",		0, PMOP_ADD, WP_OVERFLOW},
	{I_SUB,		"OCC_SUB",		0, PMOP_SUB, WP_OVERFLOW},
	{I_MUL,		"OCC_MUL",		0, PMOP_MUL, WP_OVERFLOW},
	{I_DIV,		"OCC_DIV",		0, PMOP_DIV, WP_OVERFLOW},
	{I_REM,		"OCC_REM",		0, PMOP_REM, WP_OVERFLOW},
	{I_SUM,		"OCC_SUM",		0, 0, 0},
	{I_DIFF,	"OCC_DIFF",		0, 0, 0},
	{I_PROD,	"OCC_PROD",		0, 0, 0},
	{I_AND,		"OCC_AND",		0, 0, 0},
	{I_OR,		"OCC_OR",		0, 0, 0},
	{I_XOR,		"OCC_XOR",		0, 0, 0},
	{I_NOT,		"OCC_NOT",		0, 0, 0},
	{I_SHL,		"OCC_SHL",		0, REOP_SHIFT, WP_RANGE},
	{I_SHR,		"OCC_SHR",		0, REOP_SHIFT, WP_RANGE},
	{I_GT,		"OCC_GT",		0, 0, 0},
	{I_BSUB,	"OCC_BSUB",		0, 0, 0},
	{I_WSUB,	"OCC_WSUB",		0, 0, 0},
	{I_WSUBDB,	"OCC_WSUBDB",		0, 0, 0},
	{I_BCNT,	"OCC_BCNT",		0, 0, 0},
	{I_WCNT,	"OCC_WCNT",		0, 0, 0},
	{I_LB,		"OCC_LB",		0, 0, 0},
	{I_SB,		"OCC_SB",		0, 0, 0},
	{I_MOVE,	"OCC_MOVE",		0, 0, 0},
	{I_CSUB0,	"OCC_CSUB0",		0, REOP_CSUB0, WP_RANGE},
	{I_CCNT1,	"OCC_CCNT1",		0, REOP_CCNT1, WP_RANGE},
	{I_CWORD,	"OCC_CWORD",		0, REOP_CWORD, WP_RANGE},
	{I_CSNGL,	"OCC_CSNGL",		0, REOP_CSNGL, WP_RANGE},
	{I_XDBLE,	"OCC_XDBLE",		0, 0, 0},
	{I_XWORD,	"OCC_XWORD",		0, 0, 0},
	{I_XSWORD,	"OCC_XSWORD",		0, 0, 0},
	{I_LADD,	"OCC_LADD",		0, PMOP_LADD, WP_OVERFLOW},
	{I_LSUB,	"OCC_LSUB",		0, PMOP_LSUB, WP_OVERFLOW},
	{I_LSUM,	"OCC_LSUM",		0, 0, 0},
	{I_LDIFF,	"OCC_LDIFF",		0, 0, 0},
	{I_LMUL,	"OCC_LMUL",		0, 0, 0},
	{I_LDIV,	"OCC_LDIV",		0, PMOP_LDIV, WP_OVERFLOW},
	{I_LSHL,	"OCC_LSHL",		0, 0, 0},
	{I_LSHR,	"OCC_LSHR",		0, 0, 0},
	{I_NORM,	"OCC_NORM",		0, 0, 0},
	{I_FMUL,	"OCC_FMUL",		0, PMOP_FMUL, WP_OVERFLOW},
	{I_LW,		"OCC_LW",		0, 0, 0},
	{I_SW,		"OCC_SW",		0, 0, 0},
	{I_MB,		"OCC_MB",		0, 0, 0},
	{I_RMB,		"OCC_RMB",		0, 0, 0},
	{I_WMB,		"OCC_WMB",		0, 0, 0},
	{I_FPRZ,	"OCC_FPRZ",		0, 0, 0},
	{I_FPRM,	"OCC_FPRM",		0, 0, 0},
	{I_FPRP,	"OCC_FPRP",		0, 0, 0},
	{I_FPRN,	"OCC_FPRN",		0, 0, 0},
	{I_FPTESTERR,	"OCC_FPTESTERR",	0, 0, 0},
	{I_FPCHKERR,	"OCC_FPCHKERR",		0, 0, 0},
	{I_FPCHKI32,	"OCC_FPCHKI32",		0, PMOP_FPCHKI32, WP_OVERFLOW},
	{I_FPCHKI64,	"OCC_FPCHKI64",		0, PMOP_FPCHKI64, WP_OVERFLOW},
	{I_FPREV,	"OCC_FPREV",		0, 0, 0},
	{I_FPDUP,	"OCC_FPDUP",		1, 0, 0},
	{I_FPLDNLDB,	"OCC_FPLDNLDB",		1, 0, WP_CTOFP},
	{I_FPLDNLSN,	"OCC_FPLDNLSN",		1, 0, WP_CTOFP},
	{I_FPLDNLADDDB,	"OCC_FPLDNLADDDB",	0, 0, WP_CTOFP},
	{I_FPLDNLADDSN,	"OCC_FPLDNLADDSN",	0, 0, WP_CTOFP},
	{I_FPLDNLMULDB,	"OCC_FPLDNLMULDB",	0, 0, WP_CTOFP},
	{I_FPLDNLMULSN,	"OCC_FPLDNLMULSN",	0, 0, WP_CTOFP},
	{I_FPLDNLDBI,	"OCC_FPLDNLDBI",	1, 0, WP_CTOFP},
	{I_FPLDNLSNI,	"OCC_FPLDNLSNI",	1, 0, WP_CTOFP},
	{I_FPSTNLDB,	"OCC_FPSTNLDB",		-1, 0, WP_CTOFP},
	{I_FPSTNLSN,	"OCC_FPSTNLSN",		-1, 0, WP_CTOFP},
	{I_FPSTNLI32,	"OCC_FPSTNLI32",	-1, 0, WP_CTOFP},
	{I_FPSTNLI64,	"OCC_FPSTNLI64",	-1, 0, WP_CTOFP},
	{I_FPLDZEROSN,	"OCC_FPLDZEROSN",	1, 0, 0},
	{I_FPLDZERODB,	"OCC_FPLDZERODB",	1, 0, 0},
	{I_FPADD,	"OCC_FPADD",		-1, 0, WP_CTOFP},
	{I_FPSUB,	"OCC_FPSUB",		-1, 0, WP_CTOFP},
	{I_FPMUL,	"OCC_FPMUL",		-1, 0, WP_CTOFP},
	{I_FPDIV,	"OCC_FPDIV",		-1, 0, WP_CTOFP},
	{I_FPREM,	"OCC_FPREM",		-1, 0, WP_CTOFP},
	{I_FPSQRT,	"OCC_FPSQRT",		0, 0, WP_CTOFP},
	{I_FPABS,	"OCC_FPABS",		0, 0, WP_CTOFP},
	{I_FPCHS,	"OCC_FPCHS",		0, 0, 0},
	{I_FPNAN,	"OCC_FPNAN",		0, 0, WP_CTOFP},
	{I_FPNOTFINITE,	"OCC_FPNOTFINITE",	0, 0, WP_CTOFP},
	{I_FPORDERED,	"OCC_FPORDERED",	0, 0, WP_CTOFP},
	{I_FPGT,	"OCC_FPGT",		-2, 0, WP_CTOFP},
	{I_FPEQ,	"OCC_FPEQ",		-2, 0, WP_CTOFP},
	{I_FPI32TOR64,	"OCC_FPI32TOR64",	1, 0, WP_CTOFP},
	{I_FPI32TOR32,	"OCC_FPI32TOR32",	1, 0, WP_CTOFP},
	{I_FPB32TOR64,	"OCC_FPB32TOR64",	1, 0, WP_CTOFP},
	{I_FPINT,	"OCC_FPINT",		0, 0, WP_CTOFP},
	{I_FPRTOI32,	"OCC_FPRTOI32",		0, 0, WP_CTOFP},
	{I_FPEXPDEC32,	"OCC_FPEXPDEC32",	0, 0, WP_CTOFP},
	{I_FPEXPINC32,	"OCC_FPEXPINC32",	0, 0, WP_CTOFP},
	{I_FPMULBY2,	"OCC_FPMULBY2",		0, 0, WP_CTOFP},
	{I_FPDIVBY2,	"OCC_FPDIVBY2",		0, 0, WP_CTOFP},
	{I_FPR32TOR64,	"OCC_FPR32TOR64",	0, 0, 0},
	{I_FPR64TOR32,	"OCC_FPR64TOR32",	0, 0, 0},
	{-1,		NULL,			0, 0, 0}
};
/*}}}*/
/*{{{  primary instructions that only compute*/
static wpass pass_primary[] = {
	{I_LDLP,	"OCC_LDLP",		0, 0, 0},
	{I_LDNL,	"OCC_LDNL",		0, 0, 0},
	{I_LDC,		"OCC_LDC",		0, 0, 0},
	{I_LDNLP,	"OCC_LDNLP",		0, 0, 0},
	{I_LDL,		"OCC_LDL",		0, 0, 0},
	{I_ADC,		"OCC_ADC",		0, PMOP_ADC, WP_OVERFLOW},
	{I_AJW,		"OCC_AJW",		0, 0, 0},
	{I_EQC,		"OCC_EQC",		0, 0, 0},
	{I_STL,		"OCC_STL",		0, 0, 0},
	{I_STNL,	"OCC_STNL",		0, 0, 0},
	{-1,		NULL,			0, 0, 0}
};
/*}}}*/
/*{{{  ETC specials that only compute*/
static wpass pass_special[] = {
	{BOOLINVERT,	"OCC_BOOLINVERT",	0, 0, 0},
	{WIDENSHORT,	"OCC_WIDENSHORT",	0, 0, 0},
	{NOTPROCESS,	"OCC_NOTPROCESS",	0, 0, 0},
	{CHECKNOTNULL,	"OCC_CHECKNOTNULL",	0, 0, 0},
	{INDIRECT_AREG,	"OCC_INDIRECT_AREG",	0, 0, 0},
	{INDIRECT_BREG,	"OCC_INDIRECT_BREG",	0, 0, 0},
	{INDIRECT_CREG,	"OCC_INDIRECT_CREG",	0, 0, 0},
	{FPPOP,		"OCC_FPPOP",		-1, 0, 0},
	{I64TOREAL,	"OCC_I64TOREAL",	1, 0, WP_CTOFP},
	{R32SIN,	"OCC_R32SIN",		0, 0, WP_CTOFP},
	{R64SIN,	"OCC_R64SIN",		0, 0, WP_CTOFP},
	{R32COS,	"OCC_R32COS",		0, 0, WP_CTOFP},
	{R64COS,	"OCC_R64COS",		0, 0, WP_CTOFP},
	{R32TAN,	"OCC_R32TAN",		0, 0, WP_CTOFP},
	{R64TAN,	"OCC_R64TAN",		0, 0, WP_CTOFP},
	{-1,		NULL,			0, 0, 0}
};
/* the two specials that carry their operand, and the helpers of the translation itself */
static char *macro_sllimm = "OCC_SLLIMM";
static char *macro_srlimm = "OCC_SRLIMM";
static char *macro_push = "OCC_PUSH";
static char *macro_pop = "OCC_POP";
static char *macro_fpsave = "OCC_FPRESULT_SAVE";
static char *macro_fpload = "OCC_FPRESULT_LOAD";
static char *macro_realresult = "OCC_REALRESULT";
static char *macro_adc_unchecked = "OCC_ADC_UNCHECKED";
static char *macro_stack4_keep = "OCC_STACK4_KEEP";
static char *macro_stack4_back = "OCC_STACK4_BACK";
/*}}}*/
/*{{{  secondary instructions that are kernel calls*/
/*
 *	instruction, kernel call and the numbers of inputs and outputs that
 *	do_code_secondary() in etcrtl.c gives compose_kcall() for it when the
 *	kernel has none of its entry points in line (the multi-processor
 *	interface: this target always uses that form)
 */
static wkcall kcall_secondary[] = {
	{I_MALLOC,	K_MALLOC,	1, 1, WK_DYNMEM},
	{I_MRELEASE,	K_MRELEASE,	1, 0, WK_DYNMEM},
	{I_MRELEASEP,	K_MRELEASEP,	1, 0, WK_DYNMEM | WK_NORETURN},
	{I_MFREE,	K_MFREE,	1, 0, WK_DYNMEM},
	{I_STARTP,	K_STARTP,	2, 0, WK_NEEDLABEL},
	{I_ENDP,	K_ENDP,		1, 0, WK_NORETURN},
	{I_RUNP,	K_RUNP,		1, 0, 0},
	{I_STOPP,	K_STOPP,	0, 0, 0},
	{I_IN,		K_IN,		3, 0, 0},
	{I_OUT,		K_OUT,		3, 0, 0},
	{I_OUTBYTE,	K_OUTBYTE,	2, 0, 0},
	{I_OUTWORD,	K_OUTWORD,	2, 0, 0},
	{I_IN8,		K_IN8,		2, 0, 0},
	{I_IN32,	K_IN32,		2, 0, 0},
	{I_OUT8,	K_OUT8,		2, 0, 0},
	{I_OUT32,	K_OUT32,	2, 0, 0},
	{I_MIN,		K_MIN,		2, 0, 0},
	{I_MOUT,	K_MOUT,		2, 0, 0},
	{I_MIN64,	K_MIN64,	2, 0, 0},
	{I_MOUT64,	K_MOUT64,	2, 0, 0},
	{I_MINN,	K_MINN,		3, 0, 0},
	{I_MOUTN,	K_MOUTN,	3, 0, 0},
	{I_XABLE,	K_XABLE,	1, 0, 0},
	{I_XIN,		K_XIN,		3, 0, 0},
	{I_XMIN,	K_XMIN,		2, 0, 0},
	{I_XMIN64,	K_XMIN64,	2, 0, 0},
	{I_XMINN,	K_XMINN,	3, 0, 0},
	{I_XEND,	K_XEND,		1, 0, 0},
	{I_ALT,		K_ALT,		0, 0, 0},
	{I_ALTWT,	K_ALTWT,	0, 0, 0},
	{I_ALTEND,	K_ALTEND,	0, 0, WK_NEEDLABEL},
	{I_TALT,	K_TALT,		0, 0, 0},
	{I_TALTWT,	K_TALTWT,	0, 0, 0},
	{I_ENBS,	K_ENBS,		1, 1, 0},
	{I_ENBC,	K_ENBC,		2, 1, 0},
	{I_ENBT,	K_ENBT,		2, 1, 0},
	{I_ENBC3,	K_ENBC3,	3, 1, 0},
	{I_ENBT3,	K_ENBT3,	3, 1, 0},
	{I_ENBS3,	K_ENBS3,	2, 1, 0},
	{I_ENBC2,	K_ENBC2,	2, 0, 0},
	{I_ENBT2,	K_ENBT2,	2, 0, 0},
	{I_ENBS2,	K_ENBS2,	1, 0, 0},
	{I_DISC,	K_DISC,		3, 1, 0},
	{I_DIST,	K_DIST,		3, 1, 0},
	{I_DISS,	K_DISS,		2, 1, 0},
	{I_NDISC,	K_NDISC,	3, 1, 0},
	{I_NDIST,	K_NDIST,	3, 1, 0},
	{I_NDISS,	K_NDISS,	2, 1, 0},
	{I_TIN,		K_TIN,		1, 0, 0},
	{I_LDTIMER,	K_LDTIMER,	0, 1, 0},
	{I_GETPRI,	K_GETPRI,	0, 1, 0},
	{I_SETPRI,	K_SETPRI,	1, 0, WK_UNDEFINE},
	{I_GETAFF,	K_GETAFF,	0, 1, 0},
	{I_SETAFF,	K_SETAFF,	1, 0, WK_UNDEFINE},
	{I_GETPAS,	K_GETPAS,	0, 1, 0},
	{I_PROC_ALLOC,	K_PROC_ALLOC,	2, 1, 0},
	{I_PROC_MT_COPY, K_PROC_MT_COPY, 3, 0, 0},
	{I_PROC_MT_MOVE, K_PROC_MT_MOVE, 3, 0, 0},
	{I_PROC_START,	K_PROC_START,	3, 0, 0},
	{I_PROC_END,	K_PROC_END,	1, 0, WK_NORETURN},
	{I_MT_ALLOC,	K_MT_ALLOC,	2, 1, 0},
	{I_MT_RELEASE,	K_MT_RELEASE,	1, 0, 0},
	{I_MT_CLONE,	K_MT_CLONE,	1, 1, 0},
	{I_MT_LOCK,	K_MT_LOCK,	2, 0, 0},
	{I_MT_UNLOCK,	K_MT_UNLOCK,	2, 0, 0},
	{I_MT_ENROLL,	K_MT_ENROLL,	2, 0, 0},
	{I_MT_RESIGN,	K_MT_RESIGN,	2, 0, 0},
	{I_MT_SYNC,	K_MT_SYNC,	1, 0, 0},
	{I_MT_IN,	K_MT_IN,	2, 0, 0},
	{I_MT_OUT,	K_MT_OUT,	2, 0, 0},
	{I_MT_XCHG,	K_MT_XCHG,	2, 0, 0},
	{I_MT_XIN,	K_MT_XIN,	2, 0, 0},
	{I_MT_XOUT,	K_MT_XOUT,	2, 0, 0},
	{I_MT_XXCHG,	K_MT_XXCHG,	2, 0, 0},
	{I_MT_DCLONE,	K_MT_DCLONE,	3, 1, 0},
	{I_MT_BIND,	K_MT_BIND,	3, 1, 0},
	{I_MT_RESIZE,	K_MT_RESIZE,	3, 1, 0},
	{-1,		-1,		0, 0, 0}
};
/*}}}*/
/*{{{  ETC specials that are kernel calls*/
/*
 *	as above, from the main loop of etc_to_rtl().  The semaphore and
 *	barrier operations are kernel calls in the multi-processor interface.
 */
static wkcall kcall_special[] = {
	{SEMCLAIM,	K_SEM_CLAIM,	1, 0, 0},
	{SEMRELEASE,	K_SEM_RELEASE,	1, 0, 0},
	{SEMINIT,	K_SEM_INIT,	1, 0, 0},
	{RESCHEDULE,	K_PAUSE,	0, 0, 0},
	{RMWSMAP,	K_RMWSMAP,	1, 0, 0},
	{MPPCLONE,	K_MPPCLONE,	1, 1, 0},
	{MPPSERIALISE,	K_MPPSERIALISE,	3, 0, 0},
	{MPPDESERIALISE, K_MPPDESERIALISE, 3, 0, 0},
	{FBARINIT,	K_FBAR_INIT,	1, 0, 0},
	{FBARSYNC,	K_FBAR_SYNC,	1, 0, 0},
	{FBARRESIGN,	K_FBAR_RESIGN,	2, 0, 0},
	{FBARENROLL,	K_FBAR_ENROLL,	2, 0, 0},
	{KILLCALL,	K_BX_KILL,	1, 1, 0},
	{DTRACE,	K_DTRACE,	2, 0, WK_KEEP},
	{-1,		-1,		0, 0, 0}
};
/*}}}*/
/*{{{  static wpass *find_pass (wpass *table, int ins)*/
static wpass *find_pass (wpass *table, int ins)
{
	int i;

	for (i = 0; table[i].macro; i++) {
		if (table[i].ins == ins) {
			return &(table[i]);
		}
	}
	return NULL;
}
/*}}}*/
/*{{{  static wkcall *find_kcall (wkcall *table, int ins)*/
static wkcall *find_kcall (wkcall *table, int ins)
{
	int i;

	for (i = 0; table[i].ins >= 0; i++) {
		if (table[i].ins == ins) {
			return &(table[i]);
		}
	}
	return NULL;
}
/*}}}*/
/*{{{  static int kcall_is_y (int call)*/
/*
 *	whether a kernel call is one that can end with another process running
 *	(entry points named Y_...) rather than one that always comes straight back (X_...)
 */
static int kcall_is_y (int call)
{
	kif_entrytype *entry = kif_entry (call);

	return (entry && entry->entrypoint && (entry->entrypoint[0] == 'Y'));
}
/*}}}*/
/*{{{  static int use_kcall (int call, int in, int out)*/
/*
 *	notes that the module calls a kernel entry, checking it against the kernel's table.
 *	returns 0 if it can be called, -1 if not
 */
static int use_kcall (int call, int in, int out)
{
	kif_entrytype *entry;

	if ((call < 0) || (call >= K_MAX_SUPPORTED) || !(entry = kif_entry (call)) || !entry->entrypoint) {
		wasm_error ("kernel call %d is not in the kernel interface table", call);
		return -1;
	}
	if (call != K_UNSUPPORTED) {
		if ((entry->input != in) || ((out >= 0) && (entry->output != out))) {
			wasm_error ("kernel call %s takes %d and gives %d values, the translator expected %d and %d",
					entry->entrypoint, entry->input, entry->output, in, out);
			return -1;
		}
	}
	kcall_used[call] = 1;
	return 0;
}
/*}}}*/
/*}}}*/

/*{{{  labels, data layout and control-flow components*/
/*{{{  static int is_code_item (witem *it)*/
/*
 *	whether an item is an instruction that executes (as opposed to a label, a directive or data)
 */
static int is_code_item (witem *it)
{
	switch (it->kind) {
	case WI_PRIM:
	case WI_SEC:
	case WI_XSTL:
	case WI_FUNCRESULTS:
	case WI_FUNCRETURN:
	case WI_REALRESULT:
	case WI_SLLIMM:
	case WI_SRLIMM:
	case WI_LOADLABELNAME:
	case WI_LOADCODEMAPNAME:
	case WI_J:
	case WI_CJ:
	case WI_CALL:
	case WI_LOADLABADDR:
	case WI_LOADLABDIFF:
	case WI_LEND:
	case WI_LEND3:
	case WI_LENDB:
	case WI_MOBILEINIT:
	case WI_LOADWSMAP:
	case WI_UNLOADWSMAP:
		return 1;
	case WI_SPECIAL:
		return ((it->a != CONTRSPLIT) && (it->a != CONTRJOIN) && (it->a != WIDENWORD));
	default:
		return 0;
	}
}
/*}}}*/
/*{{{  static int renamed_entry (int g)*/
/*
 *	A PROC whose body is nothing but a call of another PROC with its own
 *	parameters gets no code from the compiler: only its name, and a jump to
 *	the entry of the other one (by name).  No label is set for it either,
 *	so the label seen last belongs to whatever code came before.
 *
 *	Returns that jump (the item) if the exported name at item `g' is such a
 *	second name, else -1.
 */
static int renamed_entry (int g)
{
	int i;

	for (i = g + 1; i < nitems; i++) {
		witem *it = &(items[i]);

		if (it->kind == WI_JENTRY) {
			return i;
		}
		if (is_code_item (it)) {
			break;
		}
		switch (it->kind) {
		case WI_SETLAB:
		case WI_STUBNAME:
		case WI_GLOBNAME:
		case WI_GLOBNAMEEND:
		case WI_PROCENTRY:
		case WI_DATABYTES:
		case WI_END:
			return -1;
		default:
			break;
		}
	}
	return -1;
}
/*}}}*/
/*{{{  static int is_transparent_item (witem *it)*/
/*
 *	whether an item can stand between an instruction and "the label that follows it"
 */
static int is_transparent_item (witem *it)
{
	switch (it->kind) {
	case WI_LINE:
	case WI_COMMENT:
	case WI_MAGIC:
	case WI_SOURCEFILE:
	case WI_TSDEPTH:
	case WI_ALIGN:
	case WI_CODEMAP:
	case WI_MESSAGEBYTES:
	case WI_GLOBNAMEEND:
		return 1;
	case WI_SPECIAL:
		return ((it->a == CONTRSPLIT) || (it->a == CONTRJOIN) || (it->a == WIDENWORD));
	default:
		return 0;
	}
}
/*}}}*/
/*{{{  static int following_label (int idx)*/
/*
 *	the code label that immediately follows an item, -1 if there is none
 */
static int following_label (int idx)
{
	int j;

	for (j = idx + 1; (j < nitems) && is_transparent_item (&(items[j])); j++);
	if ((j < nitems) && (items[j].kind == WI_SETLAB) && (labels[items[j].a].kind == WL_CODE)) {
		return items[j].a;
	}
	return -1;
}
/*}}}*/
/*{{{  static int uf_find (int i)*/
static int uf_find (int i)
{
	int root = i;

	while (uf_parent[root] != root) {
		root = uf_parent[root];
	}
	while (uf_parent[i] != root) {
		int next = uf_parent[i];

		uf_parent[i] = root;
		i = next;
	}
	return root;
}
/*}}}*/
/*{{{  static void uf_union (int i, int j)*/
/*
 *	joins two components; the representative is always the earlier item
 */
static void uf_union (int i, int j)
{
	int ri = uf_find (i);
	int rj = uf_find (j);

	if (ri < rj) {
		uf_parent[rj] = ri;
	} else if (rj < ri) {
		uf_parent[ri] = rj;
	}
	return;
}
/*}}}*/
/*{{{  static void add_fixup (int doff, int label)*/
static void add_fixup (int doff, int label)
{
	if (nfixups == maxfixups) {
		int newmax = maxfixups ? (maxfixups * 2) : 32;

		fixups = (wfixup *)srealloc (fixups, maxfixups * sizeof (wfixup), newmax * sizeof (wfixup));
		maxfixups = newmax;
	}
	fixups[nfixups].doff = doff;
	fixups[nfixups].label = label;
	nfixups++;
	return;
}
/*}}}*/
/*{{{  static void classify_labels (void)*/
/*
 *	decides what each label is (code, data or the stub of an external), lays the
 *	data out in one block and collects the exported names.
 *
 *	A label is a data label if data follows it and the stub of an external if a
 *	stub name follows it.  Data keeps the order and the alignment it has in the
 *	ETC stream; code that lies between two pieces of data natively does not here,
 *	which nothing can observe except by subtracting unrelated addresses.
 */
static void classify_labels (void)
{
	int i, j;
	int doff = 0;
	int lastlab = -1;
	int typedesc = 0;
	int pf_cur = 0, pf_max = 0;
	int *pfix = NULL;		/* pending fixups: offset, label pairs */
	int curglobal = -1;

	data_align = 3;
	for (i = 0; i < nitems; i++) {
		witem *it = &(items[i]);

		switch (it->kind) {
			/*{{{  WI_SETLAB*/
		case WI_SETLAB:
			{
				wlabel *lab = &(labels[it->a]);

				if (lab->item >= 0) {
					wasm_error ("label L%d is set more than once", it->a);
					break;
				}
				lab->item = i;
				for (j = i + 1; j < nitems; j++) {
					int k = items[j].kind;

					if ((k != WI_LINE) && (k != WI_COMMENT) && (k != WI_MAGIC) && (k != WI_SOURCEFILE) && (k != WI_ALIGN) && (k != WI_SETLAB)) {
						break;
					}
				}
				if ((j < nitems) && (items[j].kind == WI_DATABYTES)) {
					lab->kind = WL_DATA;
					lab->doff = doff;
				} else if ((j < nitems) && (items[j].kind == WI_STUBNAME)) {
					lab->kind = WL_STUB;
					lab->ext = find_ext (items[j].str, items[j].slen);
				} else {
					lab->kind = WL_CODE;
				}
				lastlab = it->a;
			}
			break;
			/*}}}*/
			/*{{{  WI_ALIGN*/
		case WI_ALIGN:
			if ((it->a < 0) || (it->a > 12)) {
				wasm_error ("alignment to 2^%d bytes is not supported", it->a);
				break;
			}
			doff = (doff + ((1 << it->a) - 1)) & ~((1 << it->a) - 1);
			if (it->a > data_align) {
				data_align = it->a;
			}
			break;
			/*}}}*/
			/*{{{  WI_DATABYTES*/
		case WI_DATABYTES:
			it->a = doff;
			if (typedesc) {
				/* the type description that the fixups collected so far belong to */
				for (j = 0; j < pf_cur; j += 2) {
					if ((pfix[j] < 0) || ((pfix[j] + WASM_WORD_BYTES) > it->slen)) {
						wasm_error ("fixup at offset %d is outside its %d bytes of data", pfix[j], it->slen);
					} else {
						add_fixup (doff + pfix[j], pfix[j + 1]);
					}
				}
				typedesc = 0;
				pf_cur = 0;
			}
			doff += it->slen;
			break;
			/*}}}*/
			/*{{{  WI_MAGIC*/
		case WI_MAGIC:
			if (it->a == WM_TYPEDESC) {
				typedesc = 1;
				pf_cur = 0;
			} else if ((it->a == WM_FIXUP) && it->ivals) {
				if ((pf_cur + 2) > pf_max) {
					int newmax = pf_max ? (pf_max * 2) : 32;

					pfix = (int *)srealloc (pfix, pf_max * sizeof (int), newmax * sizeof (int));
					pf_max = newmax;
				}
				pfix[pf_cur++] = it->ivals[1];
				pfix[pf_cur++] = it->ivals[2];
			}
			break;
			/*}}}*/
			/*{{{  WI_GLOBNAME*/
		case WI_GLOBNAME:
			j = renamed_entry (i);
			if ((j < 0) && (lastlab < 0)) {
				wasm_error ("exported name %.*s has no label", it->slen, it->str);
				break;
			}
			if (nglobals == maxglobals) {
				int newmax = maxglobals ? (maxglobals * 2) : 32;

				globals = (wglobal *)srealloc (globals, maxglobals * sizeof (wglobal), newmax * sizeof (wglobal));
				maxglobals = newmax;
			}
			globals[nglobals].item = i;
			/* a second name gets the label (or the external) of the PROC it renames below */
			globals[nglobals].label = (j < 0) ? lastlab : -1;
			globals[nglobals].rename = j;
			globals[nglobals].ext = -1;
			globals[nglobals].cname = mangle_name (it->str, it->slen, 1, &(globals[nglobals].lname));
			globals[nglobals].ws = 0;
			globals[nglobals].vs = 0;
			globals[nglobals].ms = 0;
			globals[nglobals].havesizes = 0;
			globals[nglobals].func = -1;
			globals[nglobals].wrapper = 0;
			it->aux = nglobals;
			curglobal = nglobals;
			nglobals++;
			break;
			/*}}}*/
			/*{{{  WI_SETWS, WI_SETVS, WI_SETMS*/
		case WI_SETWS:
			mod_ws = it->a;
			if (curglobal >= 0) {
				globals[curglobal].ws = it->a;
				globals[curglobal].havesizes = 1;
			}
			break;
		case WI_SETVS:
			mod_vs = it->a;
			if (curglobal >= 0) {
				globals[curglobal].vs = it->a;
			}
			break;
		case WI_SETMS:
			mod_ms = it->a;
			if (curglobal >= 0) {
				globals[curglobal].ms = it->a;
			}
			break;
			/*}}}*/
		default:
			break;
		}
	}
	data_size = doff;
	if (pfix) {
		sfree (pfix);
	}
	/*
	 * a second name is a name of the code of the PROC it renames: one of
	 * this module (which comes before it, and may be a second name itself),
	 * or else one of another module
	 */
	for (i = 0; i < nglobals; i++) {
		witem *jit;
		char *cname;

		if (globals[i].rename < 0) {
			continue;
		}
		jit = &(items[globals[i].rename]);
		cname = mangle_name (jit->str, jit->slen, 1, NULL);
		for (j = 0; (j < i) && strcmp (globals[j].cname, cname); j++);
		sfree (cname);
		if (j < i) {
			globals[i].label = globals[j].label;
			globals[i].ext = globals[j].ext;
		} else {
			j = find_ext (jit->str, jit->slen);
			if (exts[j].kind != WX_OCCAM) {
				wasm_error ("%s is not occam code: %s cannot be another name of it", exts[j].name, globals[i].cname);
				globals[i].rename = -1;
				continue;
			}
			exts[j].used = 1;
			globals[i].ext = j;
		}
	}
	/* a global label must be code */
	for (i = 0; i < nglobals; i++) {
		if ((globals[i].label >= 0) && (labels[globals[i].label].kind != WL_CODE)) {
			wasm_error ("exported name %s is not the name of code", globals[i].cname);
		}
	}
	/* the fixups of one piece of data arrive in any order; the data is emitted front to back */
	for (i = 1; i < nfixups; i++) {
		wfixup tmp = fixups[i];

		for (j = i; (j > 0) && (fixups[j - 1].doff > tmp.doff); j--) {
			fixups[j] = fixups[j - 1];
		}
		fixups[j] = tmp;
	}
	for (i = 1; i < nfixups; i++) {
		if (fixups[i].doff < (fixups[i - 1].doff + WASM_WORD_BYTES)) {
			wasm_error ("overlapping fixups in data at offsets %d and %d", fixups[i - 1].doff, fixups[i].doff);
		}
	}
	return;
}
/*}}}*/
/*{{{  static int item_terminates (witem *it)*/
/*
 *	whether control never passes from an instruction to the one after it
 */
static int item_terminates (witem *it)
{
	switch (it->kind) {
	case WI_J:
		return 1;
	case WI_SEC:
		switch (it->a) {
		case I_RET:
		case I_ENDP:
		case I_MRELEASEP:
		case I_PROC_END:
		case I_SETERR:
			return 1;
		}
		return 0;
	default:
		return 0;
	}
}
/*}}}*/
/*{{{  static void find_components (void)*/
/*
 *	finds the connected pieces of the control-flow graph: instructions joined by
 *	falling through, jumps, conditional jumps, loop ends, jump tables and the
 *	guard tests of pre-enabled ALTs.  Each piece that can be entered becomes one
 *	C function.  Calls and uses of the address of a label join nothing: those go
 *	through label descriptors.
 *
 *	Also done here, because it is where the neighbours of an instruction are
 *	looked at: jump-table entries are marked, and the ".MAGIC" comments that
 *	change the next ENBx3 or loop end are attached to that instruction.
 */
static void find_components (void)
{
	int i, j;
	int terminated = 1;		/* nothing falls into the first label of a module */
	int intable = 0, tablehead = -1;
	int magic_preenable = 0, magic_unused = 0;
	int prevcode = -1;		/* previous instruction in the same run of code */

	uf_parent = (int *)smalloc ((nitems + 1) * sizeof (int));
	for (i = 0; i < nitems; i++) {
		uf_parent[i] = i;
	}
	for (i = 0; i < nitems; i++) {
		witem *it = &(items[i]);

		if (it->kind == WI_SETLAB) {
			wlabel *lab = &(labels[it->a]);

			if ((lab->kind == WL_CODE) && !terminated && (i > 0)) {
				uf_union (i, i - 1);
			}
			terminated = (lab->kind != WL_CODE);
			intable = 0;
			prevcode = -1;
			continue;
		}
		if (i > 0) {
			uf_union (i, i - 1);
		}
		if (it->kind == WI_MAGIC) {
			if (it->a == WM_PREENABLE) {
				magic_preenable = 1;
			} else if (it->a == WM_UNUSED_LOOPVAR) {
				magic_unused = 1;
			}
		}
		if ((it->kind == WI_STUBNAME) || (it->kind == WI_JENTRY) || (it->kind == WI_END)) {
			terminated = 1;
			continue;
		}
		if (!is_code_item (it)) {
			continue;
		}
		if (intable) {
			if (it->kind == WI_J) {
				it->flags |= WF_TABLEJUMP;
				it->aux = items[tablehead].aux++;
			} else {
				intable = 0;
			}
		}
		terminated = item_terminates (it);
		if (terminated) {
			it->flags |= WF_TERM;
		}
		switch (it->kind) {
		case WI_J:
		case WI_CJ:
			j = labels[it->a].item;
			if ((j >= 0) && (labels[it->a].kind == WL_CODE)) {
				uf_union (i, j);
			}
			break;
		case WI_LEND:
			if (magic_unused) {
				magic_unused = 0;
				it->flags |= WF_UNUSEDLOOP;
			}
			/* fall through */
		case WI_LEND3:
		case WI_LENDB:
			j = labels[it->c].item;
			if ((j >= 0) && (labels[it->c].kind == WL_CODE)) {
				uf_union (i, j);
			}
			break;
		case WI_SPECIAL:
			if (it->a == STARTTABLE) {
				intable = 1;
				tablehead = i;
				it->aux = 0;		/* counts the entries */
			}
			break;
		case WI_SEC:
			if (((it->a == I_ENBC3) || (it->a == I_ENBT3) || (it->a == I_ENBS3)) && magic_preenable) {
				magic_preenable = 0;
				it->flags |= WF_PREENABLE;
				/* if the address of the guarded process was loaded just before, the test can jump there itself */
				if ((prevcode >= 0) && (items[prevcode].kind == WI_LOADLABADDR)) {
					int lab = items[prevcode].a;

					j = labels[lab].item;
					if ((j >= 0) && (labels[lab].kind == WL_CODE)) {
						it->aux = lab;
						uf_union (i, j);
					}
				}
			}
			break;
		default:
			break;
		}
		prevcode = i;
	}
	return;
}
/*}}}*/
/*}}}*/

/*{{{  the linear pass: stack depth, code addresses, checks*/
/*{{{  the static account of the evaluation stack*/
/*
 *	This repeats, instruction by instruction, what tstack.c does for the
 *	other back ends, because the depth it arrives at decides how many
 *	registers a CALL stores.  It follows the instructions in the order they
 *	are in the file, not along the paths of the program: the compiler says
 *	where that would be wrong (".TSDEPTH").
 */
typedef struct TAG_wstack {
	int ts;			/* depth of the integer stack */
	int old_ts;		/* its depth before the current instruction */
	int a, b, c, d;		/* whether each register holds a value (d: the entry pushed out of c) */
	int fs;			/* depth of the floating-point stack */
} wstack;

static wstack ms;
static int ms_keep4, ms_back4;			/* what the current instruction does with the fourth stack entry (see witem) */
static int mp_line, mp_file, mp_proc;		/* source position of the current instruction */
static int mp_fline, mp_ffile, mp_fproc;	/* same, of the last floating-point operation */
static int n_ticks, n_noticks;			/* scheduling points put in, and left out because a stack was not empty */

/*{{{  static void ms_undefine (void)*/
static void ms_undefine (void)
{
	ms.a = ms.b = ms.c = ms.d = 0;
	ms.ts = 0;
	ms.fs = 0;
	return;
}
/*}}}*/
/*{{{  static void ms_pop (void)*/
static void ms_pop (void)
{
	ms.a = ms.b;
	ms.b = ms.c;
	ms.c = ms.d;
	ms.d = 0;
	return;
}
/*}}}*/
/*{{{  static void ms_push (void)*/
static void ms_push (void)
{
	if (ms.old_ts > 2) {
		switch (ms.old_ts - 2) {
		case 1:
			ms.d = ms.c;
			ms.c = 0;
			break;
		case 2:
			ms.b = ms.c = ms.d = 0;
			break;
		case 3:
			ms.a = ms.b = ms.c = ms.d = 0;
			break;
		}
		ms.ts = 2;
	}
	ms.c = ms.b;
	ms.b = ms.a;
	ms.a = 1;
	return;
}
/*}}}*/
/*{{{  static void ms_apply (int diff)*/
/*
 *	applies an entry of the stack-adjustment tables (see tstack_setprim())
 */
static void ms_apply (int diff)
{
	int i;

	if (diff >= 16) {
		ms_undefine ();
		for (i = 0; i < (diff - 16); i++) {
			ms_push ();
		}
		ms.ts = diff - 16;
	} else if (diff < 0) {
		int effective = ms.ts + (ms.d ? 1 : 0);
		int fourth = ms.d;

		for (i = 0; i < (-diff); i++) {
			ms_pop ();
		}
		ms.ts = effective + diff;
		if (fourth && (diff >= -3)) {
			/* the entry that was pushed out of Creg is back in a register */
			ms_back4 = 4 + diff;
		}
	} else if (diff) {
		for (i = 0; i < diff; i++) {
			ms_push ();
		}
		ms.ts = ms.old_ts + diff;
		if ((ms.old_ts == 3) && (diff <= 3) && ms.d) {
			/* a register that holds a value drops off the end: Creg for one push */
			ms_keep4 = 4 - diff;
		}
	}
	return;
}
/*}}}*/
/*{{{  static void ms_results (int n)*/
/*
 *	the stack after something that leaves `n' results on it
 */
static void ms_results (int n)
{
	int fs = ms.fs;

	ms_undefine ();
	ms.fs = fs;
	ms.ts = n;
	ms.a = (n > 0);
	ms.b = (n > 1);
	ms.c = (n > 2);
	return;
}
/*}}}*/
/*{{{  static void ms_fp (int diff)*/
static void ms_fp (int diff)
{
	ms.fs += diff;
	if (ms.fs < 0) {
		ms.fs = 0;
	} else if (ms.fs > 3) {
		ms.fs = 3;
	}
	return;
}
/*}}}*/
/*}}}*/
/*{{{  static int label_desc (int lab)*/
/*
 *	the descriptor of a label used as a code address (made if it has none yet); -1 if it has no code address
 */
static int label_desc (int lab)
{
	wlabel *l = &(labels[lab]);

	switch (l->kind) {
	case WL_CODE:
		if (l->desc < 0) {
			l->desc = new_desc (WD_LABEL, lab, l->item);
		}
		l->used = 1;
		return l->desc;
	case WL_STUB:
		if (exts[l->ext].kind == WX_OCCAM) {
			return ext_desc (l->ext);
		}
		wasm_error ("%s is not occam code: its address cannot be used as a code address", exts[l->ext].name);
		return -1;
	case WL_DATA:
		wasm_error ("label L%d is data, but is used as a code address", lab);
		return -1;
	default:
		wasm_error ("label L%d is used but never set", lab);
		return -1;
	}
}
/*}}}*/
/*{{{  static int goto_label (int lab, const char *what)*/
/*
 *	notes that something jumps to a label; returns 0 if it can, -1 if not
 */
static int goto_label (int lab, const char *what)
{
	if (labels[lab].kind != WL_CODE) {
		if (labels[lab].kind == WL_UNSET) {
			wasm_error ("label L%d is used but never set", lab);
		} else {
			wasm_error ("%s to L%d, which is not a label in code", what, lab);
		}
		return -1;
	}
	labels[lab].used = 1;
	return 0;
}
/*}}}*/
/*{{{  static int address_label (int lab)*/
/*
 *	notes that the address of a label is taken as a number (code or data); returns 0 if it has one
 */
static int address_label (int lab)
{
	if (labels[lab].kind == WL_DATA) {
		return 0;
	}
	return (label_desc (lab) < 0) ? -1 : 0;
}
/*}}}*/
/*{{{  static int cont_after (int idx, int needlabel, const char *what)*/
/*
 *	the descriptor of the code address "after instruction idx": that of the label
 *	which follows it if there is one, else of a label of our own.
 *	Where the kernel does arithmetic on the address it is given (it adds a
 *	difference of two labels, one of which is the one after the instruction) it
 *	has to be a label of the program.
 */
static int cont_after (int idx, int needlabel, const char *what)
{
	int lab = following_label (idx);

	if (lab >= 0) {
		return label_desc (lab);
	}
	if (needlabel) {
		wasm_error ("%s is not followed by a label, from which the address it uses could be worked out", what);
		return -1;
	}
	return new_desc (WD_INTERNAL, n_internals++, idx);
}
/*}}}*/
/*{{{  static int next_code_item (int idx)*/
/*
 *	the next instruction after an item with nothing but comments and the like between, -1 if none
 */
static int next_code_item (int idx)
{
	int j;

	for (j = idx + 1; (j < nitems) && is_transparent_item (&(items[j])); j++);
	if ((j < nitems) && is_code_item (&(items[j]))) {
		return j;
	}
	return -1;
}
/*}}}*/
/*{{{  static void model_tick (witem *it, int label)*/
/*
 *	decides whether a jump back (or a loop end) is a scheduling point.  Something
 *	has to be: processes are not pre-empted, so a loop that never calls the kernel
 *	would keep every other process waiting.  The process may be descheduled
 *	there and is then resumed at the label the jump goes to, with the evaluation
 *	stacks lost: so only where both are known to be empty.
 */
static void model_tick (witem *it, int label)
{
	if ((it->depth == 0) && (ms.fs == 0)) {
		it->cont = label_desc (label);
		if (it->cont >= 0) {
			it->flags |= WF_TICK;
			n_ticks++;
			if (options.pause_at_loopend) {
				use_kcall (K_PAUSE, 0, 0);
			}
		}
	} else {
		n_noticks++;
	}
	return;
}
/*}}}*/
/*{{{  static void model_kcall (int idx, wkcall *k, int diffvalid, int diff, const char *name)*/
/*
 *	an instruction that is a kernel call
 */
static void model_kcall (int idx, wkcall *k, int diffvalid, int diff, const char *name)
{
	witem *it = &(items[idx]);
	int call = k->call;

	if ((k->flags & WK_DYNMEM) && options.disable_dynmem) {
		wasm_error ("dynamic memory support is disabled (%s)", name);
		return;
	}
	if (use_kcall (call, k->in, k->out) < 0) {
		return;
	}
	it->aux = call;
	/* what leaves the stack: the inputs, unless the tables of the other back ends know better */
	it->aux2 = (k->flags & WK_KEEP) ? 0 : k->in;
	if (diffvalid && !k->out && (diff <= 0) && (diff >= -3) && !(k->flags & WK_KEEP)) {
		it->aux2 = -diff;
	}
	if (call == K_UNSUPPORTED) {
		/* this kernel does not have it: the call reports that when it is reached */
		return;
	}
	if (kcall_is_y (call) && !(k->flags & WK_NORETURN)) {
		it->cont = cont_after (idx, (k->flags & WK_NEEDLABEL), name);
	}
	if (k->out > 0) {
		ms_results (ms.old_ts - k->in + k->out);
	}
	if (k->flags & WK_UNDEFINE) {
		ms_undefine ();
	}
	return;
}
/*}}}*/
/*{{{  static void model_extcall (int idx, int ext, int viacall)*/
/*
 *	a call of something that is not occam, through CALL (viacall) or GCALL
 */
static void model_extcall (int idx, int ext, int viacall)
{
	witem *it = &(items[idx]);
	wext *x = &(exts[ext]);

	it->aux2 = ext;
	x->used = 1;
	switch (x->kind) {
	case WX_C:
		/* C.ccsp.suspendproc is followed by the kernel call that suspends the process */
		if ((x->nlen == 18) && !memcmp (x->name, "C.ccsp.suspendproc", 18)) {
			if (use_kcall (K_DYNPROC_SUSPEND, 1, 0) == 0) {
				it->cont = new_desc (WD_INTERNAL, n_internals++, idx);
			}
		}
		break;
	case WX_B:
		if (use_kcall (K_B_DISPATCH, 2, 0) == 0) {
			it->cont = new_desc (WD_INTERNAL, n_internals++, idx);
		}
		break;
	case WX_BX:
		if (use_kcall (K_BX_DISPATCH, 2, 0) == 0) {
			it->cont = new_desc (WD_INTERNAL, n_internals++, idx);
		}
		break;
	default:
		/* CIF processes need a C stack of their own; KR. calls hand the workspace to the loader of dynamic processes */
		wasm_error ("%s cannot be called from code for this target", x->name);
		break;
	}
	return;
}
/*}}}*/
/*{{{  static void model_secondary (int idx, int lastcode)*/
static void model_secondary (int idx, int lastcode)
{
	witem *it = &(items[idx]);
	int sec = it->a;
	int diff = 0;
	int diffvalid = tstack_secdiff (sec, &diff);
	wpass *p;
	wkcall *k;

	if ((p = find_pass (pass_secondary, sec)) != NULL) {
		/*{{{  an instruction that only computes*/
		if (diffvalid) {
			ms_apply (diff);
		}
		ms_fp (p->fpdiff);
		if (p->flags & WP_CTOFP) {
			mp_fline = mp_line;
			mp_ffile = mp_file;
			mp_fproc = mp_proc;
		}
		/*}}}*/
	} else if ((k = find_kcall (kcall_secondary, sec)) != NULL) {
		/*{{{  a kernel call*/
		if (diffvalid) {
			ms_apply (diff);
		}
		if ((it->flags & WF_PREENABLE) && ((sec == I_ENBC3) || (sec == I_ENBT3) || (sec == I_ENBS3))) {
			/* the guard is tested in line: if it is ready, control goes to the process whose address is in Areg */
			if (it->aux >= 0) {
				goto_label (it->aux, "pre-enabling jump");
			}
		} else {
			it->aux = -1;
			model_kcall (idx, k, diffvalid, diff, secondary_name (sec));
		}
		/*}}}*/
	} else {
		switch (sec) {
			/*{{{  I_RET, I_SETERR, I_LDINF -- nothing to work out*/
		case I_RET:
		case I_SETERR:
		case I_LDINF:
			break;
			/*}}}*/
			/*{{{  I_CFLERR -- clears a flag that this target does not have*/
		case I_CFLERR:
			it->flags |= WF_NOCODE;
			break;
			/*}}}*/
			/*{{{  I_STOPERR*/
		case I_STOPERR:
			if (options.disable_checking && !(options.debug_options & DEBUG_OVERFLOW)) {
				it->flags |= WF_NOCODE;
			}
			break;
			/*}}}*/
			/*{{{  I_GCALL*/
		case I_GCALL:
			if ((lastcode >= 0) && (items[lastcode].kind == WI_LOADLABADDR) && (items[lastcode].aux2 >= 0)) {
				/* the address just loaded was that of something that is not occam: this is a call of it */
				model_extcall (idx, items[lastcode].aux2, 0);
			} else {
				it->cont = cont_after (idx, 0, "GCALL");
			}
			break;
			/*}}}*/
			/*{{{  I_LDPI*/
		case I_LDPI:
			it->cont = cont_after (idx, 1, "LDPI");
			break;
			/*}}}*/
			/*{{{  I_PROC_PARAM*/
		case I_PROC_PARAM:
			break;
			/*}}}*/
		default:
			wasm_error ("instruction %s is not supported for this target", secondary_name (sec));
			/* keep the depth right for what follows */
			if (diffvalid) {
				ms_apply (diff);
			}
			return;
		}
		if (diffvalid) {
			ms_apply (diff);
		}
		if (sec == I_PROC_PARAM) {
			ms_undefine ();
		}
	}
	return;
}
/*}}}*/
/*{{{  static void model_special (int idx)*/
static void model_special (int idx)
{
	witem *it = &(items[idx]);
	wpass *p;
	wkcall *k;
	int j;

	if ((p = find_pass (pass_special, it->a)) != NULL) {
		/*{{{  specials that only compute*/
		switch (it->a) {
		case NOTPROCESS:
			ms_apply (tstack_primdiff (I_LDC));
			break;
		case I64TOREAL:
			/* the directive after it says which type is wanted */
			it->aux = 0;
			j = next_code_item (idx);
			if ((j >= 0) && (items[j].kind == WI_REALRESULT)) {
				it->aux = items[j].a;
				items[j].flags |= WF_ABSORBED;
			}
			ms_apply (-1);
			break;
		default:
			break;
		}
		ms_fp (p->fpdiff);
		if (p->flags & WP_CTOFP) {
			mp_fline = mp_line;
			mp_ffile = mp_file;
			mp_fproc = mp_proc;
		}
		/*}}}*/
	} else if ((k = find_kcall (kcall_special, it->a)) != NULL) {
		/*{{{  specials that are kernel calls*/
		model_kcall (idx, k, 0, 0, "ETC special");
		if (!k->out && !(k->flags & WK_KEEP)) {
			ms_apply (-(k->in));
		}
		/*}}}*/
	} else {
		switch (it->a) {
			/*{{{  STARTTABLE -- the jumps that follow are the table*/
		case STARTTABLE:
			if (it->aux <= 0) {
				wasm_error ("jump table without entries");
			}
			break;
			/*}}}*/
			/*{{{  CONTRSPLIT, CONTRJOIN, WIDENWORD -- nothing to do on a 32-bit target*/
		case CONTRSPLIT:
		case CONTRJOIN:
		case WIDENWORD:
			it->flags |= WF_NOCODE;
			break;
			/*}}}*/
			/*{{{  LOADCODEMAP -- there are no code maps: loads 0*/
		case LOADCODEMAP:
			ms_apply (tstack_primdiff (I_LDC));
			break;
			/*}}}*/
		default:
			wasm_error ("ETC special %d is not supported for this target", it->a);
			break;
		}
	}
	return;
}
/*}}}*/
/*{{{  static void model_tcoff (witem *it)*/
/*
 *	looks at a TCOFF record: the descriptor of the top-level PROC says which channels it wants
 *	(as the code for ETCL6 in etc_to_rtl() does)
 */
static void model_tcoff (witem *it)
{
	char *pname = it->str;
	int tcoff_len = it->slen;
	char *ch;
	int pidx = 0, psidx;
	int failed = 1;
	int cdspecs = 0;

	if ((it->a != DESCRIPTOR_TAG) || !jentry_name || options.not_main_module) {
		return;
	}
	while ((pidx < (tcoff_len - 7)) && strncmp (pname, "PROC", 4)) {
		pidx++, pname++;
	}
	if ((pidx < (tcoff_len - 7)) && !strncmp (pname, "PROC", 4)) {
		pidx += 4;
		pname += 4;
		failed = 0;
	}
	while ((pidx < (tcoff_len - 3)) && (*pname == ' ')) {
		pidx++, pname++;
	}
	for (psidx = pidx, ch = pname; (pidx < (tcoff_len - 3)) && (*ch != ' ') && (*ch != '('); ch++) {
		pidx++;
	}
	if (!failed && !strncmp (jentry_name, pname, (pidx - psidx)) && ((int)strlen (jentry_name) == (pidx - psidx))) {
		int tlp_type = check_top_level_process_signature (NULL, pname, tcoff_len - psidx, &cdspecs);

		if (options.tlp_interface != TLP_INVALID) {
			if ((tlp_type != TLP_INVALID) && (tlp_type != options.tlp_interface)) {
				fprintf (stderr, "%s: warning: specified top-level process interface does not match detected interface.\n", progname);
			}
			tlp_type = options.tlp_interface;
		}
		if (tlp_type == TLP_INVALID) {
			fprintf (stderr, "%s: fatal: top-level process does not have required process signature/usage.\n", progname);
			fprintf (stderr, "Should be something like:\n");
			fprintf (stderr, "    PROC %s (CHAN BYTE kyb%s, scr%s, err%s)\n", jentry_name,
				cdspecs ? "?" : "", cdspecs ? "!" : "", cdspecs ? "!" : "");
			n_errors++;
		} else {
			tlp_iface = tlp_type;
		}
	}
	return;
}
/*}}}*/
/*{{{  static void model_pass (void)*/
/*
 *	goes through the instructions once, in file order
 */
static void model_pass (void)
{
	int i, j;
	int magic_unchecked = 0;
	int lastcode = -1;		/* the instruction before this one, -1 after a label */
	int aftercall = 0;		/* only result directives since a call */

	memset (&ms, 0, sizeof (ms));
	mp_line = mp_file = mp_proc = -1;
	mp_fline = mp_ffile = mp_fproc = -1;
	n_ticks = n_noticks = 0;
	/* the entries of exported PROCs are code addresses that other modules use */
	for (i = 0; i < nglobals; i++) {
		if ((globals[i].label >= 0) && (labels[globals[i].label].kind == WL_CODE)) {
			label_desc (globals[i].label);
			items[labels[globals[i].label].item].flags |= WF_GLOBAL;
		}
	}
	for (i = 0; i < nitems; i++) {
		witem *it = &(items[i]);
		wpass *p;

		it->depth = ms.ts;
		ms.old_ts = ms.ts;
		ms_keep4 = ms_back4 = 0;
		it->line = err_line = mp_line;
		it->file = err_file = mp_file;
		it->proc = mp_proc;
		switch (it->kind) {
			/*{{{  WI_PRIM*/
		case WI_PRIM:
			p = find_pass (pass_primary, it->a);
			if (!p) {
				wasm_error ("unexpected primary instruction in ETC (%s)", primary_name (it->a, it->b));
				break;
			}
			if (!it->b && ((it->a == I_LDNLP) || (it->a == I_AJW) || (it->a == I_ADC))) {
				it->flags |= WF_NOCODE;
				break;
			}
			ms_apply (tstack_primdiff (it->a));
			if ((it->a == I_ADC) && magic_unchecked) {
				it->flags |= WF_UNCHECKED;
				magic_unchecked = 0;
			}
			break;
			/*}}}*/
			/*{{{  WI_SEC*/
		case WI_SEC:
			model_secondary (i, lastcode);
			break;
			/*}}}*/
			/*{{{  WI_SPECIAL*/
		case WI_SPECIAL:
			model_special (i);
			break;
			/*}}}*/
			/*{{{  WI_TSDEPTH*/
		case WI_TSDEPTH:
			{
				int n = it->a;

				if (n >= 4) {
					while (n > 3) {
						if (!ms.d) {
							fprintf (stderr, "%s: warning: register lost from stack.\n", progname);
						}
						n--;
					}
				} else if (n >= 1) {
					if (ms.old_ts != (n + 1)) {
						fprintf (stderr, "%s: warning: TSDEPTH experiencing stack problem (old depth was %d, expected it to be %d)..\n",
								progname, ms.old_ts, (n + 1));
					}
					if (n == 1) {
						ms.b = ms.c = 0;
					} else if (n == 2) {
						ms.c = 0;
					} else {
						fprintf (stderr, "%s: warning: TSDEPTH experiencing stack problem..\n", progname);
					}
				} else if (n == 0) {
					ms.a = 0;
				}
				if (n < 0) {
					n = 0;
				}
				ms.ts = n;
			}
			break;
			/*}}}*/
			/*{{{  WI_FUNCRESULTS, WI_FUNCRETURN*/
		case WI_FUNCRESULTS:
			if ((it->a < 0) || (it->a > 3)) {
				wasm_error ("FUNCTION with %d results in registers", it->a);
				break;
			}
			ms.ts = it->a;
			break;
		case WI_FUNCRETURN:
			if ((it->a < 0) || (it->a > 3)) {
				wasm_error ("FUNCTION with %d results in registers", it->a);
				break;
			}
			ms.fs = 0;
			break;
			/*}}}*/
			/*{{{  WI_REALRESULT*/
		case WI_REALRESULT:
			if (!(it->flags & WF_ABSORBED) && aftercall) {
				/* the REAL result of the FUNCTION just called */
				it->flags |= WF_AFTERCALL;
			}
			ms.fs = 1;
			break;
			/*}}}*/
			/*{{{  WI_SLLIMM, WI_SRLIMM*/
		case WI_SLLIMM:
		case WI_SRLIMM:
			break;
			/*}}}*/
			/*{{{  WI_XSTL*/
		case WI_XSTL:
			break;
			/*}}}*/
			/*{{{  WI_LINE, WI_SOURCEFILE, WI_PROCENTRY*/
		case WI_LINE:
			mp_line = it->a;
			break;
		case WI_SOURCEFILE:
			mp_file = find_string (&file_list, &file_cur, &file_max, it->str, it->slen);
			break;
		case WI_PROCENTRY:
			mp_proc = find_string (&proc_list, &proc_cur, &proc_max, it->str, it->slen);
			it->aux = mp_proc;
			ms.ts = 0;
			ms.fs = 0;
			/* the start of a PROC is a scheduling point too (recursion is a loop without a jump back) */
			it->cont = new_desc (WD_INTERNAL, n_internals++, i);
			it->flags |= WF_TICK;
			n_ticks++;
			if (options.debug_options & DEBUG_DTRACES) {
				use_kcall (K_DTRACE, 2, 0);
			}
			break;
			/*}}}*/
			/*{{{  WI_MAGIC*/
		case WI_MAGIC:
			switch (it->a) {
			case WM_UNCHECKED:
				magic_unchecked = 1;
				break;
			case WM_DYNCALL:
				/*{{{  this module provides the record that describes one of its PROCs to dynamic calls*/
				if (it->ivals) {
					char *rname = (char *)smalloc (it->c + 5);

					memcpy (rname, "DCR_", 4);
					memcpy (rname + 4, it->str + it->b, it->c);
					rname[it->c + 4] = '\0';
					j = find_ext (rname, it->c + 4);
					sfree (rname);
					exts[j].used = 1;
					it->aux = j;
					/* the PROC is found by its name: one of this module's, or else (as the other back ends leave it to the linker) another module's */
					rname = mangle_name (it->str + it->b, it->c, 1, NULL);
					for (j = 0; (j < nglobals) && strcmp (globals[j].cname, rname); j++);
					sfree (rname);
					if ((j < nglobals) && (globals[j].label >= 0)) {
						it->aux2 = label_desc (globals[j].label);
					} else if ((j < nglobals) && (globals[j].ext >= 0)) {
						/* a second name of a PROC of another module */
						it->aux2 = ext_desc (globals[j].ext);
					} else {
						j = find_ext (it->str + it->b, it->c);
						if (exts[j].kind == WX_OCCAM) {
							it->aux2 = ext_desc (j);
						} else {
							wasm_error ("%s is not occam code: it cannot be called dynamically", exts[j].name);
						}
					}
				}
				/*}}}*/
				break;
			case WM_IOSPACE:
			case WM_MAINDYNCALL:
				wasm_error ("\".MAGIC %.*s\" is not supported for this target", it->slen, it->str);
				break;
			case WM_UNKNOWN:
				fprintf (stderr, "%s: warning: unknown magic: %.*s\n", progname, it->slen, it->str);
				break;
			default:
				break;
			}
			break;
			/*}}}*/
			/*{{{  WI_J*/
		case WI_J:
			if (it->flags & WF_TABLEJUMP) {
				goto_label (it->a, "jump table entry");
			} else if ((labels[it->a].kind == WL_STUB) && (exts[labels[it->a].ext].kind == WX_OCCAM)) {
				/* a jump to a PROC of another module */
				it->aux2 = ext_desc (labels[it->a].ext);
			} else if (goto_label (it->a, "jump") == 0) {
				if (labels[it->a].item < i) {
					model_tick (it, it->a);
				}
			}
			ms_apply (tstack_primdiff (I_J));
			break;
			/*}}}*/
			/*{{{  WI_CJ*/
		case WI_CJ:
			goto_label (it->a, "conditional jump");
			ms_apply (tstack_primdiff (I_CJ));
			break;
			/*}}}*/
			/*{{{  WI_CALL*/
		case WI_CALL:
			switch (labels[it->a].kind) {
			case WL_CODE:
				it->aux = label_desc (it->a);
				it->cont = cont_after (i, 0, "CALL");
				break;
			case WL_STUB:
				if (exts[labels[it->a].ext].kind == WX_OCCAM) {
					it->aux = ext_desc (labels[it->a].ext);
					it->cont = cont_after (i, 0, "CALL");
				} else {
					model_extcall (i, labels[it->a].ext, 1);
				}
				break;
			case WL_DATA:
				wasm_error ("call of L%d, which is data", it->a);
				break;
			default:
				wasm_error ("label L%d is used but never set", it->a);
				break;
			}
			ms_apply (tstack_primdiff (I_CALL));
			break;
			/*}}}*/
			/*{{{  WI_LOADLABADDR*/
		case WI_LOADLABADDR:
			if ((labels[it->a].kind == WL_STUB) && (exts[labels[it->a].ext].kind != WX_OCCAM)) {
				/* something that is not occam has no code address; all that can be done with it is to call it */
				j = next_code_item (i);
				if ((j >= 0) && (items[j].kind == WI_SEC) && (items[j].a == I_GCALL)) {
					it->aux2 = labels[it->a].ext;
				} else {
					wasm_error ("the address of %s is used for something other than calling it", exts[labels[it->a].ext].name);
				}
			} else {
				address_label (it->a);
			}
			ms_apply (tstack_primdiff (I_LDC));
			break;
			/*}}}*/
			/*{{{  WI_LOADLABDIFF*/
		case WI_LOADLABDIFF:
			address_label (it->a);
			address_label (it->b);
			ms_apply (tstack_primdiff (I_LDC));
			break;
			/*}}}*/
			/*{{{  WI_LOADLABELNAME, WI_LOADCODEMAPNAME*/
		case WI_LOADLABELNAME:
			j = find_ext (it->str, it->slen);
			if (exts[j].kind == WX_OCCAM) {
				it->aux = ext_desc (j);
			} else if (exts[j].kind == WX_DYNREC) {
				/* the address of a data object, here or in another module */
				exts[j].used = 1;
				it->aux = j;
				it->b = 1;
			} else {
				wasm_error ("%s is not occam code: its address cannot be used as a code address", exts[j].name);
			}
			ms_apply (tstack_primdiff (I_LDC));
			break;
		case WI_LOADCODEMAPNAME:
			ms_apply (tstack_primdiff (I_LDC));
			break;
			/*}}}*/
			/*{{{  WI_LEND, WI_LEND3, WI_LENDB*/
		case WI_LEND:
		case WI_LEND3:
		case WI_LENDB:
			if (goto_label (it->c, "loop end") == 0) {
				model_tick (it, it->c);
			}
			break;
			/*}}}*/
			/*{{{  WI_LOADWSMAP, WI_UNLOADWSMAP*/
		case WI_LOADWSMAP:
		case WI_UNLOADWSMAP:
			use_kcall ((it->kind == WI_LOADWSMAP) ? K_LDWSMAP : K_ULWSMAP, 2, 0);
			address_label (it->b);
			break;
			/*}}}*/
			/*{{{  WI_JENTRY*/
		case WI_JENTRY:
			if (!options.not_main_module && !jentry_name) {
				jentry_name = string_ndup (it->str, it->slen);
				jentry_item = i;
			}
			break;
			/*}}}*/
			/*{{{  WI_TCOFF*/
		case WI_TCOFF:
			model_tcoff (it);
			break;
			/*}}}*/
		default:
			break;
		}
		it->fline = mp_fline;
		it->ffile = mp_ffile;
		it->fproc = mp_fproc;
		it->keep4 = ms_keep4;
		it->back4 = ms_back4;
		if (ms.ts < 0) {
			if (!n_errors) {
				fprintf (stderr, "%s: warning: unexpected tstack underflow, item %d of kind %d\n", progname, i, it->kind);
			}
			ms.ts = 0;
		}
		if (it->kind == WI_SETLAB) {
			lastcode = -1;
			aftercall = 0;
		} else if (is_code_item (it)) {
			if ((it->kind == WI_CALL) || ((it->kind == WI_SEC) && (it->a == I_GCALL))) {
				aftercall = 1;
			} else if ((it->kind != WI_FUNCRESULTS) && (it->kind != WI_REALRESULT)) {
				aftercall = 0;
			}
			lastcode = i;
		}
	}
	return;
}
/*}}}*/
/*}}}*/

/*{{{  functions and their entries*/
/*{{{  static void glue_offsets (int *fboffset, int *scr_offset)*/
/*
 *	where, in the frame of the top-level PROC, the things are that the code after
 *	it needs: the barrier that FORKed processes are waited for with and the screen
 *	channel (0: none).  As worked out at the end of etc_to_rtl().
 */
static void glue_offsets (int *fboffset, int *scr_offset)
{
	*fboffset = 0;
	*scr_offset = 0;
	if ((tlp_iface != TLP_INVALID) && (tlp_iface & TLP_FORK_BARRIER) && !(tlp_iface & TLP_FORK_NOWAIT)) {
		*fboffset = 1;
		switch (tlp_iface & ~(TLP_EFLAGMASK | TLP_SHAREDMASK)) {
		case TLP_SCR:
		case TLP_KYB:
		case TLP_ERR:
			*fboffset += 1;
			break;
		case TLP_SCRERR:
		case TLP_KYBSCR:
		case TLP_KYBERR:
		case TLP_FSTS:
			*fboffset += 2;
			break;
		case TLP_FSTSMEM:
		case TLP_KYBSCRERR:
			*fboffset += 3;
			break;
		case TLP_FSTSSIZEDMEM:
			*fboffset += 4;
			break;
		}
		/* past any vectorspace and mobilespace parameters */
		if (mod_vs) {
			*fboffset += 1;
		}
		if (mod_ms) {
			*fboffset += 1;
		}
	}
	switch (tlp_iface & ~TLP_EFLAGMASK) {
	case TLP_SCR:
	case TLP_SCRERR:
		*scr_offset = 1;
		break;
	case TLP_KYBSCR:
	case TLP_KYBSCRERR:
		*scr_offset = 2;
		break;
	default:
		break;
	}
	if ((tlp_iface & TLP_MPP_BARRIER) && (*scr_offset > 0)) {
		/* barrier in the way */
		*scr_offset += 1;
	}
	return;
}
/*}}}*/
/*{{{  static void find_main (void)*/
/*
 *	works out what the start-up code of a main module needs
 */
static void find_main (void)
{
	char *cname, *lname;
	int i, fboffset, scr_offset;

	main_desc = -1;
	if (options.not_main_module) {
		return;
	}
	if (!jentry_name) {
		err_file = -1;
		wasm_error ("the code has no entry point (a module that is not the main one is translated with -c)");
		return;
	}
	/* the PROC to run is named: it is in this module if this module exports that name */
	cname = mangle_name (jentry_name, strlen (jentry_name), 1, &lname);
	for (i = 0; i < nglobals; i++) {
		if (strcmp (globals[i].cname, cname)) {
			continue;
		}
		if ((globals[i].label >= 0) && (labels[globals[i].label].kind == WL_CODE)) {
			main_desc = label_desc (globals[i].label);
			break;
		} else if (globals[i].ext >= 0) {
			/* a second name of a PROC of another module */
			main_desc = ext_desc (globals[i].ext);
			break;
		}
	}
	if (main_desc < 0) {
		main_desc = ext_desc (find_ext (jentry_name, strlen (jentry_name)));
	}
	if (tlp_iface != TLP_INVALID) {
		tlp_iface |= (options.rtflags & TLP_EFLAGMASK);
	}
	for (i = 0; i < 5; i++) {
		glue_desc[i] = new_desc (WD_GLUE, i, -1);
	}
	use_kcall (K_PAUSE, 0, 0);
	use_kcall (K_SHUTDOWN, 0, 0);
	glue_offsets (&fboffset, &scr_offset);
	if (fboffset) {
		use_kcall (K_MT_SYNC, 1, 0);
	}
	if (scr_offset) {
		use_kcall (K_OUT8, 2, 0);
	}
	if ((tlp_iface != TLP_INVALID) && (tlp_iface & TLP_MPP_BARRIER)) {
		fprintf (stderr, "%s: warning: top-level process SUSPENDs\n", progname);
	}
	return;
}
/*}}}*/
/*{{{  static void make_functions (void)*/
/*
 *	turns the components that can be entered into functions and numbers their entries
 */
static void make_functions (void)
{
	int *tail;
	int i, f;
	char nbuf[64];

	comp_func = (int *)smalloc ((nitems + 1) * sizeof (int));
	item_next = (int *)smalloc ((nitems + 1) * sizeof (int));
	tail = (int *)smalloc ((nitems + 1) * sizeof (int));
	for (i = 0; i < nitems; i++) {
		comp_func[i] = -1;
		item_next[i] = -1;
		tail[i] = -1;
	}
	/* a component is a function if something has the address of a place in it */
	for (i = 0; i < ndescs; i++) {
		if ((descs[i].kind == WD_LABEL) || (descs[i].kind == WD_INTERNAL)) {
			comp_func[uf_find (descs[i].comp)] = -2;
		}
	}
	nfuncs = 0;
	for (i = 0; i < nitems; i++) {
		if (comp_func[i] == -2) {
			comp_func[i] = nfuncs++;
		}
	}
	funcs = (wfunc *)smalloc ((nfuncs + 1) * sizeof (wfunc));
	memset (funcs, 0, (nfuncs + 1) * sizeof (wfunc));
	/* the items of each function, in the order of the file */
	for (i = 0; i < nitems; i++) {
		int root = uf_find (i);

		f = comp_func[root];
		if (f < 0) {
			continue;
		}
		if (tail[root] < 0) {
			funcs[f].comp = root;
			funcs[f].first = i;
		} else {
			item_next[tail[root]] = i;
		}
		tail[root] = i;
		funcs[f].last = i;
		funcs[f].nitems++;
		if ((items[i].kind == WI_PROCENTRY) && !funcs[f].cname) {
			/* a function that is not exported is named after the first PROC in it, to be recognised in a debugger */
			char *pname = mangle_name (items[i].str, items[i].slen, 0, NULL);

			funcs[f].cname = (char *)smalloc (strlen (pname) + 32);
			sprintf (funcs[f].cname, "occam_p%d_%s", f, pname);
			sfree (pname);
		}
	}
	sfree (tail);
	/* the entries of each function, in the order their descriptors were made */
	for (i = 0; i < ndescs; i++) {
		if ((descs[i].kind == WD_LABEL) || (descs[i].kind == WD_INTERNAL)) {
			descs[i].func = comp_func[uf_find (descs[i].comp)];
			funcs[descs[i].func].nentries++;
		}
	}
	for (f = 0; f < nfuncs; f++) {
		funcs[f].entries = (int *)smalloc ((funcs[f].nentries + 1) * sizeof (int));
		funcs[f].nentries = 0;
	}
	for (i = 0; i < ndescs; i++) {
		if ((descs[i].kind == WD_LABEL) || (descs[i].kind == WD_INTERNAL)) {
			wfunc *fn = &(funcs[descs[i].func]);

			descs[i].entry = fn->nentries;
			fn->entries[fn->nentries++] = i;
		}
	}
	/* an exported PROC is entered from other modules at entry 0 of the function that has its name */
	for (i = 0; i < nglobals; i++) {
		int d;
		wfunc *fn;

		if (globals[i].label < 0) {
			/* a second name of a PROC of another module: a function that passes on to that one */
			globals[i].wrapper = (globals[i].ext >= 0);
			continue;
		}
		d = labels[globals[i].label].desc;
		if (d < 0) {
			continue;
		}
		f = descs[d].func;
		fn = &(funcs[f]);
		globals[i].func = f;
		if (!fn->exported) {
			int e = descs[d].entry;
			int other = fn->entries[0];

			fn->entries[0] = d;
			fn->entries[e] = other;
			descs[other].entry = e;
			descs[d].entry = 0;
			fn->exported = 1;
			fn->cname = globals[i].cname;
			fn->lname = globals[i].lname;
		} else {
			/* code with two names (or two exported PROCs that run into each other): the second gets a function that passes on */
			globals[i].wrapper = 1;
		}
	}
	for (f = 0; f < nfuncs; f++) {
		if (!funcs[f].cname) {
			sprintf (nbuf, "occam_f%d", f);
			funcs[f].cname = string_dup (nbuf);
		}
	}
	return;
}
/*}}}*/
/*}}}*/
/*{{{  output*/
/*{{{  static char *c_int (int v)*/
/*
 *	an int as C writes it (the most negative one has no literal)
 */
static char *c_int (int v)
{
	static char bufs[4][32];
	static int next = 0;
	char *buf = bufs[next];

	next = (next + 1) & 3;
	if (v == (int)0x80000000) {
		strcpy (buf, "(-2147483647 - 1)");
	} else {
		sprintf (buf, "%d", v);
	}
	return buf;
}
/*}}}*/
/*{{{  static void emit_address (int lab)*/
/*
 *	writes the address of a label as a number
 */
static void emit_address (int lab)
{
	switch (labels[lab].kind) {
	case WL_DATA:
		fprintf (outf, "OCCAM_DA (%d)", labels[lab].doff);
		break;
	case WL_STUB:
		fprintf (outf, "OCCAM_LA (%d)", exts[labels[lab].ext].desc);
		break;
	default:
		fprintf (outf, "OCCAM_LA (%d)", labels[lab].desc);
		break;
	}
	return;
}
/*}}}*/
/*{{{  static void emit_stmt (witem *it, int wrap, int ecode, const char *stmt)*/
/*
 *	writes a statement; `wrap' if it can report an error whose message says where it was
 */
static void emit_stmt (witem *it, int wrap, int ecode, const char *stmt)
{
	if (wrap) {
		fprintf (outf, "\tOCCAM_E (%d, %d, %d, %d, %s);\n", ecode, it->line, it->file, it->proc, stmt);
	} else {
		fprintf (outf, "\t%s;\n", stmt);
	}
	return;
}
/*}}}*/
/*{{{  static void emit_pops (int n)*/
static void emit_pops (int n)
{
	int j;

	for (j = 0; j < n; j++) {
		fprintf (outf, "\t%s ();\n", macro_pop);
	}
	return;
}
/*}}}*/
/*{{{  static void emit_cont_label (witem *it)*/
/*
 *	sets the label an instruction continues at, if that is one of ours
 */
static void emit_cont_label (witem *it)
{
	if ((it->cont >= 0) && (descs[it->cont].kind == WD_INTERNAL)) {
		fprintf (outf, "K%d: ;\n", descs[it->cont].ref);
	}
	return;
}
/*}}}*/
/*{{{  static void emit_tick (witem *it, const char *indent)*/
/*
 *	writes the scheduling point of a jump back, loop end or PROC entry
 */
static void emit_tick (witem *it, const char *indent)
{
	if (!(it->flags & WF_TICK)) {
		return;
	}
	if (options.pause_at_loopend && (it->kind != WI_PROCENTRY)) {
		fprintf (outf, "%sOCCAM_Y0 (%s, %d);\n", indent, kif_entry (K_PAUSE)->entrypoint, it->cont);
	} else {
		fprintf (outf, "%sOCCAM_TICK (%d);\n", indent, it->cont);
	}
	return;
}
/*}}}*/
/*{{{  static void emit_kcall (witem *it, wkcall *k)*/
/*
 *	writes an instruction that is a kernel call
 */
static void emit_kcall (witem *it, wkcall *k)
{
	int call = it->aux;
	kif_entrytype *entry = kif_entry (call);
	int j;

	if (call == K_UNSUPPORTED) {
		fprintf (outf, "\tOCCAM_END0 (%s);\n", entry->entrypoint);
	} else if (k->flags & WK_NORETURN) {
		fprintf (outf, "\tOCCAM_END%d (%s);\n", k->in, entry->entrypoint);
	} else if (kcall_is_y (call)) {
		fprintf (outf, "\tOCCAM_Y%d (%s, %d);\n", k->in, entry->entrypoint, it->cont);
		/*
		 *	the stack is put right before the label, which may be one that other
		 *	code jumps to.  The calls of this kind that have a result (the
		 *	three-operand enables, whose result occ21 uses to check that an ALT
		 *	has a guard at all) give it only when they come back at once, which
		 *	is the path that gets here.
		 */
		emit_pops (it->aux2);
		for (j = k->out - 1; j >= 0; j--) {
			fprintf (outf, "\t%s (OCCAM_KOUT (%d));\n", macro_push, j);
		}
		emit_cont_label (it);
	} else {
		fprintf (outf, "\tOCCAM_X%d (%s);\n", k->in, entry->entrypoint);
		emit_pops (it->aux2);
		for (j = k->out - 1; j >= 0; j--) {
			fprintf (outf, "\t%s (OCCAM_KOUT (%d));\n", macro_push, j);
		}
	}
	return;
}
/*}}}*/
/*{{{  static void emit_extcall (witem *it, int viacall)*/
/*
 *	writes the call of something that is not occam.  A CALL (viacall) makes the
 *	frame of four words that an occam PROC would get, with the registers in it;
 *	after a GCALL it is there already.  The function is given the address of
 *	its first parameter, and the frame is dropped afterwards.  A C function
 *	is called through OCCAM_CCALL, which lets the kernel see that time has
 *	gone by in it.
 */
static void emit_extcall (witem *it, int viacall)
{
	wext *x = &(exts[it->aux2]);
	int n = (it->depth > 3) ? 3 : it->depth;
	const char *frame = viacall ? "Wptr - 3" : "Wptr + 1";

	if (viacall && (n > 0)) {
		fprintf (outf, "\tOCCAM_FRAME (%d);\n", n);
	}
	switch (x->kind) {
	case WX_C:
		fprintf (outf, "\tOCCAM_CCALL (%s, %s);\n", x->cname, frame);
		if (it->cont >= 0) {
			/* C.ccsp.suspendproc: the kernel does the suspending, with the frame gone */
			if (!viacall) {
				fprintf (outf, "\tWptr += 4;\n");
			}
			fprintf (outf, "\tOCCAM_YCALL1 (%s, %d, OCCAM_ADDR (Wptr - 3));\n", kif_entry (K_DYNPROC_SUSPEND)->entrypoint, it->cont);
			emit_cont_label (it);
		} else if (!viacall) {
			fprintf (outf, "\tWptr += 4;\n");
		}
		break;
	case WX_B:
	case WX_BX:
		if (viacall) {
			fprintf (outf, "\tWptr -= 4;\n");
		}
		fprintf (outf, "\tOCCAM_YCALL2 (%s, %d, OCCAM_ADDR (%s), OCCAM_ADDR (Wptr + 1));\n",
				kif_entry ((x->kind == WX_B) ? K_B_DISPATCH : K_BX_DISPATCH)->entrypoint, it->cont, x->cname);
		emit_cont_label (it);
		fprintf (outf, "\tWptr += 4;\n");
		break;
	default:
		break;
	}
	return;
}
/*}}}*/
/*{{{  static void emit_table (int idx)*/
/*
 *	writes a jump table: the jumps that follow the STARTTABLE at `idx', chosen by Areg
 */
static void emit_table (int idx)
{
	int j;

	fprintf (outf, "\tswitch (A) {\n");
	for (j = idx + 1; j < nitems; j++) {
		witem *it = &(items[j]);

		if ((it->kind == WI_J) && (it->flags & WF_TABLEJUMP)) {
			fprintf (outf, "\tcase %d:\n\t\tgoto L%d;\n", it->aux, it->a);
		} else if ((it->kind == WI_SETLAB) || is_code_item (it)) {
			break;
		}
	}
	fprintf (outf, "\tdefault:\n\t\tOCCAM_BADENTRY ();\n\t}\n");
	return;
}
/*}}}*/
/*{{{  static void emit_secondary (witem *it)*/
static void emit_secondary (witem *it)
{
	int sec = it->a;
	wpass *p;
	wkcall *k;
	char buf[128];

	if (it->flags & WF_NOCODE) {
		return;
	}
	if ((p = find_pass (pass_secondary, sec)) != NULL) {
		sprintf (buf, "%s ()", p->macro);
		if ((sec == I_FPCHKERR) && (options.debug_options & DEBUG_FLOAT)) {
			/* a floating-point error is reported at the operation before the check */
			fprintf (outf, "\tOCCAM_EF (%d, %d, %d, %s);\n", it->fline, it->ffile, it->fproc, buf);
		} else {
			emit_stmt (it, ((p->flags & WP_OVERFLOW) && (options.debug_options & DEBUG_OVERFLOW)) ||
					((p->flags & WP_RANGE) && (options.debug_options & DEBUG_RANGESTOP)), p->ecode, buf);
		}
	} else if ((k = find_kcall (kcall_secondary, sec)) != NULL) {
		if (it->flags & WF_PREENABLE) {
			/*{{{  guard of a pre-enabled ALT, tested in line*/
			int diff = 0;
			int npop = (tstack_secdiff (sec, &diff) && (diff <= 0) && (diff >= -3)) ? -diff : (k->in - k->out);

			if (it->aux >= 0) {
				sprintf (buf, "goto L%d", it->aux);
			} else {
				strcpy (buf, "return K_DISP (Wptr, A)");
			}
			fprintf (outf, "\tOCCAM_PRE_%s (%s);\n", (sec == I_ENBC3) ? "ENBC" : ((sec == I_ENBT3) ? "ENBT" : "ENBS"), buf);
			emit_pops (npop);
			/*}}}*/
		} else {
			emit_kcall (it, k);
		}
	} else {
		switch (sec) {
		case I_RET:
			fprintf (outf, "\tOCCAM_RET ();\n");
			break;
		case I_SETERR:
			emit_stmt (it, (options.debug_options & DEBUG_RANGESTOP), 0, "OCC_ERROR (OCC_ERR_SETERR)");
			break;
		case I_STOPERR:
			emit_stmt (it, (options.debug_options & DEBUG_OVERFLOW), PMOP_STOP, "OCC_ERROR (OCC_ERR_OVERFLOW)");
			break;
		case I_LDINF:
			fprintf (outf, "\t%s (%d);\n", find_pass (pass_primary, I_LDC)->macro, (int)CONST_INFINITY);
			break;
		case I_GCALL:
			if (it->aux2 >= 0) {
				emit_extcall (it, 0);
			} else {
				fprintf (outf, "\tOCCAM_GCALL (%d);\n", it->cont);
				emit_cont_label (it);
			}
			break;
		case I_LDPI:
			fprintf (outf, "\tOCCAM_LDPI (%d);\n", it->cont);
			break;
		case I_PROC_PARAM:
			fprintf (outf, "\tOCCAM_PROC_PARAM ();\n");
			emit_pops (3);
			break;
		default:
			break;
		}
	}
	return;
}
/*}}}*/
/*{{{  static void emit_special (int idx)*/
static void emit_special (int idx)
{
	witem *it = &(items[idx]);
	wpass *p;
	wkcall *k;
	char buf[128];

	if (it->flags & WF_NOCODE) {
		return;
	}
	if ((p = find_pass (pass_special, it->a)) != NULL) {
		if (it->a == I64TOREAL) {
			sprintf (buf, "%s (%d)", p->macro, it->aux);
		} else {
			sprintf (buf, "%s ()", p->macro);
		}
		emit_stmt (it, (it->a == CHECKNOTNULL) && (options.debug_options & DEBUG_RANGESTOP), 0, buf);
	} else if ((k = find_kcall (kcall_special, it->a)) != NULL) {
		emit_kcall (it, k);
	} else if (it->a == STARTTABLE) {
		emit_table (idx);
	} else if (it->a == LOADCODEMAP) {
		fprintf (outf, "\t%s (0);\n", macro_push);
	}
	return;
}
/*}}}*/
/*{{{  static void emit_cstring (const char *str, int len)*/
/*
 *	writes a C string literal
 */
static void emit_cstring (const char *str, int len)
{
	int j;

	fputc ('"', outf);
	for (j = 0; j < len; j++) {
		unsigned char ch = (unsigned char)str[j];

		if ((ch == '"') || (ch == '\\')) {
			fprintf (outf, "\\%c", ch);
		} else if ((ch < ' ') || (ch >= 0x7f)) {
			fprintf (outf, "\\%03o", ch);
		} else {
			fputc (ch, outf);
		}
	}
	fputc ('"', outf);
	return;
}
/*}}}*/
/*{{{  static void emit_comment (const char *what, const char *str, int len)*/
/*
 *	writes text from the ETC file as a C comment (only when asked to annotate the output)
 */
static void emit_comment (const char *what, const char *str, int len)
{
	int j;

	fprintf (outf, "\t/* %s", what);
	for (j = 0; j < len; j++) {
		unsigned char ch = (unsigned char)str[j];

		if ((ch < ' ') || (ch >= 0x7f) || ((ch == '/') && j && (str[j - 1] == '*'))) {
			fputc ('?', outf);
		} else {
			fputc (ch, outf);
		}
	}
	fprintf (outf, " */\n");
	return;
}
/*}}}*/
/*{{{  static void emit_item (int idx)*/
/*
 *	writes the C for one item of a function
 */
static void emit_item (int idx)
{
	witem *it = &(items[idx]);
	wpass *p;
	char buf[128];
	int j, n;

	switch (it->kind) {
		/*{{{  WI_PRIM*/
	case WI_PRIM:
		if (it->flags & WF_NOCODE) {
			break;
		}
		p = find_pass (pass_primary, it->a);
		if ((it->a == I_ADC) && (it->flags & WF_UNCHECKED)) {
			fprintf (outf, "\t%s (%s);\n", macro_adc_unchecked, c_int (it->b));
		} else {
			sprintf (buf, "%s (%s)", p->macro, c_int (it->b));
			emit_stmt (it, (p->flags & WP_OVERFLOW) && (options.debug_options & DEBUG_OVERFLOW), p->ecode, buf);
		}
		break;
		/*}}}*/
		/*{{{  WI_XSTL*/
	case WI_XSTL:
		/* store that keeps what it stores on the stack */
		fprintf (outf, "\t%s (%d);\n", find_pass (pass_primary, I_STL)->macro, it->b);
		fprintf (outf, "\t%s (%d);\n", find_pass (pass_primary, I_LDL)->macro, it->b);
		break;
		/*}}}*/
		/*{{{  WI_SEC, WI_SPECIAL*/
	case WI_SEC:
		emit_secondary (it);
		break;
	case WI_SPECIAL:
		emit_special (idx);
		break;
		/*}}}*/
		/*{{{  WI_FUNCRESULTS, WI_FUNCRETURN, WI_REALRESULT*/
	case WI_FUNCRESULTS:
		if (it->a > 0) {
			fprintf (outf, "\tOCCAM_FUNCRESULTS (%d);\n", it->a);
		}
		break;
	case WI_FUNCRETURN:
		if (it->a > 0) {
			fprintf (outf, "\tOCCAM_FUNCRETURN (%d);\n", it->a);
		}
		/* ETC does not say whether there is a REAL result: if there is one, it is the top of the floating-point stack */
		fprintf (outf, "\t%s (1);\n", macro_fpsave);
		break;
	case WI_REALRESULT:
		if (it->flags & WF_ABSORBED) {
			break;
		}
		if (it->flags & WF_AFTERCALL) {
			fprintf (outf, "\t%s (1);\n", macro_fpload);
		} else {
			fprintf (outf, "\t%s (%d);\n", macro_realresult, it->a);
		}
		break;
		/*}}}*/
		/*{{{  WI_SLLIMM, WI_SRLIMM*/
	case WI_SLLIMM:
		fprintf (outf, "\t%s (%d);\n", macro_sllimm, it->a);
		break;
	case WI_SRLIMM:
		fprintf (outf, "\t%s (%d);\n", macro_srlimm, it->a);
		break;
		/*}}}*/
		/*{{{  WI_SETLAB*/
	case WI_SETLAB:
		if ((labels[it->a].kind == WL_CODE) && labels[it->a].used) {
			fprintf (outf, "L%d: ;\n", it->a);
		}
		break;
		/*}}}*/
		/*{{{  WI_PROCENTRY*/
	case WI_PROCENTRY:
		if (options.annotate_output) {
			emit_comment ("PROC ", it->str, it->slen);
		}
		if (options.debug_options & DEBUG_DTRACES) {
			fprintf (outf, "\tOCCAM_XCALL2 (%s, 1, OCCAM_ADDR (", kif_entry (K_DTRACE)->entrypoint);
			emit_cstring (it->str, it->slen);
			fprintf (outf, "));\n");
		}
		emit_tick (it, "\t");
		emit_cont_label (it);
		break;
		/*}}}*/
		/*{{{  WI_LINE, WI_COMMENT*/
	case WI_LINE:
		if (options.annotate_output) {
			fprintf (outf, "\t/* line %d */\n", it->a);
		}
		break;
	case WI_COMMENT:
		if (options.annotate_output) {
			emit_comment ("", it->str, it->slen);
		}
		break;
		/*}}}*/
		/*{{{  WI_J*/
	case WI_J:
		if (it->flags & WF_TABLEJUMP) {
			/* written with its table */
			break;
		}
		if (it->aux2 >= 0) {
			fprintf (outf, "\tOCCAM_JUMPOUT (%d);\n", it->aux2);
			break;
		}
		emit_tick (it, "\t");
		fprintf (outf, "\tgoto L%d;\n", it->a);
		break;
		/*}}}*/
		/*{{{  WI_CJ*/
	case WI_CJ:
		fprintf (outf, "\tOCCAM_CJ (L%d);\n", it->a);
		break;
		/*}}}*/
		/*{{{  WI_CALL*/
	case WI_CALL:
		if (it->aux2 >= 0) {
			emit_extcall (it, 1);
			break;
		}
		n = (it->depth > 3) ? 3 : it->depth;
		if (n > 0) {
			fprintf (outf, "\tOCCAM_FRAME (%d);\n", n);
		}
		if (descs[it->aux].kind == WD_EXTERN) {
			fprintf (outf, "\tOCCAM_CALL (%s, 0, %d, %d);\n", exts[descs[it->aux].ref].cname, it->aux, it->cont);
		} else {
			fprintf (outf, "\tOCCAM_CALL (%s, %d, %d, %d);\n", funcs[descs[it->aux].func].cname, descs[it->aux].entry, it->aux, it->cont);
		}
		emit_cont_label (it);
		break;
		/*}}}*/
		/*{{{  WI_LOADLABADDR, WI_LOADLABDIFF, WI_LOADLABELNAME, WI_LOADCODEMAPNAME*/
	case WI_LOADLABADDR:
		if (it->aux2 >= 0) {
			/* the GCALL that follows knows what to call */
			fprintf (outf, "\t%s (0);\n", macro_push);
			break;
		}
		fprintf (outf, "\t%s (", macro_push);
		emit_address (it->a);
		fprintf (outf, ");\n");
		break;
	case WI_LOADLABDIFF:
		fprintf (outf, "\t%s (", macro_push);
		if ((labels[it->a].kind != WL_DATA) && (labels[it->b].kind != WL_DATA)) {
			/* two code addresses: their difference is known here */
			fprintf (outf, "OCCAM_LADIFF (%d, %d)", label_desc (it->a), label_desc (it->b));
		} else if ((labels[it->a].kind == WL_DATA) && (labels[it->b].kind == WL_DATA)) {
			fprintf (outf, "%d", labels[it->a].doff - labels[it->b].doff);
		} else {
			emit_address (it->a);
			fprintf (outf, " - ");
			emit_address (it->b);
		}
		fprintf (outf, ");\n");
		break;
	case WI_LOADLABELNAME:
		if (it->b) {
			fprintf (outf, "\t%s (OCCAM_ADDR (&%s));\n", macro_push, exts[it->aux].cname);
		} else {
			fprintf (outf, "\t%s (OCCAM_LA (%d));\n", macro_push, it->aux);
		}
		break;
	case WI_LOADCODEMAPNAME:
		fprintf (outf, "\t%s (0);\n", macro_push);
		break;
		/*}}}*/
		/*{{{  WI_LEND, WI_LEND3, WI_LENDB*/
	case WI_LEND:
	case WI_LEND3:
	case WI_LENDB:
		/* count down; unless that was the last time round, step the index and go back */
		fprintf (outf, "\tif (--Wptr[%d] != 0) {\n", it->a + 1);
		if (it->kind == WI_LEND3) {
			fprintf (outf, "\t\tWptr[%d] += Wptr[%d];\n", it->a, it->a + 2);
		} else if (it->kind == WI_LENDB) {
			fprintf (outf, "\t\tWptr[%d]--;\n", it->a);
		} else if (!(it->flags & WF_UNUSEDLOOP)) {
			fprintf (outf, "\t\tWptr[%d]++;\n", it->a);
		}
		emit_tick (it, "\t\t");
		fprintf (outf, "\t\tgoto L%d;\n\t}\n", it->c);
		break;
		/*}}}*/
		/*{{{  WI_MOBILEINIT*/
	case WI_MOBILEINIT:
		/* first use of the mobilespace of a PROC: set up the slots it has there */
		fprintf (outf, "\t{\n\t\tword *occam_msp = OCCAM_PTR (Wptr[%d]);\n\n", it->a);
		fprintf (outf, "\t\tif (occam_msp[0] == 0x%8.8xU) {\n", WASM_MOSTNEG);
		for (j = 0; j < it->b; j++) {
			int slot = it->ivals[2 * j];
			int data = it->ivals[(2 * j) + 1];

			if (slot < 0) {
				fprintf (outf, "\t\t\toccam_msp[%d] = 0x%8.8xU;\n", data, WASM_MOSTNEG);
			} else if (data > 0) {
				fprintf (outf, "\t\t\toccam_msp[%d] = OCCAM_ADDR (&(occam_msp[%d]));\n", slot, data);
			} else if (data < 0) {
				fprintf (outf, "\t\t\toccam_msp[%d] = 0;\n", slot);
			} else {
				fprintf (outf, "\t\t\toccam_msp[%d] = 0x%8.8xU;\n\t\t\toccam_msp[%d] = 0;\n", slot, WASM_MOSTNEG, slot + 1);
			}
		}
		fprintf (outf, "\t\t}\n\t}\n");
		break;
		/*}}}*/
		/*{{{  WI_LOADWSMAP, WI_UNLOADWSMAP*/
	case WI_LOADWSMAP:
	case WI_UNLOADWSMAP:
		fprintf (outf, "\tOCCAM_XCALL2 (%s, ", kif_entry ((it->kind == WI_LOADWSMAP) ? K_LDWSMAP : K_ULWSMAP)->entrypoint);
		if (it->a == (int)OCC21_NO_SLOT) {
			fprintf (outf, "0, ");
		} else {
			fprintf (outf, "Wptr[%d], ", it->a);
		}
		emit_address (it->b);
		fprintf (outf, ");\n");
		break;
		/*}}}*/
	default:
		break;
	}
	return;
}
/*}}}*/
/*{{{  static void emit_function (int f)*/
/*
 *	writes one function: the switch that takes control to the label asked for, then its code
 */
static void emit_function (int f)
{
	wfunc *fn = &(funcs[f]);
	int i, e;
	int lastterm = 0;

	fprintf (outf, "%sOCCAM_CODE (%s)\n{\n\tOCC_LOCALS;\n\tOCCAM_LOCALS;\n\n\tswitch (lab) {\n", fn->exported ? "" : "static ", fn->cname);
	for (e = 0; e < fn->nentries; e++) {
		wdesc *d = &(descs[fn->entries[e]]);

		fprintf (outf, "\tcase %d:\n\t\tgoto %c%d;\n", e, (d->kind == WD_LABEL) ? 'L' : 'K', d->ref);
	}
	fprintf (outf, "\tdefault:\n\t\tOCCAM_BADENTRY ();\n\t}\n");
	for (i = fn->first; i >= 0; i = item_next[i]) {
		/* the stack is four deep between these two: the registers hold three entries */
		if (items[i].keep4) {
			fprintf (outf, "\t%s (%c);\n", macro_stack4_keep, "ABC"[items[i].keep4 - 1]);
		}
		emit_item (i);
		if (items[i].back4) {
			fprintf (outf, "\t%s (%c);\n", macro_stack4_back, "ABC"[items[i].back4 - 1]);
		}
		if (is_code_item (&(items[i]))) {
			lastterm = (items[i].flags & WF_TERM);
		} else if (items[i].kind == WI_SETLAB) {
			lastterm = 0;
		}
	}
	if (!lastterm) {
		fprintf (outf, "\tOCCAM_BADENTRY ();\n");
	}
	fprintf (outf, "}\n\n");
	return;
}
/*}}}*/
/*{{{  static void emit_declarations (void)*/
/*
 *	writes the declarations of everything the code refers to
 */
static void emit_declarations (void)
{
	int i, j;

	/*{{{  code of other modules, C functions*/
	for (i = 0; i < nexts; i++) {
		wext *x = &(exts[i]);

		if (!x->used) {
			continue;
		}
		if (x->kind == WX_OCCAM) {
			fprintf (outf, "extern OCCAM_CODE (%s)", x->cname);
		} else if (x->kind == WX_DYNREC) {
			fprintf (outf, "extern const occam_dyncall_t %s", x->cname);
		} else {
			fprintf (outf, "extern void %s (word *w)", x->cname);
		}
		if (x->lname) {
			fprintf (outf, " __asm__ (\"%s\")", x->lname);
		}
		fprintf (outf, ";\n");
	}
	/*}}}*/
	/*{{{  kernel calls*/
	for (i = 0; i < K_MAX_SUPPORTED; i++) {
		kif_entrytype *entry;

		if (!kcall_used[i] || !(entry = kif_entry (i))) {
			continue;
		}
		fprintf (outf, "extern ccsp_kdisp_t kernel_%s (", entry->entrypoint);
		for (j = 0; j < entry->input; j++) {
			fprintf (outf, "word, ");
		}
		fprintf (outf, "struct _sched_t *, word *, word);\n");
	}
	/*}}}*/
	/*{{{  the functions of this module*/
	for (i = 0; i < nfuncs; i++) {
		fprintf (outf, "%sOCCAM_CODE (%s)", funcs[i].exported ? "" : "static ", funcs[i].cname);
		if (funcs[i].exported && funcs[i].lname) {
			fprintf (outf, " __asm__ (\"%s\")", funcs[i].lname);
		}
		fprintf (outf, ";\n");
	}
	for (i = 0; i < nglobals; i++) {
		if (globals[i].wrapper) {
			fprintf (outf, "OCCAM_CODE (%s)", globals[i].cname);
			if (globals[i].lname) {
				fprintf (outf, " __asm__ (\"%s\")", globals[i].lname);
			}
			fprintf (outf, ";\n");
		}
	}
	if (main_desc >= 0) {
		fprintf (outf, "static OCCAM_CODE (occam_start_code);\n");
	}
	/*}}}*/
	fprintf (outf, "\n");
	return;
}
/*}}}*/
/*{{{  static void emit_labels (void)*/
/*
 *	writes the table of label descriptors: every code address of the module is the address of one of them
 */
static void emit_labels (void)
{
	int i;

	if (!ndescs) {
		return;
	}
	fprintf (outf, "static const occam_label_t occam_labels[%d] = {\n", ndescs);
	for (i = 0; i < ndescs; i++) {
		wdesc *d = &(descs[i]);

		switch (d->kind) {
		case WD_LABEL:
			fprintf (outf, "\t{ %s, %d }%s\t/* %d: L%d */\n", funcs[d->func].cname, d->entry, (i < (ndescs - 1)) ? "," : "", i, d->ref);
			break;
		case WD_INTERNAL:
			fprintf (outf, "\t{ %s, %d }%s\t/* %d: K%d */\n", funcs[d->func].cname, d->entry, (i < (ndescs - 1)) ? "," : "", i, d->ref);
			break;
		case WD_EXTERN:
			fprintf (outf, "\t{ %s, 0 }%s\t/* %d */\n", exts[d->ref].cname, (i < (ndescs - 1)) ? "," : "", i);
			break;
		default:
			fprintf (outf, "\t{ occam_start_code, %d }%s\t/* %d */\n", d->ref, (i < (ndescs - 1)) ? "," : "", i);
			break;
		}
	}
	fprintf (outf, "};\n\n");
	return;
}
/*}}}*/
/*{{{  static void emit_bytes (unsigned char *bytes, int len, const char *indent)*/
static void emit_bytes (unsigned char *bytes, int len, const char *indent)
{
	int i;

	for (i = 0; i < len; i++) {
		if (!(i % 16)) {
			fprintf (outf, "%s%s", i ? "\n" : "", indent);
		}
		fprintf (outf, "0x%2.2x%s", bytes[i], (i < (len - 1)) ? "," : "");
	}
	fprintf (outf, "\n");
	return;
}
/*}}}*/
/*{{{  static void emit_data (void)*/
/*
 *	writes the constant data of the module as one block, so that the differences
 *	of data addresses that the code computes are what the compiler expects.
 *	It can be written to: occam passes constants by reference like anything else.
 *	Where the data holds the address of a label (type descriptions do), the block
 *	is a structure with the addresses as members between the bytes.
 */
static void emit_data (void)
{
	unsigned char *image;
	int i, pos, part;

	if (!data_size) {
		return;
	}
	image = (unsigned char *)smalloc (data_size + 1);
	memset (image, 0, data_size + 1);
	for (i = 0; i < nitems; i++) {
		if (items[i].kind == WI_DATABYTES) {
			memcpy (image + items[i].a, items[i].str, items[i].slen);
		}
	}
	if (!nfixups) {
		fprintf (outf, "static unsigned char occam_data[%d] __attribute__ ((aligned (%d))) = {\n", data_size, 1 << data_align);
		emit_bytes (image, data_size, "\t");
		fprintf (outf, "};\n\n");
	} else {
		fprintf (outf, "static struct {\n");
		for (i = 0, pos = 0, part = 0; i <= nfixups; i++) {
			int end = (i < nfixups) ? fixups[i].doff : data_size;

			if (end > pos) {
				fprintf (outf, "\tunsigned char b%d[%d];\n", part++, end - pos);
			}
			if (i < nfixups) {
				fprintf (outf, "\tconst void *a%d;\n", i);
				pos = end + WASM_WORD_BYTES;
			}
		}
		fprintf (outf, "} __attribute__ ((packed, aligned (%d))) occam_data_block = {\n", 1 << data_align);
		for (i = 0, pos = 0; i <= nfixups; i++) {
			int end = (i < nfixups) ? fixups[i].doff : data_size;

			if (end > pos) {
				fprintf (outf, "\t{\n");
				emit_bytes (image + pos, end - pos, "\t\t");
				fprintf (outf, "\t}%s\n", (i < nfixups) ? "," : "");
			}
			if (i < nfixups) {
				wlabel *lab = &(labels[fixups[i].label]);

				if (lab->kind == WL_DATA) {
					fprintf (outf, "\t(const unsigned char *) &occam_data_block + %d", lab->doff);
				} else {
					fprintf (outf, "\t&(occam_labels[%d])", (lab->kind == WL_STUB) ? exts[lab->ext].desc : lab->desc);
				}
				pos = end + WASM_WORD_BYTES;
				fprintf (outf, "%s\n", ((i < (nfixups - 1)) || (data_size > pos)) ? "," : "");
			}
		}
		fprintf (outf, "};\n#define occam_data ((unsigned char *) &occam_data_block)\n\n");
	}
	sfree (image);
	return;
}
/*}}}*/
/*{{{  static void emit_nametable (const char *cname, char **list, int count)*/
/*
 *	writes a table of names for the kernel's error messages: the number of names,
 *	the offset of each from the start of the table (ints), then the names, each
 *	ended by one to four NULs so that the next starts on a word (the layout that
 *	the other back ends give these tables)
 */
static void emit_nametable (const char *cname, char **list, int count)
{
	unsigned char *image;
	int size = (count + 1) * 4;
	int i, off;

	for (i = 0; i < count; i++) {
		int len = strlen (list[i]);

		size += len + (4 - (len % 4));
	}
	image = (unsigned char *)smalloc (size + 4);
	memset (image, 0, size + 4);
	image[0] = count & 0xff;
	image[1] = (count >> 8) & 0xff;
	image[2] = (count >> 16) & 0xff;
	image[3] = (count >> 24) & 0xff;
	off = (count + 1) * 4;
	for (i = 0; i < count; i++) {
		int len = strlen (list[i]);
		unsigned char *slot = image + ((i + 1) * 4);

		slot[0] = off & 0xff;
		slot[1] = (off >> 8) & 0xff;
		slot[2] = (off >> 16) & 0xff;
		slot[3] = (off >> 24) & 0xff;
		memcpy (image + off, list[i], len);
		off += len + (4 - (len % 4));
	}
	fprintf (outf, "static const unsigned char %s[%d] __attribute__ ((aligned (4), unused)) = {\n", cname, size);
	emit_bytes (image, size, "\t");
	fprintf (outf, "};\n\n");
	sfree (image);
	return;
}
/*}}}*/
/*{{{  static void emit_main (void)*/
/*
 *	writes what makes a module the main one of a program: the code that starts
 *	the top-level PROC and the code that it returns to, and the symbols that
 *	tell the run-time system what the PROC needs.
 */
static void emit_main (void)
{
	int fboffset, scr_offset;

	glue_offsets (&fboffset, &scr_offset);
	fprintf (outf, "static OCCAM_CODE (occam_start_code)\n{\n\tOCC_LOCALS;\n\tOCCAM_LOCALS;\n\n");
	fprintf (outf, "\tswitch (lab) {\n\tcase 0:\n\t\tbreak;\n\tcase 1:\n\t\tgoto G1;\n\tcase 2:\n\t\tgoto G2;\n");
	fprintf (outf, "\tcase 3:\n\t\tgoto G3;\n\tcase 4:\n\t\tgoto G4;\n\tdefault:\n\t\tOCCAM_BADENTRY ();\n\t}\n");
	/* let whatever else is ready start first, then enter the PROC as if it had been called from G2 */
	fprintf (outf, "\tOCCAM_Y0 (%s, %d);\nG1: ;\n", kif_entry (K_PAUSE)->entrypoint, glue_desc[1]);
	fprintf (outf, "\tWptr[0] = OCCAM_LA (%d);\n\tOCCAM_JUMPOUT (%d);\n", glue_desc[2], main_desc);
	/* the PROC has returned: its frame, with its parameters, is still below */
	fprintf (outf, "G2: ;\n\tWptr -= 4;\n");
	if (fboffset) {
		/* wait for the processes it FORKed */
		fprintf (outf, "\tA = Wptr[%d];\n\tOCCAM_Y1 (%s, %d);\n", fboffset, kif_entry (K_MT_SYNC)->entrypoint, glue_desc[3]);
	}
	fprintf (outf, "G3: ;\n");
	if (scr_offset) {
		/* send the screen process the byte that makes it flush its output */
		fprintf (outf, "\t*(unsigned char *) Wptr = 0xff;\n\tB = OCCAM_ADDR (Wptr);\n\tA = Wptr[%d];\n", scr_offset);
		if (tlp_iface & TLP_MPP_BARRIER) {
			fprintf (outf, "\tA = *OCCAM_PTR (A);\n");
		}
		fprintf (outf, "\tOCCAM_Y2 (%s, %d);\n", kif_entry (K_OUT8)->entrypoint, glue_desc[4]);
	}
	fprintf (outf, "G4: ;\n\tWptr += 4;\n\tOCCAM_END0 (%s);\n}\n\n", kif_entry (K_SHUTDOWN)->entrypoint);
	fprintf (outf, "const occam_label_t _occam_start = { occam_start_code, 0 };\n");
	fprintf (outf, "word _wsbytes = %d;\nword _vsbytes = %d;\nword _msbytes = %d;\n", mod_ws * WASM_WORD_BYTES, mod_vs * WASM_WORD_BYTES, mod_ms * WASM_WORD_BYTES);
	fprintf (outf, "int _occam_errormode = %d;\n", (options.debug_options & DEBUG_STOPMODE));
	if (tlp_iface != TLP_INVALID) {
		fprintf (outf, "int _occam_tlp_iface = %d;\n", tlp_iface);
	}
	fprintf (outf, "\n");
	return;
}
/*}}}*/
/*{{{  static void emit_module (void)*/
/*
 *	writes the whole output file
 */
static void emit_module (void)
{
	int i, j;

	fprintf (outf, "/*\n *\tC code generated by tranx86 for WebAssembly");
	if (file_cur > 0) {
		fprintf (outf, " from the ETC code of %s", file_list[0]);
	}
	fprintf (outf, ".\n *\tDo not edit: changes will be lost.\n */\n\n");
	if (options.debug_options & DEBUG_OVERFLOW) {
		fprintf (outf, "#define OCCAM_DEBUG_OVERFLOW 1\n");
	}
	if (options.debug_options & DEBUG_RANGESTOP) {
		fprintf (outf, "#define OCCAM_DEBUG_RANGESTOP 1\n");
	}
	if (options.debug_options & DEBUG_FLOAT) {
		fprintf (outf, "#define OCCAM_DEBUG_FLOAT 1\n");
	}
	if (options.disable_checking) {
		fprintf (outf, "#define OCC_NO_CHECKS 1\n");
	}
	if (options.underflow_error) {
		/* division by zero, overflow and underflow are floating-point errors */
		fprintf (outf, "#define OCC_FP_CHECK_MASK 0x1c\n");
	}
	fprintf (outf, "#include <occam_wasm.h>\n\n");
	emit_declarations ();
	emit_labels ();
	emit_data ();
	if (debug_any) {
		emit_nametable ("occam_proctab", proc_list, proc_cur);
		emit_nametable ("occam_filetab", file_list, file_cur);
	}
	for (i = 0; i < nfuncs; i++) {
		emit_function (i);
	}
	/*{{{  second names of code that has one already*/
	for (i = 0; i < nglobals; i++) {
		if (globals[i].wrapper && (globals[i].label < 0)) {
			/* the code is in another module, which has all its labels */
			fprintf (outf, "OCCAM_CODE (%s)\n{\n\treturn %s (sched, Wptr, lab, depth);\n}\n\n",
					globals[i].cname, exts[globals[i].ext].cname);
		} else if (globals[i].wrapper) {
			wdesc *d = &(descs[labels[globals[i].label].desc]);

			fprintf (outf, "OCCAM_CODE (%s)\n{\n\treturn %s (sched, Wptr, (lab == 0) ? %d : lab, depth);\n}\n\n",
					globals[i].cname, funcs[d->func].cname, d->entry);
		}
	}
	/*}}}*/
	if (main_desc >= 0) {
		emit_main ();
	}
	/*{{{  what dynamic calls need to know about the PROCs that can be called that way*/
	for (i = 0; i < nitems; i++) {
		witem *it = &(items[i]);

		if ((it->kind == WI_MAGIC) && (it->a == WM_DYNCALL) && it->ivals) {
			fprintf (outf, "const occam_dyncall_t %s = { &(occam_labels[%d]), %u, %u, 0x%8.8x };\n", exts[it->aux].cname,
					it->aux2, (unsigned int)it->ivals[0], (unsigned int)it->ivals[1], (unsigned int)it->ivals[2]);
		}
	}
	/*}}}*/
	/*{{{  sizes of the PROCs of a library, for whoever loads it*/
	if (options.is_library) {
		for (i = 0; i < nglobals; i++) {
			char *name;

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
			if (j == i) {
				fprintf (outf, "word _%s_wsbytes = %d;\nword _%s_wsadjust = %d;\nword _%s_vsbytes = %d;\nword _%s_msbytes = %d;\n",
						name, (globals[i].ws + 6) * WASM_WORD_BYTES, name, 4 * WASM_WORD_BYTES,
						name, globals[i].vs * WASM_WORD_BYTES, name, globals[i].ms * WASM_WORD_BYTES);
			}
			sfree (name);
		}
	}
	/*}}}*/
	return;
}
/*}}}*/
/*}}}*/
/*{{{  output as a WebAssembly object file*/
#include "etcwasmobj.c"
/*}}}*/
/*{{{  static int translate (etc_chain *etc_code, char *outfile, int object)*/
/*
 *	translates 32-bit ETC code (after etc_preoptimise) into C source in `outfile',
 *	or into a WebAssembly object file if `object'.
 *	returns 0 on success, -1 on failure (having said why on stderr)
 */
static int translate (etc_chain *etc_code, char *outfile, int object)
{
	int i;

	/*{{{  initialise*/
	items = NULL;
	nitems = maxitems = 0;
	labels = NULL;
	nlabels = 0;
	descs = NULL;
	ndescs = maxdescs = 0;
	exts = NULL;
	nexts = maxexts = 0;
	funcs = NULL;
	nfuncs = 0;
	globals = NULL;
	nglobals = maxglobals = 0;
	fixups = NULL;
	nfixups = maxfixups = 0;
	file_list = proc_list = NULL;
	file_cur = file_max = proc_cur = proc_max = 0;
	n_errors = 0;
	n_internals = 0;
	data_size = 0;
	mod_ws = mod_vs = mod_ms = 0;
	jentry_name = NULL;
	jentry_item = -1;
	tlp_iface = TLP_INVALID;
	main_desc = -1;
	err_line = err_file = -1;
	debug_any = (options.debug_options & (DEBUG_OVERFLOW | DEBUG_RANGESTOP | DEBUG_FLOAT)) ? 1 : 0;
	kcall_used = (unsigned char *)smalloc (K_MAX_SUPPORTED + 1);
	memset (kcall_used, 0, K_MAX_SUPPORTED + 1);
	note_label (0);
	/*}}}*/
	/*{{{  work out everything; nothing is written if anything is wrong*/
	decode_etc (etc_code);
	if (!n_errors) {
		classify_labels ();
	}
	if (!n_errors) {
		find_components ();
		model_pass ();
		find_main ();
	}
	if (n_errors) {
		fprintf (stderr, "%s: %d error%s: no output written\n", progname, n_errors, (n_errors == 1) ? "" : "s");
		return -1;
	}
	make_functions ();
	/*}}}*/
	if (object) {
		/*{{{  write the object file*/
		if (object_module (outfile) < 0) {
			if (n_errors) {
				fprintf (stderr, "%s: %d error%s: no output written\n", progname, n_errors, (n_errors == 1) ? "" : "s");
			}
			return -1;
		}
		/*}}}*/
	} else {
		/*{{{  write the C*/
		outf = fopen (outfile, "w");
		if (!outf) {
			fprintf (stderr, "%s: error: unable to open %s for writing: %s\n", progname, outfile, strerror (errno));
			return -1;
		}
		emit_module ();
		if (ferror (outf) || (fclose (outf) != 0)) {
			fprintf (stderr, "%s: error: failed to write %s: %s\n", progname, outfile, strerror (errno));
			unlink (outfile);
			return -1;
		}
		outf = NULL;
		/*}}}*/
	}
	/*{{{  names for the export table, if one is being written*/
	for (i = 0; i < nitems; i++) {
		if ((items[i].kind == WI_MAGIC) && (items[i].a == WM_EXPORT) && options.etab_filename) {
			if (!options.etabfile) {
				options.etabfile = fopen (options.etab_filename, "w");
				if (!options.etabfile) {
					fprintf (stderr, "%s: error: failed to open %s for writing: %s\n", progname, options.etab_filename, strerror (errno));
					break;
				}
			}
			if (items[i].slen > 7) {
				fprintf (options.etabfile, "%.*s\n", items[i].slen - 7, items[i].str + 7);
			}
		}
	}
	/*}}}*/
	if (options.verbose) {
		fprintf (stderr, "%s: %d items, %d functions, %d code addresses, %d bytes of data, %d scheduling points (%d places without one)\n",
				progname, nitems, nfuncs, ndescs, data_size, n_ticks, n_noticks);
	}
	return 0;
}
/*}}}*/
/*{{{  int etc_to_wasm_c (etc_chain *etc_code, char *outfile)*/
/*
 *	translates 32-bit ETC code (after etc_preoptimise) into C source in `outfile'.
 *	returns 0 on success, -1 on failure (having said why on stderr)
 */
int etc_to_wasm_c (etc_chain *etc_code, char *outfile)
{
	return translate (etc_code, outfile, 0);
}
/*}}}*/
/*{{{  int etc_to_wasm_object (etc_chain *etc_code, char *outfile)*/
/*
 *	translates 32-bit ETC code (after etc_preoptimise) into a WebAssembly object
 *	file `outfile', which is linked like the one that a compiler makes of the C.
 *	returns 0 on success, -1 on failure (having said why on stderr)
 */
int etc_to_wasm_object (etc_chain *etc_code, char *outfile)
{
	return translate (etc_code, outfile, 1);
}
/*}}}*/
