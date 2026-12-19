/*
 *	externals-c.c -- the C side of externals.occ: each function gets a pointer
 *	to its parameters, one word each (two for an array: address, size)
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

void _sum3 (intptr_t *w)
{
	*(int *) w[2] = (int) w[0] + (int) w[1];
}

void _fill (intptr_t *w)
{
	unsigned char *buf = (unsigned char *) w[1];
	int size = (int) w[2];
	int i;

	for (i = 0; i < size; i++) {
		buf[i] = (unsigned char) (w[0] + i);
	}
	*(int *) w[3] = size;
}

void _slow_sum (intptr_t *w)
{
	*(int *) w[2] = (int) w[0] + (int) w[1];
}

void _slow_mul (intptr_t *w)
{
	*(int *) w[2] = (int) w[0] * (int) w[1];
}
