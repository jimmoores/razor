/*
 *	wasmobj.c -- writer of WebAssembly object files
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
 *	The file written here is a relocatable WebAssembly module: an ordinary
 *	module (types, imports, functions, code, data) followed by the custom
 *	sections "linking" (the symbol table and the names of the data segments)
 *	and "reloc.CODE" / "reloc.DATA" (the places that hold the index of a
 *	function or the address of data, which the linker fills in).  The format
 *	is the one LLVM's tools use; it is described in "WebAssembly Object File
 *	Linking" of the WebAssembly tool conventions.
 *
 *	What is undefined here is imported from the module "env"; the linker
 *	matches such imports with the definitions of other files by name.  The
 *	memory is imported too.
 *
 *	Nothing here knows about occam: etcwasm.c decides what goes in.
 */

/*{{{  includes*/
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

#include "main.h"
#include "support.h"
#include "wasmobj.h"

#ifndef VERSION
#define VERSION "unknown"
#endif
/*}}}*/
/*{{{  private types and data*/
typedef struct TAG_wobuf {
	unsigned char *data;
	int len, max;
} wobuf;

typedef struct TAG_woreloc {
	int kind;
	int offset;			/* in the function body or the segment */
	int sym;
	int addend;
} woreloc;

typedef struct TAG_wotype {
	char *params;
	char *results;
} wotype;

#define WOSYM_FUNC	0
#define WOSYM_DATA	1

#define WOFLAG_LOCAL		0x02
#define WOFLAG_HIDDEN		0x04
#define WOFLAG_UNDEFINED	0x10

typedef struct TAG_wosym {
	int kind;
	char *name;
	int defined;
	int local;
	int type;			/* function: its type */
	int ordinal;			/* function: place among the imported, or among the defined functions */
	int segment, offset, size;	/* defined data */
} wosym;

typedef struct TAG_wofunc {
	int sym;
	wobuf body;			/* locals and code, without the size in front */
	woreloc *relocs;
	int nrelocs, maxrelocs;
	int done;
} wofunc;

typedef struct TAG_woseg {
	char *name;
	int align;
	int size;
	unsigned char *bytes;
	woreloc *relocs;
	int nrelocs, maxrelocs;
	int address;			/* where it is in the memory of this file alone */
} woseg;

static wotype *types = NULL;
static int ntypes = 0, maxtypes = 0;
static wosym *syms = NULL;
static int nsyms = 0, maxsyms = 0;
static wofunc *funcs = NULL;
static int nfuncs = 0, maxfuncs = 0;
static woseg *segs = NULL;
static int nsegs = 0, maxsegs = 0;
static int nimports = 0;		/* imported functions */
static wofunc *cur = NULL;		/* the function whose body is being written */
/*}}}*/

/*{{{  buffers*/
static void buf_need (wobuf *b, int more)
{
	if ((b->len + more) > b->max) {
		int newmax = b->max ? (b->max * 2) : 256;

		while (newmax < (b->len + more)) {
			newmax *= 2;
		}
		b->data = (unsigned char *)srealloc (b->data, b->max, newmax);
		b->max = newmax;
	}
	return;
}

static void buf_byte (wobuf *b, int v)
{
	buf_need (b, 1);
	b->data[b->len++] = (unsigned char)v;
	return;
}

static void buf_bytes (wobuf *b, const unsigned char *bytes, int len)
{
	if (len > 0) {
		buf_need (b, len);
		memcpy (b->data + b->len, bytes, len);
		b->len += len;
	}
	return;
}

static void buf_u (wobuf *b, unsigned int v)
{
	do {
		int byte = v & 0x7f;

		v >>= 7;
		buf_byte (b, byte | (v ? 0x80 : 0));
	} while (v);
	return;
}

static void buf_s64 (wobuf *b, long long v)
{
	int more = 1;

	while (more) {
		int byte = (int)(v & 0x7f);

		v >>= 7;		/* arithmetic shift: the compilers tranx86 is built with all do that */
		if (((v == 0) && !(byte & 0x40)) || ((v == -1) && (byte & 0x40))) {
			more = 0;
		} else {
			byte |= 0x80;
		}
		buf_byte (b, byte);
	}
	return;
}

/* a number the linker replaces: always five bytes, whatever its value */
static void buf_u_padded (wobuf *b, unsigned int v)
{
	int i;

	for (i = 0; i < 5; i++) {
		buf_byte (b, (v & 0x7f) | ((i < 4) ? 0x80 : 0));
		v >>= 7;
	}
	return;
}

