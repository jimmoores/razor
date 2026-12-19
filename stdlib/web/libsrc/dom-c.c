/*
 *	dom-c.c -- the externals of the dom module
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

/*{{{  the host, handles and failures*/
/* PROC C.dom.caps (RESULT INT caps) */
void _dom_caps (word *w)
{
	WEB_INT_RESULT (w, 0) = web_host_caps ();
}

/* PROC C.dom.release (VAL DOM.NODE node) */
void _dom_release (word *w)
{
	web_release (WEB_INT (w, 0));
}

/* PROC C.dom.valid (VAL DOM.NODE node, RESULT INT valid) */
void _dom_valid (word *w)
{
	WEB_INT_RESULT (w, 1) = web_valid (WEB_INT (w, 0));
}

/* PROC C.dom.same (VAL DOM.NODE a, b, RESULT INT same) */
void _dom_same (word *w)
{
	WEB_INT_RESULT (w, 2) = web_same (WEB_INT (w, 0), WEB_INT (w, 1));
}

/* PROC C.dom.error.count (RESULT INT count) */
void _dom_error_count (word *w)
{
	WEB_INT_RESULT (w, 0) = web_error_count ();
}

/* PROC C.dom.error.text (RESULT INT length) */
void _dom_error_text (word *w)
{
	WEB_INT_RESULT (w, 0) = web_error_text ();
}

