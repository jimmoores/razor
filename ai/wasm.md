# The WebAssembly (wasm32) target

The user documentation is `docs/wasm.md` (and `docs/wasm-web.md` for the
web library); read it first.  This note is the short version for working
on the target.

## Pipeline

`occ21` in its 32-bit ETC mode (as for i386: INT and addresses are 32
bits) -> `tranx86 -mwasm32` writes C -> the wasi-sdk's clang compiles it
(always with optimisation; `-O0` exceeds the engines' limit on locals for
large PROCs) -> linked with `libccsp` (single-threaded wasm32
configuration), `libkrocif` and `rtsmain.o` -> one `.wasm` file plus a
launcher script.  `razor --html` also packs a self-contained page.

## Code map

| Path | What |
|---|---|
| `m4/occam-wasm.m4` | configure: the wasi-sdk, the target's tools, node; `TARGET_CFLAGS`, `TARGET_CPPFLAGS`, `TARGET_LDFLAGS`, `TARGET_LIBS` |
| `m4/occam-subdirs.m4` | `OCCAM_OUTPUT_SUBDIRS`: a sub-directory built for the target gets the target's compiler and the `TARGET_` flags as its `CC`, `CFLAGS`, ..., never the `CFLAGS` and the like of the build machine's tools |
| `configure.ac` (end) | `OCCAM_WITHOUT_SUBDIRS`: what is left out for wasm32, and why |
| `bin/razor.in` | wasm32 parts: compile with `@TARGET_CC@`, link options and exports, launcher script, `--html`, `--target` hand-over |
| `bin/occbuild.in` | `RazorWasmToolchain` |
| `bin/razor-wasm-run.in` | the runner the launcher scripts call |
| `translator/tranx86/etcwasm.c` | the back end (its head comment explains the translation) |
| `runtime/ccsp/include/ccsp_wasm.h` | the interface: dispositions, labels, kernel calls, blocking calls, host exports |
| `runtime/ccsp/include/occam_wasm.h`, `occam_wasm_ops.h` | included by generated C: control flow and the meaning of every instruction |
| `runtime/ccsp/include/wasm32/`, `runtime/ccsp/*/*_wasm32.c` | the kernel's wasm32 configuration |
| `runtime/libkrocif/rts/*_wasm32.c`, `io/io.c` (`TARGET_CPU_WASM32`) | start-up, exports, the WASI command loop, the keyboard |
| `runtime/wasmhost/` | the JavaScript host: `razor-rt.js` (core and WASI shim), `razor-node.mjs` (launcher), `razor-web.js`, `razor-term.js`, `razor.html` (page), `razor-pack.mjs`, `razor-serve.mjs`, plug-ins; `README` |
| `stdlib/web/` | the web library and its plug-in `runtime/wasmhost/razor-plugin-web.js` |

## Building and testing

A cross build, in a build directory of its own (never the native one):

    ../configure --prefix=P --target=wasm32-unknown-wasi --with-wasi-sdk=DIR
    make && make check && make install

One program: `wasm32-unknown-wasi-razor -o p p.occ && ./p`, or in a build
tree `BUILD/bin/razor --in-tree BUILD -o p p.occ` and run it with
`RAZOR_WASM_RUNNER="node BUILD/runtime/wasmhost/razor-node.mjs" ./p`.

Tests of the target (all run by `make check` of a wasm32 build):

- `runtime/ccsp/tests/wasm32`: the kernel harness, one C program
  (`ktest`, no occam) run on each case of `cases/` (82 tests and a check
  of their list);
- `translator/tranx86/tests/wasm32-ops/run-tests.sh`: every instruction
  macro against a reference, in many compiler configurations; a macro
  that is defined but not tested fails it.  `make check` runs it from
  `runtime/ccsp/tests/wasm32` with `--quick --wasm-only` (`make check` in
  `translator/tranx86` runs nothing); without options it also builds for
  this machine, with and without the sanitizers, on every random case;
- `translator/tranx86/tests/wasm32-occam/run-tests.sh`: occam programs
  with known answers (`tests/cgtests/wasm32-occam.test` runs it).  Against
  an installation, in that directory:

      OCCBUILD="wasm32-unknown-wasi-occbuild --toolchain=kroc" RAZOR=wasm32-unknown-wasi-razor sh run-tests.sh

- `tests/cgtests`: judged by the count of checks (`expected-counts`),
  not only the verdict; cgtest98 is the expected failure;
- `runtime/wasmhost/tests/run.mjs`: the host with a C stand-in;
- `tests/wasm32`: compiled programs in every host (launcher, node:wasi,
  wasmtime, page), and what the driver does for this target
  (`driver.py`); `make installcheck` runs `installed.py` on the
  installed tools alone;
- `stdlib/web/examples`: the web library in headless Chrome.

Debugging: `--razor-opts -k` (or `razor -k`) keeps the generated C
(`p.tce.c`); `wasmtime p.wasm` prints a backtrace with function names for
a trap that the launcher reports only as `razor: fatal: ...`;
`--cc-opts=-g` keeps debugging information.

## Rules that are easy to break

- **Native builds must not change.**  `tranx86` (`main.c`, `tstack.c`,
  `etcrtl.c`, `machine.h`), the kernel and libkrocif are shared with the
  native targets.  Every wasm32 change there is under `TARGET_CPU_WASM32`
  / `--target`-dependent conditionals, and must leave native output
  identical: the same `tranx86` output for the native targets over a
  corpus of `.tce` files (all of `-m386`, `-mx64`, `-maarch64`, with and
  without `-d`), the same preprocessed token streams of the kernel's and
  libkrocif's C for the native configurations apart from the values of
  `__LINE__` (compare with line numbers normalised: the native code of
  `kernel/sched.c` and of libkrocif's `support/spunix.c` differs from that
  before the port in these constants only), and the same native `make
  check` results and cgtest transcripts.  Check that after a change, not
  only that the wasm32 tests pass.
- When a wasm32 result and a native one differ, decide from the occam.
  The native aarch64 and x86_64 builds have known defects (INT in 64-bit
  slots, INT64 add/subtract on aarch64); the i386 build is the closest
  reference for 32-bit code.
- Blocking externals have no thread: they park with
  `ccsp_wasm_bcall_wait` and decide from real state (rules in
  `ccsp_wasm.h`).  Events are edges.
- Generated C and the instruction header go together: a change to one
  usually needs the other, and the unit tests of the header.
- Timing tests (cgtest08, keyboard-and-timer ALTs, deeprec of
  `tests/wasm32`'s exits, the kernel cases with a 100 ms bound on a call
  of `ccsp_wasm_run`: `*-warm`, `ccall-loop-slow`, `ccall-loop-mixed`,
  `ccall-loop-look`, `tick-slow-start`)
  fail under heavy machine load: re-run alone before concluding.