static void buf_s_padded (wobuf *b, int v)
{
	int i;

	for (i = 0; i < 5; i++) {
		buf_byte (b, (v & 0x7f) | ((i < 4) ? 0x80 : 0));
		v >>= 7;
	}
	return;
}

static void buf_name (wobuf *b, const char *name)
{
	int len = strlen (name);

	buf_u (b, len);
	buf_bytes (b, (const unsigned char *)name, len);
	return;
}

static void buf_free (wobuf *b)
{
	if (b->data) {
		sfree (b->data);
	}
	b->data = NULL;
	b->len = b->max = 0;
	return;
}

static int valtype (char letter)
{
	switch (letter) {
	case 'I':
		return 0x7e;
	case 'f':
		return 0x7d;
	case 'F':
		return 0x7c;
	default:
		return 0x7f;
	}
}
/*}}}*/
/*{{{  void wo_begin (void)*/
void wo_begin (void)
{
	types = NULL;
	ntypes = maxtypes = 0;
	syms = NULL;
	nsyms = maxsyms = 0;
	funcs = NULL;
	nfuncs = maxfuncs = 0;
	segs = NULL;
	nsegs = maxsegs = 0;
	nimports = 0;
	cur = NULL;
	return;
}
/*}}}*/
/*{{{  void wo_end (void)*/
void wo_end (void)
{
	int i;

	for (i = 0; i < ntypes; i++) {
		sfree (types[i].params);
		sfree (types[i].results);
	}
	for (i = 0; i < nsyms; i++) {
		sfree (syms[i].name);
	}
	for (i = 0; i < nfuncs; i++) {
		buf_free (&(funcs[i].body));
		if (funcs[i].relocs) {
			sfree (funcs[i].relocs);
		}
	}
	for (i = 0; i < nsegs; i++) {
		sfree (segs[i].name);
		sfree (segs[i].bytes);
		if (segs[i].relocs) {
			sfree (segs[i].relocs);
		}
	}
	if (types) {
		sfree (types);
	}
	if (syms) {
		sfree (syms);
	}
	if (funcs) {
		sfree (funcs);
	}
	if (segs) {
		sfree (segs);
	}
	wo_begin ();
	return;
}
/*}}}*/
/*{{{  int wo_type (const char *params, const char *results)*/
int wo_type (const char *params, const char *results)
{
	int i;

	for (i = 0; i < ntypes; i++) {
		if (!strcmp (types[i].params, params) && !strcmp (types[i].results, results)) {
			return i;
		}
	}
	if (ntypes == maxtypes) {
		int newmax = maxtypes ? (maxtypes * 2) : 16;

		types = (wotype *)srealloc (types, maxtypes * sizeof (wotype), newmax * sizeof (wotype));
		maxtypes = newmax;
	}
	types[ntypes].params = string_dup ((char *)params);
	types[ntypes].results = string_dup ((char *)results);
	return ntypes++;
}
/*}}}*/
/*{{{  symbols*/
static int new_sym (int kind, const char *name)
{
	if (nsyms == maxsyms) {
		int newmax = maxsyms ? (maxsyms * 2) : 64;

		syms = (wosym *)srealloc (syms, maxsyms * sizeof (wosym), newmax * sizeof (wosym));
		maxsyms = newmax;
	}
	memset (&(syms[nsyms]), 0, sizeof (wosym));
	syms[nsyms].kind = kind;
	syms[nsyms].name = string_dup ((char *)name);
	return nsyms++;
}

int wo_func_undefined (const char *name, int type)
{
	int s = new_sym (WOSYM_FUNC, name);

	syms[s].type = type;
	syms[s].ordinal = nimports++;
	return s;
}

int wo_func_defined (const char *name, int type, int local)
{
	int s = new_sym (WOSYM_FUNC, name);

	if (nfuncs == maxfuncs) {
		int newmax = maxfuncs ? (maxfuncs * 2) : 32;

		funcs = (wofunc *)srealloc (funcs, maxfuncs * sizeof (wofunc), newmax * sizeof (wofunc));
		maxfuncs = newmax;
	}
	memset (&(funcs[nfuncs]), 0, sizeof (wofunc));
	funcs[nfuncs].sym = s;
	syms[s].type = type;
	syms[s].defined = 1;
	syms[s].local = local;
	syms[s].ordinal = nfuncs++;
	return s;
}

