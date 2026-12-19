/*
 *	webraster-c.c -- the external of the webraster module
 *	Copyright (C) 2026 The Razor developers
 *
 *	This library is free software; you can redistribute it and/or
 *	modify it under the terms of the GNU Lesser General Public
 *	License as published by the Free Software Foundation, either
 *	version 2 of the License, or (at your option) any later version.
 *
 *	This library is distributed in the hope that it will be useful,
 *	but WITHOUT ANY WARRANTY; without even the implied warranty of
 *	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *	Lesser General Public License for more details.
 *
 *	You should have received a copy of the GNU Lesser General Public
 *	License along with this library.  If not, see
 *	<http://www.gnu.org/licenses/>.
 */

#include <stdio.h>

#include "web.h"

/*
 *	PROC C.webraster.no.page ()
 *
 *	A raster display was asked for where there is no web page to show
 *	it in.  A display process has no channel to say so on, and the
 *	program is about to be stopped: the reason goes to the standard
 *	error stream, as the messages of the run-time system do.
 */
void _webraster_no_page (word *w)
{
	(void) w;
	fputs ("raster display: there is no web page here to show a display in (this program needs a browser)\n", stderr);
	fflush (stderr);
}
