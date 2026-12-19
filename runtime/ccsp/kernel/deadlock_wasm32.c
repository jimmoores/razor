/*
 *	deadlock_wasm32.c -- run-time deadlock handling (WebAssembly version)
 *	Copyright (C) 2000-2002 Fred Barnes  <frmb2@ukc.ac.uk>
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
 *	deadlock.c reports where the deadlocked processes are: it searches
 *	the workspaces it has been given for return addresses and decodes
 *	the machine instructions it finds there.  There is nothing of the
 *	kind to decode in a WebAssembly module (a code address is the
 *	address of a label descriptor), so a deadlock is reported without
 *	locations, and the workspaces need not be remembered.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <stdio.h>

#define __DEADLOCK_C

#include <kernel.h>
#include <rts.h>
#include <deadlock.h>
#include <arch/atomics.h>

/*{{{  void ccsp_deadlock_init (void)*/
/*
 * 	initialises deadlock debugging data
 */
void ccsp_deadlock_init (void)
{
	return;
}
/*}}}*/
/*{{{  void ccsp_give_ws_code (char *ws, int ws_bytes, unsigned char *codeptr)*/
/*
 *	used to add a workspace for deadlock debugging
 */
void ccsp_give_ws_code (char *ws, int ws_bytes, unsigned char *codeptr)
{
	return;
}
/*}}}*/
/*{{{  void ccsp_take_ws (char *ws)*/
/*
 *	removes a workspace added with `ccsp_give_ws_code'
 */
void ccsp_take_ws (char *ws)
{
	return;
}
/*}}}*/
/*{{{  void ccsp_kernel_deadlock (void)*/
/*
 *	called when the kernel deadlocks
 */
void ccsp_kernel_deadlock (void)
{
	if (att_val (&(ccsp_shutdown))) {
		ccsp_kernel_exit (0, 0);
	}

	ccsp_dead (0);
}
/*}}}*/
