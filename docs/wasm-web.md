# The web library: occam programs in a web page

An occam program that is compiled for WebAssembly can run in a web page,
and a page is more than a terminal.  The web library is how a program
reaches the rest of it: the elements of the document, what the user does
with them, a canvas to draw on, further terminals, and the raster display
that programs written for the SDL display expect.

Contents:

1. [What there is](#1-what-there-is)
2. [A tour through the examples](#2-a-tour-through-the-examples)
3. [How things work](#3-how-things-work)
4. [Reference: the `dom` module](#4-reference-the-dom-module)
5. [Reference: the `canvas` module](#5-reference-the-canvas-module)
6. [Reference: the `webterm` module](#6-reference-the-webterm-module)
7. [Reference: the `webraster` module, and `sdlraster` and `miniraster`](#7-reference-the-webraster-module-and-sdlraster-and-miniraster)
8. [The plug-in of the host and what the library imports](#8-the-plug-in-of-the-host-and-what-the-library-imports)
9. [What is not provided](#9-what-is-not-provided)

The reference sections say the same as the comments in the sources
(`stdlib/web/libsrc`), which `occamdoc` reads; where the two disagree, the
sources are right and this file needs correcting.  `make check` in
`stdlib/web/examples` fails when an operation, a type or a constant of the
library is not named here, or when a `PROC` is given here with other
parameters than it has.

`occamdoc` makes pages from those comments when the tree is built for
WebAssembly: they are installed in `share/razor/doc/wasm32-unknown-wasi-api`,
beside the pages of a native installation (`share/razor/doc/api`), which
leave this library out.  The
operations of `webraster` and the key symbols of `sdlkeys.inc` are not
declared on them: `occamdoc` follows a reference to the first declaration
of a name that it finds in the whole tree, these names are those of
`sdlraster` and `occSDL`, and the pages of those modules are to keep their
references.  The page of `webraster` points to them.


## 1. What there is

| Module | What it is for | Needs |
|---|---|---|
| `dom` | The document: handles of elements, their attributes, styles and text, properties and methods of anything in the page by name, events, animation frames | |
| `canvas` | Drawing: a 2D canvas with plain `PROC`s for the usual operations, rasters put into it and pixels read back, a server process for sharing one canvas | `dom` |
| `webterm` | Terminals: the size, title and place of the one that the page has, and further ones with keyboard and screen channels | `dom` |
| `webraster` | The raster display of the `sdlraster` module (`raster.display` and its companions) on a canvas | `raster`, `canvas` |
| `sdlraster`, `miniraster` | The same under the names that existing programs include, with the older interfaces of the SDL display (`SDLRaster`, `miniraster`) | `webraster` |

A program names what it uses in the usual way, and the compiler driver
finds the libraries:

    #INCLUDE "course.module"
    #INCLUDE "dom.module"

The modules exist for the WebAssembly target only; a native build of Razor
does not have them.  Their occam is in `stdlib/web/libsrc`, with a few
lines of C for each that call functions which the host of the program
provides.  In a page those functions come from a plug-in of the host,
`runtime/wasmhost/razor-plugin-web.js`, which the page of a program that
needs it gets without anybody asking (section 8).

A page is made by the compiler driver of the WebAssembly target (a cross
build installs it as `wasm32-unknown-wasi-razor`; it is called `razor`
in this file):

    razor --html form.occ

writes `form.wasm`, the launcher `form` that runs it from the command line,
and `form.html`: one file with the program, the host and the plug-in in
it, which a browser opens from anywhere, a disk included.  It loads nothing
from a network.


## 2. A tour through the examples

`stdlib/web/examples` has a program for each part of the library.  `make`
builds them (`NAME.wasm`, `NAME` and `NAME.html` in the build directory);
`make check` runs every one of them in a browser without a window, types
and clicks, and looks at what the page shows (section 2.6).

### 2.1 `terminal`: a program that knows nothing of pages

    PROC terminal (CHAN BYTE kyb?, scr!, err!)

`terminal.occ` includes the course library and nothing else.  It draws a
field with a marker in it, moves the marker with the arrow keys, shows a
clock that another process keeps, and ends at `q`.  It uses the cursor
operations of the course library (`cursor.x.y`, `erase.screen`,
`erase.eol`, `cursor.invisible`) and reads the escape sequences of the
arrow keys from its keyboard channel.

In a page it runs in the terminal that every page of a program has; from
the command line (`./terminal`) it runs in the terminal of the user.
Nothing in the program tells the two apart.  This is the starting point:
a program needs the web library only for what a terminal cannot do.

### 2.2 `form`: elements, and what the user does with them

`form.occ` builds a form: a field for a name, a tick box, two buttons.  It
counts the characters while the name is typed, greets by that name when
the first button is clicked or Enter is pressed in the field, and ends
when the second button is clicked.

It asks first whether there is a page at all:

    PROC form (CHAN BYTE kyb?, scr!, err!)
      BOOL page:
      SEQ
        dom.available (page)
        IF
          page
            run.form (scr!)
          TRUE
            out.string ("form: there is no web page here (no DOM) to show a form in*n", 0, scr!)
    :

Elements are made with `dom.add`, which makes an element with a text in it
and puts it at the end of another.  `DOM.STAGE` is the part of the page
that is there for the program's own elements.  What an operation gives is a
handle (`DOM.NODE`); a handle that the program has no further use for is
given back with `dom.release`, which does nothing to the element:

    dom.add (DOM.STAGE, "div", "", box)
    dom.set.attribute (box, "id", "form")
    dom.set.style (box, "font", "14px/2 sans-serif")
    dom.add (box, "div", "", row)
    dom.add (row, "label", "Your name: ", label)
    dom.add (label, "input", "", name)
    dom.set.attribute (name, "type", "text")
    dom.release (label)

The program says what it wants to hear of, and then waits for it:

    dom.open.queue (queue)
    dom.listen (queue, name, DOM.ET.INPUT, 0)
    -- of all the keys in the field only Enter, which the page decides
    dom.listen.named (queue, name, "keydown", DOM.EF.KEY.FILTER, DOM.KEY.ENTER)
    dom.listen (queue, greet, DOM.ET.CLICK, 0)
    dom.listen (queue, done, DOM.ET.CLICK, 0)
    dom.invoke (name, "focus")
    WHILE running
      DOM.EVENT event:
      SEQ
        dom.wait.event (queue, event)
        IF
          event[type] = DOM.ET.INPUT
            ...
          (event[type] = DOM.ET.NAMED) OR (event[target] = greet)
            ...
          event[target] = done
            running := FALSE

`event[target]` is the handle that the subscription was made with, so the
program compares it with the handles it has.  While it waits in
`dom.wait.event` the program takes no processor time, and the run-time
system does not take a program for deadlocked in which every process
waits like this.

What has no operation of its own is reached by the name that the browser
has for it.  The number of characters in the field and the state of the
tick box are properties:

    dom.get.int (name, "value.length", n)
    dom.set.int (count, "textContent", n)
    dom.get.string (name, "value", who)
    dom.get.bool (shout, "checked", loud)
    dom.set.bool (greet, "disabled", TRUE)

and giving the field the keyboard is a method without arguments
(`dom.invoke (name, "focus")`).  Section 3.3 has the general form.

### 2.3 `sketch`: a canvas and the mouse

`sketch.occ` is a sheet of paper to draw on: the left button draws, the
middle button gives a clean sheet, the right button takes the next
colour, the wheel makes the pen wider or narrower, the border shows
whether the pointer is on the paper, and a button of the page ends the
program.

    canvas.open (WIDTH, HEIGHT, canvas)
    canvas.set.fill (canvas, PAPER)
    canvas.fill.rect (canvas, 0, 0, WIDTH, HEIGHT)

A canvas is an element like any other (the program gives it a border and
a padding with `dom.set.style`; the places of the mouse are still those
of the pixels of the bitmap) and its events are subscribed to with its
handle.  The
flags of a subscription are what the host does with an event at the
moment it happens, which is the only moment at which the browser can be
kept from its own reaction:

    -- the pen stays down when the pointer leaves the paper with the button held
    dom.listen (queue, canvas, (DOM.ET.MOUSEBUTTONDOWN \/ DOM.ET.MOUSEBUTTONUP) \/ DOM.ET.MOUSEMOTION, DOM.EF.GRAB)
    dom.listen (queue, canvas, DOM.ET.ENTER \/ DOM.ET.LEAVE, 0)
    -- the wheel changes the pen and does not move the page
    dom.listen (queue, canvas, DOM.ET.WHEEL, DOM.EF.PREVENT.DEFAULT)
    -- the right button takes a colour and does not open a menu
    dom.listen.named (queue, canvas, "contextmenu", DOM.EF.PREVENT.DEFAULT \/ DOM.EF.DISCARD, 0)

The events go down a channel, a decoder turns them into the messages of
the protocol `DOM.MOUSE`, and the painter is an ordinary occam process
that reads them next to the clicks of the button:

    PAR
      dom.pump (queue, events!)
      dom.mouse.decoder (events?, mouse!)
      dom.events (done, DOM.ET.CLICK, 0, clicks!, stop.clicks?)
      painter (canvas, status, queue, mouse?, clicks?, stop.clicks!, strokes)

    ...
    mouse ? CASE
      INT x, y, buttons:
      mouse.move; x; y; buttons
        IF
          drawing AND ((buttons /\ DOM.BUTTONS.LEFT) <> 0)
            SEQ
              canvas.line (canvas, last.x, last.y, x, y)
              last.x, last.y := x, y
          TRUE
            drawing := FALSE

The strokes have round ends, which the canvas module has no operation
for.  The drawing context of the canvas has a property for it, and
`canvas.context` gives a handle of the context:

    canvas.context (canvas, context)
    dom.set.string (context, "lineCap", "round")
    dom.set.string (context, "lineJoin", "round")
    dom.release (context)

The end of the program shows how such a network of processes is taken
down: the queue is closed, which makes `DOM.ET.SHUTDOWN` its last event;
the pump passes that on and ends; the decoder turns it into
`mouse.shutdown` and ends; `dom.events` is told to stop on its own
channel.  Whoever reads a channel reads it up to the shutdown.

### 2.4 `terminals`: the terminal as a thing of the page

`terminals.occ` asks the terminal of the page for its size, gives it a
title and another size, opens a second terminal next to it and lets
another process write a clock into that:

    webterm.get.size (TERMINAL.DEFAULT, columns, rows)
    webterm.set.title (TERMINAL.DEFAULT, "Two terminals")
    dom.open.queue (queue)
    webterm.listen (queue, TERMINAL.DEFAULT)
    webterm.set.size (TERMINAL.DEFAULT, 60, 14)

    dom.add (DOM.STAGE, "div", "", desk)
    dom.set.style (desk, "display", "flex")
    webterm.place (TERMINAL.DEFAULT, desk)

    webterm.open (36, 6, second)
    webterm.set.title (second, "The second terminal")
    webterm.place (second, desk)
    webterm.listen (queue, second)

A further terminal has a screen process and a keyboard process with
channels of bytes, exactly like the three channels of the program, so
everything that is written for those works on it:

    SHARED! CHAN BYTE to.second:
    CHAN BYTE from.second:
    PAR
      webterm.screen (second, to.second?, kill.screen?)
      webterm.keyboard (second, from.second!)
      clock (stop.clock?, to.second!)
      ...
        CLAIM to.second!
          SEQ
            cursor.x.y (1, 4, to.second!)
            out.string ("written while hidden", 0, to.second!)
            to.second ! FLUSH

Keys go to the terminal that was clicked last.  A change of size, whoever
makes it, arrives as a `DOM.ET.RESIZE` event of the queue, with the
terminal in `id` and the new columns and rows in `x` and `y`.  The
program also hides and shows the second terminal (`webterm.hide`,
`webterm.show`; a hidden terminal goes on working), styles its element
(`webterm.node`) and closes it (`webterm.close`, after which its keyboard
process sends the byte 255 and ends).  At the end it shows what is a
failure (section 3.2) and what is not: `webterm.screen`,
`webterm.keyboard` and `webterm.close` with `TERMINAL.DEFAULT`,
`TERMINAL.NULL` and a terminal that was never made are, a screen process
and a keyboard process of the terminal that it has closed are not.

### 2.5 Raster programs

Three programs draw into rasters and pass them round a ring.

`mrevents` and `sdltest` are not programs of this directory: the build
takes `contrib/sdlraster/examples/mrevents.occ` and `sdltest.occ` as they
are, and the checks compare what was compiled with those files byte for
byte.  They include `sdlraster.module`, which here is the web library's.
`mrevents` uses `raster.display` and writes every event that it gets;
`sdltest` uses `SDLRaster`, the oldest interface of the SDL display, asks
for the size of its display on the keyboard and paints random pixels.

(`sdltest` does not end well when its display is closed: its processes
then wait for each other, and the run-time system reports a deadlock.
It does the same with the SDL display; the cause is in the program and
in `SDLRaster`, not in the display.)

`oldnames.occ` uses the four names of `miniraster.module`, and
`rastertest.occ` is the test of `webraster` itself.

A display is a box in the stage of the page with the title, a close box
and the canvas.  Keys reach the program while the canvas has the keyboard,
which it takes when the display is made and when it is clicked.

### 2.6 The checks

`make check` in the build directory of `stdlib/web/examples` runs
`check.mjs` once for each file in `checks/`.  A check opens the page of a
program in Chrome or Chromium without a window, through the DevTools
driver of the host's tests (`runtime/wasmhost/tests/cdp.mjs`), and does
what a user would do: it types, moves the mouse, clicks, and reads the
document, the pixels of a canvas and the screen of a terminal.  Most
checks also run their program from the command line, where there is no
page.  A check is skipped (not failed) where there is no node or no
browser; the environment variable `CHROME` names a browser to use.

No check measures how fast the machine is.  A check waits for what it
looks at, thirty seconds at most each time, and the driver of the host's
tests, which starts the browser, is given the same limit for that (`make
check MJS_LOG_FLAGS="--timeout 120"` allows two minutes, for a machine
that is very busy).  Where pace matters a check counts in the page instead
of looking at a clock: the pictures that a display shows against the
frames of the browser, and what the page does by itself while a program
waits.

| Check | What it looks at |
|---|---|
| `terminal` | the screen of the page's terminal row by row, the arrow keys, the clock; the same program under node |
| `form` | the elements of the form, typing, clicking, the Enter key; that the waiting program is not run at all; `form-node`: the same program without a page |
| `sketch` | pixels of the canvas (which has a padding) after strokes, colours, pen widths; the right button and the wheel with the browser's own reaction prevented; a stroke that leaves the canvas |
| `terminals` | sizes, the title, the place in the page, keys typed into either terminal, hiding and showing, closing; the failures with terminals that are not the program's own |
| `mrevents`, `sdltest` | that the sources are the originals; the pictures in the canvas; keys, modifiers, the mouse, the wheel, the close box, the Stop button of the page (after which the display has no listeners, and its keys are the page's again) |
| `oldnames` | the display under the names of `miniraster` |
| `noask` | a program that uses the page without asking whether there is one: ended by the host from the command line, an ordinary program in a page |
| `domtest`, `canvastest`, `rastertest` | every operation of `dom`, `canvas` and `webraster`, with the events played by the check; what functions of the page throw; promises and an observer; the programs count what they have checked and say how much of it failed |
| `coverage` | that every operation of the library is called by one of these programs, that every program is run by a check, and that this file names everything |

One check by hand, from the build directory of the examples:

    node SRC/stdlib/web/examples/check.mjs --build . --source SRC/stdlib/web/examples \
        --host ../../../runtime/wasmhost --cdp SRC/runtime/wasmhost/tests/cdp.mjs \
        SRC/stdlib/web/examples/checks/form.mjs


## 3. How things work

### 3.1 With a page and without one

The same `.wasm` file runs in a page and from the command line.  Only in
a page is there a document, and a program finds out which it is:

    dom.available (page)        -- or canvas.available (page)

Where the answer is `FALSE` the program must use nothing else of `dom`,
`canvas` and `webterm`.  If it does, the first such call ends it with a
message of the host on the standard error stream and the exit status 1
(the example `noask.occ` is such a program):

    razor: razor.web_add is not available in this host

It is ended at once, as by any other error, and a line that it wrote to
its screen channel just before can still be with the screen process and
is then lost; `scr ! FLUSH` before the call makes sure of the line.

A raster display is for programs that were written without this question
in mind, so `raster.display` asks it itself: where there is no page it
writes

    raster display: there is no web page here to show a display in (this program needs a browser)

to the standard error stream and stops the program (exit status 1), as
the SDL display stops a program where it cannot open a window.

A program that is linked with one of these modules imports functions of a
module called `razor` (section 8).  The hosts of Razor (the launcher, the
page) provide them or answer as above; a WebAssembly runtime that knows
only WASI does not instantiate such a program at all.  A program that
uses none of the modules is not affected.

### 3.2 Handles, and operations that fail

A `DOM.NODE` is a small number that the host looks up in a table.  It is
not only for elements: anything of the page can have one, a text and a
number too.  Five handles are always there (`DOM.WINDOW`, `DOM.DOCUMENT`,
`DOM.BODY`, `DOM.STAGE`, and `DOM.NULL` for nothing); every other handle
comes from an operation with a `RESULT DOM.NODE` and is the program's
until it gives it to `dom.release`.  Each such result is a new handle,
also when the program has a handle of the same thing already (`dom.same`
compares).  The table has room for 65531 handles of the program at a
time; a program that makes handles in a loop and never releases them
fills it, and the operations that would make another then fail.

Nothing in this library stops the program on a mistake.  An operation
that is given `DOM.NULL`, a handle that has been released (the table
entry has a generation count, so a stale handle is recognised) or
something that the browser refuses does nothing and gives the neutral
result: `DOM.NULL`, zero, `FALSE`, the empty text.  So does an operation
in which a function of the page throws anything else: an error of
another window (the document of an `iframe`), or a value that is no
error at all (`throw "negative"`).  It is counted, and the first twenty
are written to the console of the browser, named as the program wrote
them, with what the browser said or what was thrown:

    razor web: canvas.fill.rect: handle 3 is not a canvas
    razor web: dom.set.attribute: handle 5 is not valid (released?)
    razor web: dom.invoke: noSuchMethod is not a method
    razor web: dom.invoke.numbers: negative

A few operations are carried out by the library with another one and
have its name: `dom.find.in` is `dom.find`, `dom.get.text` and
`dom.set.text` are `dom.get.string` and `dom.set.string`,
`dom.poll.event` and `dom.pump` are `dom.wait.event`,
`canvas.set.fill.alpha` and `canvas.set.stroke.alpha` are
`canvas.set.fill` and `canvas.set.stroke`, `canvas.get.pixel` is
`canvas.get.pixels`, `canvas.put.raster.part` is `canvas.put.raster` and
`canvas.pixel.ratio` is `dom.get.real`.  One that is made of several
(`canvas.find`, `canvas.context`, `canvas.clear`, `canvas.fill.circle`,
`canvas.stroke.circle`, `canvas.server`, `dom.events`, the raster
display) reports the failures of those, each under its own name; the
test of the canvas with which `canvas.context` begins is that of
`canvas.find`, and has its name.

A function of the page that ends the program is no failure of the
operation that called it: `razor.stop` (section 3.3), or `exit` and
`fail` of the run-time system (`razor.rt`).  The program ends in that
operation as it would anywhere else, and nothing is counted or written;
`domtest` ends so.

`dom.error.count` and `dom.error.text` let a program look (the tests do,
after every group of operations).

### 3.3 Properties and methods of anything

A browser has thousands of properties and methods, and they keep coming.
The library wraps the few that almost every program needs and gives the
rest by name, with one operation for each type that crosses:

| | get | set |
|---|---|---|
| text (`[]BYTE`, UTF-8) | `dom.get.string` | `dom.set.string` |
| `INT` | `dom.get.int` | `dom.set.int` |
| `REAL64` | `dom.get.real` | `dom.set.real` |
| `BOOL` | `dom.get.bool` | `dom.set.bool` |
| a handle | `dom.get.node` | `dom.set.node` |

A name can be a path (`"style.color"`, `"value.length"`,
`"parentNode.firstElementChild"`), and the empty name is the value
itself, which is how a number or a text that a method returned is read.

Methods are called with handles as arguments.  Texts and numbers become
handles for the purpose (`dom.new.string`, `dom.new.number`), and three
shorter forms cover the common cases:

    dom.invoke (field, "focus")                               -- no argument
    dom.invoke.string (box, "classList.add", "marked")        -- one text
    dom.invoke.numbers (field, "setSelectionRange", [1.0, 3.0]) -- numbers

    DOM.NODE a, b, c, result:
    REAL64 r:
    SEQ
      dom.new.number (3.0, a)
      dom.new.number (17.5, b)
      dom.new.number (-4.0, c)
      dom.call (DOM.WINDOW, "Math.max", [a, b, c], result)
      dom.get.real (result, "", r)                            -- 17.5
      dom.release (result)
      ...

A method without arguments that returns something is called with
`DOM.NO.ARGUMENTS`.  An object that the page's own language makes with
`new` is made with the method that the browser has for that:

    -- new Text ("made with new")
    dom.new.string ("made with new", text.value)
    dom.call (DOM.WINDOW, "Array.of", [text.value], list)
    dom.get.node (DOM.WINDOW, "Text", constructor)
    dom.call (DOM.WINDOW, "Reflect.construct", [constructor, list], node)

*What they reach.*  A name is looked up as a script of the page would
look it up, without any restriction, so these operations reach
everything that the page's own scripts reach.  That includes running a
text as a program of the page: `dom.call (DOM.WINDOW, "eval", [text],
result)` does, and so do `Function`, a `script` element that the program
adds (`dom.add (DOM.BODY, "script", text, node)`) and the handlers in a
text given to `innerHTML`.  It includes `window.razor`, the page's
control of the program (`razor.stop`, and `razor.rt`, the run-time
system of the host with the memory of the program) and of its terminal
(`razor.term`).  A program in a page has the authority of a script of
the page, and has to be trusted as one is: the library sets it no
boundary.  A page that is to run programs that it does not trust has to
keep them out of its own origin, as it would such scripts.

*Functions of the page.*  The browser cannot call a function of the
program, but it can call functions of the page, and those can be made
without a text, with `bind`, and given to any method that wants one.
Two kinds do nearly everything: one that sends an event, which the
program subscribes to by its name, and one that keeps what it is called
with in an array:

    -- signal = window.dispatchEvent.bind (window, new Event ("settled"))
    dom.new.string ("settled", name)
    dom.call (DOM.WINDOW, "Array.of", [name], list)
    dom.get.node (DOM.WINDOW, "Event", constructor)
    dom.call (DOM.WINDOW, "Reflect.construct", [constructor, list], event)
    dom.call (DOM.WINDOW, "dispatchEvent.bind", [DOM.WINDOW, event], signal)
    dom.listen.named (queue, DOM.WINDOW, "settled", 0, 1)

    -- keep = values.push.bind (values), values being a new array
    dom.call (DOM.WINDOW, "Array.of", DOM.NO.ARGUMENTS, values)
    dom.call (values, "push.bind", [values], keep)

An interface that answers with a promise is used through them: the value
(or, with a second keeper, the reason of a refusal) goes into the array
first, and the event follows:

    -- promise.then (keep, refuse).then (signal)
    dom.call (promise, "then", [keep, refuse], after)
    dom.call (after, "then", [signal], last)
    dom.wait.event (queue, event)                 -- DOM.ET.NAMED, id 1
    dom.get.int (values, "length", n)             -- 1 if it was fulfilled,
    dom.get.string (values, "0", text)            -- with this value

A `MutationObserver` calls its function with the list of its records and
itself.  One whose function is `signal` sends the event, but the records
go with the call: `takeRecords` gives only those that the browser has not
reported yet.  Where the program wants the records, two observers of the
node do it: one with `keep`, which keeps each list (followed by the
observer), and one with `signal`.  The browser tells all the observers
of a change in one go, and the program runs only after that, so the
records are in the array when the event comes, whichever of the two
began to observe first.  `domtest` does all of this: a promise of
`Blob.text`, one that is refused, an observer.

*Blocks of bytes.*  A method that wants bytes is given a typed array
that the program makes in the page and fills one element at a time (or
its `buffer`, where an `ArrayBuffer` is wanted), and bytes that a
method gives are read the same way: no operation copies a block between
the memory of the program and the page (section 9).

    -- bytes = new Uint8Array (2), holding the text "hi"
    dom.new.number (2.0, length)
    dom.call (DOM.WINDOW, "Array.of", [length], list)
    dom.get.node (DOM.WINDOW, "Uint8Array", constructor)
    dom.call (DOM.WINDOW, "Reflect.construct", [constructor, list], bytes)
    dom.set.int (bytes, "0", 104)
    dom.set.int (bytes, "1", 105)
    dom.call (decoder, "decode", [bytes], result)     -- of a TextDecoder: "hi"

`Uint8Array.of` makes one of number handles in a single call, and the
`encode` method of a `TextEncoder` gives the bytes of a text in UTF-8,
whose elements `dom.get.int` reads (`dom.get.int (bytes, "3", n)`).
`domtest` does this too.

### 3.4 Events

The browser tells a page what happens by calling functions of the page
while it is in the middle of something else; an occam process wants to
wait for a message.  The host stands between the two with a queue
(`dom.open.queue`).  A subscription (`dom.listen` for the usual events by
a mask of `DOM.ET` bits, `dom.listen.named` for any event by the name
that the browser has for it) makes the host put a record into the queue
when the event happens, and the program takes records out: one at a time
(`dom.wait.event`, which waits; `dom.poll.event`, which does not), or on
a channel (`dom.pump` for a queue; `dom.events`, which is a queue, a
subscription and a pump in one process).  A program can have several
queues, and a queue any number of subscriptions.

*When a subscription begins.*  An event is reported if it happens once
the subscription has been made; the browser keeps nothing for later.
`dom.events` makes its subscription when its process starts to run, so
an event that another process of the same `PAR` causes at once (a click
or a focus by the program itself) is reported or not, depending on which
of the two runs first.  Where none may be missed, the queue is opened
and the subscription made in a `SEQ` before the `PAR`, and `dom.pump`
runs in it:

    SEQ
      dom.open.queue (queue)
      dom.listen (queue, button, DOM.ET.CLICK, 0)
      PAR
        dom.pump (queue, events!)
        SEQ
          dom.invoke (button, "click")
          events ? event                    -- this click
          ...

*What the browser does by itself.*  When the program sees an event, the
browser has long finished with it, and it is too late to say that a key
should not scroll the page.  So the program says so beforehand, with the
flags of the subscription (`DOM.EF`), and the host acts on them while the
event is delivered: `DOM.EF.PREVENT.DEFAULT`, `DOM.EF.STOP.PROPAGATION`,
`DOM.EF.PLAIN.KEYS` (prevent plain keys but leave the shortcuts of the
browser alone), `DOM.EF.KEY.FILTER` (one key only), `DOM.EF.NO.REPEAT`,
`DOM.EF.DISCARD` (act on the flags and do not report the event at all),
`DOM.EF.GRAB` (follow the mouse outside the node while a button is held)
and `DOM.EF.CAPTURE`.

*A queue has room for 256 events.*  A movement of the mouse that is
still the last event of its queue when the mouse moves again is replaced
by the new one (the place is the latest, the distances are added up), so
a slow program sees fewer movements rather than old ones.  When a queue
is full all the same, events are dropped from then on, until the program
has taken everything that the queue holds; then one `DOM.ET.OVERFLOW`
event says how many were lost, and the queue takes events again.
Nothing overtakes what was lost: the program knows at which point of the
order it missed something.

*The end of a queue.*  `dom.close.queue` ends the subscriptions.  The
events that are still in the queue can be taken, and after them comes
`DOM.ET.SHUTDOWN`, also for a process that is waiting at that moment.
This is how a pump is ended, and it is the last thing that the reader of
its channel gets.

*Waiting costs nothing.*  A process in `dom.wait.event` or
`dom.next.frame` is not run until there is something for it, and a
program whose processes all wait there, for the keyboard or for a
`TIMER` is asleep: the host does not run it, and the browser has nothing
to do for it.  It is not deadlocked either: only a program in which no
process can ever go on again is.  The Stop button of the page ends a
program that waits.

*The record.*  `DOM.EVENT` has ten fields, all `INT`, in a packed record
(the reference in section 4 has each of them):

| Field | Keyboard | Mouse buttons, motion, click, enter, leave | Wheel | Resize | Others |
|---|---|---|---|---|---|
| `type` | `DOM.ET.KEYDOWN`, `KEYUP` | `MOUSEBUTTONDOWN`, `MOUSEBUTTONUP`, `MOUSEMOTION`, `CLICK`, `ENTER`, `LEAVE` | `WHEEL` | `RESIZE` | `FOCUS`, `BLUR`, `CHANGE`, `INPUT`, `NAMED`, `OVERFLOW`, `QUIT`, `SHUTDOWN` |
| `target` | the handle that was subscribed with | the same | the same | the same; 0 for a terminal | the same; 0 for `OVERFLOW`, `SHUTDOWN` |
| `id` | the key | the button (0 for motion, enter, leave) | 0 | 0; the terminal for a terminal | `NAMED`: the number given with the subscription; `OVERFLOW`: how many were lost |
| `mod` | modifiers held | modifiers held | modifiers held | 0 | `NAMED`: modifiers, if the event has them |
| `x`, `y` | where the key is: `x` is 0 standard, 1 left, 2 right, 3 numeric pad | the place of the pointer | the place of the pointer | the new width and height (a terminal: columns and rows) | `NAMED`: the place, if the event has one |
| `dx`, `dy` | 0 | motion: how far since the last motion event | the amount scrolled, in pixels | 0 | `NAMED` of a keyboard event: `dx` is the key |
| `buttons` | 0 | the buttons held (`DOM.BUTTONS`) | the buttons held | 0 | `NAMED`: the buttons, if the event has them |
| `time` | when it happened, in milliseconds since the page was loaded | the same | the same | the same | the same |

Records are made by the host and only read by the program.  (A
`RASTER.EVENT`, which is not a packed record, is always made in occam,
from a `DOM.EVENT`: `raster.convert.event`.)

### 3.5 Keys

There are two ways of saying which key it was, because there are two
kinds of program.

**A program written for the page** gets keys as the browser reports
them.  `id` is the character that the key makes, as its Unicode number
and as typed (`'A'` with Shift, `'a'` without, whatever the layout of
the keyboard gives), or one of `DOM.KEY` for a key without a character:
`DOM.KEY.ENTER`, `DOM.KEY.LEFT`, `DOM.KEY.F0 + n` for the function key
*n*.  `mod` has `DOM.MOD` bits: `SHIFT`, `CONTROL`, `ALT`, `META`, and
`REPEAT` for the repeats of a key that is held down.  The left and the
right key of a kind are not told apart in `mod`; `x` says where the key
of the event itself is.

**A program written for the SDL display** expects what SDL 1.2 gives,
and gets it when the subscription has the flag `DOM.EF.SDL` (the raster
display sets it; nothing has to be done for such a program):

- `id` is an SDL key symbol, the numbers of `RASTER.KEY` and `SDLK`.  A
  letter is the lower-case letter, with or without Shift.  Every other
  key is known by its place on the keyboard and gets the symbol that an
  American keyboard has there without Shift (`'1'` for the key that
  makes `!`, 273 to 276 for the arrows, 282 to 296 for F1 to F15, 256 to
  265 for the digits of the numeric pad).  A key at a place that the
  library has no symbol for is given by its character where SDL has a
  number for that (ASCII and Latin-1), and is 0 otherwise.
- `mod` has the bits of `RASTER.MOD`, the left and the right key of a
  kind apart (`LSHIFT` 1, `RSHIFT` 2, `LCTRL` 64, `RCTRL` 128, `LALT` 256,
  `RALT` 512, `LMETA` 1024, `RMETA` 2048), and `NUM`, `CAPS` and `MODE`
  for the locks and AltGr.  The event of a modifier key itself does not
  carry the bit of that key, as in SDL: Shift pressed arrives with `mod`
  0, the letter after it with `mod` 1.
- Mouse buttons count from one (1 left, 2 middle, 3 right), where the
  page counts from zero.

Three things differ from SDL 1.2 and cannot be helped.  The lock keys
arrive as keys that are pressed and released, not as a press when the
lock goes on and a release when it goes off.  What a key is without
Shift is taken from an American keyboard for everything but letters,
because the browser does not say.  And the keys that the browser or the
system keep for themselves never reach the page.

### 3.6 The mouse

The place of the pointer (`x`, `y`) is counted in pixels of the page,
from the top left corner of the node that was subscribed to, inside its
border.  For a canvas it is counted from the corner of the box in which
the bitmap is shown, inside its padding as well, and in pixels of its
bitmap: also when the canvas is shown larger or smaller than that
(section 3.8), and when the page draws it larger or smaller with a
transformation that scales it or an element that it is in
(`transform: scale(2)`) or with a zoom.  So the place can be given to a
drawing operation as it is; so can the distances of a motion.  Not
taken into account are a transformation that rotates, skews or mirrors
the canvas (a negative scale, such as `scaleX(-1)`) and an `object-fit`
other than `fill`, which shows the bitmap in a part of its box.  For any
other node a transformation or a zoom is not undone: the place stays in
pixels of the page, and a border that is drawn wider or narrower is
counted at the width of its style.  For the window and the document it
is the place in the window.  The pixel is the one under the middle of
the pointer's own pixel: an element can begin between two pixels of the
page.

A place can lie outside the node (negative, or beyond its size) for
motion and release events of a subscription with `DOM.EF.GRAB`, which
follows the pointer while a button is held.  Without the flag the events
stop when the pointer leaves, and a button that is released outside is
not seen.

`buttons` has a bit for each button that is held (`DOM.BUTTONS.LEFT`,
`RIGHT`, `MIDDLE`); `id` of a button event is the button that changed.
The wheel is an event of its own (`DOM.ET.WHEEL`) with the amount
scrolled in `dx` and `dy`, positive to the right and towards the user.
The menu of the right button is the event `"contextmenu"`, to be
subscribed to by name with `DOM.EF.PREVENT.DEFAULT` by a program that
uses that button.

`dom.mouse.decoder` turns all of this into the protocol `DOM.MOUSE`, for
a process that would rather read `mouse.down; button; x; y; modifiers`
than take records apart.

### 3.7 Time and animation

`dom.next.frame` waits until the browser is about to draw the page
again, which is the pace for anything that moves: sixty times a second
on most displays, and not at all while the page cannot be seen.  A
program that draws in a loop calls it once in every turn; a loop that
draws without waiting changes pictures that nobody sees.

It gives the time at which the frame began, in milliseconds on the
clock of the events (`time` of `DOM.EVENT`), and every frame is later
than the one before, so the difference between two of them can be
divided by.  That is the library's doing: a browser that is behind
with its work can run what waits for a frame a second time for the
same frame (Chrome does on a busy machine), and the library then waits
for the next one.  How long a frame takes is not promised by anybody:
a busy browser draws when it can.

Everything else about time is occam's: a `TIMER` works in a page as it
does anywhere (in microseconds), and `tim ? AFTER t` costs nothing
while it waits.  The library has no timers of the browser.

### 3.8 The canvas

*Pixels.*  Coordinates are whole pixels of the bitmap.  The operations
for areas cover exactly the pixels they are given, and so do lines and
outlines of width one: the library puts the points of a path in the
middle of their pixels and gives lines square ends, so that
`canvas.line (c, 0, 0, 9, 0)` colours ten pixels and none of them half.
Wider lines, circles, text and anything drawn at an angle have soft
edges, as the browser draws them.  A canvas that the library did not
make (`canvas.find`) gets the square ends when the library first sees
it; what the program then sets through `canvas.context` stays, until
`canvas.set.size` gives the canvas the state of a new one.

*Colours* are `#RRGGBB` numbers as in the raster module.  A raster that
is put into a canvas (`canvas.put.raster`) is taken as programs for
rasters leave it, with nothing above the lowest 24 bits, and every pixel
of it becomes solid.  `canvas.get.pixels` gives pixels back with their
opacity above those 24 bits (`#AARRGGBB`): `#FF` for a pixel that was
drawn solid, and zero, like the rest of the pixel, where nothing was
drawn.

*Size.*  A canvas has two sizes: that of its bitmap, in pixels that the
program draws, and that at which the page shows it.  `canvas.open` makes
both the same, so one pixel of the bitmap is one pixel of the page.  A
pixel of the page (a CSS pixel) is two or three pixels of the screen on
a display of high resolution, where such a canvas looks as it would on
any other display: its pixels are shown larger, not more of them.  The
library does not multiply sizes behind the back of the program, because
programs for rasters count pixels.  A program that wants every pixel of
such a screen asks for the ratio and gives the canvas a bitmap that is
larger than the canvas is shown (`canvas.set.size` changes the bitmap
only, `canvas.set.display.size` only the size in the page):

    canvas.open (WIDTH, HEIGHT, canvas)                -- shown at WIDTH by HEIGHT
    canvas.pixel.ratio (ratio)                         -- 2.0, say
    canvas.set.size (canvas, 2 * WIDTH, 2 * HEIGHT)    -- four pixels of the bitmap for one of the page
    canvas.scale (canvas, 2.0, 2.0)                    -- and coordinates as before

The places of mouse events are in pixels of the bitmap in either case,
and also where the page draws the canvas larger or smaller, but not
where it rotates, skews or mirrors it (a negative scale, such as
`scaleX(-1)`) or shows the bitmap in a part of its box (an `object-fit`
other than `fill`): section 3.6.  The size in the page is that of the
box in which the bitmap is shown, and a border and a padding come round
it: `canvas.open` and `canvas.set.display.size` give the canvas's own
style the width, the height and `box-sizing: content-box`, which hold
whatever the style sheets of the page say about them (but for a rule
marked `!important`), also for a canvas that is not in the page yet and
when a border or a padding is given to it later (`dom.set.style`).  The
layout of the page can still make the canvas narrower or wider (a
`max-width` or a `min-width`, a flex box): in the page that
`razor --html` writes, a style rule gives a canvas in the stage
`max-width: 100%`, so the box in which it shows its bitmap is no wider
than the element that the canvas is in (the stage, or a box in the
stage; for a canvas that the program positions with `position: absolute`
or `fixed`, the box that it is positioned in), and a border and a
padding, which come round that box, can reach beyond it.  A size below
one is one.
`canvas.get.display.size` gives the size at which the canvas is shown,
in whole pixels: what `canvas.set.display.size` was given, unless the
program has changed the width, the height or the `box-sizing` of the
canvas's style itself or the layout of the page makes the canvas
narrower or wider.  It is zero while the canvas is not in the page or is
not displayed (`display: none` on it or on an element that it is in); a
canvas that is only invisible (`visibility: hidden`) keeps its size.  A
transformation or a zoom with which the page draws the canvas larger or
smaller does not count.

*Several processes.*  Each operation is carried out whole, so two
processes that draw into one canvas do not damage it; but the colour,
the width of lines and the font are a state of the canvas, and a process
that sets a colour and then draws can find that another process set
another colour in between.  `canvas.server` owns that state: it takes
commands of the protocol `CANVAS.COMMAND` from a channel, which the
painters share (`SHARED! CHAN CANVAS.COMMAND`), and a painter claims the
channel for as long as its colour is to hold.

### 3.9 Terminals

The page of a program has a terminal, which is where the keyboard, screen
and error channels of the program end: `TERMINAL.DEFAULT`.  `webterm`
does not replace those channels; it adds what a channel of bytes cannot
say.

- *Size.*  `webterm.get.size` and `webterm.set.size`, in columns and
  rows.  When a terminal gets fewer rows, rows go from the top as long
  as that does not take the row of the cursor, and then from the bottom;
  new rows come at the bottom.  `webterm.listen` makes a terminal report
  every change of its size to a queue as `DOM.ET.RESIZE`.
- *Title.*  `webterm.set.title`: for the terminal of the page it is the
  title of the page (the tab of the browser); a further terminal shows
  its title above its screen.
- *Place.*  `webterm.hide` and `webterm.show`; `webterm.place` moves a
  terminal into an element of the program's choosing, and a terminal
  that has the keyboard keeps it; `webterm.node` gives the element of a
  terminal for everything else (`dom.set.style`).
- *More of them.*  `webterm.open` makes a terminal, `webterm.screen` and
  `webterm.keyboard` are its two processes, and `webterm.close` ends it:
  the keyboard process sends the byte 255 and ends, the screen process
  ends when it is told to on its kill channel, and what is written to a
  terminal that is closed is dropped.  These three are for the terminals
  that `webterm.open` made.  With `TERMINAL.DEFAULT` (whose keys and
  screen are the program's own channels), with `TERMINAL.NULL` and with
  a number that was never a terminal they are failures (section 3.2):
  the screen process drops what it is given, a failure for each piece
  that it writes; the keyboard process sends 255 at once and ends, a
  failure; and `webterm.close` closes nothing, a failure.

A program that is a pure terminal program may want the opposite of more
terminals: `webterm.hide (TERMINAL.DEFAULT)` leaves the page to the
program's own elements.

### 3.10 The raster display

`webraster` is the display of `contrib/sdlraster` on a canvas, written in
occam on top of `dom` and `canvas`: `raster.display`,
`raster.display.simple`, `raster.shutdown` and `raster.clear` with the
parameters that they have there, and `raster.convert.event`, which makes
a `RASTER.EVENT` of a `DOM.EVENT` here and of an event of SDL there.
The modules `sdlraster` and `miniraster` of the web library stand for
it, with the compatibility layer of the SDL library compiled from that
library's own source (`contrib/sdlraster/libsrc/sdlrcompat.occ`), so a
program that includes either of them is compiled as it is.

What such a program sees:

- A box in the stage of the page with the title of the display, a close
  box and a canvas of the size asked for.  The close box gives
  `RASTER.ET.QUIT` and nothing else; closing is the program's business.
- A raster that is sent to the display is shown at the next animation
  frame, and the display passes it on when that frame has come.  A ring
  turns at the rate of the screen and stops while the page is hidden.
- Events as `RASTER.EVENT` records with the numbers of SDL (section
  3.5).  Keys come while the canvas has the keyboard; a key that is held
  down is reported once; the keys that the display takes are kept from
  scrolling the page, and the shortcuts of the browser are left alone.
  While a button is held the mouse is followed outside the canvas, and
  places are limited to what an `INT16` holds.  The wheel is the buttons
  4 and 5, pressed and released at once.  The menu of the right button
  does not open over a display.
- `RASTER.ET.SHUTDOWN` as the last event when the ring has been shut
  down, after which the box is taken out of the page.

Differences from the SDL display:

- `RASTER.ET.EXPOSE` never comes: the browser keeps the picture.
- The SDL display keeps two keys for itself (Alt-Enter for the whole
  screen, Alt-Backspace to stop the program).  This one passes them on
  like any others.
- `raster.display.simple`: when the close box is clicked, the ring is
  shut down, and the raster that the process in between was holding at
  that moment is not sent on afterwards.  The SDL display sends it, to a
  process that has ended if the program was written as the module asks,
  and the program then deadlocks.
- Key symbols and the lock keys: see section 3.5.
- Without a page there is no display: section 3.1.

Not provided: anything of SDL itself.  `sdlraster.module` gives the key
symbols (`SDLK`, as `occSDL.module` has them) because programs name
them; a program that includes `occSDL.module` and calls SDL does not
compile here.


## 4. Reference: the `dom` module

    #INCLUDE "dom.module"

The page that a WebAssembly program runs in.

A program that was compiled for WebAssembly and is run in a web page (see `razor --html`) can work with the document of that page: find and make elements, read and change them, and be told what the user does with them.

Elements are referred to by handles (`DOM.NODE`).  A few operations are wrapped for convenience; everything else is reached with the operations on properties and methods, which take the names that the browser uses (`dom.get.string`, `dom.call`).

Events are collected by the host in a queue (`dom.open.queue`, `dom.listen`) and come to the program as `DOM.EVENT` records, either one at a time (`dom.wait.event`) or on a channel (`dom.pump`, `dom.events`).  A process that waits for an event uses no processor time, and a program in which all processes wait for events is not deadlocked.

There is no page when the program is run from the command line: `dom.available` says which it is, and a program must not use anything else of this module when the answer is no (the first such call ends the program with a message of the host).

Time is not part of this module: use a `TIMER`.

### Operations of `dom`, in short

| Operation | |
|---|---|
| `dom.available` | Ask whether there is a page. |
| `dom.error.count` | Get the number of operations that have failed. |
| `dom.error.text` | Get the description of the most recent failure. |
| `dom.release` | Give a handle back. |
| `dom.valid` | Ask whether a handle can be used. |
| `dom.same` | Ask whether two handles refer to the same thing. |
| `dom.find` | Find an element of the document. |
| `dom.find.in` | Find an element inside another. |
| `dom.create` | Make an element. |
| `dom.add` | Make an element with a text in it and put it at the end of another. |
| `dom.append` | Put a node at the end of another. |
| `dom.insert.before` | Put a node in front of one of the children of another. |
| `dom.remove` | Take a node out of the document. |
| `dom.set.attribute` | Set an attribute of an element. |
| `dom.get.attribute` | Get an attribute of an element. |
| `dom.remove.attribute` | Remove an attribute from an element. |
| `dom.set.style` | Set a style property of an element. |
| `dom.get.style` | Get a style property of an element as the browser has worked it out. |
| `dom.set.text` | Set the text of a node. |
| `dom.get.text` | Get the text of a node and of everything inside it. |
| `dom.get.string` | Get a property as text. |
| `dom.set.string` | Set a property to a text. |
| `dom.get.int` | Get a property as an integer. |
| `dom.set.int` | Set a property to an integer. |
| `dom.get.real` | Get a property as a real number. |
| `dom.set.real` | Set a property to a real number. |
| `dom.get.bool` | Get a property as a truth value. |
| `dom.set.bool` | Set a property to a truth value. |
| `dom.get.node` | Get a handle of a property. |
| `dom.set.node` | Set a property to what a handle refers to. |
| `dom.new.string` | Make a text value, to be an argument of `dom.call`. |
| `dom.new.number` | Make a number value, to be an argument of `dom.call`. |
| `dom.call` | Call a method. |
| `dom.invoke` | Call a method that needs no arguments, and ignore what it returns. |
| `dom.invoke.string` | Call a method with one text as its argument, and ignore what it returns. |
| `dom.invoke.numbers` | Call a method with numbers as its arguments, and ignore what it returns. |
| `dom.open.queue` | Make a queue of events. |
| `dom.close.queue` | Close a queue. |
| `dom.listen` | Subscribe to events of a node. |
| `dom.listen.named` | Subscribe to an event of a node by the name that the browser has for it. |
| `dom.unlisten` | End the subscriptions of a queue that were made with a handle. |
| `dom.wait.event` | Wait for the next event of a queue. |
| `dom.poll.event` | Take the next event of a queue if there is one. |
| `dom.pump` | Send the events of a queue down a channel. |
| `dom.events` | Report events of a node on a channel. |
| `dom.mouse.decoder` | Turn events into the messages of `DOM.MOUSE`. |
| `dom.next.frame` | Wait until the browser is about to draw the page again. |

### Types and constants of `dom`

#### `DOM.NODE`

    DATA TYPE DOM.NODE IS INT:

A handle of something in the page.

Usually an element of the document, but any value of the browser can have a handle: the window, a style declaration, a drawing context, a text, a number.  A handle is a small number that the host looks up in a table; it is given out by the operations that have a `RESULT DOM.NODE` and stays valid until it is given to `dom.release`.  The table entry carries a generation count, so a handle that is used after its release is recognised: such an operation does nothing, gives the neutral result (`DOM.NULL`, zero, `FALSE`, no text) and is counted (see `dom.error.count`).  The same is true of `DOM.NULL`.

| Name | Value | Meaning |
|---|---|---|
| `DOM.NULL` | `0` | No node: what an operation gives that found or made nothing. |
| `DOM.WINDOW` | `1` | The window (the global object of the page). |
| `DOM.DOCUMENT` | `2` | The document. |
| `DOM.BODY` | `3` | The body element of the document. |
| `DOM.STAGE` | `4` | The element of the page that programs put their own elements into. In the page that `razor --html` writes it is above the terminal. |
| `DOM.NO.ARGUMENTS` | `[[DOM.NULL] FOR 0]` | The arguments of a method that takes none (see `dom.call`). |

#### `DOM.QUEUE`

    DATA TYPE DOM.QUEUE IS INT:

A queue of events in the host (see `dom.open.queue`).

| Name | Value | Meaning |
|---|---|---|
| `DOM.NO.QUEUE` | `0` | No queue. |

#### `DOM.EVENT`

    DATA TYPE DOM.EVENT
      PACKED RECORD
        INT type:
        DOM.NODE target:
        INT id:
        INT mod:
        INT x:
        INT y:
        INT dx:
        INT dy:
        INT buttons:
        INT time:
    :

An event.

All fields are of the same size and the record is packed, so its layout is the same for the host as for the program.

- `INT type`: What happened: one of `DOM.ET`.
- `DOM.NODE target`: The handle that the subscription was made with (not a new handle: nothing has to be released).  Zero for events of a queue itself and of terminals.
- `INT id`: Identifier.

  - Keyboard events: the key, a Unicode character or one of `DOM.KEY` (with `DOM.EF.SDL`: an SDL key symbol, as `RASTER.KEY` in the raster module).
  - Mouse button events and clicks: the button, 0 left, 1 middle, 2 right (with `DOM.EF.SDL`: 1 left, 2 middle, 3 right).
  - Events subscribed to by name: the number given then.
  - `DOM.ET.OVERFLOW`: the number of events lost.
  - Resize events of a terminal: the terminal.
- `INT mod`: Modifier keys held: `DOM.MOD` bits (with `DOM.EF.SDL`: SDL modifier bits, as `RASTER.MOD` in the raster module).
- `INT x`: Position.

  - Mouse events: the place of the pointer relative to the node subscribed to, in pixels of the page (for a canvas the pixels of its bitmap, whatever size it is shown or drawn at, as long as the page does not rotate, skew or mirror it or show the bitmap in a part of its box); relative to the window for the window and the document.
  - Resize events: the new width (the window: pixels; a terminal: columns).
  - Keyboard events: where the key is, 0 standard, 1 left, 2 right, 3 numeric pad.
- `INT y`: See `x`; the height (rows) for resize events.
- `INT dx`: Movement.

  - Mouse motion: how far the pointer moved since the last motion event (events that were merged are added up).
  - Wheel: the amount scrolled, in pixels, positive to the right.
  - Keyboard events subscribed to by name: the key.
- `INT dy`: See `dx`; wheel: positive downwards (towards the user).
- `INT buttons`: Mouse events: the buttons held, `DOM.BUTTONS` bits.
- `INT time`: When it happened: milliseconds since the page was loaded.

#### `DOM.ET`: Event types

Each is one bit, so that they can be combined into the mask that `dom.listen` takes.  The first eight have the values of `RASTER.ET` in the raster module.

| Name | Value | Meaning |
|---|---|---|
| `DOM.ET.SHUTDOWN` | `1 << 1` | The queue has been closed: its last event. |
| `DOM.ET.QUIT` | `1 << 2` | A display was asked to close (the close box of a `webraster` display).  Nothing in the page makes it by itself. |
| `DOM.ET.KEYDOWN` | `1 << 3` | Key pressed (`keydown`). |
| `DOM.ET.KEYUP` | `1 << 4` | Key released (`keyup`). |
| `DOM.ET.MOUSEBUTTONDOWN` | `1 << 5` | Mouse button pressed (`mousedown`). |
| `DOM.ET.MOUSEBUTTONUP` | `1 << 6` | Mouse button released (`mouseup`). |
| `DOM.ET.MOUSEMOTION` | `1 << 7` | Mouse moved (`mousemove`). |
| `DOM.ET.EXPOSE` | `1 << 8` | Not made by the page; the value is kept free because `RASTER.ET.EXPOSE` has it. |
| `DOM.ET.WHEEL` | `1 << 9` | Mouse wheel turned (`wheel`). |
| `DOM.ET.RESIZE` | `1 << 10` | Size changed: of the window (`resize`; subscribe on `DOM.WINDOW`) or of a terminal (`webterm.listen`). |
| `DOM.ET.ENTER` | `1 << 11` | Pointer came onto the node (`mouseenter`). |
| `DOM.ET.LEAVE` | `1 << 12` | Pointer left the node (`mouseleave`). |
| `DOM.ET.FOCUS` | `1 << 13` | The node now has the keyboard (`focus`). |
| `DOM.ET.BLUR` | `1 << 14` | The node has the keyboard no longer (`blur`). |
| `DOM.ET.CHANGE` | `1 << 15` | The value of a form control was changed and committed (`change`). |
| `DOM.ET.INPUT` | `1 << 16` | The value of a form control is being edited (`input`). |
| `DOM.ET.CLICK` | `1 << 17` | The node was clicked or activated (`click`). |
| `DOM.ET.OVERFLOW` | `1 << 18` | Events were lost because the queue was full; `id` says how many. It arrives where they would have. |
| `DOM.ET.NAMED` | `1 << 30` | An event that was subscribed to by its name (`dom.listen.named`). |
| `DOM.ET.ALL` | `#3FEF8` | All the event types that `dom.listen` can subscribe to. |

#### `DOM.EF`: Subscription flags

A program sees an event after the browser has finished with it, which is too late to stop what the browser does by default.  So the program says beforehand what is to be done, and the host does it while the event is being delivered.

| Name | Value | Meaning |
|---|---|---|
| `DOM.EF.PREVENT.DEFAULT` | `#01` | Prevent the default action of the event (a key that scrolls the page, the menu of the right button, the submission of a form). |
| `DOM.EF.STOP.PROPAGATION` | `#02` | Do not let the event reach the listeners of the nodes around this one. |
| `DOM.EF.CAPTURE` | `#04` | Listen while the event travels down to its target rather than on the way back up (needed to see `focus` and `blur` of the elements inside a node). |
| `DOM.EF.PLAIN.KEYS` | `#08` | Keyboard events: apply `DOM.EF.PREVENT.DEFAULT` and `DOM.EF.STOP.PROPAGATION` to plain keys only, and leave the keys of the browser alone (those with Control or Command held, and the function keys).  All keys are still reported. |
| `DOM.EF.KEY.FILTER` | `#10` | Keyboard events subscribed to by name: take only the key that is given as `id`; the others are neither reported nor prevented. |
| `DOM.EF.NO.REPEAT` | `#20` | Keyboard events: do not report the repeats of a key that is held down. |
| `DOM.EF.SDL` | `#40` | Report keys, modifiers and buttons as SDL 1.2 does (what programs written for `sdlraster` expect): `id` is the symbol of the key without Shift (`'a'`, not `'A'`; `RASTER.KEY` for the others), `mod` has `RASTER.MOD` bits (left and right keys apart) and the buttons count from one. |
| `DOM.EF.DISCARD` | `#80` | Apply the other flags and then throw the event away: the program is not woken. |
| `DOM.EF.GRAB` | `#100` | Mouse button events: while a button is held, keep getting the motion and the release of the pointer when it leaves the node. |

#### `DOM.MOD`: Modifier bits of an event

| Name | Value | Meaning |
|---|---|---|
| `DOM.MOD.SHIFT` | `#01` | Shift |
| `DOM.MOD.CONTROL` | `#02` | Control |
| `DOM.MOD.ALT` | `#04` | Alt (Option) |
| `DOM.MOD.META` | `#08` | Meta (Command, the Windows key) |
| `DOM.MOD.REPEAT` | `#10` | Keyboard events: the key is being held down and this is a repeat. |

#### `DOM.BUTTONS`: Bits for the mouse buttons that are held

| Name | Value | Meaning |
|---|---|---|
| `DOM.BUTTONS.LEFT` | `#01` | Left button |
| `DOM.BUTTONS.RIGHT` | `#02` | Right button |
| `DOM.BUTTONS.MIDDLE` | `#04` | Middle button (the wheel) |

#### `DOM.KEY`: Keys that are not characters

A key that makes a character is reported as that character (its Unicode number, as typed: `'A'` with Shift, `'a'` without).  The others have these numbers; five of them are their ASCII control characters, the rest lie above all characters.

| Name | Value | Meaning |
|---|---|---|
| `DOM.KEY.BACKSPACE` | `8` | Backspace |
| `DOM.KEY.TAB` | `9` | Tab |
| `DOM.KEY.ENTER` | `13` | Enter (Return) |
| `DOM.KEY.ESCAPE` | `27` | Escape |
| `DOM.KEY.DELETE` | `127` | Delete |
| `DOM.KEY.UNKNOWN` | `#110000` | A key that this list does not have. |
| `DOM.KEY.UP` | `#110001` | Up arrow |
| `DOM.KEY.DOWN` | `#110002` | Down arrow |
| `DOM.KEY.LEFT` | `#110003` | Left arrow |
| `DOM.KEY.RIGHT` | `#110004` | Right arrow |
| `DOM.KEY.HOME` | `#110005` | Home |
| `DOM.KEY.END` | `#110006` | End |
| `DOM.KEY.PAGEUP` | `#110007` | Page Up |
| `DOM.KEY.PAGEDOWN` | `#110008` | Page Down |
| `DOM.KEY.INSERT` | `#110009` | Insert |
| `DOM.KEY.SHIFT` | `#110010` | Shift |
| `DOM.KEY.CONTROL` | `#110011` | Control |
| `DOM.KEY.ALT` | `#110012` | Alt (Option) |
| `DOM.KEY.META` | `#110013` | Meta (Command, the Windows key) |
| `DOM.KEY.CAPSLOCK` | `#110014` | Caps Lock |
| `DOM.KEY.NUMLOCK` | `#110015` | Num Lock |
| `DOM.KEY.SCROLLLOCK` | `#110016` | Scroll Lock |
| `DOM.KEY.ALTGRAPH` | `#110017` | AltGr |
| `DOM.KEY.CONTEXTMENU` | `#110018` | Menu |
| `DOM.KEY.PAUSE` | `#110019` | Pause |
| `DOM.KEY.PRINTSCREEN` | `#11001A` | Print Screen |
| `DOM.KEY.F0` | `#110100` | The function keys: F1 is `DOM.KEY.F0 + 1`, and so on up to F24. |
| `DOM.KEY.F1` | `#110101` | F1 |
| `DOM.KEY.F2` | `#110102` | F2 |
| `DOM.KEY.F3` | `#110103` | F3 |
| `DOM.KEY.F4` | `#110104` | F4 |
| `DOM.KEY.F5` | `#110105` | F5 |
| `DOM.KEY.F6` | `#110106` | F6 |
| `DOM.KEY.F7` | `#110107` | F7 |
| `DOM.KEY.F8` | `#110108` | F8 |
| `DOM.KEY.F9` | `#110109` | F9 |
| `DOM.KEY.F10` | `#11010A` | F10 |
| `DOM.KEY.F11` | `#11010B` | F11 |
| `DOM.KEY.F12` | `#11010C` | F12 |

#### `DOM.MOUSE`

    PROTOCOL DOM.MOUSE
      CASE
        mouse.move; INT; INT; INT
        mouse.down; INT; INT; INT; INT
        mouse.up; INT; INT; INT; INT
        mouse.wheel; INT; INT; INT; INT
        mouse.enter
        mouse.leave
        mouse.shutdown
    :

What the mouse does, as `dom.mouse.decoder` reports it.

- `mouse.move; INT; INT; INT`: The pointer moved: x; y; buttons held (`DOM.BUTTONS`).
- `mouse.down; INT; INT; INT; INT`: A button was pressed: button; x; y; modifiers.
- `mouse.up; INT; INT; INT; INT`: A button was released: button; x; y; modifiers.
- `mouse.wheel; INT; INT; INT; INT`: The wheel was turned: dx; dy; x; y.
- `mouse.enter`: The pointer came onto the node.
- `mouse.leave`: The pointer left the node.
- `mouse.shutdown`: The source of events has shut down: the last message.

### Operations of `dom`

#### `dom.available`

    PROC dom.available (RESULT BOOL available)

Ask whether there is a page.

- `available`: `TRUE` in a web page, `FALSE` when the program is run from the command line.  Nothing else of this module may be used then.

#### `dom.error.count`

    PROC dom.error.count (RESULT INT count)

Get the number of operations that have failed. An operation fails when it is given `DOM.NULL` or a handle that has been released, or when the browser refuses it (a selector that cannot be parsed, a method that does not exist).  A failed operation does nothing and gives `DOM.NULL`, zero, `FALSE` or no text; the browser's console shows the first failures.

- `count`: How many operations have failed since the program started

#### `dom.error.text`

    PROC dom.error.text (RESULT MOBILE []BYTE text)

Get the description of the most recent failure.

- `text`: What failed and why; empty if nothing has

#### `dom.release`

    PROC dom.release (VAL DOM.NODE node)

Give a handle back. The handle is not valid afterwards, and what was subscribed to with it is no longer reported.  What it referred to is not affected: an element stays in the document.  Releasing `DOM.NULL`, one of the well-known handles or a handle that was released before does nothing.

- `node`: The handle

#### `dom.valid`

    PROC dom.valid (VAL DOM.NODE node, RESULT BOOL valid)

Ask whether a handle can be used.

- `node`: The handle
- `valid`: `FALSE` for `DOM.NULL` and for a handle that has been released

#### `dom.same`

    PROC dom.same (VAL DOM.NODE a, b, RESULT BOOL same)

Ask whether two handles refer to the same thing. Every operation that gives a handle gives a new one, so the same element can have several.

- `a, b`: The handles
- `same`: `TRUE` if both are valid and refer to the same thing

#### `dom.find`

    PROC dom.find (VAL []BYTE selector, RESULT DOM.NODE node)

Find an element of the document.

- `selector`: A CSS selector, such as `"#name"` or `"form input[type=text]"`
- `node`: The first element that matches, or `DOM.NULL`

#### `dom.find.in`

    PROC dom.find.in (VAL DOM.NODE parent, VAL []BYTE selector, RESULT DOM.NODE node)

Find an element inside another.

- `parent`: Where to look
- `selector`: A CSS selector
- `node`: The first element inside `parent` that matches, or `DOM.NULL`

#### `dom.create`

    PROC dom.create (VAL []BYTE tag, RESULT DOM.NODE node)

Make an element. It is not part of the document until it is put somewhere (`dom.append`, `dom.insert.before`).

- `tag`: The kind of element, such as `"div"` or `"button"`
- `node`: The new element

#### `dom.add`

    PROC dom.add (VAL DOM.NODE parent, VAL []BYTE tag, text, RESULT DOM.NODE node)

Make an element with a text in it and put it at the end of another.

- `parent`: The element that gets the new one as its last child
- `tag`: The kind of element
- `text`: Its text (may be empty)
- `node`: The new element

#### `dom.append`

    PROC dom.append (VAL DOM.NODE parent, child)

Put a node at the end of another. A node that is somewhere in the document already is moved.

- `parent`: The node that gets the child
- `child`: The node that becomes the last child of `parent`

#### `dom.insert.before`

    PROC dom.insert.before (VAL DOM.NODE parent, child, before)

Put a node in front of one of the children of another.

- `parent`: The node that gets the child
- `child`: The node to put there (it is moved if it is in the document)
- `before`: The child of `parent` that `child` goes in front of; `DOM.NULL` puts it at the end

#### `dom.remove`

    PROC dom.remove (VAL DOM.NODE node)

Take a node out of the document. The handle stays valid, and the node can be put back.

- `node`: The node

#### `dom.set.attribute`

    PROC dom.set.attribute (VAL DOM.NODE node, VAL []BYTE name, value)

Set an attribute of an element.

- `node`: The element
- `name`: The name of the attribute, such as `"class"`
- `value`: Its new value

#### `dom.get.attribute`

    PROC dom.get.attribute (VAL DOM.NODE node, VAL []BYTE name, RESULT MOBILE []BYTE value)

Get an attribute of an element.

- `node`: The element
- `name`: The name of the attribute
- `value`: Its value; empty if the element has no such attribute

#### `dom.remove.attribute`

    PROC dom.remove.attribute (VAL DOM.NODE node, VAL []BYTE name)

Remove an attribute from an element.

- `node`: The element
- `name`: The name of the attribute

#### `dom.set.style`

    PROC dom.set.style (VAL DOM.NODE node, VAL []BYTE property, value)

Set a style property of an element.

- `node`: The element
- `property`: The CSS name of the property, such as `"background-color"`
- `value`: Its new value, such as `"#ffcc00"`; empty to remove the property from the element

#### `dom.get.style`

    PROC dom.get.style (VAL DOM.NODE node, VAL []BYTE property, RESULT MOBILE []BYTE value)

Get a style property of an element as the browser has worked it out. This is the computed value, with the style sheets of the page applied, whether or not the property has been set on the element.

- `node`: The element
- `property`: The CSS name of the property
- `value`: Its value, such as `"rgb(255, 204, 0)"`

#### `dom.set.text`

    PROC dom.set.text (VAL DOM.NODE node, VAL []BYTE text)

Set the text of a node. Whatever the node contained is replaced by the text.

- `node`: The node
- `text`: Its new text

#### `dom.get.text`

    PROC dom.get.text (VAL DOM.NODE node, RESULT MOBILE []BYTE text)

Get the text of a node and of everything inside it.

- `node`: The node
- `text`: Its text

#### `dom.get.string`

    PROC dom.get.string (VAL DOM.NODE object, VAL []BYTE property, RESULT MOBILE []BYTE value)

Get a property as text. This and the operations after it work on any value that has a handle, with the names that the browser uses.  A name may be a path: `"style.color"` is the property `color` of the property `style`.  The empty name stands for the value itself, which is how the result of `dom.call` is read.

- `object`: The value
- `property`: The name of the property, such as `"value"`
- `value`: The property as text; empty if there is none

#### `dom.set.string`

    PROC dom.set.string (VAL DOM.NODE object, VAL []BYTE property, value)

Set a property to a text.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`)
- `value`: The text

#### `dom.get.int`

    PROC dom.get.int (VAL DOM.NODE object, VAL []BYTE property, RESULT INT value)

Get a property as an integer.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`)
- `value`: The property as a number, rounded towards zero and limited to the range of `INT`; zero if it is not a number

#### `dom.set.int`

    PROC dom.set.int (VAL DOM.NODE object, VAL []BYTE property, VAL INT value)

Set a property to an integer.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`)
- `value`: The number

#### `dom.get.real`

    PROC dom.get.real (VAL DOM.NODE object, VAL []BYTE property, RESULT REAL64 value)

Get a property as a real number.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`)
- `value`: The property as a number; zero if it is not a number

#### `dom.set.real`

    PROC dom.set.real (VAL DOM.NODE object, VAL []BYTE property, VAL REAL64 value)

Set a property to a real number.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`)
- `value`: The number

#### `dom.get.bool`

    PROC dom.get.bool (VAL DOM.NODE object, VAL []BYTE property, RESULT BOOL value)

Get a property as a truth value.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`)
- `value`: `TRUE` if the property is what the browser takes for true: anything but false, zero, the empty text and nothing at all

#### `dom.set.bool`

    PROC dom.set.bool (VAL DOM.NODE object, VAL []BYTE property, VAL BOOL value)

Set a property to a truth value.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`)
- `value`: The truth value

#### `dom.get.node`

    PROC dom.get.node (VAL DOM.NODE object, VAL []BYTE property, RESULT DOM.NODE value)

Get a handle of a property.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`), such as `"parentNode"` or `"firstElementChild"`
- `value`: A new handle of the property, to be released when it is no longer needed; `DOM.NULL` if there is no such property

#### `dom.set.node`

    PROC dom.set.node (VAL DOM.NODE object, VAL []BYTE property, VAL DOM.NODE value)

Set a property to what a handle refers to.

- `object`: The value
- `property`: The name of the property (see `dom.get.string`)
- `value`: The handle; `DOM.NULL` sets the property to nothing

#### `dom.new.string`

    PROC dom.new.string (VAL []BYTE text, RESULT DOM.NODE value)

Make a text value, to be an argument of `dom.call`.

- `text`: The text
- `value`: A handle of the text, to be released after use

#### `dom.new.number`

    PROC dom.new.number (VAL REAL64 number, RESULT DOM.NODE value)

Make a number value, to be an argument of `dom.call`. A method that expects a truth value takes zero for false and any other number for true.

- `number`: The number
- `value`: A handle of the number, to be released after use

#### `dom.call`

    PROC dom.call (VAL DOM.NODE object, VAL []BYTE method, VAL []DOM.NODE arguments, RESULT DOM.NODE result)

Call a method.

- `object`: The value whose method is called
- `method`: The name of the method, which may be a path as for properties (`"classList.add"`)
- `arguments`: The arguments, as handles: elements and other values that the program has handles of, texts (`dom.new.string`) and numbers (`dom.new.number`).  `DOM.NULL` is an argument that is nothing (`null`); `DOM.NO.ARGUMENTS` is no argument at all.
- `result`: A new handle of what the method returned, to be read with the property operations and the empty name and to be released; `DOM.NULL` if it returned nothing

#### `dom.invoke`

    PROC dom.invoke (VAL DOM.NODE object, VAL []BYTE method)

Call a method that needs no arguments, and ignore what it returns.

- `object`: The value whose method is called
- `method`: The name of the method, such as `"focus"`

#### `dom.invoke.string`

    PROC dom.invoke.string (VAL DOM.NODE object, VAL []BYTE method, argument)

Call a method with one text as its argument, and ignore what it returns.

- `object`: The value whose method is called
- `method`: The name of the method, such as `"classList.add"`
- `argument`: The text

#### `dom.invoke.numbers`

    PROC dom.invoke.numbers (VAL DOM.NODE object, VAL []BYTE method, VAL []REAL64 arguments)

Call a method with numbers as its arguments, and ignore what it returns.

- `object`: The value whose method is called
- `method`: The name of the method, such as `"scrollTo"`
- `arguments`: The numbers

#### `dom.open.queue`

    PROC dom.open.queue (RESULT DOM.QUEUE queue)

Make a queue of events. The host puts the events that are subscribed to into the queue as they happen, and the program takes them out.  A queue holds 256 events: when it is full, further events are dropped and a `DOM.ET.OVERFLOW` event says how many.  Movements of the mouse that have not been taken yet are merged into one.

- `queue`: The new queue

#### `dom.close.queue`

    PROC dom.close.queue (VAL DOM.QUEUE queue)

Close a queue. Its subscriptions end.  The events that it still holds can be taken, and after them comes a `DOM.ET.SHUTDOWN` event, which also ends a process that is waiting for an event of this queue.

- `queue`: The queue

#### `dom.listen`

    PROC dom.listen (VAL DOM.QUEUE queue, VAL DOM.NODE node, VAL INT mask, flags)

Subscribe to events of a node.

- `queue`: The queue that gets the events
- `node`: The node; `DOM.WINDOW` or `DOM.DOCUMENT` for events wherever they happen in the page.  The events carry this handle as their `target`.
- `mask`: The events wanted: `DOM.ET` values (from `DOM.ET.KEYDOWN` to `DOM.ET.CLICK`) combined with `\/`
- `flags`: What the host is to do with each event when it happens: `DOM.EF` values combined with `\/`, or zero

#### `dom.listen.named`

    PROC dom.listen.named (VAL DOM.QUEUE queue, VAL DOM.NODE node, VAL []BYTE name, VAL INT flags, id)

Subscribe to an event of a node by the name that the browser has for it. The events arrive with the type `DOM.ET.NAMED` and the given `id`; position, buttons and modifiers are filled in when the event has them.

- `queue`: The queue that gets the events
- `node`: The node
- `name`: The name of the event, such as `"dblclick"` or `"submit"`
- `flags`: `DOM.EF` values combined with `\/`, or zero
- `id`: A number to recognise the events by.  With `DOM.EF.KEY.FILTER` it is the key wanted.

#### `dom.unlisten`

    PROC dom.unlisten (VAL DOM.QUEUE queue, VAL DOM.NODE node)

End the subscriptions of a queue that were made with a handle. Events that are in the queue already stay there.

- `queue`: The queue
- `node`: The handle that was given to `dom.listen` or `dom.listen.named`

#### `dom.wait.event`

    PROC dom.wait.event (VAL DOM.QUEUE queue, RESULT DOM.EVENT event)

Wait for the next event of a queue. Only the calling process waits; the others run.

- `queue`: The queue.  For a queue that has been closed, and for something that is no queue, the event is `DOM.ET.SHUTDOWN`.
- `event`: The event

#### `dom.poll.event`

    PROC dom.poll.event (VAL DOM.QUEUE queue, RESULT BOOL got, RESULT DOM.EVENT event)

Take the next event of a queue if there is one.

- `queue`: The queue
- `got`: Whether there was an event
- `event`: The event, if `got`

#### `dom.pump`

    PROC dom.pump (VAL DOM.QUEUE queue, CHAN DOM.EVENT out!)

Send the events of a queue down a channel. This process ends when the queue has been closed (`dom.close.queue`), after it has sent the `DOM.ET.SHUTDOWN` event; whoever reads the channel must take the events up to that one.

- `queue`: The queue
- `out`: The events, in the order in which they happened

#### `dom.events`

    PROC dom.events (VAL DOM.NODE node, VAL INT mask, flags, CHAN DOM.EVENT out!, CHAN BOOL kill?)

Report events of a node on a channel. This is a queue of its own, a subscription and `dom.pump` in one process.  The subscription is made when the process starts to run: an event that another process of the same `PAR` causes at once (a click or a focus by the program itself) is reported or not, depending on which of the two runs first.  Where none may be missed, open the queue and subscribe (`dom.open.queue`, `dom.listen`) in a `SEQ` before the `PAR`, and run `dom.pump` in it.

- `node`: The node (see `dom.listen`)
- `mask`: The events wanted (see `dom.listen`)
- `flags`: What the host is to do with each event (see `dom.listen`)
- `out`: The events.  The last one is `DOM.ET.SHUTDOWN`.
- `kill`: Any value ends the process: it sends what is still in its queue and the `DOM.ET.SHUTDOWN` event, which must be taken.

#### `dom.mouse.decoder`

    PROC dom.mouse.decoder (CHAN DOM.EVENT in?, CHAN DOM.MOUSE out!)

Turn events into the messages of `DOM.MOUSE`. Events that have nothing to do with the mouse are dropped.  The process ends when it has passed on the shutdown.

- `in`: Events, as `dom.events` or `dom.pump` send them
- `out`: What the mouse does

#### `dom.next.frame`

    PROC dom.next.frame (RESULT INT time)

Wait until the browser is about to draw the page again. This is the pace for anything that moves: usually sixty times a second, and not at all while the page cannot be seen.  Every frame began later than the one before: `time` grows from one call to the next, on the clock that the times of events are on.

- `time`: When the frame began, in milliseconds since the page was loaded


## 5. Reference: the `canvas` module

    #INCLUDE "canvas.module"

(which includes `dom.module`).

Drawing in a web page.

A canvas is an element of the page (`DOM.NODE` of the dom module) with a bitmap that the program draws into: `canvas.open` makes one, `canvas.find` takes one that the page has.  What the user does with it comes through the events of the dom module, subscribed to with the handle of the canvas.

Coordinates are pixels of the bitmap, x to the right and y downwards from the top left corner.  A rectangle that is filled or cleared covers the pixels from `(x, y)` to `(x + width - 1, y + height - 1)`.  A line or an outline of width one covers the pixels that it is given: a point of a path is the middle of its pixel, and lines have square ends (the `lineCap` of the browser is `"square"` for a canvas of this module), so the pixels at the two ends of a line are covered like those in between. Transformations (`canvas.translate`, `canvas.rotate`, `canvas.scale`) apply to all of this.

Colours are `#RRGGBB` as in the raster module; what is above the lowest 24 bits is ignored, and the operations with `alpha` in their names take the opacity separately, from 0 (nothing) to 255 (solid).

The bitmap has the size that the program asks for and is shown at one pixel of the bitmap for one pixel of the page (a CSS pixel, which is several pixels of a high-resolution display): see `canvas.set.size`, `canvas.set.display.size` and `canvas.pixel.ratio`.

Each operation is carried out at once and as a whole, so processes that know the handle can all draw.  A process that changes the colour and then draws can have another process change the colour in between, though: `canvas.server` is a process that owns the drawing state and takes its commands from a channel, which processes can share.

What is not wrapped here is reached with the operations on properties and methods of the dom module and the handle that `canvas.context` gives.

### Operations of `canvas`, in short

| Operation | |
|---|---|
| `canvas.available` | Ask whether there is a page to draw in. |
| `canvas.open` | Make a canvas. |
| `canvas.find` | Find a canvas that the page has. |
| `canvas.context` | Get the drawing context of a canvas. |
| `canvas.set.size` | Change the size of the bitmap of a canvas. |
| `canvas.get.size` | Get the size of the bitmap of a canvas. |
| `canvas.set.display.size` | Change the size at which a canvas is shown. |
| `canvas.get.display.size` | Get the size at which a canvas is shown. |
| `canvas.pixel.ratio` | Get the number of display pixels that one CSS pixel covers. |
| `canvas.set.fill` | Set the colour for areas and text. |
| `canvas.set.fill.alpha` | Set the colour for areas and text, with its opacity. |
| `canvas.set.stroke` | Set the colour for lines and outlines. |
| `canvas.set.stroke.alpha` | Set the colour for lines and outlines, with its opacity. |
| `canvas.set.line.width` | Set the width of lines and outlines. |
| `canvas.set.font` | Set the font for text. |
| `canvas.save` | Remember the drawing state |
| `canvas.restore` | Go back to the drawing state that was last remembered. |
| `canvas.translate` | Move the origin of the coordinates. |
| `canvas.rotate` | Turn the coordinates about their origin. |
| `canvas.scale` | Stretch the coordinates. |
| `canvas.reset.transform` | Go back to coordinates that are the pixels of the bitmap. |
| `canvas.begin.path` | Start a new path. |
| `canvas.move.to` | Continue the path at another point, without a line to it. |
| `canvas.line.to` | Add a line from the end of the path to a point. |
| `canvas.arc` | Add an arc of a circle to the path. |
| `canvas.rect` | Add a rectangle to the path. |
| `canvas.close.path` | Add a line from the end of the path back to where it started. |
| `canvas.fill` | Fill the inside of the path with the fill colour. |
| `canvas.stroke` | Draw the path with the stroke colour and the line width. |
| `canvas.fill.rect` | Fill a rectangle with the fill colour. |
| `canvas.stroke.rect` | Outline a rectangle with the stroke colour. |
| `canvas.clear.rect` | Make a rectangle transparent. |
| `canvas.clear` | Make the whole canvas transparent, whatever the transformation is. |
| `canvas.line` | Draw a line with the stroke colour. |
| `canvas.fill.circle` | Fill a circle with the fill colour. |
| `canvas.stroke.circle` | Outline a circle with the stroke colour. |
| `canvas.fill.text` | Draw text with the fill colour and the font. |
| `canvas.stroke.text` | Draw the outlines of text with the stroke colour and the font. |
| `canvas.measure.text` | Get the width that a text would have in the font. |
| `canvas.put.raster` | Copy a raster into a canvas. |
| `canvas.put.raster.part` | Copy a rectangle of a raster into a canvas. |
| `canvas.get.pixels` | Read a rectangle of a canvas. |
| `canvas.get.pixel` | Read one pixel of a canvas. |
| `canvas.server` | Draw what is asked for on a channel. |

### Constants and the protocol of `canvas`

| Name | Value | Meaning |
|---|---|---|
| `CANVAS.MAX.TEXT` | `256` | The longest text, in bytes, that a `CANVAS.COMMAND` can carry. |

#### `CANVAS.COMMAND`

    PROTOCOL CANVAS.COMMAND
      CASE
        draw.fill.colour; INT
        draw.stroke.colour; INT
        draw.line.width; REAL32
        draw.font; INT::[]BYTE
        draw.clear
        draw.fill.rect; INT; INT; INT; INT
        draw.stroke.rect; INT; INT; INT; INT
        draw.stroke.line; INT; INT; INT; INT
        draw.fill.circle; INT; INT; INT
        draw.stroke.circle; INT; INT; INT
        draw.fill.text; INT; INT; INT::[]BYTE
        draw.quit
    :

What `canvas.server` can be asked to draw. Coordinates and colours are as for the operations of the canvas (`canvas.fill.rect` for `draw.fill.rect` and so on; a line is `canvas.line`).  No command has the name of an operation of the raster libraries, which programs use next to a display: their `draw.line` and `draw.text` draw into a raster.

- `draw.fill.colour; INT`: Set the colour for areas and text: colour.
- `draw.stroke.colour; INT`: Set the colour for lines and outlines: colour.
- `draw.line.width; REAL32`: Set the width of lines: width.
- `draw.font; INT::[]BYTE`: Set the font for text: a CSS font description.
- `draw.clear`: Make the whole canvas transparent.
- `draw.fill.rect; INT; INT; INT; INT`: Fill a rectangle: x; y; width; height.
- `draw.stroke.rect; INT; INT; INT; INT`: Outline a rectangle: x; y; width; height.
- `draw.stroke.line; INT; INT; INT; INT`: Draw a line: x0; y0; x1; y1.
- `draw.fill.circle; INT; INT; INT`: Fill a circle: x; y; radius.
- `draw.stroke.circle; INT; INT; INT`: Outline a circle: x; y; radius.
- `draw.fill.text; INT; INT; INT::[]BYTE`: Draw text: x; y; the text.
- `draw.quit`: End the server.

### Operations of `canvas`

#### `canvas.available`

    PROC canvas.available (RESULT BOOL available)

Ask whether there is a page to draw in.

- `available`: `FALSE` when the program is run from the command line; nothing else of this module may be used then

#### `canvas.open`

    PROC canvas.open (VAL INT width, height, RESULT DOM.NODE canvas)

Make a canvas. It is put at the end of `DOM.STAGE`, the part of the page for what programs show; `dom.append` moves it elsewhere.  It is transparent until something is drawn.

- `width, height`: The size of its bitmap, which is also the size it is shown at, as far as the layout of the page allows (see `canvas.set.display.size`)
- `canvas`: The canvas

#### `canvas.find`

    PROC canvas.find (VAL []BYTE selector, RESULT DOM.NODE canvas)

Find a canvas that the page has.

- `selector`: A CSS selector, such as `"canvas"` or `"#chart"`
- `canvas`: The first element that matches, if it is a canvas; `DOM.NULL` otherwise

#### `canvas.context`

    PROC canvas.context (VAL DOM.NODE canvas, RESULT DOM.NODE context)

Get the drawing context of a canvas. This is the object of the browser that the operations of this module work on (a `CanvasRenderingContext2D`).  With it and the dom module a program reaches what this module does not wrap: `dom.set.string (context, "lineCap", "round")`.

- `canvas`: The canvas
- `context`: A handle of its context, to be released when it is no longer needed

#### `canvas.set.size`

    PROC canvas.set.size (VAL DOM.NODE canvas, VAL INT width, height)

Change the size of the bitmap of a canvas. The canvas becomes transparent and its drawing state (colours, line width, font, transformation) goes back to what a new canvas has.  The size at which the canvas is shown does not change: see `canvas.set.display.size`.

- `canvas`: The canvas
- `width, height`: The new size, in pixels

#### `canvas.get.size`

    PROC canvas.get.size (VAL DOM.NODE canvas, RESULT INT width, height)

Get the size of the bitmap of a canvas.

- `canvas`: The canvas
- `width, height`: The size, in pixels

#### `canvas.set.display.size`

    PROC canvas.set.display.size (VAL DOM.NODE canvas, VAL INT width, height)

Change the size at which a canvas is shown. The browser stretches the bitmap to this size, without smoothing. Positions of the mouse are reported in pixels of the bitmap whatever the size.  A border and a padding of the canvas come round this size: the canvas's own style is given the width, the height and `box-sizing: content-box`, which hold whatever the style sheets of the page say about them (but for a rule marked `!important`), also for a canvas that is not in the page yet.  The layout of the page can still make it narrower or wider (a `max-width` or a `min-width`, a flex box): in the page that `razor --html` writes, a style rule gives a canvas in the stage `max-width: 100%`, so the box in which it shows its bitmap is no wider than the element that the canvas is in (the stage, or a box in the stage; for a canvas that the program positions with `position: absolute` or `fixed`, the box that it is positioned in), and a border and a padding, which come round that box, can reach beyond it.  A size below one is one.

- `canvas`: The canvas
- `width, height`: The size in the page, in CSS pixels, of the box in which the bitmap is shown

#### `canvas.get.display.size`

    PROC canvas.get.display.size (VAL DOM.NODE canvas, RESULT INT width, height)

Get the size at which a canvas is shown. In whole pixels, this is what `canvas.set.display.size` sets, unless the program has changed the width, the height or the `box-sizing` of the canvas's style itself, or the layout of the page makes the canvas narrower or wider.  A transformation or a zoom with which the page draws the canvas larger or smaller does not count.

- `canvas`: The canvas
- `width, height`: The size in the page, in CSS pixels, of the box in which the bitmap is shown, without a border or a padding; zero while the canvas is not part of the page or is not displayed (`display: none` on it or on an element that it is in), but not while it is only invisible (`visibility: hidden`)

#### `canvas.pixel.ratio`

    PROC canvas.pixel.ratio (RESULT REAL32 ratio)

Get the number of display pixels that one CSS pixel covers. A canvas whose bitmap is this many times as large as the size it is shown at is drawn at the full resolution of the display.

- `ratio`: 1.0 on an ordinary display, 2.0 or more on a high-resolution one; it also changes when the user zooms the page

#### `canvas.set.fill`

    PROC canvas.set.fill (VAL DOM.NODE canvas, VAL INT colour)

Set the colour for areas and text.

- `canvas`: The canvas
- `colour`: The colour, `#RRGGBB`

#### `canvas.set.fill.alpha`

    PROC canvas.set.fill.alpha (VAL DOM.NODE canvas, VAL INT colour, alpha)

Set the colour for areas and text, with its opacity.

- `canvas`: The canvas
- `colour`: The colour, `#RRGGBB`
- `alpha`: From 0 (nothing is drawn) to 255 (solid)

#### `canvas.set.stroke`

    PROC canvas.set.stroke (VAL DOM.NODE canvas, VAL INT colour)

Set the colour for lines and outlines.

- `canvas`: The canvas
- `colour`: The colour, `#RRGGBB`

#### `canvas.set.stroke.alpha`

    PROC canvas.set.stroke.alpha (VAL DOM.NODE canvas, VAL INT colour, alpha)

Set the colour for lines and outlines, with its opacity.

- `canvas`: The canvas
- `colour`: The colour, `#RRGGBB`
- `alpha`: From 0 (nothing is drawn) to 255 (solid)

#### `canvas.set.line.width`

    PROC canvas.set.line.width (VAL DOM.NODE canvas, VAL REAL32 width)

Set the width of lines and outlines.

- `canvas`: The canvas
- `width`: The width in pixels (1.0 in a new canvas)

#### `canvas.set.font`

    PROC canvas.set.font (VAL DOM.NODE canvas, VAL []BYTE font)

Set the font for text.

- `canvas`: The canvas
- `font`: A CSS font description, such as `"16px sans-serif"` or `"bold 12px monospace"` (a new canvas has `"10px sans-serif"`)

#### `canvas.save`

    PROC canvas.save (VAL DOM.NODE canvas)

Remember the drawing state: colours, line width, font, transformation. States are kept on a stack; `canvas.restore` takes the last one off.

- `canvas`: The canvas

#### `canvas.restore`

    PROC canvas.restore (VAL DOM.NODE canvas)

Go back to the drawing state that was last remembered.

- `canvas`: The canvas

#### `canvas.translate`

    PROC canvas.translate (VAL DOM.NODE canvas, VAL REAL32 x, y)

Move the origin of the coordinates.

- `canvas`: The canvas
- `x, y`: Where the new origin is, in the present coordinates

#### `canvas.rotate`

    PROC canvas.rotate (VAL DOM.NODE canvas, VAL REAL32 angle)

Turn the coordinates about their origin.

- `canvas`: The canvas
- `angle`: The angle in radians, clockwise

#### `canvas.scale`

    PROC canvas.scale (VAL DOM.NODE canvas, VAL REAL32 x, y)

Stretch the coordinates.

- `canvas`: The canvas
- `x, y`: The factors for the two directions

#### `canvas.reset.transform`

    PROC canvas.reset.transform (VAL DOM.NODE canvas)

Go back to coordinates that are the pixels of the bitmap.

- `canvas`: The canvas

#### `canvas.begin.path`

    PROC canvas.begin.path (VAL DOM.NODE canvas)

Start a new path. A path is a shape made of lines and arcs, which is then filled (`canvas.fill`) or drawn (`canvas.stroke`).

- `canvas`: The canvas

#### `canvas.move.to`

    PROC canvas.move.to (VAL DOM.NODE canvas, VAL INT x, y)

Continue the path at another point, without a line to it.

- `canvas`: The canvas
- `x, y`: The point

#### `canvas.line.to`

    PROC canvas.line.to (VAL DOM.NODE canvas, VAL INT x, y)

Add a line from the end of the path to a point.

- `canvas`: The canvas
- `x, y`: The point

#### `canvas.arc`

    PROC canvas.arc (VAL DOM.NODE canvas, VAL INT x, y, radius, VAL REAL32 from, to)

Add an arc of a circle to the path. If the path has an end already, a line joins it to the start of the arc.

- `canvas`: The canvas
- `x, y`: The centre of the circle
- `radius`: Its radius
- `from, to`: Where the arc starts and ends: angles in radians, clockwise from the direction of the x axis

#### `canvas.rect`

    PROC canvas.rect (VAL DOM.NODE canvas, VAL INT x, y, width, height)

Add a rectangle to the path. It is the area that `canvas.fill.rect` fills: its corners are corners of pixels, where the other points of a path are their middles. (To outline the pixels along its edge, use `canvas.stroke.rect`.)

- `canvas`: The canvas
- `x, y`: Its top left corner
- `width, height`: Its size

#### `canvas.close.path`

    PROC canvas.close.path (VAL DOM.NODE canvas)

Add a line from the end of the path back to where it started.

- `canvas`: The canvas

#### `canvas.fill`

    PROC canvas.fill (VAL DOM.NODE canvas)

Fill the inside of the path with the fill colour.

- `canvas`: The canvas

#### `canvas.stroke`

    PROC canvas.stroke (VAL DOM.NODE canvas)

Draw the path with the stroke colour and the line width.

- `canvas`: The canvas

#### `canvas.fill.rect`

    PROC canvas.fill.rect (VAL DOM.NODE canvas, VAL INT x, y, width, height)

Fill a rectangle with the fill colour.

- `canvas`: The canvas
- `x, y`: Its top left corner
- `width, height`: Its size

#### `canvas.stroke.rect`

    PROC canvas.stroke.rect (VAL DOM.NODE canvas, VAL INT x, y, width, height)

Outline a rectangle with the stroke colour. With a line width of one the outline is the outermost pixels of what `canvas.fill.rect` fills.

- `canvas`: The canvas
- `x, y`: Its top left corner
- `width, height`: Its size

#### `canvas.clear.rect`

    PROC canvas.clear.rect (VAL DOM.NODE canvas, VAL INT x, y, width, height)

Make a rectangle transparent.

- `canvas`: The canvas
- `x, y`: Its top left corner
- `width, height`: Its size

#### `canvas.clear`

    PROC canvas.clear (VAL DOM.NODE canvas)

Make the whole canvas transparent, whatever the transformation is.

- `canvas`: The canvas

#### `canvas.line`

    PROC canvas.line (VAL DOM.NODE canvas, VAL INT x0, y0, x1, y1)

Draw a line with the stroke colour. The path is used for it: a path that was being built is lost.

- `canvas`: The canvas
- `x0, y0`: One end
- `x1, y1`: The other end

#### `canvas.fill.circle`

    PROC canvas.fill.circle (VAL DOM.NODE canvas, VAL INT x, y, radius)

Fill a circle with the fill colour. The path is used for it: a path that was being built is lost.

- `canvas`: The canvas
- `x, y`: Its centre
- `radius`: Its radius

#### `canvas.stroke.circle`

    PROC canvas.stroke.circle (VAL DOM.NODE canvas, VAL INT x, y, radius)

Outline a circle with the stroke colour. The path is used for it: a path that was being built is lost.

- `canvas`: The canvas
- `x, y`: Its centre
- `radius`: Its radius

#### `canvas.fill.text`

    PROC canvas.fill.text (VAL DOM.NODE canvas, VAL []BYTE text, VAL INT x, y)

Draw text with the fill colour and the font.

- `canvas`: The canvas
- `text`: The text (UTF-8)
- `x, y`: Where the text starts: the left end of its baseline

#### `canvas.stroke.text`

    PROC canvas.stroke.text (VAL DOM.NODE canvas, VAL []BYTE text, VAL INT x, y)

Draw the outlines of text with the stroke colour and the font.

- `canvas`: The canvas
- `text`: The text (UTF-8)
- `x, y`: Where the text starts: the left end of its baseline

#### `canvas.measure.text`

    PROC canvas.measure.text (VAL DOM.NODE canvas, VAL []BYTE text, RESULT INT width)

Get the width that a text would have in the font.

- `canvas`: The canvas
- `text`: The text (UTF-8)
- `width`: Its width in pixels, rounded up

#### `canvas.put.raster`

    PROC canvas.put.raster (VAL DOM.NODE canvas, VAL [][]INT raster, VAL INT x, y)

Copy a raster into a canvas. The pixels of the canvas are replaced, not painted over, and the transformation does not apply.  The pixels of a raster are solid: whatever is above the lowest 24 bits of a pixel is ignored.

- `canvas`: The canvas
- `raster`: The raster: rows of pixels `#RRGGBB`, as `RASTER` of the raster module
- `x, y`: Where its top left corner goes

#### `canvas.put.raster.part`

    PROC canvas.put.raster.part (VAL DOM.NODE canvas, VAL [][]INT raster, VAL INT sx, sy, width, height, x, y)

Copy a rectangle of a raster into a canvas.

- `canvas`: The canvas
- `raster`: The raster
- `sx, sy`: The top left corner of the rectangle in the raster
- `width, height`: Its size; it must lie inside the raster
- `x, y`: Where its top left corner goes in the canvas

#### `canvas.get.pixels`

    PROC canvas.get.pixels (VAL DOM.NODE canvas, VAL INT x, y, [][]INT pixels)

Read a rectangle of a canvas.

- `canvas`: The canvas
- `x, y`: The top left corner of the rectangle
- `pixels`: The pixels, `#AARRGGBB`: the rectangle has the size of this array.  `AA` is the opacity, #FF for a pixel that was drawn solid and zero, with the rest, for one that nothing was drawn on (and for what lies outside the canvas).

#### `canvas.get.pixel`

    PROC canvas.get.pixel (VAL DOM.NODE canvas, VAL INT x, y, RESULT INT colour)

Read one pixel of a canvas.

- `canvas`: The canvas
- `x, y`: The pixel
- `colour`: Its colour, `#AARRGGBB` (see `canvas.get.pixels`)

#### `canvas.server`

    PROC canvas.server (VAL DOM.NODE canvas, CHAN CANVAS.COMMAND in?)

Draw what is asked for on a channel. The server owns the colours, the line width and the font of its canvas, so whoever sends a sequence of commands without another process sending in between gets what the sequence says.  Processes share the channel for that (a `SHARED` channel end and `CLAIM`), or a process of the program merges their channels.

- `canvas`: The canvas
- `in`: The commands; `draw.quit` ends the server


## 6. Reference: the `webterm` module

    #INCLUDE "webterm.module"

(which includes `dom.module`).

The terminals of a web page.

A WebAssembly program in a web page has a terminal there, which its keyboard, screen and error channels are connected to (`TERMINAL.DEFAULT`).  This module treats that terminal as a thing of the page: its size, its title, whether and where it is shown.  It also makes further terminals (`webterm.open`), each with a keyboard process and a screen process that have channels of bytes like those of the program itself, so everything that is written for those channels (the cursor and colour operations of the course library, for one) works on them.

There are no terminals of this kind when the program is run from the command line: ask `dom.available` of the dom module first.

### Operations of `webterm`, in short

| Operation | |
|---|---|
| `webterm.get.size` | Get the size of a terminal. |
| `webterm.set.size` | Change the size of a terminal. |
| `webterm.listen` | Be told when the size of a terminal changes. |
| `webterm.set.title` | Give a terminal a title. |
| `webterm.hide` | Take a terminal out of sight. |
| `webterm.show` | Show a terminal that was hidden. |
| `webterm.node` | Get the element of the page that is a terminal. |
| `webterm.place` | Move a terminal to another place of the page. |
| `webterm.open` | Make a further terminal. |
| `webterm.close` | Remove a terminal that `webterm.open` made. |
| `webterm.screen` | The screen process of a terminal. |
| `webterm.keyboard` | The keyboard process of a terminal. |

### The type and the constants of `webterm`

#### `TERMINAL`

    DATA TYPE TERMINAL IS INT:

A terminal in the page.

| Name | Value | Meaning |
|---|---|---|
| `TERMINAL.DEFAULT` | `0` | The terminal that the page starts with: the one that the keyboard, screen and error channels of the program are connected to. |
| `TERMINAL.NULL` | `-1` | No terminal: what `webterm.open` gives when it cannot make one. |

### Operations of `webterm`

#### `webterm.get.size`

    PROC webterm.get.size (VAL TERMINAL term, RESULT INT columns, rows)

Get the size of a terminal.

- `term`: The terminal
- `columns, rows`: Its size in characters

#### `webterm.set.size`

    PROC webterm.set.size (VAL TERMINAL term, VAL INT columns, rows)

Change the size of a terminal. What is on its screen stays, as far as there is room for it: rows that become shorter lose their ends, and when there are fewer rows than before, rows go from the top of the screen as long as that does not take the row of the cursor, and from the bottom after that.  New rows are added at the bottom.

- `term`: The terminal
- `columns, rows`: Its new size in characters

#### `webterm.listen`

    PROC webterm.listen (VAL DOM.QUEUE queue, VAL TERMINAL term)

Be told when the size of a terminal changes. Each change, whoever made it, puts a `DOM.ET.RESIZE` event into the queue, with the new columns and rows as its `x` and `y` and the terminal as its `id`.

- `queue`: A queue of the dom module (`dom.open.queue`); the subscription ends when the queue is closed
- `term`: The terminal

#### `webterm.set.title`

    PROC webterm.set.title (VAL TERMINAL term, VAL []BYTE title)

Give a terminal a title. The title of `TERMINAL.DEFAULT` is the title of the page (what the tab of the browser shows); a further terminal has a line above it for its title.

- `term`: The terminal
- `title`: The title

#### `webterm.hide`

    PROC webterm.hide (VAL TERMINAL term)

Take a terminal out of sight. It goes on working: what is written to it is there when it is shown again.

- `term`: The terminal

#### `webterm.show`

    PROC webterm.show (VAL TERMINAL term)

Show a terminal that was hidden.

- `term`: The terminal

#### `webterm.node`

    PROC webterm.node (VAL TERMINAL term, RESULT DOM.NODE node)

Get the element of the page that is a terminal.

- `term`: The terminal
- `node`: A handle of its element, to be released when it is no longer needed

#### `webterm.place`

    PROC webterm.place (VAL TERMINAL term, VAL DOM.NODE parent)

Move a terminal to another place of the page. A terminal that has the keyboard keeps it.  (An element that is moved with `dom.append` loses the keyboard: that is how browsers are.)

- `term`: The terminal
- `parent`: The element that it becomes the last child of

#### `webterm.open`

    PROC webterm.open (VAL INT columns, rows, RESULT TERMINAL term)

Make a further terminal. It appears below the others.  Run `webterm.screen` and `webterm.keyboard` to write to it and to read its keys.

- `columns, rows`: Its size in characters
- `term`: The terminal, or `TERMINAL.NULL` if the page cannot make one

#### `webterm.close`

    PROC webterm.close (VAL TERMINAL term)

Remove a terminal that `webterm.open` made. Its keyboard process ends (see `webterm.keyboard`); what its screen process still gets is dropped.  `TERMINAL.DEFAULT` cannot be closed: that, `TERMINAL.NULL`, a terminal that was never made and one that is closed already are failures, counted as those of the dom module are (`dom.error.count`).

- `term`: The terminal

#### `webterm.screen`

    PROC webterm.screen (VAL TERMINAL term, CHAN BYTE in?, CHAN BOOL kill?)

The screen process of a terminal. It does what the screen process of a program does: bytes are collected and written to the terminal at the end of each line, when 255 (the `FLUSH` of the course library) arrives, which is not written itself, and when sixty-four are waiting.  What is written to a terminal that has been closed (`webterm.close`) is dropped.  For `TERMINAL.DEFAULT` (which the program's own screen channel writes to), `TERMINAL.NULL` or a terminal that was never made it is dropped too, and each write is a failure (`dom.error.count`).

- `term`: A terminal that `webterm.open` made
- `in`: The bytes for the terminal
- `kill`: Any value ends the process, after it has written what it was holding

#### `webterm.keyboard`

    PROC webterm.keyboard (VAL TERMINAL term, CHAN BYTE out!)

The keyboard process of a terminal. It sends the bytes that are typed into the terminal while it has the keyboard (the user clicks on it for that), as the keyboard channel of a program gets them: one byte for a character key, several for a key such as an arrow.  Control-C is a byte like any other here.  When the terminal has been closed (`webterm.close`) the process sends 255 and ends; whoever reads the channel must take the bytes up to that one. It does the same at once for `TERMINAL.DEFAULT` (whose keys come on the program's own keyboard channel), `TERMINAL.NULL` or a terminal that was never made, which is a failure (`dom.error.count`).

- `term`: A terminal that `webterm.open` made
- `out`: The bytes typed


## 7. Reference: the `webraster` module, and `sdlraster` and `miniraster`

    #INCLUDE "webraster.module"

(which includes `raster.module` and `canvas.module`), or, in a program
that was written for the SDL display,

    #INCLUDE "sdlraster.module"
    #INCLUDE "miniraster.module"

A raster display in a web page.

This module provides the raster display of the `sdlraster` module for WebAssembly programs that run in a web page: the same processes with the same parameters, drawing to a canvas instead of an SDL window.  A program that is written for `sdlraster` (or `miniraster`) is compiled unchanged; the modules of those names are provided as well and stand for this one.

The operations are `raster.display`, `raster.display.simple`, `raster.shutdown`, `raster.clear` and `raster.convert.event`: those of the `sdlraster` module, with the same parameters, except that `raster.convert.event` takes a `DOM.EVENT` of a subscription with `DOM.EF.SDL` here.

It uses the ring pattern. `RASTER` arrays cycle around a ring of processes. One of the processes is `raster.display` (or `raster.display.simple`), which generates fresh rasters on startup, and draws rasters it receives to the display before passing them around the ring again. The other processes in the ring can do whatever they like to the rasters before passing them on.

To shut down the ring, a raster of height zero is sent around the ring, replacing one of the existing rasters. Each process passes it on and then exits, aside from the process that sent it which just waits to receive it again before exiting. (You can use `raster.shutdown` to do this.)

The display is a box in the page with the title, a close box and the canvas.  A raster is shown at the next animation frame of the browser, and the display waits for that frame before it passes the raster on: a ring turns as fast as the screen is redrawn, and not at all while the page is hidden.

Input comes as `RASTER.EVENT` records with the key symbols, modifiers and buttons of SDL (`RASTER.KEY`, `RASTER.MOD`, `RASTER.BUTTON`).  Keys are those typed while the canvas has the keyboard: it takes it when the display is made and when it is clicked. A key that is held down is reported once.  The wheel is the buttons 4 (away from the user) and 5, pressed and released at once.  The close box gives `RASTER.ET.QUIT`; `RASTER.ET.EXPOSE` never comes.

There is no display when the program is run from the command line: a program that starts one there is stopped, as it is by the SDL display where no window can be opened, after a line on its standard error stream that says why.

The types `RASTER` and `RASTER.EVENT` and the constants `RASTER.ET`,
`RASTER.KEY`, `RASTER.MOD` and `RASTER.BUTTON` are those of the raster
module (`contrib/raster/libsrc/base/raster.inc`), which is the same for
every display.

### Operations of `webraster`, in short

| Operation | |
|---|---|
| `raster.clear` | Clear a raster to a solid colour. |
| `raster.convert.event` | Convert a `DOM.EVENT` into a `RASTER.EVENT`. |
| `raster.display` | Raster display process. |
| `raster.shutdown` | Shut down a raster ring. |
| `raster.display.simple` | Simple interface for programs that don't need to handle events. |

### Operations of `webraster`

A ring can start with 256 rasters at most (`MAX.RASTERS` in the comment
of `raster.display` below is a constant of the library's own source; a
program cannot name it).

#### `raster.clear`

    PROC raster.clear (RASTER r, VAL INT colour)

Clear a raster to a solid colour.

#### `raster.convert.event`

    PROC raster.convert.event (VAL DOM.EVENT event, RESULT RASTER.EVENT ev)

Convert a `DOM.EVENT` into a `RASTER.EVENT`. The event must come from a subscription with `DOM.EF.SDL`, which makes the host report keys, modifiers and buttons as SDL numbers them. An event that has no counterpart gets the type -1.

#### `raster.display`

    PROC raster.display (VAL []BYTE title, VAL INT width, height, num.rasters,
                     CHAN RASTER in?, out!, CHAN RASTER.EVENT events!)

Raster display process. Generate a number of rasters on startup, and draw incoming rasters to the display. In addition, report any events received on the display.

This process provides `num.rasters + 1` places of buffering in the ring.

- `title`: Title of the display
- `width`: Width of the display
- `height`: Height of the display
- `num.rasters`: Initial number of rasters to inject into the ring. This must be at least 1, and no more than `MAX.RASTERS`.
- `in`: Raster input
- `out`: Raster output
- `events`: Input events. When it shuts down, the raster will send a `RASTER.ET.SHUTDOWN` event as its last message, so you know when to stop reading from this channel.

#### `raster.shutdown`

    PROC raster.shutdown (CHAN RASTER in?, out!)

Shut down a raster ring. You must have read a raster from the ring yourself before calling this. This outputs an empty raster, and then discards incoming rasters until the empty one's received again.

#### `raster.display.simple`

    PROC raster.display.simple (VAL []BYTE title, VAL INT width, height, num.buffers,
                            CHAN RASTER in?, out!)

Simple interface for programs that don't need to handle events. This automatically shuts down the ring when the close box of the display is clicked; otherwise it behaves like `raster.display`.

### What `sdlraster.module` and `miniraster.module` add

Both names give the same: `webraster`, the key symbols of SDL, and the
older interfaces of the SDL display.  The older interfaces are not
written again for the web: they are the file
`contrib/sdlraster/libsrc/sdlrcompat.occ` of the SDL library, compiled
as it is, with its include file `sdlrcompat.inc`.  The comments in those
two files are their reference; they mark everything in them as
deprecated.  In short:

| Name | What it is |
|---|---|
| `SDLRaster (dispname, width, height, nbuffers, in?, out!, events!, control?)` | The display of the oldest interface: it hands out rasters and shows those that come back; `CTL.SHUTDOWN` on `control` ends it |
| `SDLRasterAutoClose (events?, control!)` | Answers `EVENT.QUIT` with `CTL.SHUTDOWN` |
| `SDLRasterClear (r)`, `SDLRasterUpdate (r)`, `SDLRasterUpdateBuf (bufnum)` | Clear a raster; have a raster, or one of the display's buffers, shown without sending it |
| `SDLEVENT` | The event record of that interface (`type`, `data`, `id`, `mod`, `x`, `y`), with the functions `SDLEVENT.XPOS`, `SDLEVENT.YPOS`, `SDLEVENT.BUTTON`, `SDLEVENT.BSTATE`, `SDLEVENT.KSTATE` |
| `EVENT.UNKNOWN`, `EVENT.EXPOSE`, `EVENT.BUTTON.PRESS`, `EVENT.BUTTON.RELEASE`, `EVENT.KEY.PRESS`, `EVENT.KEY.RELEASE`, `EVENT.QUIT`, `EVENT.MOTION`, `EVENT.CKEY.PRESS`, `EVENT.CKEY.RELEASE` | Its event types (those that have one are the `RASTER.ET` values) |
| `CTL.UNKNOWN`, `CTL.SHUTDOWN` | Its control messages |
| `CKEY.UNKNOWN`, `CKEY.BACKSPACE`, `CKEY.NUMLOCK`, `CKEY.CAPSLOCK`, `CKEY.SCROLLOCK`, `CKEY.RSHIFT`, `CKEY.LSHIFT`, `CKEY.RCTRL`, `CKEY.LCTRL`, `CKEY.RALT`, `CKEY.LALT`, `CKEY.RMETA`, `CKEY.LMETA`, `CKEY.RSUPER`, `CKEY.LSUPER`, `CKEY.SYSREQ`, `CKEY.MENU`, `CKEY.MODE`, `CKEY.UP`, `CKEY.DOWN`, `CKEY.LEFT`, `CKEY.RIGHT`, `CKEY.HOME`, `CKEY.END`, `CKEY.PAGEUP`, `CKEY.PAGEDOWN`, `CKEY.INSERT`, `CKEY.DELETE` | Its names for keys without a character (the `SDLK` values) |
| `miniraster (title, width, height, num.rasters, in?, out!, events!)` | `raster.display` |
| `miniraster.simple (title, width, height, num.buffers, in?, out!)` | `raster.display.simple` |
| `miniraster.shutdown (in?, out!)` | `raster.shutdown` |
| `clear.raster (r, colour)` | `raster.clear` |

The key symbols are in `stdlib/web/libsrc/sdlkeys.inc`, with the names
and the values that `occSDL.module` has for them:

#### `SDLKey`

    DATA TYPE SDLKey IS INT:

An SDL key symbol.

#### `SDLK`: SDL key symbols

```
SDLK.UNKNOWN           0      SDLK.FIRST             1      SDLK.BACKSPACE         8
SDLK.TAB               9      SDLK.CLEAR             12     SDLK.RETURN            13
SDLK.PAUSE             19     SDLK.ESCAPE            27     SDLK.SPACE             32
SDLK.EXCLAIM           33     SDLK.QUOTEDBL          34     SDLK.HASH              35
SDLK.DOLLAR            36     SDLK.AMPERSAND         38     SDLK.QUOTE             39
SDLK.LEFTPAREN         40     SDLK.RIGHTPAREN        41     SDLK.ASTERISK          42
SDLK.PLUS              43     SDLK.COMMA             44     SDLK.MINUS             45
SDLK.PERIOD            46     SDLK.SLASH             47     SDLK.0                 48
SDLK.1                 49     SDLK.2                 50     SDLK.3                 51
SDLK.4                 52     SDLK.5                 53     SDLK.6                 54
SDLK.7                 55     SDLK.8                 56     SDLK.9                 57
SDLK.COLON             58     SDLK.SEMICOLON         59     SDLK.LESS              60
SDLK.EQUALS            61     SDLK.GREATER           62     SDLK.QUESTION          63
SDLK.AT                64     SDLK.LEFTBRACKET       91     SDLK.BACKSLASH         92
SDLK.RIGHTBRACKET      93     SDLK.CARET             94     SDLK.UNDERSCORE        95
SDLK.BACKQUOTE         96     SDLK.a                 97     SDLK.b                 98
SDLK.c                 99     SDLK.d                 100    SDLK.e                 101
SDLK.f                 102    SDLK.g                 103    SDLK.h                 104
SDLK.i                 105    SDLK.j                 106    SDLK.k                 107
SDLK.l                 108    SDLK.m                 109    SDLK.n                 110
SDLK.o                 111    SDLK.p                 112    SDLK.q                 113
SDLK.r                 114    SDLK.s                 115    SDLK.t                 116
SDLK.u                 117    SDLK.v                 118    SDLK.w                 119
SDLK.x                 120    SDLK.y                 121    SDLK.z                 122
SDLK.DELETE            127    SDLK.WORLD.0           160    SDLK.WORLD.1           161
SDLK.WORLD.2           162    SDLK.WORLD.3           163    SDLK.WORLD.4           164
SDLK.WORLD.5           165    SDLK.WORLD.6           166    SDLK.WORLD.7           167
SDLK.WORLD.8           168    SDLK.WORLD.9           169    SDLK.WORLD.10          170
SDLK.WORLD.11          171    SDLK.WORLD.12          172    SDLK.WORLD.13          173
SDLK.WORLD.14          174    SDLK.WORLD.15          175    SDLK.WORLD.16          176
SDLK.WORLD.17          177    SDLK.WORLD.18          178    SDLK.WORLD.19          179
SDLK.WORLD.20          180    SDLK.WORLD.21          181    SDLK.WORLD.22          182
SDLK.WORLD.23          183    SDLK.WORLD.24          184    SDLK.WORLD.25          185
SDLK.WORLD.26          186    SDLK.WORLD.27          187    SDLK.WORLD.28          188
SDLK.WORLD.29          189    SDLK.WORLD.30          190    SDLK.WORLD.31          191
SDLK.WORLD.32          192    SDLK.WORLD.33          193    SDLK.WORLD.34          194
SDLK.WORLD.35          195    SDLK.WORLD.36          196    SDLK.WORLD.37          197
SDLK.WORLD.38          198    SDLK.WORLD.39          199    SDLK.WORLD.40          200
SDLK.WORLD.41          201    SDLK.WORLD.42          202    SDLK.WORLD.43          203
SDLK.WORLD.44          204    SDLK.WORLD.45          205    SDLK.WORLD.46          206
SDLK.WORLD.47          207    SDLK.WORLD.48          208    SDLK.WORLD.49          209
SDLK.WORLD.50          210    SDLK.WORLD.51          211    SDLK.WORLD.52          212
SDLK.WORLD.53          213    SDLK.WORLD.54          214    SDLK.WORLD.55          215
SDLK.WORLD.56          216    SDLK.WORLD.57          217    SDLK.WORLD.58          218
SDLK.WORLD.59          219    SDLK.WORLD.60          220    SDLK.WORLD.61          221
SDLK.WORLD.62          222    SDLK.WORLD.63          223    SDLK.WORLD.64          224
SDLK.WORLD.65          225    SDLK.WORLD.66          226    SDLK.WORLD.67          227
SDLK.WORLD.68          228    SDLK.WORLD.69          229    SDLK.WORLD.70          230
SDLK.WORLD.71          231    SDLK.WORLD.72          232    SDLK.WORLD.73          233
SDLK.WORLD.74          234    SDLK.WORLD.75          235    SDLK.WORLD.76          236
SDLK.WORLD.77          237    SDLK.WORLD.78          238    SDLK.WORLD.79          239
SDLK.WORLD.80          240    SDLK.WORLD.81          241    SDLK.WORLD.82          242
SDLK.WORLD.83          243    SDLK.WORLD.84          244    SDLK.WORLD.85          245
SDLK.WORLD.86          246    SDLK.WORLD.87          247    SDLK.WORLD.88          248
SDLK.WORLD.89          249    SDLK.WORLD.90          250    SDLK.WORLD.91          251
SDLK.WORLD.92          252    SDLK.WORLD.93          253    SDLK.WORLD.94          254
SDLK.WORLD.95          255    SDLK.KP0               256    SDLK.KP1               257
SDLK.KP2               258    SDLK.KP3               259    SDLK.KP4               260
SDLK.KP5               261    SDLK.KP6               262    SDLK.KP7               263
SDLK.KP8               264    SDLK.KP9               265    SDLK.KP.PERIOD         266
SDLK.KP.DIVIDE         267    SDLK.KP.MULTIPLY       268    SDLK.KP.MINUS          269
SDLK.KP.PLUS           270    SDLK.KP.ENTER          271    SDLK.KP.EQUALS         272
SDLK.UP                273    SDLK.DOWN              274    SDLK.RIGHT             275
SDLK.LEFT              276    SDLK.INSERT            277    SDLK.HOME              278
SDLK.END               279    SDLK.PAGEUP            280    SDLK.PAGEDOWN          281
SDLK.F1                282    SDLK.F2                283    SDLK.F3                284
SDLK.F4                285    SDLK.F5                286    SDLK.F6                287
SDLK.F7                288    SDLK.F8                289    SDLK.F9                290
SDLK.F10               291    SDLK.F11               292    SDLK.F12               293
SDLK.F13               294    SDLK.F14               295    SDLK.F15               296
SDLK.NUMLOCK           300    SDLK.CAPSLOCK          301    SDLK.SCROLLOCK         302
SDLK.RSHIFT            303    SDLK.LSHIFT            304    SDLK.RCTRL             305
SDLK.LCTRL             306    SDLK.RALT              307    SDLK.LALT              308
SDLK.RMETA             309    SDLK.LMETA             310    SDLK.LSUPER            311
SDLK.RSUPER            312    SDLK.MODE              313    SDLK.COMPOSE           314
SDLK.HELP              315    SDLK.PRINT             316    SDLK.SYSREQ            317
SDLK.BREAK             318    SDLK.MENU              319    SDLK.POWER             320
SDLK.EURO              321    SDLK.UNDO              322    SDLK.LAST              323
```


## 8. The plug-in of the host and what the library imports

The occam of the library calls C functions of the library as externals,
and those call functions that the WebAssembly module imports from the
import module `razor`.  The host of the program provides them: one
(`host_caps`) is part of every host of Razor, the others (`web_...`) come
from the plug-in `runtime/wasmhost/razor-plugin-web.js`.

`runtime/wasmhost/README` says what a plug-in is and how hosts find one.
For this one nothing has to be done: it is installed with the host, the
launcher finds it next to itself, and `razor --html` puts it into the
page of every program that imports one of its functions (and of no other
program).  Outside a browser the plug-in provides nothing, so that a
program which calls one of its functions there is ended by the host with
the name of the function (section 3.1), and `host_caps` is 0.

`host_caps` gives bits: 1 there is a document (`dom.available`), 2 there
are canvases (`canvas.available`), 4 there are animation frames.  In a
page with the plug-in it is 7.

### Conventions

- Numbers cross as 32-bit integers (`int`) and as floating point
  (`double`, and `float` in three functions of the canvas); nothing
  crosses as a 64-bit integer.  A truth value is an integer, zero or
  one.
- Text goes to the host as a pointer and a length in bytes, UTF-8,
  without a terminator.  A function that gives text keeps it in the host
  and returns its length in bytes; `web_take_string` then copies it into
  a buffer of the program (so the program can make the buffer the right
  size first).
- A handle is an integer: the index of an entry in the table of the host
  in the lower 16 bits and the generation of that entry above them
  (releasing a handle moves its entry on to the next of 32768
  generations).
- An event is copied into ten words of the program's memory
  (`web_event_next`), in the order of the fields of `DOM.EVENT`.
- A raster or a block of pixels is a pointer to words `#AARRGGBB` (in
  memory: blue, green, red, alpha) with its width and height; the
  plug-in turns them into the red, green, blue, alpha bytes of the
  browser and back, and makes every pixel that it puts solid.
- No function of the plug-in waits.  Where a process has to wait
  (`dom.wait.event`, `dom.next.frame`, the keyboard of a terminal) the C
  function asks, and when there is nothing it parks the call with the
  kernel (`ccsp_wasm_bcall_wait` with the event bit `CCSP_WASM_EV_DOM`
  or `CCSP_WASM_EV_FRAME`) and asks again when the host has signalled
  that bit.  A wake-up without anything to take is harmless: the call
  parks again.
- A listener of the plug-in never calls the program.  It puts a record
  into a queue and signals; the program runs when the browser is done
  with the event.  That is also so for events that the program itself
  causes inside a call (`dom.invoke (button, "click")`).

### The imports

**The host**

| Import | As the C glue declares it |
|---|---|
| `host_caps` | `int web_host_caps (void)` |

**Handles and failures**

| Import | As the C glue declares it |
|---|---|
| `web_release` | `void web_release (int handle)` |
| `web_valid` | `int web_valid (int handle)` |
| `web_same` | `int web_same (int a, int b)` |
| `web_error_count` | `int web_error_count (void)` |
| `web_error_text` | `int web_error_text (void)` |
| `web_take_string` | `int web_take_string (char *buffer, int size)` |

**The document**

| Import | As the C glue declares it |
|---|---|
| `web_find` | `int web_find (int parent, const char *selector, int selector_len)` |
| `web_create` | `int web_create (const char *tag, int tag_len)` |
| `web_add` | `int web_add (int parent, const char *tag, int tag_len, const char *text, int text_len)` |
| `web_append` | `void web_append (int parent, int child)` |
| `web_insert_before` | `void web_insert_before (int parent, int child, int before)` |
| `web_remove` | `void web_remove (int node)` |
| `web_set_attribute` | `void web_set_attribute (int node, const char *name, int name_len, const char *value, int value_len)` |
| `web_get_attribute` | `int web_get_attribute (int node, const char *name, int name_len)` |
| `web_remove_attribute` | `void web_remove_attribute (int node, const char *name, int name_len)` |
| `web_set_style` | `void web_set_style (int node, const char *name, int name_len, const char *value, int value_len)` |
| `web_get_style` | `int web_get_style (int node, const char *name, int name_len)` |

**Properties and methods of any value**

| Import | As the C glue declares it |
|---|---|
| `web_get_string` | `int web_get_string (int object, const char *property, int property_len)` |
| `web_set_string` | `void web_set_string (int object, const char *property, int property_len, const char *value, int value_len)` |
| `web_get_int` | `int web_get_int (int object, const char *property, int property_len)` |
| `web_set_int` | `void web_set_int (int object, const char *property, int property_len, int value)` |
| `web_get_real` | `double web_get_real (int object, const char *property, int property_len)` |
| `web_set_real` | `void web_set_real (int object, const char *property, int property_len, double value)` |
| `web_get_bool` | `int web_get_bool (int object, const char *property, int property_len)` |
| `web_set_bool` | `void web_set_bool (int object, const char *property, int property_len, int value)` |
| `web_get_node` | `int web_get_node (int object, const char *property, int property_len)` |
| `web_set_node` | `void web_set_node (int object, const char *property, int property_len, int value)` |
| `web_new_string` | `int web_new_string (const char *text, int text_len)` |
| `web_new_number` | `int web_new_number (double number)` |
| `web_call` | `int web_call (int object, const char *method, int method_len, const int *arguments, int count, int want_result)` |
| `web_call_string` | `void web_call_string (int object, const char *method, int method_len, const char *argument, int argument_len)` |
| `web_call_numbers` | `void web_call_numbers (int object, const char *method, int method_len, const void *arguments, int count)` |

**Events and animation frames**

| Import | As the C glue declares it |
|---|---|
| `web_queue_open` | `int web_queue_open (void)` |
| `web_queue_close` | `void web_queue_close (int queue)` |
| `web_listen` | `void web_listen (int queue, int node, int mask, int flags)` |
| `web_listen_named` | `void web_listen_named (int queue, int node, const char *name, int name_len, int flags, int id)` |
| `web_unlisten` | `void web_unlisten (int queue, int node)` |
| `web_event_next` | `int web_event_next (int queue, int *event)` |
| `web_frame_count` | `int web_frame_count (void)` |
| `web_frame_time` | `int web_frame_time (void)` |

**Canvas**

| Import | As the C glue declares it |
|---|---|
| `web_canvas_open` | `int web_canvas_open (int width, int height)` |
| `web_canvas_check` | `int web_canvas_check (int node)` |
| `web_canvas_size` | `int web_canvas_size (int canvas, int which)` |
| `web_canvas_resize` | `void web_canvas_resize (int canvas, int which, int width, int height)` |
| `web_canvas_colour` | `void web_canvas_colour (int canvas, int which, int rgb, int alpha)` |
| `web_canvas_line_width` | `void web_canvas_line_width (int canvas, float width)` |
| `web_canvas_font` | `void web_canvas_font (int canvas, const char *font, int font_len)` |
| `web_canvas_state` | `void web_canvas_state (int canvas, int op, float a, float b)` |
| `web_canvas_path` | `void web_canvas_path (int canvas, int op, int x, int y)` |
| `web_canvas_arc` | `void web_canvas_arc (int canvas, int x, int y, int radius, float from, float to)` |
| `web_canvas_rect` | `void web_canvas_rect (int canvas, int op, int x, int y, int width, int height)` |
| `web_canvas_line` | `void web_canvas_line (int canvas, int x0, int y0, int x1, int y1)` |
| `web_canvas_text` | `int web_canvas_text (int canvas, int op, const char *text, int text_len, int x, int y)` |
| `web_canvas_put` | `void web_canvas_put (int canvas, const int *pixels, int raster_width, int raster_height, int sx, int sy, int width, int height, int dx, int dy)` |
| `web_canvas_get` | `void web_canvas_get (int canvas, int x, int y, int *pixels, int width, int height)` |

**Terminals**

| Import | As the C glue declares it |
|---|---|
| `web_term_open` | `int web_term_open (int columns, int rows)` |
| `web_term_close` | `void web_term_close (int terminal)` |
| `web_term_size` | `int web_term_size (int terminal, int which)` |
| `web_term_resize` | `void web_term_resize (int terminal, int columns, int rows)` |
| `web_term_title` | `void web_term_title (int terminal, const char *title, int title_len)` |
| `web_term_show` | `void web_term_show (int terminal, int shown)` |
| `web_term_node` | `int web_term_node (int terminal)` |
| `web_term_place` | `void web_term_place (int terminal, int parent)` |
| `web_term_write` | `void web_term_write (int terminal, const char *bytes, int count)` |
| `web_term_read` | `int web_term_read (int terminal)` |
| `web_term_listen` | `void web_term_listen (int queue, int terminal)` |
(`host_caps` is declared as `web_host_caps` in the C glue, with the
import name `host_caps`.)

### What the plug-in puts into the page

| Class | What |
|---|---|
| `razor-web-box` | The box of a raster display or of a further terminal; with `razor-web-display` or `razor-web-terminal` to tell them apart |
| `razor-web-caption`, `razor-web-title` | The line above it and the title in that line |
| `razor-web-close` | The close box of a raster display |
| `razor-web-canvas` | A canvas that `canvas.open` made (that of a raster display is one): a block of its own, with its pixels shown as they are when it is shown larger (`image-rendering: pixelated`) |

Its style sheet (one `style` element with the id
`razor-plugin-web-style`) only lays these out.  A program changes the
look of what it has a handle of with `dom.set.style`.

Limits that are constants of the plug-in: a queue holds 256 events, a
terminal keeps 4096 bytes that were typed and not read yet, and the
console gets the first 20 failures.


## 9. What is not provided

Deliberately, with the way round where there is one:

- **A boundary round the program.**  The operations of section 3.3 reach
  everything that a script of the page reaches, `eval`, `Function`,
  `script` elements and `window.razor` among it: a program in a page has
  the authority of the page's own scripts and is to be trusted as they
  are.  A page that runs programs that it does not trust keeps them out
  of its origin.
- **Functions of the program for the page to call.**  An occam process
  waits for messages, it is not called.  What methods that want a
  function are used for has its own form here: events of any name
  (`dom.listen.named`), time (`TIMER`), animation frames
  (`dom.next.frame`).  Where a method wants a function all the same, a
  function of the page made with `bind` is given: one that sends an
  event, or one that keeps what it is called with.  That is how
  interfaces that answer through a promise or an observer are used
  (section 3.3).
- **More of an event than its record.**  The record has the fields that
  keys, the mouse and sizes need.  Other properties of an event of the
  browser (the files of a drop, the kind of an input) are not kept: the
  event is gone when the program takes the record.  Touches and pens
  can be subscribed to by name as pointer events (`"pointerdown"`,
  `"pointermove"`), which have places like those of the mouse; the
  tests do not try them.
- **Timers of the browser.**  Use a `TIMER`.
- **Wrappers for the rest of the browser** (WebGL, sound, video,
  storage, the network, workers), and for the rest of the 2D canvas
  (gradients, patterns, images, curves, shadows, clipping, dashes, the
  alignment of text).  As far as they are properties and methods with
  numbers, texts and objects as arguments they are reached through the
  operations of section 3.3, the canvas ones with the handle that
  `canvas.context` gives, what needs functions or promises with the
  functions of the page that section 3.3 makes, and what needs blocks of
  bytes with typed arrays that the program builds in the page with its
  own constructors (`Uint8Array` through `Reflect.construct`, or
  `Uint8Array.of`; `TextEncoder` for a text), one operation for each
  byte, because no operation copies a block (the next item).  Only what
  the examples use has been tried.
- **Blocks of bytes** copied in one operation between the memory of the
  program and the page, other than text and the pixels of a canvas.
- **64-bit integers** across the boundary.
- **A higher resolution without being asked** on displays that have one
  (section 3.8).
- **SDL.**  `sdlraster.module` gives the raster display, the key symbols
  and the older interfaces of the SDL display; a program that calls SDL
  itself (`occSDL.module`) is not compiled.  No full-screen mode, no
  `RASTER.ET.EXPOSE`.
- **A page under node.**  There is no imitation of a document: outside a
  browser a program is told that there is no page (section 3.1).
- **These modules for native targets.**  They exist where there can be a
  page.
