## Process this file with automake to produce Makefile.in

## The kernel's own tests for WebAssembly.  They are occam processes written
## by hand in the form of the code that tranx86 generates, linked with the
## kernel library into one program (`ktest NAME' runs the test NAME) and
## run under node.js by `make check'.  Each file in cases/ says what one
## of them must print and how it must end.

@SET_MAKE@
AM_CPPFLAGS = -I$(top_srcdir)/include

AUTOMAKE_OPTIONS=foreign

DEFS=@DEFS@ @EXTRA_DEFS@ -Wall

cases = \
	cases/list.case \
	cases/kernel-calls.case \
	cases/chan-out-first.case \
	cases/chan-in-first.case \
	cases/chan-kinds.case \
	cases/chan-extended-out-first.case \
	cases/chan-extended-in-first.case \
	cases/par.case \
	cases/par-many.case \
	cases/call-depth.case \
	cases/alt-channels.case \
	cases/alt-guards.case \
	cases/alt-classic.case \
	cases/timer.case \
	cases/timer-order.case \
	cases/timer-alt-timeout.case \
	cases/timer-alt-past.case \
	cases/timer-alt-classic.case \
	cases/timer-alt-channel.case \
	cases/timer-busy.case \
	cases/timer-busy-unlimited.case \
	cases/bcall-park.case \
	cases/bcall-spurious.case \
	cases/bcall-two-events.case \
	cases/bcall-own-event.case \
	cases/bcall-each-other.case \
	cases/bcall-again.case \
	cases/bcall-again-slice.case \
	cases/bcall-again-warm.case \
	cases/bcall-loop-warm.case \
	cases/ccall-loop-warm.case \
	cases/ccall-loop-slow.case \
	cases/ccall-loop-mixed.case \
	cases/ccall-loop-look.case \
	cases/bcall-again-long.case \
	cases/bcall-event-inside.case \
	cases/bcall-no-park.case \
	cases/bcall-sleep-event.case \
	cases/bcall-wait-outside.case \
	cases/bx-kill-parked.case \
	cases/bx-kill-before.case \
	cases/bx-kill-self.case \
	cases/kbd-deadlock.case \
	cases/kbd-wait.case \
	cases/kbd-other-call.case \
	cases/kbd-ready.case \
	cases/kbd-shutdown.case \
	cases/event-hook-other.case \
	cases/fork-sync-wait.case \
	cases/fork-sync-last.case \
	cases/fork-malloc.case \
	cases/barrier-full.case \
	cases/fbar.case \
	cases/sem.case \
	cases/mt-lock.case \
	cases/mobile-data.case \
	cases/host-mobiles.case \
	cases/error-halt-overflow.case \
	cases/error-halt-zero-div.case \
	cases/error-halt-floaterr.case \
	cases/error-halt-seterr.case \
	cases/error-halt-range.case \
	cases/error-halt-basic-range.case \
	cases/error-halt-bseterr.case \
	cases/error-halt-bnseterr.case \
	cases/error-halt-unsupported.case \
	cases/error-halt-not-built.case \
	cases/error-halt-not-built-x.case \
	cases/error-stop.case \
	cases/error-stop-not-built-x.case \
	cases/error-trap.case \
	cases/tick.case \
	cases/tick-slow-start.case \
	cases/priority.case \
	cases/affinity.case \
	cases/priority-channel.case \
	cases/stop-run.case \
	cases/shutdown-drain.case \
	cases/deadlock.case \
	cases/deadlock-par.case \
	cases/host-values.case \
	cases/host-run-nested.case \
	cases/host-run-too-early.case

ktest_SOURCES = \
	main.c kcalls.c \
	chan.c par.c alt.c timer.c sched.c bcall.c mobile.c error.c \
	harness.h
nodist_ktest_SOURCES = kcalls.h
ktest_LDADD = $(top_builddir)/libccsp.a
# The linker only warns when a kernel call is declared here with other
# arguments than the library defines it with; that has to stop the build.
# The stack is the one that the driver gives a compiled program.
ktest_LDFLAGS = -Wl,--fatal-warnings -Wl,-z,stack-size=1048576

if CCSP_WASM32
check_PROGRAMS = ktest
BUILT_SOURCES = kcalls.h
TESTS = $(cases)
endif

# The kernel calls as this build of the kernel has them, from its table.
kcalls.h: $(srcdir)/mkkcalls.py $(top_builddir)/include/kitable.h
	python3 $(srcdir)/mkkcalls.py $(top_builddir)/include/kitable.h kcalls.h

TEST_EXTENSIONS = .case
if CCSP_HAVE_NODE
CASE_LOG_COMPILER = $(NODE)
AM_CASE_LOG_FLAGS = $(srcdir)/run.mjs ./ktest$(EXEEXT)
else
# without node.js the tests cannot be run: every case is skipped
CASE_LOG_COMPILER = $(SHELL)
AM_CASE_LOG_FLAGS = -c 'echo "node.js was not found when the kernel was configured: not run"; exit 77' skip
endif

EXTRA_DIST = mkkcalls.py run.mjs $(cases)
CLEANFILES = kcalls.h

# What an instruction of occam code does is written in C in
# ../../include/occam_wasm_ops.h.  Its unit tests are kept with the
# translator, which writes the calls; "make check" runs them from here,
# where the header and the tools for WebAssembly are known: the quick run,
# with the target's compiler only (run-tests.sh says what else there is).
# The script wants the compiler as one name: the first word of $(CC).
ops_tests = $(top_srcdir)/../../translator/tranx86/tests/wasm32-ops/run-tests.sh

if CCSP_WASM32
check-local:
	@if test ! -f "$(ops_tests)"; then \
	  echo "SKIP: the unit tests of occam_wasm_ops.h: they are not in this source tree (translator/tranx86/tests/wasm32-ops)"; \
	elif test "x$(NODE)" = xno; then \
	  echo "SKIP: the unit tests of occam_wasm_ops.h: node.js was not found when the kernel was configured"; \
	else \
	  set x $(CC); \
	  echo " WASM_CC=$$2 RAZOR_NODE=$(NODE) $(SHELL) $(ops_tests) --quick --wasm-only"; \
	  WASM_CC="$$2" RAZOR_NODE="$(NODE)" $(SHELL) "$(ops_tests)" --quick --wasm-only || exit 1; \
	fi
endif
