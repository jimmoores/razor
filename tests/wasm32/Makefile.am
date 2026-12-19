@SET_MAKE@

AUTOMAKE_OPTIONS = foreign no-dependencies
ACLOCAL_AMFLAGS = -I ../../m4

# Tests of the WebAssembly (wasm32) target with whole programs: each test
# is a Python program that builds occam programs with the tools of the
# build tree and runs them under the launcher, as plain WASI commands and
# as pages in a browser (see wasmtest.py and README).

OCCBUILD = @OCCBUILD@

tests = \
	light.py \
	exits.py \
	keyboard.py \
	timers.py \
	blocking.py \
	sched.py \
	pages.py \
	driver.py

EXTRA_DIST = \
	README \
	wasmtest.py \
	wasi-run.mjs \
	page.mjs \
	$(tests) \
	installed.py \
	light \
	exits \
	keyboard \
	timers \
	blocking \
	sched \
	pages \
	driver

TEST_EXTENSIONS = .py
PY_LOG_COMPILER = $(PYTHON3)

if RUN_WASM32_TESTS
TESTS = $(tests)

# course.module and hostio.module include files (consts.inc, hostio.inc)
# that only the source directories of the libraries have.
AM_TESTS_ENVIRONMENT = \
	RAZOR_TEST_BUILD='$(KROC_BUILD_ROOT)'; export RAZOR_TEST_BUILD; \
	RAZOR_TEST_SRC='$(KROC_SRC_ROOT)'; export RAZOR_TEST_SRC; \
	RAZOR_TEST_OCCBUILD='$(OCCBUILD) --search $(KROC_SRC_ROOT)/examples/course/libsrc --search $(KROC_SRC_ROOT)/stdlib/inmoslibs/libsrc/hostio'; export RAZOR_TEST_OCCBUILD; \
	RAZOR_TEST_CC='$(CC)'; export RAZOR_TEST_CC; \
	RAZOR_TEST_CFLAGS='$(OCCBUILD_CFLAGS)'; export RAZOR_TEST_CFLAGS; \
	RAZOR_TEST_NODE="$${RAZOR_NODE:-$(NODE)}"; export RAZOR_TEST_NODE; \
	RAZOR_TEST_WASMTIME="$${RAZOR_TEST_WASMTIME:-$(WASMTIME)}"; export RAZOR_TEST_WASMTIME; \
	RAZOR_TEST_WORK='$(abs_builddir)/work'; export RAZOR_TEST_WORK; \
	PYTHONDONTWRITEBYTECODE=1; export PYTHONDONTWRITEBYTECODE;

# The installed tools build and run programs without the build tree.
# (installed.py imports wasmtest.py from the source directory, where
# Python is not to write a compiled copy.)
installcheck-local:
	PYTHONDONTWRITEBYTECODE=1 $(PYTHON3) $(srcdir)/installed.py \
		--bindir '$(DESTDIR)$(bindir)' --src '$(KROC_SRC_ROOT)' \
		--work '$(abs_builddir)/work' --wasmtime '$(WASMTIME)'
endif

clean-local:
	rm -rf work
