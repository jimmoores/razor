--
--	dom.inc -- types and constants of the dom module
--	Copyright (C) 2026 The Razor developers
--
--	This library is free software; you can redistribute it and/or
--	modify it under the terms of the GNU Lesser General Public
--	License as published by the Free Software Foundation, either
--	version 2 of the License, or (at your option) any later version.
--
--	This library is distributed in the hope that it will be useful,
--	but WITHOUT ANY WARRANTY; without even the implied warranty of
--	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
--	Lesser General Public License for more details.
--
--	You should have received a copy of the GNU Lesser General Public
--	License along with this library.  If not, see
--	<http://www.gnu.org/licenses/>.
--

--** @module dom

--{{{  DATA TYPE DOM.NODE
--* A handle of something in the page.
--
-- Usually an element of the document, but any value of the browser can have
-- a handle: the window, a style declaration, a drawing context, a text, a
-- number.  A handle is a small number that the host looks up in a table; it
-- is given out by the operations that have a [@code RESULT DOM.NODE] and
-- stays valid until it is given to [@ref dom.release].  The table entry
-- carries a generation count, so a handle that is used after its release is
-- recognised: such an operation does nothing, gives the neutral result
-- ([@ref DOM.NULL], zero, [@code FALSE], no text) and is counted (see
-- [@ref dom.error.count]).  The same is true of [@ref DOM.NULL].
DATA TYPE DOM.NODE IS INT:
--}}}
--{{{  well-known handles
--* No node: what an operation gives that found or made nothing.
VAL DOM.NODE DOM.NULL IS 0:
--* The window (the global object of the page).
VAL DOM.NODE DOM.WINDOW IS 1:
--* The document.
VAL DOM.NODE DOM.DOCUMENT IS 2:
--* The body element of the document.
VAL DOM.NODE DOM.BODY IS 3:
--* The element of the page that programs put their own elements into.
-- In the page that [@code razor --html] writes it is above the terminal.
VAL DOM.NODE DOM.STAGE IS 4:
--* The arguments of a method that takes none (see [@ref dom.call]).
VAL []DOM.NODE DOM.NO.ARGUMENTS IS [[DOM.NULL] FOR 0]:
--}}}
--{{{  DATA TYPE DOM.QUEUE
--* A queue of events in the host (see [@ref dom.open.queue]).
DATA TYPE DOM.QUEUE IS INT:
--* No queue.
VAL DOM.QUEUE DOM.NO.QUEUE IS 0:
--}}}
--{{{  DATA TYPE DOM.EVENT
--* An event.
--
-- All fields are of the same size and the record is packed, so its layout
-- is the same for the host as for the program.
DATA TYPE DOM.EVENT
  PACKED RECORD
    --* What happened: one of [@ref DOM.ET].
    INT type:
    --* The handle that the subscription was made with (not a new handle:
    -- nothing has to be released).  Zero for events of a queue itself and
    -- of terminals.
    DOM.NODE target:
    --* Identifier.
    -- [@item] Keyboard events: the key, a Unicode character or one of
    -- [@ref DOM.KEY] (with [@ref DOM.EF.SDL]: an SDL key symbol, as
    -- [@code RASTER.KEY] in the raster module).
    -- [@item] Mouse button events and clicks: the button, 0 left, 1 middle,
    -- 2 right (with [@ref DOM.EF.SDL]: 1 left, 2 middle, 3 right).
    -- [@item] Events subscribed to by name: the number given then.
    -- [@item] [@ref DOM.ET.OVERFLOW]: the number of events lost.
    -- [@item] Resize events of a terminal: the terminal.
    INT id:
    --* Modifier keys held: [@ref DOM.MOD] bits (with [@ref DOM.EF.SDL]:
    -- SDL modifier bits, as [@code RASTER.MOD] in the raster module).
    INT mod:
    --* Position.
    -- [@item] Mouse events: the place of the pointer relative to the
    -- node subscribed to, in pixels of the page (for a canvas the pixels
    -- of its bitmap, whatever size it is shown or drawn at, as long as
    -- the page does not rotate, skew or mirror it or show the bitmap in a
    -- part of its box); relative to the window for the window and the
    -- document.
    -- [@item] Resize events: the new width (the window: pixels; a
    -- terminal: columns).
    -- [@item] Keyboard events: where the key is, 0 standard, 1 left,
    -- 2 right, 3 numeric pad.
    INT x:
    --* See [@code x]; the height (rows) for resize events.
    INT y:
    --* Movement.
    -- [@item] Mouse motion: how far the pointer moved since the last
    -- motion event (events that were merged are added up).
    -- [@item] Wheel: the amount scrolled, in pixels, positive to the
    -- right.
    -- [@item] Keyboard events subscribed to by name: the key.
    INT dx:
    --* See [@code dx]; wheel: positive downwards (towards the user).
    INT dy:
    --* Mouse events: the buttons held, [@ref DOM.BUTTONS] bits.
    INT buttons:
    --* When it happened: milliseconds since the page was loaded.
    INT time:
:
--}}}
--{{{  DOM.ET
--*{{{  DOM.ET Event types.
-- Each is one bit, so that they can be combined into the mask that
-- [@ref dom.listen] takes.  The first eight have the values of
-- [@code RASTER.ET] in the raster module.

--* The queue has been closed: its last event.
VAL INT DOM.ET.SHUTDOWN IS 1 << 1:
--* A display was asked to close (the close box of a [@code webraster]
-- display).  Nothing in the page makes it by itself.
VAL INT DOM.ET.QUIT IS 1 << 2:
--* Key pressed ([@code keydown]).
VAL INT DOM.ET.KEYDOWN IS 1 << 3:
--* Key released ([@code keyup]).
VAL INT DOM.ET.KEYUP IS 1 << 4:
--* Mouse button pressed ([@code mousedown]).
VAL INT DOM.ET.MOUSEBUTTONDOWN IS 1 << 5:
--* Mouse button released ([@code mouseup]).
VAL INT DOM.ET.MOUSEBUTTONUP IS 1 << 6:
--* Mouse moved ([@code mousemove]).
VAL INT DOM.ET.MOUSEMOTION IS 1 << 7:
--* Not made by the page; the value is kept free because
-- [@code RASTER.ET.EXPOSE] has it.
VAL INT DOM.ET.EXPOSE IS 1 << 8:
--* Mouse wheel turned ([@code wheel]).
VAL INT DOM.ET.WHEEL IS 1 << 9:
--* Size changed: of the window ([@code resize]; subscribe on
-- [@ref DOM.WINDOW]) or of a terminal ([@code webterm.listen]).
VAL INT DOM.ET.RESIZE IS 1 << 10:
--* Pointer came onto the node ([@code mouseenter]).
VAL INT DOM.ET.ENTER IS 1 << 11:
--* Pointer left the node ([@code mouseleave]).
VAL INT DOM.ET.LEAVE IS 1 << 12:
--* The node now has the keyboard ([@code focus]).
VAL INT DOM.ET.FOCUS IS 1 << 13:
--* The node has the keyboard no longer ([@code blur]).
VAL INT DOM.ET.BLUR IS 1 << 14:
--* The value of a form control was changed and committed ([@code change]).
VAL INT DOM.ET.CHANGE IS 1 << 15:
--* The value of a form control is being edited ([@code input]).
VAL INT DOM.ET.INPUT IS 1 << 16:
--* The node was clicked or activated ([@code click]).
VAL INT DOM.ET.CLICK IS 1 << 17:
--* Events were lost because the queue was full; [@code id] says how many.
-- It arrives where they would have.
VAL INT DOM.ET.OVERFLOW IS 1 << 18:
--* An event that was subscribed to by its name ([@ref dom.listen.named]).
VAL INT DOM.ET.NAMED IS 1 << 30:
--* All the event types that [@ref dom.listen] can subscribe to.
VAL INT DOM.ET.ALL IS #3FEF8:
--*}}}
--}}}
--{{{  DOM.EF
--*{{{  DOM.EF Subscription flags.
-- A program sees an event after the browser has finished with it, which is
-- too late to stop what the browser does by default.  So the program says
-- beforehand what is to be done, and the host does it while the event is
-- being delivered.

--* Prevent the default action of the event (a key that scrolls the page,
-- the menu of the right button, the submission of a form).
VAL INT DOM.EF.PREVENT.DEFAULT IS #01:
--* Do not let the event reach the listeners of the nodes around this one.
VAL INT DOM.EF.STOP.PROPAGATION IS #02:
--* Listen while the event travels down to its target rather than on the way
-- back up (needed to see [@code focus] and [@code blur] of the elements
-- inside a node).
VAL INT DOM.EF.CAPTURE IS #04:
--* Keyboard events: apply [@ref DOM.EF.PREVENT.DEFAULT] and
-- [@ref DOM.EF.STOP.PROPAGATION] to plain keys only, and leave the keys of
-- the browser alone (those with Control or Command held, and the function
-- keys).  All keys are still reported.
VAL INT DOM.EF.PLAIN.KEYS IS #08:
--* Keyboard events subscribed to by name: take only the key that is given
-- as [@code id]; the others are neither reported nor prevented.
VAL INT DOM.EF.KEY.FILTER IS #10:
--* Keyboard events: do not report the repeats of a key that is held down.
VAL INT DOM.EF.NO.REPEAT IS #20:
--* Report keys, modifiers and buttons as SDL 1.2 does (what programs written
-- for [@code sdlraster] expect): [@code id] is the symbol of the key without
-- Shift ([@code 'a'], not [@code 'A']; [@code RASTER.KEY] for the others),
-- [@code mod] has [@code RASTER.MOD] bits (left and right keys apart) and
-- the buttons count from one.
VAL INT DOM.EF.SDL IS #40:
--* Apply the other flags and then throw the event away: the program is not
-- woken.
VAL INT DOM.EF.DISCARD IS #80:
--* Mouse button events: while a button is held, keep getting the motion and
-- the release of the pointer when it leaves the node.
VAL INT DOM.EF.GRAB IS #100:
--*}}}
--}}}
--{{{  DOM.MOD
--*{{{  DOM.MOD Modifier bits of an event.
VAL INT DOM.MOD.SHIFT IS #01: --* Shift
VAL INT DOM.MOD.CONTROL IS #02: --* Control
VAL INT DOM.MOD.ALT IS #04: --* Alt (Option)
VAL INT DOM.MOD.META IS #08: --* Meta (Command, the Windows key)
--* Keyboard events: the key is being held down and this is a repeat.
VAL INT DOM.MOD.REPEAT IS #10:
--*}}}
--}}}
--{{{  DOM.BUTTONS
--*{{{  DOM.BUTTONS Bits for the mouse buttons that are held.
VAL INT DOM.BUTTONS.LEFT IS #01: --* Left button
VAL INT DOM.BUTTONS.RIGHT IS #02: --* Right button
VAL INT DOM.BUTTONS.MIDDLE IS #04: --* Middle button (the wheel)
--*}}}
--}}}
--{{{  DOM.KEY
--*{{{  DOM.KEY Keys that are not characters.
-- A key that makes a character is reported as that character (its Unicode
-- number, as typed: [@code 'A'] with Shift, [@code 'a'] without).  The
-- others have these numbers; five of them are their ASCII control
-- characters, the rest lie above all characters.
VAL INT DOM.KEY.BACKSPACE IS 8: --* Backspace
VAL INT DOM.KEY.TAB IS 9: --* Tab
VAL INT DOM.KEY.ENTER IS 13: --* Enter (Return)
VAL INT DOM.KEY.ESCAPE IS 27: --* Escape
VAL INT DOM.KEY.DELETE IS 127: --* Delete
--* A key that this list does not have.
VAL INT DOM.KEY.UNKNOWN IS #110000:
VAL INT DOM.KEY.UP IS #110001: --* Up arrow
VAL INT DOM.KEY.DOWN IS #110002: --* Down arrow
VAL INT DOM.KEY.LEFT IS #110003: --* Left arrow
VAL INT DOM.KEY.RIGHT IS #110004: --* Right arrow
VAL INT DOM.KEY.HOME IS #110005: --* Home
VAL INT DOM.KEY.END IS #110006: --* End
VAL INT DOM.KEY.PAGEUP IS #110007: --* Page Up
VAL INT DOM.KEY.PAGEDOWN IS #110008: --* Page Down
VAL INT DOM.KEY.INSERT IS #110009: --* Insert
VAL INT DOM.KEY.SHIFT IS #110010: --* Shift
VAL INT DOM.KEY.CONTROL IS #110011: --* Control
VAL INT DOM.KEY.ALT IS #110012: --* Alt (Option)
VAL INT DOM.KEY.META IS #110013: --* Meta (Command, the Windows key)
VAL INT DOM.KEY.CAPSLOCK IS #110014: --* Caps Lock
VAL INT DOM.KEY.NUMLOCK IS #110015: --* Num Lock
VAL INT DOM.KEY.SCROLLLOCK IS #110016: --* Scroll Lock
VAL INT DOM.KEY.ALTGRAPH IS #110017: --* AltGr
VAL INT DOM.KEY.CONTEXTMENU IS #110018: --* Menu
VAL INT DOM.KEY.PAUSE IS #110019: --* Pause
VAL INT DOM.KEY.PRINTSCREEN IS #11001A: --* Print Screen
--* The function keys: F1 is [@code DOM.KEY.F0 + 1], and so on up to F24.
VAL INT DOM.KEY.F0 IS #110100:
VAL INT DOM.KEY.F1 IS #110101: --* F1
VAL INT DOM.KEY.F2 IS #110102: --* F2
VAL INT DOM.KEY.F3 IS #110103: --* F3
VAL INT DOM.KEY.F4 IS #110104: --* F4
VAL INT DOM.KEY.F5 IS #110105: --* F5
VAL INT DOM.KEY.F6 IS #110106: --* F6
VAL INT DOM.KEY.F7 IS #110107: --* F7
VAL INT DOM.KEY.F8 IS #110108: --* F8
VAL INT DOM.KEY.F9 IS #110109: --* F9
VAL INT DOM.KEY.F10 IS #11010A: --* F10
VAL INT DOM.KEY.F11 IS #11010B: --* F11
VAL INT DOM.KEY.F12 IS #11010C: --* F12
--*}}}
--}}}
--{{{  PROTOCOL DOM.MOUSE
--* What the mouse does, as [@ref dom.mouse.decoder] reports it.
PROTOCOL DOM.MOUSE
  CASE
    --* The pointer moved: x; y; buttons held ([@ref DOM.BUTTONS]).
    mouse.move; INT; INT; INT
    --* A button was pressed: button; x; y; modifiers.
    mouse.down; INT; INT; INT; INT
    --* A button was released: button; x; y; modifiers.
    mouse.up; INT; INT; INT; INT
    --* The wheel was turned: dx; dy; x; y.
    mouse.wheel; INT; INT; INT; INT
    --* The pointer came onto the node.
    mouse.enter
    --* The pointer left the node.
    mouse.leave
    --* The source of events has shut down: the last message.
    mouse.shutdown
:
--}}}
