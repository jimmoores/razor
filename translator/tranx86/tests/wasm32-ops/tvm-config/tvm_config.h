/*
 *	tvm_config.h -- how the Transterpreter sources that the instruction
 *	tests borrow are configured (see ../tvm-check.c); the Transterpreter's
 *	own build generates its tvm_config.h with configure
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

#ifndef TVM_CONFIG_H
#define TVM_CONFIG_H

#define HAVE_INTTYPES_H 1
#define HAVE_STRING_H 1

/* a 32-bit little-endian transputer */
#define TVM_WORD_LENGTH 4
#define TVM_LITTLE_ENDIAN 1
/* a T4: the integer instructions and FMUL, not the T8's floating-point unit */
#define TVM_EMULATE_T4 1
/* the T9000's byte and 16-bit instructions */
#define TVM_SHORT_OPS 1
/* TVM_HAVE_TWOWORD is left out on purpose: the long arithmetic is then done a word at a time */

#define TVM_OS_NONE 1
#define TVM_USE_INLINE 1
#define TVM_USE_MEMCPY 1
#define TVM_USE_MEMSET 1

#endif	/* !TVM_CONFIG_H */