int wo_data_undefined (const char *name)
{
	return new_sym (WOSYM_DATA, name);
}

int wo_data_defined (const char *name, int segment, int offset, int size, int local)
{
	int s = new_sym (WOSYM_DATA, name);

	syms[s].defined = 1;
	syms[s].local = local;
	syms[s].segment = segment;
	syms[s].offset = offset;
	syms[s].size = size;
	return s;
}
/*}}}*/
/*{{{  data segments*/
int wo_segment (const char *name, int align, int size)
{
	if (nsegs == maxsegs) {
		int newmax = maxsegs ? (maxsegs * 2) : 16;

		segs = (woseg *)srealloc (segs, maxsegs * sizeof (woseg), newmax * sizeof (woseg));
		maxsegs = newmax;
	}
	memset (&(segs[nsegs]), 0, sizeof (woseg));
	segs[nsegs].name = string_dup ((char *)name);
	segs[nsegs].align = align;
	segs[nsegs].size = size;
	segs[nsegs].bytes = (unsigned char *)smalloc (size + 4);
	memset (segs[nsegs].bytes, 0, size + 4);
	return nsegs++;
}

unsigned char *wo_segment_bytes (int segment)
{
	return segs[segment].bytes;
}

void wo_segment_word (int segment, int offset, unsigned int value)
{
	unsigned char *p = segs[segment].bytes + offset;

	p[0] = value & 0xff;
	p[1] = (value >> 8) & 0xff;
	p[2] = (value >> 16) & 0xff;
	p[3] = (value >> 24) & 0xff;
	return;
}

static void add_reloc (woreloc **relocs, int *n, int *max, int kind, int offset, int sym, int addend)
{
	if (*n == *max) {
		int newmax = *max ? (*max * 2) : 32;

		*relocs = (woreloc *)srealloc (*relocs, *max * sizeof (woreloc), newmax * sizeof (woreloc));
		*max = newmax;
	}
	(*relocs)[*n].kind = kind;
	(*relocs)[*n].offset = offset;
	(*relocs)[*n].sym = sym;
	(*relocs)[*n].addend = addend;
	(*n)++;
	return;
}

void wo_segment_reloc (int segment, int offset, int kind, int sym, int addend)
{
	woseg *sg = &(segs[segment]);

	add_reloc (&(sg->relocs), &(sg->nrelocs), &(sg->maxrelocs), kind, offset, sym, addend);
	return;
}
/*}}}*/
/*{{{  function bodies*/
void wo_body_begin (int sym, const char *locals)
{
	int i, groups = 0;

	cur = &(funcs[syms[sym].ordinal]);
	cur->body.len = 0;
	cur->nrelocs = 0;
	/* the locals, as runs of one type */
	for (i = 0; locals[i] != '\0'; i++) {
		if (!i || (locals[i] != locals[i - 1])) {
			groups++;
		}
	}
	buf_u (&(cur->body), groups);
	for (i = 0; locals[i] != '\0'; ) {
		int j;

		for (j = i; locals[j] == locals[i]; j++);
		buf_u (&(cur->body), j - i);
		buf_byte (&(cur->body), valtype (locals[i]));
		i = j;
	}
	return;
}

void wo_body_end (void)
{
	buf_byte (&(cur->body), 0x0b);
	cur->done = 1;
	cur = NULL;
	return;
}

void wo_op (int byte)
{
	buf_byte (&(cur->body), byte);
	return;
}

void wo_u (unsigned int v)
{
	buf_u (&(cur->body), v);
	return;
}

void wo_s (int v)
{
	buf_s64 (&(cur->body), (long long)v);
	return;
}

void wo_s64 (long long v)
{
	buf_s64 (&(cur->body), v);
	return;
}

void wo_bytes (const unsigned char *bytes, int len)
{
	buf_bytes (&(cur->body), bytes, len);
	return;
}

void wo_reloc (int kind, int sym, int addend)
{
	add_reloc (&(cur->relocs), &(cur->nrelocs), &(cur->maxrelocs), kind, cur->body.len, sym, addend);
	if ((kind == WO_R_MEMORY_ADDR_SLEB) || (kind == WO_R_TABLE_INDEX_SLEB)) {
		buf_s_padded (&(cur->body), 0);
	} else {
		buf_u_padded (&(cur->body), 0);
	}
	return;
}

