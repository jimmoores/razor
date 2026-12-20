# Razor for WebAssembly

WebAssembly is a target of Razor in the same way as i386, x86_64 and
aarch64: `occ21` compiles occam to ETC, `tranx86` translates the ETC, and
the result is linked with the CCSP run-time kernel and `libkrocif`.  What
comes out is one `.wasm` file, which runs

- from the command line, under node, with Razor's own host (a small
  launcher script next to the `.wasm` file starts it);
- in a web page, which the compiler driver writes on request: one
  self-contained HTML file with a terminal for the program;
- as a plain WASI command (wasmtime, node's `node:wasi`), when the
  program needs nothing beyond WASI.

The keyboard, screen and error channels of the top-level `PROC` work in
all three: on the command line they are the user's terminal, pipes and
files; in a page they are a terminal emulator.  Programs in a page can
also use the document itself through the web library (`dom`, `canvas`,
`webterm`, `webraster`), which has its own manual,
[wasm-web.md](wasm-web.md).

Contents:

1. [What is needed](#1-what-is-needed)
2. [Building and installing](#2-building-and-installing)
3. [Compiling and running a program](#3-compiling-and-running-a-program)
4. [The hosts](#4-the-hosts)
5. [How a program behaves compared with a native one](#5-how-a-program-behaves-compared-with-a-native-one)
6. [Libraries, C code and the host](#6-libraries-c-code-and-the-host)
7. [Testing](#7-testing)
8. [How it works](#8-how-it-works)
9. [Limitations](#9-limitations)


## 1. What is needed

To build:

- the [wasi-sdk](https://github.com/WebAssembly/wasi-sdk) (a clang and a
  C library for WASI preview 1); configure is given its directory with
  `--with-wasi-sdk=DIR` or the environment variable `WASI_SDK_PATH`;
- everything a native build needs (the tools of the build machine,
  `occ21`, `tranx86` and the others, are built for the build machine as
  usual), and `python3`;
- when the autotools files are generated (`autoreconf -f -i`, which a
  tree from git needs): an Automake whose `config.sub` knows the system
  `wasi`.  Automake 1.17 has one; with Automake 1.14 configure stops with
  `Invalid configuration wasm32-unknown-wasi: system wasi not
  recognized`.

To run programs and to make pages: node.  To run the browser tests: Chrome
or Chromium.  wasmtime is optional (some tests use it when it is there).

The port was developed and tested with wasi-sdk 34, node 26.12, Chrome 157
(headless) and wasmtime 48.0.11, on macOS (aarch64).  The launcher says so
when a node is too old for it.


## 2. Building and installing

A WebAssembly Razor is a cross build: configure it in a build directory
of its own, next to (not instead of) a native build of the same source.

    mkdir build-wasm && cd build-wasm
    ../configure --prefix=PREFIX --target=wasm32-unknown-wasi --with-wasi-sdk=/opt/wasi-sdk
    make
    make check
    make install

The top-level `make` is not parallel-safe, as for a native build;
sub-directories are.

`CFLAGS`, `CPPFLAGS`, `LDFLAGS` and `LIBS`, given to configure as
arguments or in the environment, are for the tools of the build machine
(`occ21`, `tranx86` and the others).  The parts built for WebAssembly
(the kernel, `libkrocif`, the occam libraries and their C parts, the
examples and the tests) never get them: their flags are given as
`TARGET_CFLAGS`, `TARGET_CPPFLAGS`, `TARGET_LDFLAGS` and `TARGET_LIBS`
(`configure --help` lists them).  There `TARGET_CFLAGS` takes the place
of configure's default `CFLAGS`, `-g -O2`, as `CFLAGS` does natively.
The configuration of each of these directories records all four
(`TARGET_CFLAGS` or `-g -O2`, and the other `TARGET_` values or
nothing), so a `./config.status --recheck` run in one of them later does
not take the build machine's flags from the environment either.

Configure stops at once with one message when the wasi-sdk is missing or
is not a wasi-sdk.  When node is not found it says so as its last line;
programs can then be built but not run, `make check` skips its tests, and
`razor --html` fails until the environment variable `RAZOR_NODE` names a
node.

Some parts of the tree need what a WebAssembly program does not have, and
configure leaves them out for this target, saying why:

| Left out | Because |
|---|---|
| `stdlib/cif` | C code scheduled as occam processes needs stacks the kernel can switch |
| `stdlib/dynproc` | loading code at run time |
| `stdlib/bsclib/examples`, `contrib/pony`, `contrib/trap`, `contrib/udc`, `examples/demos/game` | sockets and processes |
| `contrib/cdx`, `moa`, `occSDL`, `sdlraster`, `occade`, `occGL`, `ocuda`, `button`, `video`, `graphics3d`, `player`, `examples/demos/robots` | the SDL, OpenGL, MySQL, CUDA, Video4Linux and Player libraries |

Programs written for `sdlraster` (and `miniraster`) still run in a page:
the web library provides modules of those names that draw on a canvas
([wasm-web.md](wasm-web.md), section 7).  Programs written for `occSDL`
do not.  The web library itself (`stdlib/web`) is built for this target
only.

### What is installed

The installed names have the target in them, so a WebAssembly Razor can
be installed into the same prefix as a native one of the same source
without changing any of the native files:

| Installed | What it is |
|---|---|
| `bin/wasm32-unknown-wasi-razor` | the compiler driver |
| `bin/wasm32-unknown-wasi-occbuild` | `occbuild` for this target |
| `bin/wasm32-unknown-wasi-razor-wasm-run` | the runner that the launcher scripts of programs call |
| `bin/wasm32-unknown-wasi-occ21`, `-tranx86`, `-ilibr`, `-mkoccdeps`, `-kmakef`, `-occamdoc` | the tools of the build machine, for this target |
| `bin/wasm32-unknown-wasi-razor-setup.sh`, `.csh` | the setup scripts: they put `PREFIX/bin` at the head of `PATH` and add `PREFIX/share/man` to `MANPATH`, and set nothing else (the native `razor-setup.sh` also sets the library path, `PKG_CONFIG_PATH` and `ACLOCAL`; sourcing both leaves those as the native one set them) |
| `include/razor/wasm32-unknown-wasi/razor/` | the C headers of the kernel for this target (`ccsp.h`, `ccsp_wasm.h`, `occam_wasm.h`, ...) |
| `lib/razor/wasm32-unknown-wasi/` | the kernel, `libkrocif`, `rtsmain.o` and the C parts of the libraries; `pkgconfig/ccsp-1.6.pc` for C code of this target (no setup script puts it on `PKG_CONFIG_PATH`) |
| `lib/razor/wasm32-unknown-wasi/razor/wasm32-unknown-wasi-examples/` | the examples: each program is a `.wasm` file with its launcher script, the web examples also have their pages |
| `share/razor/wasm32-unknown-wasi-vtlib/`, `-vtinclude/` | the occam libraries and their modules |
| `share/razor/wasm/` | the JavaScript host (`razor-node.mjs`, `razor-rt.js`, the page, the packer, the plug-in of the web library), and Razor's own linker with what makes its image (`razor-link.js`, `razor-link.mjs`, `razor-image.mjs`: section 3) |
| `share/razor/doc/wasm32-unknown-wasi-api/` | the pages that `occamdoc` makes of the occam libraries for this target, the web library included (a native installation has its own in `share/razor/doc/api`) |
| `share/man/man1/wasm32-unknown-wasi-*.1`, `share/man/man3/wasm32-unknown-wasi-*.3` | the manual pages of the tools and the libraries: the native ones, under names with the target as prefix |

It also installs 52 files that do not depend on the target, under the
same names as a native installation and with the same content: the
Autoconf macros in `share/aclocal`, the documentation in `share/razor/doc`
(but not the API pages), the data of `occamdoc` in
`share/razor/occamdoc`, an XSLT style sheet in `share/razor/xslt` and two
data files of the examples in `share/razor/shootout`.  In one prefix the
two installations share these files.  Installing one over the other
changes nothing, but `make uninstall` in either build directory removes
them, for both installations (the `occamdoc` of each needs its data):
run `make install` again in the other build directory afterwards.
(`make uninstall` does not remove everything that `make install`
installed, in a native build either.)  A package of the WebAssembly
installation should leave these files to the native package.

With both in one prefix, the native driver hands over:
`razor --target=wasm32 ...` runs `wasm32-unknown-wasi-razor ...`.  A
`--target` inside the value of another option (`--cc-opts`, `--linkcc`,
...) is that option's.  When no WebAssembly Razor is installed beside
it, it says what to configure and ends with status 1.

### One build directory, one target

A build directory belongs to the target it was configured for.  `make
distclean` does not make it fit for another: it leaves what the occam
directories built.  Use a new build directory.  Configuring the source
directory itself (`./configure && make`) works for this target as for a
native one, and a configured source directory then refuses build
directories elsewhere, as usual for Automake.


## 3. Compiling and running a program

    wasm32-unknown-wasi-razor -o hello hello.occ
    ./hello

The driver writes two files: `hello.wasm`, the program, and `hello`, a
short shell script that runs it (`exec $RAZOR_WASM_RUNNER hello.wasm
...`, by default the installed runner).  The two can be moved anywhere
together.  The script can also be started through a symbolic link, or a
chain of them (from a directory on `PATH`, for example): it then runs
the `.wasm` file beside the file that the link leads to.  It needs only
`sh`, `readlink` and `dirname`.

When it links `hello`, the driver also removes a `hello.html` that the
packer wrote for an earlier build, which would run the old program (it
knows such a page by the note that the packer puts into its first
lines).  Any other `hello.html` is left as it is, unless `--html` is
given, which replaces it with the new page.  `occbuild --clean` (and so
`make clean` in a package built with occbuild) removes the packer's
page in the same way, and no other.

The options of the driver are those of the native one, with these
additions and differences:

| Option | Meaning for this target |
|---|---|
| `--html` | also write `hello.html`, a page that runs the program (section 4.2) |
| `--cc-opts=OPTS` | options for the WebAssembly C compiler.  The driver compiles with `-O2`; a level given here wins.  The program is linked without debugging information unless `OPTS` contains `-g` (a hello world is about 89 KB without, 660 KB with: section 8.4) |
| `-k` | keep the C that `tranx86` wrote (`hello.tce.c`) |
| `--direct` | translate to WebAssembly without the C compiler ("Without the C compiler" below); `--via-c` is the opposite, and the default |
| `--link-image FILE` | link with the image `FILE` and Razor's own linker, without the linker of the C compiler; implies `--direct` |
| `--image` | write an image for `--link-image` to the file that `-o` names |
| `-d` | debugging information: run-time errors name the `PROC`, the file and the line |
| `-S`, `-H` | STOP and HALT error modes, as natively |
| `-P` | a scheduling point at the end of every loop (section 5.1) |

The generated C must be compiled with optimisation: at `-O0` a large
`PROC` becomes a function with more local variables than WebAssembly
engines accept (more than 50,000).

`occbuild` works as natively (`wasm32-unknown-wasi-occbuild --program
hello.occ`, `--run`, `--install`, `--install-examples`); `--install`
installs the `.wasm` file with the launcher, and `--install-examples`
the page of a program that has one.  In a build tree, before `make
install`, a program is run with `occbuild --in-tree DIR --run PROG` (the
launcher script names the installed runner, which does not exist yet).

Environment variables:

| Variable | Meaning |
|---|---|
| `RAZOR_WASM_RUNNER` | the command that a launcher script runs the program with, instead of the installed runner (for example `wasmtime --dir=.`); it gets the `.wasm` file and the arguments, and, when the script was started through a symbolic link, the name of the link in `RAZOR_WASM_NAME` (Razor's host makes that argument 0 and leaves it out of the program's environment) |
| `RAZOR_NODE` | the node that the runner and `--html` use, instead of the one configure found |
| `RAZOR_WASM_PLUGINS` | further plug-ins of the host (section 6.4), separated as in `PATH` |
| `RAZOR_WASM_DIRECT` | set to anything but `0` or `no`: `--direct` is the default |
| `RAZOR_WASM_IMAGE` | the image to link with, as `--link-image` |

### Without the C compiler

    wasm32-unknown-wasi-razor --direct -o hello hello.occ

With `--direct`, `tranx86` writes the WebAssembly of a module itself, as
an object file, where it otherwise writes C for the C compiler to make
that object file of (section 8.1).  The program is the same in everything
this manual describes: the same kernel and libraries, the same hosts,
errors, messages and arithmetic.  Object files of the two kinds link
into one program, so a program translated this way uses the installed
libraries as they are, and may have modules of either kind.

What differs:

- compiling takes a fraction of the time, and time in proportion to the
  size of the program rather than to the size of its largest `PROC`
  (section 8.4);
- there is no C to keep (`-k`), and `--cc-opts` reaches only the link
  and the C files of the program;
- there is no debugging information for the occam code
  (`--cc-opts=-g`); the names of its functions are there as before;
- programs run at the same speed in what was measured (section 8.4).
  The C compiler optimises and the translator does not, but the code is
  of a kind that leaves an optimiser little to do, and the WebAssembly
  engine compiles it again anyway.

`RAZOR_WASM_DIRECT=1` in the environment makes `--direct` the default
for the driver and so for `occbuild`: `RAZOR_WASM_DIRECT=1 make` builds a
package, or the libraries of Razor itself, that way.

### Without its linker either

A program is still linked by the linker of the C compiler, which a
machine that only compiles occam need not have: a web page that compiles
occam, for one.  For that Razor has a linker of its own, written in
JavaScript, which links what `tranx86 --wasm-object` writes and nothing
else:

    wasm32-unknown-wasi-razor --image -o razor-image.wasm
    wasm32-unknown-wasi-razor --link-image razor-image.wasm -o hello hello.occ

`--image` makes the *image*: the run-time system and everything of the
installed libraries that is written in C, linked once, by the linker of
the C compiler, into a module that exports all it defines.  `--link-image
FILE` (or `RAZOR_WASM_IMAGE=FILE` in the environment) then builds
programs with nothing of the wasi-sdk: it implies `--direct`, and the
driver has node run `razor-link.mjs` on the objects of the program, the
image, and the occam libraries that the program uses.  The program is
the image with the program's code and data added: nothing in the image
moves.

- The occam code of the libraries has to have been translated without
  the C compiler (Razor built with `RAZOR_WASM_DIRECT=1`): the linker
  takes the members a program needs from the installed libraries.
  `--image` says so and stops if a library was compiled through C.  (All
  of a library cannot go into the image instead: some libraries are
  alternatives to each other and define the same names.)
- A program with C code of its own cannot be linked this way.
- The whole image is in every program, used or not: a hello world is
  about 270 KB, against 118 KB from the linker of the C compiler, which
  leaves out what is not used.
- In a build tree (`--in-tree`), `--image` puts in the run-time system
  only, not the C code of the libraries.

In a page or anywhere else without the driver, `razor-link.js` is the
linker itself (`RazorLink.link (image, objects, { libraries })`, on
arrays of bytes); its head comment says what it is given and how it
works.


## 4. The hosts

### 4.1 The launcher (node)

`./hello ARGS` runs the program with node and Razor's host
(`share/razor/wasm/razor-node.mjs`).  The program has the terminal,
pipes and the machine's files as a native program has them, with the
current directory as its own.  Argument 0 is the name that the launcher
script was started under (started through a symbolic link, the name of
the link), as natively, except that the shell gives a script found on
`PATH` its whole path (`/usr/local/bin/hello`, where a native program
gets `hello`).

- The terminal is left alone until the program waits for a key: a
  program with a keyboard channel does at once, because its keyboard
  process does when no key is there.  From then on the terminal is in
  raw mode, as natively, and it is restored at every kind of end,
  including signals and faults.  Control-C and Control-\ end the
  program with status 0, as natively; Control-Z suspends it.  Every
  other key reaches the program, also Control-S, Control-Q, Control-V,
  Control-O and Control-Y, which a terminal driver keeps from a native
  program; settings made with `stty` are not seen.  C code that only
  polls standard input finds the terminal as it is natively (echo, line
  mode, Control-C a signal: see the next points) and sees a line when
  Enter is pressed.
- SIGINT, SIGTERM, SIGHUP and SIGQUIT end the program with status 0, as
  the native run time does, when the program is back in the host,
  between two slices (section 5.1).  A signal that arrives while C code
  of the program computes waits until then, which can take long
  (section 6.2), unless sleeps or polls of C code earlier in the slice
  have taken the handler away until then (next point); C code that
  computes without end, and never waits, cannot be ended by these
  signals.
- No JavaScript can run while C code of the program waits inside the
  host, so the launcher then takes its handler of these signals away,
  unless a terminal is in raw mode, and a signal has its default action:
  the process ends at once by the signal, and a shell reports status
  128 + N (130 for SIGINT, from Control-C too, 143 for SIGTERM, 129 for
  SIGHUP, 131 for SIGQUIT, which can also leave a core file of node).
  It does so for a blocking read of standard input from a terminal or a
  pipe that the program's queue of input cannot answer, whether or not
  the read then has to wait (a line read with `so.gets`, for one; a poll
  of standard input without a time limit counts as one), a sleep of
  20 ms or more, and a poll of standard input from a terminal or a pipe
  with a time limit of 20 ms or more that the queue cannot answer.  The
  queue holds the input that the launcher has read for the program and
  the program has not taken yet, and the end of input once a read or a
  poll has met it, or node, which reads ahead of the program, has passed
  it on, which it does only when the program is back in the host; what
  is still in the terminal or the pipe is not in it, and the read or the
  poll reads it.  It does so too from the first sleep or poll that
  begins 20 ms or more after the first one of the same slice began,
  until the program is back in the host.  The sleeps and polls that
  count for this are every sleep of more than 0 ms and every poll of
  standard input from a terminal or a pipe with a time limit that the
  queue cannot answer, however short the limit (0 included: the keyboard
  process looks for input with such polls).  So a signal ends a loop of
  short polls in C code at once too, and C code that computes after such
  a loop.  A slice in which the handler is never taken away (C code that
  computes and then only asks for input once, say) leaves the signal to
  the handler, and status 0.  A signal that arrived earlier in the slice
  in which the handler is taken away is lost, and the program goes on.
  In raw mode every signal takes effect when the program is back in the
  host, with status 0.
- When a signal has ended the program by its default action, a pipe on
  standard input that the program had polled can be left non-blocking,
  and the next command that reads the pipe can then fail (`Resource
  temporarily unavailable`).  node itself does the same when SIGHUP or
  SIGQUIT ends it.
- A signal that was ignored when the program was started (a background
  job of a script) is not ignored under the launcher: node resets the
  signal dispositions before any script runs.
- `prog | head` ends with status 0 when `head` goes away, as natively.
- Start-up takes a fraction of a second (node and the compilation of the
  module).

### 4.2 A page

    wasm32-unknown-wasi-razor --html -o hello hello.occ

writes `hello.html`: one file that holds the program, the host and the
terminal, and works from anywhere, a local disk included (`file:`).  It
loads nothing from a network.  The page shows a terminal (the keyboard
channel reads from it; the screen and error channels write to it, as they
do to a terminal window), a status line and a Stop button, which ends a
computing or a sleeping program at once (but not while C code of the
program runs: see below).  The terminal keeps the last 1024 lines.

The address of the page can give the program arguments and set the size
of the terminal: `hello.html?arg=one&arg=two%20words&cols=100&rows=30`.
A size is a whole number from 2 to 1000, as for the packer; another value
is ignored, and the terminal says so before the program's output.

A program in a page has no files of its own: it can read the files that
were packed into the page with the packer's `--embed` option
(`node share/razor/wasm/razor-pack.mjs hello.wasm --embed data.txt -o
hello.html`), and cannot write any.

For scripts and tests, the page publishes its state: the attribute
`data-razor-state` of the document element is `loading`, `running`,
`exited` or `failed`, and `data-razor-status` is the exit status once
there is one.  `runtime/wasmhost/README` has the details, the packer's
other options, and `razor-serve.mjs`, a server for this machine that runs
programs in the page without packing them (that page loads the program,
its plug-ins and its files only from the server it came from).

A program in a page, with its plug-ins, has the authority of the page's
own scripts: it can change the page and read whatever the page's server
serves ([wasm-web.md](wasm-web.md), section 3.3).  Serve with
`razor-serve.mjs` only directories whose programs and files you trust
with that.

The program runs in slices of about 10 ms, between which the page paints
and handles input (measured: while a program computed, made blocking
calls, or called a C function that computes for 20 microseconds in a
loop, another task of the page got its turn at least every 18 ms).  C
code of the program is the exception (section 6.2).  C code that sleeps,
or that polls standard input with a time limit when no key is there,
makes the page wait that time out busy, without painting or handling
input, and the Stop button acts only afterwards; so does C code that
computes, beyond the end of a slice: calls of a C function for up to
about 250 microseconds plus sixteen calls of it and the rest of the pass
of the loop that makes them, and the functions of blocking calls for up
to about 250 microseconds plus five calls of each (section 6.2).  A page
in a background tab is slowed down by the browser (timers once a
second); nothing else changes.

### 4.3 A plain WASI command

    wasmtime --dir=. hello.wasm ARGS

The same `.wasm` file is a WASI command: `_start` runs the program to its
end.  This works for every program that imports nothing but WASI, that is
every program that does not use the web library or another plug-in of the
host (a module that imports from `razor` is refused by the runtime, which
names the import).

- The terminal stays in line mode: what is typed is echoed by the
  terminal and reaches the program at the end of the line.  The interrupt
  key ends the runtime itself, by the signal.
- wasmtime needs `--dir=.` (or another directory) for the program to see
  files.
- Under `node:wasi`, keys from a pipe are seen only by a program that is
  idle for at least a millisecond now and then (node's poll never reports
  a pipe with a shorter timeout).
- Under wasmtime a failed write to standard output or error is reported
  without its reason; the run time takes it for a reader that has gone
  (ending with status 0) unless the output is a regular file.  A full
  disk under `wasmtime prog.wasm > file`, or a full non-blocking output
  pipe, therefore ends the program where natively it would run on
  without that output.

### 4.4 Exit statuses

| Status | When |
|---|---|
| 0 | the program ended (also: the end of its output went away; a terminating signal under the launcher, which takes effect when the program is back in the host, but see 128 + N) |
| 1 | an error in HALT mode (`KRoC: application error, stopped. (BNSeterr)`, a range error, ...), as natively |
| 2 | deadlock, and errors in STOP mode, which end as a deadlock, as natively |
| N | C code called `exit (N)` |
| 70 | the run time gave up: `KRoC: fatal: out of memory (N bytes requested)` (natively such a program usually dies of SIGSEGV); under a plain WASI runtime also a wait for an event that only Razor's host can signal |
| 134 | a fault in WebAssembly code: from Razor's host (launcher, page) with `razor: fatal: unreachable`, `memory access out of bounds`, `divide by zero`, ...; from wasmtime with a backtrace (`node:wasi` ends with 1).  Also from Razor's host: a wait that can never end.  (A wrong access inside the program's memory is no fault: section 5.2) |
| 126 | the host cannot run the module (`razor: FILE: REASON`) |
| 64 | the launcher was given a wrong command line |
| 77, 127 | the runner: no node was configured (77, so that a test counts as skipped), or the configured node cannot be run (127) |
| 128 + N | as a shell reports it: under the launcher, signal N while C code of the program waits inside the host (a read of standard input, a sleep or a poll of 20 ms or more), and from a sleep or poll that begins 20 ms or more after the first of the same slice began until the program is back in the host, when no terminal is in raw mode (section 4.1 says which reads, sleeps and polls count) |

`so.exit (fs, ts, status)` of the hostio library ends the program with
status 0 whatever its argument: this is the behaviour of the native
library too.


## 5. How a program behaves compared with a native one

### 5.1 One scheduler thread

A WebAssembly program behaves as a native one that is run with one
scheduler thread (`CCSP_RUNTIME_THREADS=1`).  The programs of
`tests/wasm32/sched` print line for line what the native programs print
that way.

Provided, as natively:

- Scheduling is cooperative.  A process runs until it communicates and
  has to wait, waits for a timer, reaches an `ALT` with nothing ready,
  pauses (`RESCHEDULE ()`), makes a blocking call, or ends.  Processes
  that are ready run in the order in which they became ready.
- `PRI ALT` takes the first ready guard in the order written, also a
  timer guard whose time has passed and `SKIP`; a plain `ALT` with
  several ready guards is as arbitrary as natively.
- Priorities: `GETPRI`, `SETPRI`, 32 levels, a smaller number is more
  urgent.  A ready process that is more urgent runs before the others.
  `PRI PAR` is compiled as `PAR` and gives no priorities, natively too.
- Processes that pause share the processor evenly.
- Timers, `FORK` and the barrier at the end of the program, mobile data,
  channel ends (moved, shared and claimed), mobile processes that are sent
  to another process and resumed there.
- `SETAFF` is accepted and changes nothing: there is one scheduler.

Not provided, or different:

- Nothing ever runs at the same time as an occam process.
  `CCSP_RUNTIME_THREADS` is not read.
- A process that computes without any of the scheduling points above
  keeps every other process waiting, including timers, the keyboard and
  the screen process.  A native program does the same on its scheduler
  thread.  The remedy is the same: `RESCHEDULE ()`, or the driver's `-P`.
  (Razor's host still gets control every 10 ms or so, to paint a page or
  to see a signal, and the command loop under a plain WASI runtime every
  20 ms or so; the same process then continues.  C code that the program
  calls can put that off: section 6.2.)
- Blocking calls (`B.` and `BX.` externals) have no thread of their own:
  see section 6.2.
- When the program asks to end (its top-level process has ended), the
  processes that are ready to run still run first, so the screen and
  error processes write what they were sent (natively the process exits
  at once).  The program then ends as soon as no process is ready to
  run: it does not wait for processes that wait for a timeout or an
  event.  A program cannot tell the difference, because its top-level
  process has waited for everything it started, unless it was translated
  with `--nfw` (`razor --octran-opts=--nfw`), which does not wait for
  FORKed processes.  A FORKed process that is still ready to run at the
  end then runs on until it is no longer ready, and what it prints comes
  out up to its last newline, carriage return or `FLUSH` (the screen
  process also writes when it has 62 bytes; what follows stays with the
  screen process and is lost; what it sends to the error channel comes
  out as it is sent): a loop that only computes and calls
  `RESCHEDULE ()`, or that only prints, keeps the program running.
  Natively such a process ends with the program.
- Output that the screen and error processes have been sent by the time
  the top-level process ends is written (natively it can be lost).

### 5.2 Errors and messages

The messages are the native ones, with these differences:

- A range error without `-d` says `KRoC: range error at address 0x0.`:
  there is no code address to report.  With `-d` the message names the
  `PROC`, the file and the line.
- A deadlock is reported as `KRoC: program deadlocked (no processes to
  run)`, without the native first line `KRoC: deadlock: no valid
  processes found in workspace(s)`.
- A REAL operation that overflows reports the error itself.  The i386
  build computes in the 387's longer format and often reports nothing
  (`1.0E+20 * 1.0E+20` as `REAL32`: an error here, `#7F800000` and status
  0 on i386).
- A wrong memory access is not caught where a native program dies of
  SIGSEGV.  Every address inside the program's memory can be read and
  written, address 0 and everything below 1 MiB included: that is the C
  stack, which grows down from 1 MiB and whose bottom is normally unused.
  So an undefined `MOBILE` or channel end, an error that `--no-checks`
  leaves unchecked, or `PLACE ... AT` an address reads and writes the
  program's own memory there: the program runs on with wrong data, ends
  with a deadlock report (`KRoC: program deadlocked`), or shows nothing
  wrong at all, where natively it dies of SIGSEGV.  Only an access
  beyond the end of the memory is a fault (status 134, `memory access
  out of bounds`).

### 5.3 Arithmetic

`INT` is 32 bits, as on i386; `INT64`, `REAL32` and `REAL64` are what
they say, and the results of REAL arithmetic are exactly those of IEEE
single and double arithmetic.  The i386 build can differ in the last
places and for very small values, because the 387 keeps intermediate
results in a longer format.

`SIN`, `COS` and `TAN`, and `DSIN`, `DCOS` and `DTAN` for `REAL64`, are
predefined as on i386 and x86_64 (the driver gives `occ21` `-zzs`): they
need no library.  Their results come from the C library of the wasi-sdk
(musl), which is not always correctly rounded, and can differ from i386
in the last place: `TAN (3.0 (REAL32))` is `#BE11F7B8` here and
`#BE11F7B9` (correctly rounded) on i386.  A program that uses
`maths.module` gets that library's functions of these names instead.

Some results of the native builds are wrong where these are right (they
are defects of those back ends, recorded with the project): the i386
conversion of REAL to `INT64`, `(MOSTNEG INT) + x` on i386, INT64
addition and subtraction on aarch64 (eight cgtests print `Failed` there),
and `INT` values kept in 64-bit workspace slots on the 64-bit targets
(`test-format` fails on aarch64 and x86_64; the course example
`test_utils` prints a wrong length on aarch64).  When a WebAssembly
program and a native one disagree, decide from the occam source; the
i386 build is the closest native reference for 32-bit code.

### 5.4 Keyboard and standard input

- The keyboard channel gives what the terminal or the pipe gives, and
  byte 255 for ever after the end of the input, as natively.
- A program without a keyboard channel (and without C code that reads or
  polls standard input) never reads standard input, so a command after
  it in a script gets all of it.
- A program with a keyboard channel takes more of its standard input
  than it reads, natively too.  How much depends on the host and on the
  kind of input: its keyboard process reads ahead, and the hosts read in
  blocks of their own.  Measured with a program that reads two bytes and
  ends, and a `cat` after it, on macOS:

| Standard input | Native | Launcher | `node:wasi` | wasmtime |
|---|---|---|---|---|
| a regular file | 4 KiB at a time (the C library's buffer) | one byte more than the program reads | one byte more than the program reads | 64 KiB at a time |
| a pipe | up to 64 KiB at a time | what the pipe holds, up to 64 KiB at a time; once the program has had to wait for input, what node has read ahead (196,608 of 200,000 bytes in the measurement) | what the program reads | up to 64 KiB at a time |
| a terminal (keys typed ahead) | everything typed (what the program has not read is discarded when the terminal is restored) | everything typed | what the program reads: the rest of the line is left | the whole line |

### 5.5 Time

`TIMER` is the microsecond clock, as natively, and wraps at 2^32 in the
same way.  A wait is never shorter than asked for.  Waits shorter than the
host's own timer resolution (about 1.5 ms under node, 5 ms in a page) are
served by looking at the clock again; longer ones sleep in the host, so a
program that only waits uses no processor time.  Measured: a 10 ms period
held for 3 s without drift in every host, the latest wake-up 3 to 8 ms
late.


## 6. Libraries, C code and the host

### 6.1 Libraries

Every occam library of the tree that configure does not leave out
(section 2) is built for this target, with its C parts compiled by the
wasi-sdk: `course`, `hostio`, `file`, `string`, `convert`, `maths`,
`useful`, `random`, `time`, `ttyutil`, `raster`, `shared_screen` and the
others.  Files are those of the host: the machine's under the launcher
and `node:wasi`, the directories given with `--dir` under wasmtime, and
the packed files in a page.  `system ()` is not available: the host
library's `so.system` reports failure.

### 6.2 C code

C code for an occam program is written as natively (`void _name (word
*w)`) and compiled with the wasi-sdk (the driver's `--cc` and `--cflags`
print the compiler and its flags).  WASI has no signals, no `setjmp`, no
`<sys/resource.h>`, no threads and no processes.

A blocking external (`B.` and `BX.`) has no thread here: the kernel runs
the function on its own stack, and it must not block.  It either
finishes, or parks the call with `ccsp_wasm_bcall_wait (events)` and
returns, and is called again (with the same arguments) when one of those
events is signalled: by the host, or by C code of the program with
`ccsp_wasm_event`, the function of another blocking call or of the same
one included; other processes run in between.  Existing C code that
really blocks (a `sleep`, a blocking `read`) stalls every process while
it does, and in a page the page as well (section 4.2).

While processes can run, the host gets the processor back only when the
kernel looks at the clock (section 8.2), and nothing cuts C code short:

- Calls of C functions from occam code (`C.` externals) are counted
  apart.  The kernel reads the clock after the first such call after
  each look and after each switch from one process to another, then
  after a number of calls that it doubles while they are quick, up to
  sixteen, and sets back to one when 250 microseconds or more have
  passed since the last read; when that long has passed since its last
  look, the next count is a look.  A loop of calls of a C function
  therefore gives the host control within about 250 microseconds plus
  sixteen calls after the end of each slice while the calls are quick,
  and about one call after it while they are slow, in each case with the
  rest of the pass of the loop: the look comes at the next count of
  generated code (section 8.2).  Calls that turn slow right after quick
  ones of the same process, with no look and no switch in between, can
  go unseen for up to sixteen calls.  Measured, after one second of a
  tight occam loop, with 4 s of a loop of calls of a C function that
  computes for 20 microseconds: another task of a page got its turn at
  least every 13 ms, and a SIGTERM under the launcher took effect within
  11 ms; with 2 s of calls that compute for 20 ms (after a quick call of
  the screen process), at least every 25 ms, and within about one call
  (17 to 22 ms).  The count costs about 3 ns a call under node and 9 ns
  in a page, which more than doubles the time of a call of a function
  that does nothing: a loop of such calls makes about 195 million calls
  a second under the launcher and 90 million in a page, against 450 and
  430 million uncounted.  The read after a switch costs about 40 ns
  under node and 120 ns in a page: a process that sends numbers to
  another, which calls a function that does nothing after each, makes
  about 21 million sends a second under the launcher and 10.5 million in
  a page, against 47 million uncounted (the receiver is switched to, and
  reads the clock, after every second send).
- After each call of the function of a blocking call the kernel reads
  the clock, and when 250 microseconds or more have passed since its
  last look, the next count is a look.  So a loop of blocking calls, or
  a call that parks and is called again, gives the host control within
  about 250 microseconds plus a few calls of the function after the end
  of each slice, and of each other call that events wake with it, as the
  kernel calls them one after another.  Measured in the same way, with
  calls that compute for 20 microseconds: another task of a page got its
  turn at least every 18 ms, and a SIGTERM under the launcher took
  effect within 16 ms.  A call that takes longer than a slice is not cut
  short: a slice then lasts up to about three calls of it, and of each
  other call that events wake with it, or five when a process becomes
  ready meanwhile (a timeout, or a call that completes), which the
  kernel continues before the slice can end (section 8.2).  The read of
  the clock costs about 70 ns a call under node and 160 ns in a page: a
  loop of blocking calls whose function does nothing makes about 11
  million calls a second under the launcher, and 5.5 million in a page.

C code that works for long therefore belongs in pieces, a call for
each: of a C function, called in a loop, or of the function of a
blocking call (`B.` or `BX.`), which can also do a piece, signal its own
event with `ccsp_wasm_event` and park on it with `ccsp_wasm_bcall_wait`,
to be called again for the next.  Other processes run between the calls
of a blocking call; a loop of calls of a C function keeps them waiting,
as any process that computes does (section 5.1).

Under the launcher, C code that polls standard input with a time limit
sees the input that is there or that arrives within the limit, as
natively.  Node cannot look at a pipe without reading it, so such a poll
moves what the pipe holds, up to 64 KiB, into the program's own queue of
input, which a command after the program in a script does not get.  In a
page such a poll sees only the keys typed before it.

The rules are in `runtime/ccsp/include/ccsp_wasm.h`.  The one that
matters most: events are edges, not states.  Every event wakes every
parked call that waits for one of its bits, so a function must decide
from real state (is there a byte, is the queue non-empty), must expect to
be called again for nothing, and must not ask the host for a new event
each time it is woken.  `tests/wasm32/blocking/hostwait.c` is a timed wait
written that way; `read_keyboard` in `runtime/libkrocif/io/io.c` is the
keyboard.

`KILLCALL` works on parked calls as the native kill word does, without
its value 2: a parked call returns at once with its results untouched,
and its function is not called again.

### 6.3 ASM

`ASM` blocks are translated like the rest.  Of the 207 instruction names
that `occ21` accepts in 32-bit `ASM`, 50 are refused by the translator
with a message (i386 refuses 15); no source of the tree uses any of them.

### 6.4 Functions of the host

A library can call JavaScript: its C code imports functions from a
WebAssembly module called `razor`, and a plug-in of the host provides
them.  The web library works that way
(`share/razor/wasm/razor-plugin-web.js`).  `runtime/wasmhost/README`
describes plug-ins: the factory function, what the host gives it (the
program's memory, events, the page), and how the launcher, the page and
the packer find them.  Under node a plug-in is loaded as an ES module,
as a browser loads it, whatever its name and whatever `package.json`
lies above it.  Its `import.meta.url` is the file's own address
(`file:///...`, the real path of the file), so `new URL ('data.bin',
import.meta.url)` names a file beside it.  That needs node's
`module.registerHooks`, which came with node 22.15 and 23.5; an older
node loads the plug-in from its text through a `data:` address, which
`import.meta.url` then is, and against which no relative name can be
resolved (`Invalid URL`).  In a page, `import.meta.url` is the
plug-in's address on the server (`razor.html`), or the address of the
page itself (a packed page, which holds the plug-in's text).  By the
convention of the host's files a plug-in has no import statement:
`razor-pack.mjs`, and so `razor --html`, refuses one that has
(`FILE:LINE: an import statement ...`), although the launcher may run
it.  A program that imports something no plug-in provides ends with
status 1 and `razor: razor.NAME is not available in this host` when it
calls it; under a plain WASI runtime it cannot start.


## 7. Testing

`make check` in a WebAssembly build directory runs, besides the tests a
native build has:

| Where | What |
|---|---|
| `runtime/ccsp` | the kernel's own harness: one C program, `ktest`, linked with the wasm32 kernel and run on each of its 83 cases (`runtime/ccsp/tests/wasm32/cases`: 82 tests of the kernel and a check of their list); and the quick run of the unit tests of the instruction header (`translator/tranx86/tests/wasm32-ops/run-tests.sh --quick --wasm-only`): every operation against a reference, in 12 builds for wasm32 (`-O0` and `-O2`, with and without `-fno-strict-aliasing`, three configurations of the header), with a tenth of the random cases |
| `runtime/wasmhost` | the host's own tests (204), with a C stand-in for a program: launcher, terminal, page, packer, server |
| `tests/cgtests` | the 78 code-generation tests, each judged by the number of checks it reports (`expected-counts`); `cgtest98` is an expected failure on every 4-byte-word target (i386 fails it the same way); and the translator's 30 occam tests (`translator/tranx86/tests/wasm32-occam`, `wasm32-occam.test`), which then run three times more: translated without the C compiler (`wasm32-occam-direct.test`), the same with every floating-point instruction as a call of the run-time system (`-fpcalls`), and linked by Razor's own linker with an image that the test makes (`-image`: the 28 of them that have no C code of their own; skipped unless the libraries of the build were translated without the C compiler) |
| `tests/occbench` | each benchmark once |
| `tests/wasm32` | compiled occam programs in every host (launcher, `node:wasi`, wasmtime, page): start-up, every way a program ends, keyboard and screen, timers, blocking calls, scheduling, pages; and what the driver does for this target (`driver.py`) |
| `stdlib/web/examples` | the 13 checks of the examples of the web library, driven in headless Chrome |

The full run of the unit tests of the instruction header,
`translator/tranx86/tests/wasm32-ops/run-tests.sh` without options, adds
every random case, the same 12 builds for the build machine, and one more
per configuration with the sanitizers; `--help` lists its options.  After
`make install`, `make installcheck` builds and runs programs with the
installed tools alone (`tests/wasm32/installed.py`).

Everything else is built the way the driver builds by default.  To run
the tests on programs translated without the C compiler, run `make
check` with `RAZOR_WASM_DIRECT=1` in the environment (in a directory
that has built its programs already, after `make clean`); with
`RAZOR_WASM_IMAGE` naming an image as well, the programs are linked by
Razor's own linker.  All of `tests/cgtests` passes both ways.

`make check` needs node; without it every test is skipped, not failed.
The browser tests need Chrome or Chromium, the terminal tests python3, and
each is skipped with a message when it is missing.  The variables
`RAZOR_NODE`, `CHROME` and `RAZOR_TEST_WASMTIME` name the programs to use;
`RAZOR_TEST_STRICT=1` turns a skipped check of `tests/wasm32` into a
failure.  On a busy machine `make check MJS_LOG_FLAGS="--timeout 120"` in
`stdlib/web/examples` gives its browser checks more time.

Some tests have wall-clock expectations (`cgtest08`; in `tests/wasm32`
the keyboard and timer `ALT` and `deeprec` of the exits; the kernel's
cases `bcall-again-warm`, `bcall-loop-warm`, `ccall-loop-warm`,
`ccall-loop-slow`, `ccall-loop-mixed`, `ccall-loop-look` and
`tick-slow-start`, in which no call of `ccsp_wasm_run` may take 100 ms
or more): under heavy machine load run them again alone before
concluding.


## 8. How it works

### 8.1 Compiling

`occ21` compiles for the 32-bit ETC target, as for i386: `INT` and
addresses are 32 bits, which is what `wasm32` has.  `tranx86 -mwasm32`
(`translator/tranx86/etcwasm.c`) writes C, because WebAssembly has no
computed jumps, no access to return addresses and no way to switch
stacks:

- the code of a module is cut into C functions, one for each connected
  piece of its control-flow graph (in practice one for each `PROC`, each
  branch of a `PAR`, ...), each starting with a `switch` on the label it
  is entered at;
- a code address (a return address, a process's instruction pointer, an
  `ALT` branch) is the address of a label descriptor: the function and
  the number of the label in it;
- every kernel call, occam call and timeslice check returns a
  "disposition": the workspace and code address at which to continue.  A
  caller continues in line when that is its own continuation, and returns
  it otherwise, up to the dispatch loop of the kernel, which makes the
  transfer.  No occam state is kept on the C stack across a disposition;
- what each instruction computes is a macro of
  `runtime/ccsp/include/occam_wasm_ops.h`; the evaluation stack is local
  variables of the C function.

The wasi-sdk's clang compiles the C, and the driver links it with
`libccsp`, `libkrocif`, `rtsmain.o` and the libraries.

With `--wasm-object` (`razor --direct`) the translator writes the object
file itself (`translator/tranx86/etcwasmobj.c` and `wasmobj.c`; the
head comment of the first says how).  It is the object file that the C
would have become, as far as the rest of a program can tell: the same
functions with the same names and types, the same label descriptors and
data, in the format that the linker reads.  The header stays the
definition of the instructions, and the two translations are tested
against the same expected results.  In this one:

- the evaluation stack is three locals, renamed as the stack moves, so
  that a push or a pop copies nothing; the floating-point stack is locals
  of the type that each entry is known to have;
- an instruction is written in line.  What is rare in it (which
  exception a floating-point operation raised, directed rounding) is a
  call of a small function of `libccsp`
  (`runtime/ccsp/common/occam_wasm_rt.c`), and so is a whole
  floating-point instruction where the type of an operand is not known
  when the code is written, which code from the compiler seldom makes
  happen.  Those functions are made from the macros of the header;
- WebAssembly has blocks and loops but no jumps.  The code of a function
  keeps its order: a jump back makes a loop of the code it jumps over, a
  jump forwards leaves a block that ends at its target, and a jump into
  a loop (resuming a process inside one is such a jump) sets a local and
  enters the loop at its start, where that local is looked at.

### 8.2 Running

The CCSP kernel has a single-threaded configuration for `wasm32`
(`runtime/ccsp/include/wasm32`, `ccsp_wasm.h`, the `*_wasm32.c` files)
whose scheduler never blocks and never waits: the host calls into the
module, and the module returns.  The module exports, besides `_start` and
its memory:

| Export | |
|---|---|
| `razor_abi` | the version of this interface (a host refuses a module whose version it does not know) |
| `razor_host_init` | sets the program up |
| `razor_run` | runs the program for a slice; answers whether it can run on, sleeps until a time (`razor_wake_delay_us`), or waits for an event of the host |
| `razor_event` | an event of the host: standard input, a DOM event, an animation frame, ... |
| `razor_waiting` | which events parked calls wait for |

`_start`, the WASI entry, is a loop over the same functions that waits
with WASI's `poll_oneoff`; Razor's host (`runtime/wasmhost/razor-rt.js`,
the same file under node and in a page) drives them from the event loop
of node or of the browser instead, and provides the WASI functions itself
for the standard streams, clocks and polling (under node the file system
comes from `node:wasi`).

Nothing interrupts the module, so the kernel looks at the clock itself.
Generated code counts down at jumps back, loop ends and `PROC` entries,
and the scheduler at every decision it makes.  When the count has run
out, the kernel reads the clock, ends the slice if it is over, handles
the timeouts that have expired, and starts the count again from a value
that it adapts so that the looks come every 100 to 250 microseconds (the
first look of a program comes after the first count).  It also reads the
clock after every call of the function of a blocking call, and makes the
next count a look when 250 microseconds or more have passed since the
last one.  Generated code counts the calls of C functions apart: the
kernel reads the clock in the same way after the first of them after
each look and after each switch from one process to another, then after
a number of them that it doubles while they are quick, up to sixteen,
and sets back to one when 250 microseconds or more have passed since
the last read.  A slice in which a process is ready to run continues
one before it can end.

### 8.3 Where things are

| Path | What |
|---|---|
| `m4/occam-wasm.m4` | the configure part of the target (`OCCAM_WASM_TARGET`) |
| `bin/razor.in`, `bin/occbuild.in`, `bin/razor-wasm-run.in` | the drivers and the runner |
| `translator/tranx86/etcwasm.c` | the back end that writes C |
| `translator/tranx86/etcwasmobj.c`, `wasmobj.c` | the same back end writing an object file instead (`--wasm-object`), and the writer of the file format |
| `runtime/ccsp/common/occam_wasm_rt.c` | instructions as functions, for that code |
| `runtime/wasmhost/razor-link.js`, `razor-link.mjs`, `razor-image.mjs` | Razor's own linker and what makes its image |
| `runtime/ccsp/include/occam_wasm.h`, `occam_wasm_ops.h` | what generated code includes: control flow, kernel interface, and the meaning of each instruction |
| `runtime/ccsp/include/ccsp_wasm.h` | the interface between generated code, the kernel, blocking externals and the host |
| `runtime/ccsp/include/wasm32/`, `runtime/ccsp/*/*_wasm32.c` | the kernel's wasm32 configuration |
| `runtime/libkrocif/rts/rtsmain_wasm32.c`, `userproc_wasm32.c` | start-up, the exports, the command loop of `_start` |
| `runtime/wasmhost/` | the JavaScript host (`README` there) |
| `stdlib/web/` | the web library ([wasm-web.md](wasm-web.md)) |
| `tests/wasm32/`, `runtime/ccsp/tests/wasm32/`, `translator/tranx86/tests/wasm32-*` | the tests of the target |

### 8.4 Size and speed

Measured on an Apple M1 machine, the native and the WebAssembly program
run in turn: `commstime` takes about 1.6 to 1.7 times the native time per
loop under node (72 to 75 ns against 43 to 46 ns).

Compiling a small program takes a tenth of a second or so either way.  A
large one takes about 6 to 29 times as long as natively, almost all of it
in clang (for `cgtest25`: `occ21` 0.03 s, `tranx86` 0.01 s, clang
10.25 s).  The time grows with the amount of C that the translator
writes, and faster with the size of its largest function, which is in
practice the code of the largest `PROC`.  Measured with `-c`, the two
drivers in turn, five times each (`cgtest56` three times), as processor
time of the driver and the tools it runs.  Other work kept the machine
at a load average of 5 to 8 on its 8 cores, so the figures are good to
about 10% only:

| Program | Lines of occam | Lines of C (in its largest function) | Native | WebAssembly |
|---|---|---|---|---|
| `examples/course/examples/hello_world.occ` | 7 | 52 (30) | 0.05 to 0.15 s | 0.08 to 0.11 s |
| `examples/course/examples/commstime.occ` | 88 | 694 (250) | 0.05 to 0.06 s | 0.10 to 0.11 s |
| `tests/cgtests/cgtest56.occ` | 1703 | 17104 (4934) | 0.21 to 0.22 s | 1.23 to 1.36 s |
| `tests/cgtests/cgtest24.occ` | 3501 | 51028 (4810) | 0.60 to 0.63 s | 4.78 to 4.89 s |
| `tests/cgtests/cgtest26.occ` | 3245 | 38827 (6984) | 0.41 to 0.43 s | 5.42 to 5.51 s |
| `tests/cgtests/cgtest25.occ` | 3343 | 36455 (17967) | 0.35 to 0.41 s | 10.10 to 10.47 s |

A hello world that writes its bytes to the screen channel itself is about
89 KB; the one of the course examples, which uses the course library,
about 118 KB.  Linked with `--cc-opts=-g` they are about 660 KB and
690 KB.  The page that `--html` makes of the first is about 210 KB.

Translated without the C compiler (`--direct`, section 3) the same
programs compile in a tenth of a second or so whatever their size.
Measured later on the same machine when it was idle, in the same way,
three times each:

| Program | Through C | `--direct` |
|---|---|---|
| `hello_world.occ` | 0.15 to 0.16 s | 0.09 s |
| `commstime.occ` | 0.19 to 0.20 s | 0.09 to 0.10 s |
| `cgtest56.occ` | 1.54 to 1.56 s | 0.11 s |
| `cgtest24.occ` | 5.77 to 5.81 s | 0.17 s |
| `cgtest26.occ` | 6.35 to 6.40 s | 0.12 s |
| `cgtest25.occ` | 12.00 to 12.50 s | 0.13 to 0.14 s |

Programs of the two kinds were the same size within 4% (`hello_world`
118 KB either way, `cgtest25` 601 KB through C and 578 KB direct) and
ran at the same speed under node: `commstime` 110 to 115 ns per loop
against 111 to 113 ns, and four small programs that only compute (a
sieve, a matrix product, a Mandelbrot set in `REAL64` and a loop of
`PROC` and `FUNCTION` calls) within 5% of each other.  All of
`tests/cgtests` builds and runs in about two minutes that way.


## 9. Limitations

- The WebAssembly toolchain was built and tested on macOS (aarch64) with
  Chrome only.  The native regression of the port was also checked on
  Linux (x86_64, aarch64 and i686), but no WebAssembly build has been made
  on Linux, and no other browser has been tried.
- The translation without the C compiler (`--direct`) has been run on
  what the tests have: the translator's occam tests, `tests/cgtests`,
  `tests/wasm32` and the libraries.  A floating-point instruction whose
  operand has a type that the translator cannot know where it writes the
  code is a call of the run-time system and several times slower than in
  line; code from the compiler has that only for a `REAL` that is on the
  floating-point stack across a jump.  Razor's own linker (`--link-image`)
  links no C code, and its programs carry the whole run-time system
  (section 3).
- The evaluation stack of ETC is three deep, and `occ21` warns `Stack
  overflow` when an expression makes it deeper.  At four entries the
  translator keeps the value.  At five it warns `unexpected tstack
  underflow` and a value is lost (the i386 build cannot assemble such a
  program at all).
- A `MOBILE PROC` declared inside another `PROC` has no code map from
  `occ21`; on this target such a program links and fails when it runs
  (natively it fails to link).
- Under the launcher, a signal that was ignored when the program started
  is not ignored.  A signal that comes while C code of the program waits
  inside the host (a read of standard input, a sleep or a poll of 20 ms
  or more, or one that begins 20 ms or more after the first of the same
  slice began: section 4.1 says which count), with no terminal in raw
  mode, ends the program by the signal instead of with status 0, and one
  that came earlier in that slice is lost.  A signal that comes while
  C code computes takes effect only when the program next returns to the
  host, unless sleeps or polls of C code earlier in the same slice have
  taken the handler away until then: it then ends the program by the
  signal (section 4.1).
- C code that sleeps, or polls standard input with a time limit, keeps a
  page busy for that time, Stop button included, and so does C code that
  computes, beyond the end of a slice: calls of a C function for up to
  about 250 microseconds plus sixteen calls of it and the rest of the
  pass of the loop that makes them, and the functions of blocking calls
  for up to about 250 microseconds plus five calls of each: nothing cuts
  it short (sections 4.2 and 6.2).
- A wrong memory access inside the program's memory, address 0
  included, is not caught (section 5.2).
- A program translated with `--nfw` runs on after its top-level process
  has ended for as long as a FORKed process stays ready to run (section
  5.1).
- The limits of the plain WASI runtimes in section 4.3.
- Programs that need what configure leaves out (section 2) cannot be
  built for this target.