/* PROC C.dom.take.string ([]BYTE buffer) */
void _dom_take_string (word *w)
{
	web_take_string ((char *) w[0], WEB_INT (w, 1));
}
/*}}}*/
/*{{{  the document*/
/* PROC C.dom.find (VAL DOM.NODE parent, VAL []BYTE selector, RESULT DOM.NODE node) */
void _dom_find (word *w)
{
	WEB_INT_RESULT (w, 3) = web_find (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.dom.create (VAL []BYTE tag, RESULT DOM.NODE node) */
void _dom_create (word *w)
{
	WEB_INT_RESULT (w, 2) = web_create (WEB_TEXT (w, 0));
}

/* PROC C.dom.add (VAL DOM.NODE parent, VAL []BYTE tag, text, RESULT DOM.NODE node) */
void _dom_add (word *w)
{
	WEB_INT_RESULT (w, 5) = web_add (WEB_INT (w, 0), WEB_TEXT (w, 1), WEB_TEXT (w, 3));
}

/* PROC C.dom.append (VAL DOM.NODE parent, child) */
void _dom_append (word *w)
{
	web_append (WEB_INT (w, 0), WEB_INT (w, 1));
}

/* PROC C.dom.insert.before (VAL DOM.NODE parent, child, before) */
void _dom_insert_before (word *w)
{
	web_insert_before (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2));
}

/* PROC C.dom.remove (VAL DOM.NODE node) */
void _dom_remove (word *w)
{
	web_remove (WEB_INT (w, 0));
}

/* PROC C.dom.set.attribute (VAL DOM.NODE node, VAL []BYTE name, value) */
void _dom_set_attribute (word *w)
{
	web_set_attribute (WEB_INT (w, 0), WEB_TEXT (w, 1), WEB_TEXT (w, 3));
}

/* PROC C.dom.get.attribute (VAL DOM.NODE node, VAL []BYTE name, RESULT INT length) */
void _dom_get_attribute (word *w)
{
	WEB_INT_RESULT (w, 3) = web_get_attribute (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.dom.remove.attribute (VAL DOM.NODE node, VAL []BYTE name) */
void _dom_remove_attribute (word *w)
{
	web_remove_attribute (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.dom.set.style (VAL DOM.NODE node, VAL []BYTE property, value) */
void _dom_set_style (word *w)
{
	web_set_style (WEB_INT (w, 0), WEB_TEXT (w, 1), WEB_TEXT (w, 3));
}

/* PROC C.dom.get.style (VAL DOM.NODE node, VAL []BYTE property, RESULT INT length) */
void _dom_get_style (word *w)
{
	WEB_INT_RESULT (w, 3) = web_get_style (WEB_INT (w, 0), WEB_TEXT (w, 1));
}
/*}}}*/
/*{{{  properties and methods*/
/* PROC C.dom.get.string (VAL DOM.NODE object, VAL []BYTE property, RESULT INT length) */
void _dom_get_string (word *w)
{
	WEB_INT_RESULT (w, 3) = web_get_string (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.dom.set.string (VAL DOM.NODE object, VAL []BYTE property, value) */
void _dom_set_string (word *w)
{
	web_set_string (WEB_INT (w, 0), WEB_TEXT (w, 1), WEB_TEXT (w, 3));
}

/* PROC C.dom.get.int (VAL DOM.NODE object, VAL []BYTE property, RESULT INT value) */
void _dom_get_int (word *w)
{
	WEB_INT_RESULT (w, 3) = web_get_int (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.dom.set.int (VAL DOM.NODE object, VAL []BYTE property, VAL INT value) */
void _dom_set_int (word *w)
{
	web_set_int (WEB_INT (w, 0), WEB_TEXT (w, 1), WEB_INT (w, 3));
}

/* PROC C.dom.get.real (VAL DOM.NODE object, VAL []BYTE property, RESULT REAL64 value) */
void _dom_get_real (word *w)
{
	web_real64_result (w, 3, web_get_real (WEB_INT (w, 0), WEB_TEXT (w, 1)));
}

/* PROC C.dom.set.real (VAL DOM.NODE object, VAL []BYTE property, VAL REAL64 value) */
void _dom_set_real (word *w)
{
	web_set_real (WEB_INT (w, 0), WEB_TEXT (w, 1), web_real64 (w, 3));
}

/* PROC C.dom.get.bool (VAL DOM.NODE object, VAL []BYTE property, RESULT INT value) */
void _dom_get_bool (word *w)
{
	WEB_INT_RESULT (w, 3) = web_get_bool (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.dom.set.bool (VAL DOM.NODE object, VAL []BYTE property, VAL INT value) */
void _dom_set_bool (word *w)
{
	web_set_bool (WEB_INT (w, 0), WEB_TEXT (w, 1), WEB_INT (w, 3));
}

/* PROC C.dom.get.node (VAL DOM.NODE object, VAL []BYTE property, RESULT DOM.NODE value) */
void _dom_get_node (word *w)
{
	WEB_INT_RESULT (w, 3) = web_get_node (WEB_INT (w, 0), WEB_TEXT (w, 1));
}

/* PROC C.dom.set.node (VAL DOM.NODE object, VAL []BYTE property, VAL DOM.NODE value) */
void _dom_set_node (word *w)
{
	web_set_node (WEB_INT (w, 0), WEB_TEXT (w, 1), WEB_INT (w, 3));
}

/* PROC C.dom.new.string (VAL []BYTE text, RESULT DOM.NODE value) */
void _dom_new_string (word *w)
{
	WEB_INT_RESULT (w, 2) = web_new_string (WEB_TEXT (w, 0));
}

/* PROC C.dom.new.number (VAL REAL64 number, RESULT DOM.NODE value) */
void _dom_new_number (word *w)
{
	WEB_INT_RESULT (w, 1) = web_new_number (web_real64 (w, 0));
}

/* PROC C.dom.call (VAL DOM.NODE object, VAL []BYTE method, VAL []DOM.NODE arguments, VAL INT want.result, RESULT DOM.NODE result) */
void _dom_call (word *w)
{
	WEB_INT_RESULT (w, 6) = web_call (WEB_INT (w, 0), WEB_TEXT (w, 1), (const int *) w[3], WEB_INT (w, 4), WEB_INT (w, 5));
}

/* PROC C.dom.call.string (VAL DOM.NODE object, VAL []BYTE method, argument) */
void _dom_call_string (word *w)
{
	web_call_string (WEB_INT (w, 0), WEB_TEXT (w, 1), WEB_TEXT (w, 3));
}

/* PROC C.dom.call.numbers (VAL DOM.NODE object, VAL []BYTE method, VAL []REAL64 arguments) */
void _dom_call_numbers (word *w)
{
	web_call_numbers (WEB_INT (w, 0), WEB_TEXT (w, 1), (const void *) w[3], WEB_INT (w, 4));
}
/*}}}*/
/*{{{  events and animation frames*/
/* PROC C.dom.open.queue (RESULT DOM.QUEUE queue) */
void _dom_open_queue (word *w)
{
	WEB_INT_RESULT (w, 0) = web_queue_open ();
}

/* PROC C.dom.close.queue (VAL DOM.QUEUE queue) */
void _dom_close_queue (word *w)
{
	web_queue_close (WEB_INT (w, 0));
}

/* PROC C.dom.listen (VAL DOM.QUEUE queue, VAL DOM.NODE node, VAL INT mask, flags) */
void _dom_listen (word *w)
{
	web_listen (WEB_INT (w, 0), WEB_INT (w, 1), WEB_INT (w, 2), WEB_INT (w, 3));
}

/* PROC C.dom.listen.named (VAL DOM.QUEUE queue, VAL DOM.NODE node, VAL []BYTE name, VAL INT flags, id) */
void _dom_listen_named (word *w)
{
	web_listen_named (WEB_INT (w, 0), WEB_INT (w, 1), WEB_TEXT (w, 2), WEB_INT (w, 4), WEB_INT (w, 5));
}

/* PROC C.dom.unlisten (VAL DOM.QUEUE queue, VAL DOM.NODE node) */
void _dom_unlisten (word *w)
{
	web_unlisten (WEB_INT (w, 0), WEB_INT (w, 1));
}

/* PROC C.dom.poll.event (VAL DOM.QUEUE queue, RESULT DOM.EVENT event, RESULT INT got) */
void _dom_poll_event (word *w)
{
	WEB_INT_RESULT (w, 2) = web_event_next (WEB_INT (w, 0), (int *) w[1]);
}

/*
 *	PROC B.dom.wait.event (VAL DOM.QUEUE queue, RESULT DOM.EVENT event)
 *
 *	Waits for the next event of a queue.  A blocking call does not wait
 *	here: it says what it waits for and returns, and is called again
 *	when the host has signalled that; that may be for another queue, or
 *	for nothing, so the queue is asked each time.  A queue that is
 *	closed (or was never open) always has an event, the shutdown.
 */
void _dom_wait_event (word *w)
{
	if (!web_event_next (WEB_INT (w, 0), (int *) w[1])) {
		ccsp_wasm_bcall_wait (CCSP_WASM_EV_DOM);
	}
}

/*
 *	PROC B.dom.wait.frame (RESULT INT frame, time)
 *
 *	Waits for the next animation frame of the page.  The host counts
 *	the frames; the count at the first call is kept in "frame", which
 *	stays where it is while the call is parked.
 */
void _dom_wait_frame (word *w)
{
	int now = web_frame_count ();

	if (!ccsp_wasm_bcall_retry ()) {
		WEB_INT_RESULT (w, 0) = now;
	} else if (now != WEB_INT_RESULT (w, 0)) {
		WEB_INT_RESULT (w, 0) = now;
		WEB_INT_RESULT (w, 1) = web_frame_time ();
		return;
	}
	ccsp_wasm_bcall_wait (CCSP_WASM_EV_FRAME);
}
/*}}}*/