int wo_body_size (void)
{
	return cur ? cur->body.len : 0;
}
/*}}}*/
/*{{{  writing the file*/
static void put_section (wobuf *out, int id, wobuf *payload)
{
	buf_byte (out, id);
	buf_u (out, payload->len);
	buf_bytes (out, payload->data, payload->len);
	payload->len = 0;
	return;
}

static void put_relocs (wobuf *sec, woreloc *relocs, int n, int base)
{
	int i;

	for (i = 0; i < n; i++) {
		buf_byte (sec, relocs[i].kind);
		buf_u (sec, base + relocs[i].offset);
		buf_u (sec, relocs[i].sym);
		if ((relocs[i].kind == WO_R_MEMORY_ADDR_LEB) || (relocs[i].kind == WO_R_MEMORY_ADDR_SLEB) || (relocs[i].kind == WO_R_MEMORY_ADDR_I32)) {
			buf_s64 (sec, (long long)relocs[i].addend);
		}
	}
	return;
}

/*
 *	writes the object file; returns 0, or -1 having said why on stderr
 */
int wo_write (const char *filename)
{
	static const unsigned char header[8] = {0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00};
	wobuf out = {NULL, 0, 0};
	wobuf sec = {NULL, 0, 0};
	wobuf sub = {NULL, 0, 0};
	wobuf rcode = {NULL, 0, 0};
	wobuf rdata = {NULL, 0, 0};
	int nsections = 0;
	int codesec = -1, datasec = -1;
	int ncoderelocs = 0, ndatarelocs = 0;
	int memsize = 0;
	int i, j;
	FILE *f;

	for (i = 0; i < nfuncs; i++) {
		if (!funcs[i].done) {
			fprintf (stderr, "%s: internal error: function %s has no body\n", progname, syms[funcs[i].sym].name);
			return -1;
		}
	}
	/* where each segment would be if this file were all there is */
	for (i = 0; i < nsegs; i++) {
		int mask = (1 << segs[i].align) - 1;

		memsize = (memsize + mask) & ~mask;
		segs[i].address = memsize;
		memsize += segs[i].size;
	}
	buf_bytes (&out, header, 8);
	/*{{{  types*/
	buf_u (&sec, ntypes);
	for (i = 0; i < ntypes; i++) {
		buf_byte (&sec, 0x60);
		buf_u (&sec, strlen (types[i].params));
		for (j = 0; types[i].params[j] != '\0'; j++) {
			buf_byte (&sec, valtype (types[i].params[j]));
		}
		buf_u (&sec, strlen (types[i].results));
		for (j = 0; types[i].results[j] != '\0'; j++) {
			buf_byte (&sec, valtype (types[i].results[j]));
		}
	}
	put_section (&out, 1, &sec);
	nsections++;
	/*}}}*/
	/*{{{  imports: the memory, then the undefined functions in the order of their indices*/
	buf_u (&sec, nimports + 1);
	buf_name (&sec, "env");
	buf_name (&sec, "__linear_memory");
	buf_byte (&sec, 0x02);
	buf_byte (&sec, 0x00);
	buf_u (&sec, (memsize + 0xffff) >> 16);
	for (j = 0; j < nimports; j++) {
		for (i = 0; i < nsyms; i++) {
			if ((syms[i].kind == WOSYM_FUNC) && !syms[i].defined && (syms[i].ordinal == j)) {
				buf_name (&sec, "env");
				buf_name (&sec, syms[i].name);
				buf_byte (&sec, 0x00);
				buf_u (&sec, syms[i].type);
				break;
			}
		}
	}
	put_section (&out, 2, &sec);
	nsections++;
	/*}}}*/
	/*{{{  functions*/
	buf_u (&sec, nfuncs);
	for (i = 0; i < nfuncs; i++) {
		buf_u (&sec, syms[funcs[i].sym].type);
	}
	put_section (&out, 3, &sec);
	nsections++;
	/*}}}*/
	/*{{{  number of data segments*/
	if (nsegs) {
		buf_u (&sec, nsegs);
		put_section (&out, 12, &sec);
		nsections++;
	}
	/*}}}*/
	/*{{{  code*/
	buf_u (&sec, nfuncs);
	for (i = 0; i < nfuncs; i++) {
		buf_u (&sec, funcs[i].body.len);
		put_relocs (&rcode, funcs[i].relocs, funcs[i].nrelocs, sec.len);
		ncoderelocs += funcs[i].nrelocs;
		buf_bytes (&sec, funcs[i].body.data, funcs[i].body.len);
	}
	codesec = nsections++;
	put_section (&out, 10, &sec);
	/*}}}*/
	/*{{{  data*/
	if (nsegs) {
		buf_u (&sec, nsegs);
		for (i = 0; i < nsegs; i++) {
			buf_byte (&sec, 0x00);
			buf_byte (&sec, 0x41);
			buf_s64 (&sec, (long long)segs[i].address);
			buf_byte (&sec, 0x0b);
			buf_u (&sec, segs[i].size);
			put_relocs (&rdata, segs[i].relocs, segs[i].nrelocs, sec.len);
			ndatarelocs += segs[i].nrelocs;
			buf_bytes (&sec, segs[i].bytes, segs[i].size);
		}
		datasec = nsections++;
		put_section (&out, 11, &sec);
	}
	/*}}}*/
	/*{{{  linking: the symbols and what the data segments are called*/
	buf_name (&sec, "linking");
	buf_u (&sec, 2);
	buf_u (&sub, nsyms);
	for (i = 0; i < nsyms; i++) {
		wosym *s = &(syms[i]);
		int flags = s->defined ? (s->local ? WOFLAG_LOCAL : WOFLAG_HIDDEN) : WOFLAG_UNDEFINED;

		buf_byte (&sub, s->kind);
		buf_u (&sub, flags);
		if (s->kind == WOSYM_FUNC) {
			buf_u (&sub, s->defined ? (nimports + s->ordinal) : s->ordinal);
			if (s->defined) {
				buf_name (&sub, s->name);
			}
		} else {
			buf_name (&sub, s->name);
			if (s->defined) {
				buf_u (&sub, s->segment);
				buf_u (&sub, s->offset);
				buf_u (&sub, s->size);
			}
		}
	}
	buf_byte (&sec, 8);
	buf_u (&sec, sub.len);
	buf_bytes (&sec, sub.data, sub.len);
	sub.len = 0;
	if (nsegs) {
		buf_u (&sub, nsegs);
		for (i = 0; i < nsegs; i++) {
			buf_name (&sub, segs[i].name);
			buf_u (&sub, segs[i].align);
			buf_u (&sub, 0);
		}
		buf_byte (&sec, 5);
		buf_u (&sec, sub.len);
		buf_bytes (&sec, sub.data, sub.len);
		sub.len = 0;
	}
	put_section (&out, 0, &sec);
	nsections++;
	/*}}}*/
	/*{{{  relocations*/
	if (ncoderelocs) {
		buf_name (&sec, "reloc.CODE");
		buf_u (&sec, codesec);
		buf_u (&sec, ncoderelocs);
		buf_bytes (&sec, rcode.data, rcode.len);
		put_section (&out, 0, &sec);
		nsections++;
	}
	if (ndatarelocs) {
		buf_name (&sec, "reloc.DATA");
		buf_u (&sec, datasec);
		buf_u (&sec, ndatarelocs);
		buf_bytes (&sec, rdata.data, rdata.len);
		put_section (&out, 0, &sec);
		nsections++;
	}
	/*}}}*/
	/*{{{  producers: who wrote the file (a linker that only links what this translator writes looks for it)*/
	buf_name (&sec, "producers");
	buf_u (&sec, 1);
	buf_name (&sec, "processed-by");
	buf_u (&sec, 1);
	buf_name (&sec, "tranx86");
	buf_name (&sec, VERSION);
	put_section (&out, 0, &sec);
	nsections++;
	/*}}}*/
	buf_free (&sec);
	buf_free (&sub);
	buf_free (&rcode);
	buf_free (&rdata);
	f = fopen (filename, "wb");
	if (!f) {
		fprintf (stderr, "%s: error: unable to open %s for writing: %s\n", progname, filename, strerror (errno));
		buf_free (&out);
		return -1;
	}
	if ((fwrite (out.data, 1, out.len, f) != (size_t)out.len) || (fclose (f) != 0)) {
		fprintf (stderr, "%s: error: failed to write %s: %s\n", progname, filename, strerror (errno));
		unlink (filename);
		buf_free (&out);
		return -1;
	}
	buf_free (&out);
	return 0;
}
/*}}}*/
