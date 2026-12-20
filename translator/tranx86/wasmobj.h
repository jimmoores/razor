/*
 *	wasmobj.h -- interface to the writer of WebAssembly object files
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

#ifndef __WASMOBJ_H
#define __WASMOBJ_H

/*
 *	One object file is built at a time: wo_begin (), then types, symbols,
 *	data segments and function bodies in any order, then wo_write () and
 *	wo_end ().  The file is a relocatable WebAssembly module as the linker
 *	of LLVM (wasm-ld) reads it.
 *
 *	Types of values are written as letters: 'i' i32, 'I' i64, 'f' f32,
 *	'F' f64.
 */

/* the relocations that are used (the numbers are those of the file format) */
#define WO_R_FUNCTION_INDEX_LEB	0	/* index of a function, as the operand of a call */
#define WO_R_TABLE_INDEX_SLEB	1	/* pointer to a function, as the operand of i32.const */
#define WO_R_TABLE_INDEX_I32	2	/* pointer to a function, as a word of data */
#define WO_R_MEMORY_ADDR_LEB	3	/* address of data, as the offset of a load or store */
#define WO_R_MEMORY_ADDR_SLEB	4	/* address of data, as the operand of i32.const */
#define WO_R_MEMORY_ADDR_I32	5	/* address of data, as a word of data */

extern void wo_begin (void);
extern void wo_end (void);
extern int wo_write (const char *filename);

/* a function type, for example wo_type ("iiii", "I"); returns its index */
extern int wo_type (const char *params, const char *results);

/* symbols; each returns the index of the symbol, which relocations refer to */
extern int wo_func_undefined (const char *name, int type);
extern int wo_func_defined (const char *name, int type, int local);
extern int wo_data_undefined (const char *name);
extern int wo_data_defined (const char *name, int segment, int offset, int size, int local);

/* a data segment of `size' zero bytes, aligned to 1 << align; returns its index */
extern int wo_segment (const char *name, int align, int size);
extern unsigned char *wo_segment_bytes (int segment);
extern void wo_segment_word (int segment, int offset, unsigned int value);
extern void wo_segment_reloc (int segment, int offset, int kind, int sym, int addend);

/* the body of a defined function: its locals (after the parameters), then its code */
extern void wo_body_begin (int sym, const char *locals);
extern void wo_body_end (void);
extern void wo_op (int byte);
extern void wo_u (unsigned int v);
extern void wo_s (int v);
extern void wo_s64 (long long v);
extern void wo_bytes (const unsigned char *bytes, int len);
extern void wo_reloc (int kind, int sym, int addend);
extern int wo_body_size (void);

#endif	/* !__WASMOBJ_H */
