/*
 *	webterm-c.c -- the externals of the webterm module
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

#include "web.h"

/* PROC C.webterm.open (VAL INT columns, rows, RESULT TERMINAL term) */
void _webterm_open (word *w)
{
	WEB_INT_RESULT (w, 2) = web_term_open (WEB_INT (w, 0), WEB_INT (w, 1));
}

/* PROC C.webterm.close (VAL TERMINAL term) */
void _webterm_close (word *w)
{
	web_term_close (WEB_INT (w, 0));
}

/* PROC C.webterm.size (VAL TERMINAL term, RESULT INT columns, rows) */
void _webterm_size (word *w)
{
	WEB_INT_RESULT (w, 1) = web_term_size (WEB_INT (w, 0), 0);
	WEB_INT_RESULT (w, 2) = web_term_size (WEB_INT (w, 0), 1);
}

/* PROC C.webterm.resize (VAL TERMINAL term, VAL INT columns, rows) */
void _webterm_resize (word *w)
{
	web_term_resize (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2));
}

/* PROC C.webterm.title (VAL TERMINAL term, VAL []BYTE title) */
void _webterm_title (word *w)
{
	web_term_title (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.webterm.show (VAL TERMINAL term, VAL INT shown) */
void _webterm_show (word *w)
{
	web_term_show (WEB_INT (w, 0), WEB_INT (w, 1));
}

/* PROC C.webterm.node (VAL TERMINAL term, RESULT DOM.NODE node) */
void _webterm_node (word *w)
{
	WEB_INT_RESULT (w, 1) = web_term_node (WEB_INT (w, 0));
}

/* PROC C.webterm.place (VAL TERMINAL term, VAL DOM.NODE parent) */
void _webterm_place (word *w)
{
	web_term_place (WEB_INT (w, 0), WEB_INT (w, 1));
}

/* PROC C.webterm.listen (VAL DOM.QUEUE queue, VAL TERMINAL term) */
void _webterm_listen (word *w)
{
	web_term_listen (WEB_INT (w, 0), WEB_INT (w, 1));
}

/* PROC C.webterm.write (VAL TERMINAL term, VAL []BYTE bytes) */
void _webterm_write (word *w)
{
	web_term_write (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/*
 *	PROC B.webterm.read (VAL TERMINAL term, RESULT INT ch)
 *
 *	Waits for a byte from the keyboard of a terminal; negative when the
 *	terminal has been closed.  Like every blocking call it is called
 *	again after the host has signalled something, which need not be a
 *	key of this terminal: the host is asked each time.
 */
void _webterm_read (word *w)
{
	int ch = web_term_read (WEB_INT (w, 0));

	if (ch == -1) {
		ccsp_wasm_bcall_wait (CCSP_WASM_EV_DOM);
		return;
	}
	WEB_INT_RESULT (w, 1) = ch;
}
