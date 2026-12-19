@SET_MAKE@

AUTOMAKE_OPTIONS = foreign no-dependencies
ACLOCAL_AMFLAGS = -I ../../m4

OCCBUILD = @OCCBUILD@

EXTRA_DIST = \
	occbench

SUBDIRS = benchmarks 

if OCCBENCH_WASM
# For a WebAssembly target "make check" runs each benchmark once: it has
# to end with status 0.  (The harness below measures how a program scales
# with the number of CPUs; such a program has one.)
if BUILD_BENCHMARKS
TESTS_ENVIRONMENT = $(OCCBUILD) --run
TESTS = \
	benchmarks/fft2 \
	benchmarks/fft2-noresched \
	benchmarks/fft3 \
	benchmarks/mandelbrot
endif
else
TESTS_ENVIRONMENT = \
	$(PYTHON) $(top_srcdir)/occbench \
		--occbuild "$(OCCBUILD)" \
		--bin-dir "$(top_builddir)/benchmarks" \
		--tag "$(TAG)"
TESTS = benchmarks
endif

