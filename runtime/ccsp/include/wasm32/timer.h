/*
 *	Portable timer interface definitions (WebAssembly version)
 *	Copyright (C) 1996-1999 Jim Moores
 *	Modifications (C) 2001-2005 Fred Barnes  <frmb@kent.ac.uk>
 *	Modifications (C) 2007 Carl Ritson <cgr@kent.ac.uk>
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

#ifndef WASM32_TIMER_H
#define WASM32_TIMER_H

#if defined(HAVE_CONFIG_H)
#include <config.h>
#endif

#include <sched_types.h>
#include <wasm32/ccsp_types.h>

/* the only clock is the host's, read through the system interface */
static inline Time Time_GetTime (sched_t *sched)
{
	return ccsp_rtime ();
}

#endif	/* !WASM32_TIMER_H */

