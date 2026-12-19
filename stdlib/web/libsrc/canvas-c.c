/*
 *	canvas-c.c -- the externals of the canvas module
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

/* PROC C.canvas.caps (RESULT INT caps) */
void _canvas_caps (word *w)
{
	WEB_INT_RESULT (w, 0) = web_host_caps ();
}

/* PROC C.canvas.open (VAL INT width, height, RESULT DOM.NODE canvas) */
void _canvas_open (word *w)
{
	WEB_INT_RESULT (w, 2) = web_canvas_open (WEB_INT (w, 0), WEB_INT (w, 1));
}

/* PROC C.canvas.check (VAL DOM.NODE node, RESULT INT is.canvas) */
void _canvas_check (word *w)
{
	WEB_INT_RESULT (w, 1) = web_canvas_check (WEB_INT (w, 0));
}

/* PROC C.canvas.size (VAL DOM.NODE canvas, VAL INT which, RESULT INT width, height) */
void _canvas_size (word *w)
{
	WEB_INT_RESULT (w, 2) = web_canvas_size (WEB_INT (w, 0), 2 * WEB_INT (w, 1));
	WEB_INT_RESULT (w, 3) = web_canvas_size (WEB_INT (w, 0), 2 * WEB_INT (w, 1) + 1);
}

/* PROC C.canvas.resize (VAL DOM.NODE canvas, VAL INT which, width, height) */
void _canvas_resize (word *w)
{
	web_canvas_resize (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2), WEB_INT (w, 3));
}

/* PROC C.canvas.colour (VAL DOM.NODE canvas, VAL INT which, colour, alpha) */
void _canvas_colour (word *w)
{
	web_canvas_colour (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2), WEB_INT (w, 3));
}

/* PROC C.canvas.line.width (VAL DOM.NODE canvas, VAL REAL32 width) */
void _canvas_line_width (word *w)
{
	web_canvas_line_width (WEB_INT (w, 0), web_real32 (w, 1));
}

/* PROC C.canvas.font (VAL DOM.NODE canvas, VAL []BYTE font) */
void _canvas_font (word *w)
{
	web_canvas_font (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.canvas.state (VAL DOM.NODE canvas, VAL INT op, VAL REAL32 a, b) */
void _canvas_state (word *w)
{
	web_canvas_state (WEB_INT (w, 0), WEB_INT (w, 1), web_real32 (w, 2), web_real32 (w, 3));
}

/* PROC C.canvas.path (VAL DOM.NODE canvas, VAL INT op, x, y) */
void _canvas_path (word *w)
{
	web_canvas_path (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2), WEB_INT (w, 3));
}

/* PROC C.canvas.arc (VAL DOM.NODE canvas, VAL INT x, y, radius, VAL REAL32 from, to) */
void _canvas_arc (word *w)
{
	web_canvas_arc (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2), WEB_INT (w, 3), web_real32 (w, 4), web_real32 (w, 5));
}

/* PROC C.canvas.rect (VAL DOM.NODE canvas, VAL INT op, x, y, width, height) */
void _canvas_rect (word *w)
{
	web_canvas_rect (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2), WEB_INT (w, 3), WEB_INT (w, 4), WEB_INT (w, 5));
}

/* PROC C.canvas.line (VAL DOM.NODE canvas, VAL INT x0, y0, x1, y1) */
void _canvas_line (word *w)
{
	web_canvas_line (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2), WEB_INT (w, 3), WEB_INT (w, 4));
}

/* PROC C.canvas.text (VAL DOM.NODE canvas, VAL INT op, VAL []BYTE text, VAL INT x, y, RESULT INT width) */
void _canvas_text (word *w)
{
	WEB_INT_RESULT (w, 6) = web_canvas_text (WEB_INT (w, 0), WEB_INT (w, 1), WEB_TEXT (w, 2), WEB_INT (w, 4), WEB_INT (w, 5));
}

/*
 *	PROC C.canvas.put (VAL DOM.NODE canvas, VAL [][]INT raster, VAL INT sx, sy, width, height, x, y)
 *
 *	A raster is an array of rows: its first dimension is its height.
 */
void _canvas_put (word *w)
{
	web_canvas_put (WEB_INT (w, 0), (const int *) w[1], WEB_INT (w, 3), WEB_INT (w, 2), WEB_INT (w, 4), WEB_INT (w, 5),
			WEB_INT (w, 6), WEB_INT (w, 7), WEB_INT (w, 8), WEB_INT (w, 9));
}

/* PROC C.canvas.get (VAL DOM.NODE canvas, VAL INT x, y, [][]INT pixels) */
void _canvas_get (word *w)
{
	web_canvas_get (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2), (int *) w[3], WEB_INT (w, 5), WEB_INT (w, 4));
}
