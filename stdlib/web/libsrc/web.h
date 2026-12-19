/*
 *	web.h -- what the occam web libraries ask of the JavaScript host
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

#ifndef WEB_H
#define WEB_H

#include <ccsp_wasm.h>

/*
 *	The libraries dom, canvas and webterm are occam on top of C functions
 *	that the occam calls as externals ("C.dom.find" is _dom_find here),
 *	and those call the functions below, which the host provides in the
 *	import module "razor": host_caps is in every Razor host, the web_*
 *	ones come from its plug-in razor-plugin-web.js and exist in a page
 *	only.  In a host without them the first call of one ends the program
 *	with the host's message, so a program asks dom.available first.
 *
 *	Numbers cross as 32-bit integers and as floating point, never as
 *	64-bit integers; text as a pointer and a length in bytes, UTF-8,
 *	without a terminator.  A function that gives text keeps it in the
 *	host and returns its length; web_take_string then copies it.
 */
#define WEB_IMPORT(NAME) __attribute__((import_module ("razor"), import_name (NAME)))

/*{{{  the host*/
WEB_IMPORT ("host_caps") extern int web_host_caps (void);
/*}}}*/
/*{{{  handles and failures*/
WEB_IMPORT ("web_release") extern void web_release (int handle);
WEB_IMPORT ("web_valid") extern int web_valid (int handle);
WEB_IMPORT ("web_same") extern int web_same (int a, int b);
WEB_IMPORT ("web_error_count") extern int web_error_count (void);
WEB_IMPORT ("web_error_text") extern int web_error_text (void);
WEB_IMPORT ("web_take_string") extern int web_take_string (char *buffer, int size);
/*}}}*/
/*{{{  the document*/
WEB_IMPORT ("web_find") extern int web_find (int parent, const char *selector, int selector_len);
WEB_IMPORT ("web_create") extern int web_create (const char *tag, int tag_len);
WEB_IMPORT ("web_add") extern int web_add (int parent, const char *tag, int tag_len, const char *text, int text_len);
WEB_IMPORT ("web_append") extern void web_append (int parent, int child);
WEB_IMPORT ("web_insert_before") extern void web_insert_before (int parent, int child, int before);
WEB_IMPORT ("web_remove") extern void web_remove (int node);
WEB_IMPORT ("web_set_attribute") extern void web_set_attribute (int node, const char *name, int name_len, const char *value, int value_len);
WEB_IMPORT ("web_get_attribute") extern int web_get_attribute (int node, const char *name, int name_len);
WEB_IMPORT ("web_remove_attribute") extern void web_remove_attribute (int node, const char *name, int name_len);
WEB_IMPORT ("web_set_style") extern void web_set_style (int node, const char *name, int name_len, const char *value, int value_len);
WEB_IMPORT ("web_get_style") extern int web_get_style (int node, const char *name, int name_len);
/*}}}*/
/*{{{  properties and methods of any value*/
WEB_IMPORT ("web_get_string") extern int web_get_string (int object, const char *property, int property_len);
WEB_IMPORT ("web_set_string") extern void web_set_string (int object, const char *property, int property_len, const char *value, int value_len);
WEB_IMPORT ("web_get_int") extern int web_get_int (int object, const char *property, int property_len);
WEB_IMPORT ("web_set_int") extern void web_set_int (int object, const char *property, int property_len, int value);
WEB_IMPORT ("web_get_real") extern double web_get_real (int object, const char *property, int property_len);
WEB_IMPORT ("web_set_real") extern void web_set_real (int object, const char *property, int property_len, double value);
WEB_IMPORT ("web_get_bool") extern int web_get_bool (int object, const char *property, int property_len);
WEB_IMPORT ("web_set_bool") extern void web_set_bool (int object, const char *property, int property_len, int value);
WEB_IMPORT ("web_get_node") extern int web_get_node (int object, const char *property, int property_len);
WEB_IMPORT ("web_set_node") extern void web_set_node (int object, const char *property, int property_len, int value);
WEB_IMPORT ("web_new_string") extern int web_new_string (const char *text, int text_len);
WEB_IMPORT ("web_new_number") extern int web_new_number (double number);
WEB_IMPORT ("web_call") extern int web_call (int object, const char *method, int method_len, const int *arguments, int count, int want_result);
WEB_IMPORT ("web_call_string") extern void web_call_string (int object, const char *method, int method_len, const char *argument, int argument_len);
WEB_IMPORT ("web_call_numbers") extern void web_call_numbers (int object, const char *method, int method_len, const void *arguments, int count);
/*}}}*/
/*{{{  events and animation frames*/
WEB_IMPORT ("web_queue_open") extern int web_queue_open (void);
WEB_IMPORT ("web_queue_close") extern void web_queue_close (int queue);
WEB_IMPORT ("web_listen") extern void web_listen (int queue, int node, int mask, int flags);
WEB_IMPORT ("web_listen_named") extern void web_listen_named (int queue, int node, const char *name, int name_len, int flags, int id);
WEB_IMPORT ("web_unlisten") extern void web_unlisten (int queue, int node);
WEB_IMPORT ("web_event_next") extern int web_event_next (int queue, int *event);
WEB_IMPORT ("web_frame_count") extern int web_frame_count (void);
WEB_IMPORT ("web_frame_time") extern int web_frame_time (void);
/*}}}*/
/*{{{  canvas*/
WEB_IMPORT ("web_canvas_open") extern int web_canvas_open (int width, int height);
WEB_IMPORT ("web_canvas_check") extern int web_canvas_check (int node);
WEB_IMPORT ("web_canvas_size") extern int web_canvas_size (int canvas, int which);
WEB_IMPORT ("web_canvas_resize") extern void web_canvas_resize (int canvas, int which, int width, int height);
WEB_IMPORT ("web_canvas_colour") extern void web_canvas_colour (int canvas, int which, int rgb, int alpha);
WEB_IMPORT ("web_canvas_line_width") extern void web_canvas_line_width (int canvas, float width);
WEB_IMPORT ("web_canvas_font") extern void web_canvas_font (int canvas, const char *font, int font_len);
WEB_IMPORT ("web_canvas_state") extern void web_canvas_state (int canvas, int op, float a, float b);
WEB_IMPORT ("web_canvas_path") extern void web_canvas_path (int canvas, int op, int x, int y);
WEB_IMPORT ("web_canvas_arc") extern void web_canvas_arc (int canvas, int x, int y, int radius, float from, float to);
WEB_IMPORT ("web_canvas_rect") extern void web_canvas_rect (int canvas, int op, int x, int y, int width, int height);
WEB_IMPORT ("web_canvas_line") extern void web_canvas_line (int canvas, int x0, int y0, int x1, int y1);
WEB_IMPORT ("web_canvas_text") extern int web_canvas_text (int canvas, int op, const char *text, int text_len, int x, int y);
WEB_IMPORT ("web_canvas_put") extern void web_canvas_put (int canvas, const int *pixels, int raster_width, int raster_height, int sx, int sy, int width, int height, int dx, int dy);
WEB_IMPORT ("web_canvas_get") extern void web_canvas_get (int canvas, int x, int y, int *pixels, int width, int height);
/*}}}*/
/*{{{  terminals*/
WEB_IMPORT ("web_term_open") extern int web_term_open (int columns, int rows);
WEB_IMPORT ("web_term_close") extern void web_term_close (int terminal);
WEB_IMPORT ("web_term_size") extern int web_term_size (int terminal, int which);
WEB_IMPORT ("web_term_resize") extern void web_term_resize (int terminal, int columns, int rows);
WEB_IMPORT ("web_term_title") extern void web_term_title (int terminal, const char *title, int title_len);
WEB_IMPORT ("web_term_show") extern void web_term_show (int terminal, int shown);
WEB_IMPORT ("web_term_node") extern int web_term_node (int terminal);
WEB_IMPORT ("web_term_place") extern void web_term_place (int terminal, int parent);
WEB_IMPORT ("web_term_write") extern void web_term_write (int terminal, const char *bytes, int count);
WEB_IMPORT ("web_term_read") extern int web_term_read (int terminal);
WEB_IMPORT ("web_term_listen") extern void web_term_listen (int queue, int terminal);
/*}}}*/

/*{{{  the parameters of an external*/
/*
 *	An external is called with a pointer to its parameters, one word
 *	each: small values themselves (a REAL32 as its bits), a pointer for
 *	everything else (a REAL64 too), and an array as its pointer followed
 *	by its length.
 */
#define WEB_INT(W, N) ((int) (W)[N])
#define WEB_TEXT(W, N) ((const char *) (W)[N]), ((int) (W)[(N) + 1])
#define WEB_INT_RESULT(W, N) (*(int *) (W)[N])

static inline float web_real32 (const word *w, int n)
{
	float value;

	__builtin_memcpy (&value, &w[n], sizeof (value));
	return value;
}

/* a REAL64 is only as well aligned as a word */
static inline double web_real64 (const word *w, int n)
{
	double value;

	__builtin_memcpy (&value, (const void *) w[n], sizeof (value));
	return value;
}

static inline void web_real64_result (const word *w, int n, double value)
{
	__builtin_memcpy ((void *) w[n], &value, sizeof (value));
}
/*}}}*/

#endif	/* !WEB_H */
