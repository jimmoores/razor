/*
 *	ccalls-c.c -- the C side of ccalls.occ: the count of calls of C
 *	functions as a function sees it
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
#include <stdint.h>
#include <ccsp_wasm.h>

/* PROC C.count (RESULT INT n): the calls that are left before the kernel is told */
void _count (intptr_t *w)
{
	*(int *) w[0] = ccsp_occam_regs.ccalls;
}
