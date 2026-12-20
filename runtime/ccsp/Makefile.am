## -*- makefile -*-
##
## Process this file with automake to produce Makefile.in
##
## $Source:$
##
## $Id:$
##

@SET_MAKE@

AUTOMAKE_OPTIONS = foreign
ACLOCAL_AMFLAGS = -I ../../m4

SUBDIRS = include utils common kernel
if CCSP_WASM32
# the tests link with the library that this directory makes
SUBDIRS += . tests/wasm32
endif
EXTRALDFLAGS=@EXTRA_LDFLAGS@

# This odd workaround is necessary because we don't want to use libtool to
# build shared libraries -- we get automake to build us a static library, then
# use the same objects to build a shared library. (We used to be able to build
# shared libraries directly, but the automake maintainers appear to have
# decided that we shouldn't be allowed to do that any more.)

EXTRA_LIBRARIES = libccsp.a
if BUILD_SHARED
shared_libs = @LIBCCSP@
endif

# WebAssembly has its own versions of the files that depend on signals,
# threads and on reading the program's code.
if CCSP_WASM32
userproc_o = common/userproc_wasm32.o
bsyscalls_o = kernel/bsyscalls_wasm32.o
deadlock_o = kernel/deadlock_wasm32.o
wasmrt_o = common/occam_wasm_rt.o
else
userproc_o = common/userproc.o
bsyscalls_o = kernel/bsyscalls.o
deadlock_o = kernel/deadlock.o
wasmrt_o =
endif

libccsp_a_SOURCES =
libccsp_a_LIBADD = \
	common/dmem.o \
	common/dtrace.o \
	common/mobproc.o \
	common/rtsmain.o \
	common/timercal.o \
	$(userproc_o) \
	$(bsyscalls_o) \
	$(deadlock_o) \
	$(wasmrt_o) \
	kernel/dynproc.o \
	kernel/entry.o \
	kernel/sched.o \
	kernel/stats.o

if CCSP_AARCH64
libccsp_a_LIBADD += kernel/aarch64_cif.o
endif
if CCSP_X64
libccsp_a_LIBADD += kernel/x64_cif.o
endif
if CCSP_I386
libccsp_a_LIBADD += kernel/i386_cif.o
endif

pkgconfigdir = $(libdir)/pkgconfig
pkgconfig_DATA = ccsp-1.6.pc

all-local: libccsp.a $(shared_libs)

if BUILD_SHARED
@LIBCCSP@: libccsp.a
	$(CC) @SLINKFLAGS@ $(CFLAGS) $(EXTRALDFLAGS) -Wl,-Bsymbolic @SONAMEFLAGS@ -o @LIBCCSP@ $(libccsp_a_LIBADD) @LIBS@
endif

install-exec-local: libccsp.a $(shared_libs)
	$(mkinstalldirs) "$(DESTDIR)$(libdir)"
	$(INSTALL_DATA) libccsp.a "$(DESTDIR)$(libdir)/libccsp.a"
if BUILD_SHARED
	$(INSTALL_DATA) @LIBCCSP@ "$(DESTDIR)$(libdir)/@LIBCCSP@"
else
	rm -f "$(DESTDIR)$(libdir)/@LIBCCSP@"
endif

EXTRA_DIST = README INSTALL COPYRIGHT
DISTCLEANFILES = libccsp.a $(shared_libs)
