/*
 *	etcwasm.h -- interface to the ETC to C translation for WebAssembly targets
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

#ifndef __ETCWASM_H
#define __ETCWASM_H

/*
 *	translates 32-bit ETC code (after etc_preoptimise) into C source in `outfile'.
 *	returns 0 on success, -1 on failure (having said why on stderr)
 */
extern int etc_to_wasm_c (etc_chain *etc_code, char *outfile);
extern int etc_to_wasm_object (etc_chain *etc_code, char *outfile);

#endif	/* !__ETCWASM_H */
