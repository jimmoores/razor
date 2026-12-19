## Process this file with automake to produce Makefile.in

@SET_MAKE@

AUTOMAKE_OPTIONS = foreign subdir-objects no-dependencies
ACLOCAL_AMFLAGS = -I ../../m4

RAZOR=@RAZOR@
ILIBR=@ILIBR@

DEFS = -I$(srcdir)/include @DEFS@ @KROC_CCSP_CFLAGS@ @KROC_CCSP_CINCPATH@ @KROCIF_PIC_CFLAGS@
EXTRALDFLAGS = @KROC_CCSP_LDFLAGS@ @KROC_CCSP_LIBPATH@

SUBDIRS = include

noinst_LIBRARIES = libkrocif.a
if BUILD_SHARED
shared_libs = @LIBKROCIF@
endif

# A WebAssembly program is driven by its host, which also owns the
# terminal: there are no signals to catch, no terminal modes to change and
# no processes written in C.  What starts the program is not in the
# library there (see below).
if KROCIF_WASM32
rts_sources = \
	rts/occam_entry.c \
	rts/userproc_wasm32.c

# The library is part of every program, and so are the names of its source
# files where it has them for a message (assert): without the directory
# that they were compiled from.
AM_CFLAGS = -fmacro-prefix-map=$(srcdir)/=
else
rts_sources = \
	rts/cif.c \
	rts/occam_entry.c \
	rts/rtsmain.c \
	rts/tty.c \
	rts/userproc.c
endif

libkrocif_a_SOURCES = \
	io/io.c \
	io/input.occ \
	io/output.occ \
	$(rts_sources) \
	support/spinterf.c \
	support/spunix.c

EXTRA_DIST = rts/rtsmain_wasm32.c

all-local: libkrocif.a $(shared_libs) rts/rtsmain.o

if KROCIF_WASM32
# The functions that a WebAssembly module exports to its host, and its
# main ().  The driver links this object into every program by name, as it
# does with rtsmain.o elsewhere: the linker keeps exported functions only
# from the objects it is given, and nothing refers to these.
rts/rtsmain.o: $(srcdir)/rts/rtsmain_wasm32.c
	$(COMPILE) -c -o $@ $(srcdir)/rts/rtsmain_wasm32.c
endif

if BUILD_SHARED
@LIBKROCIF@: $(libkrocif_a_OBJECTS)
	$(CC) @SLINKFLAGS@ $(CFLAGS) $(EXTRALDFLAGS) -Wl,-Bsymbolic @SONAMEFLAGS@ -lccsp -o @LIBKROCIF@ $(libkrocif_a_OBJECTS)
endif

install-exec-local: libkrocif.a $(shared_libs) rts/rtsmain.o
	$(mkinstalldirs) "$(DESTDIR)$(libdir)"
	$(INSTALL_DATA) libkrocif.a "$(DESTDIR)$(libdir)/libkrocif.a"
	$(INSTALL_DATA) rts/rtsmain.o "$(DESTDIR)$(libdir)/rtsmain.o"
if BUILD_SHARED
	$(INSTALL_DATA) @LIBKROCIF@ "$(DESTDIR)$(libdir)/@LIBKROCIF@"
else
	rm -f "$(DESTDIR)$(libdir)/@LIBKROCIF@"
endif

CLEANFILES = libkrocif.a $(shared_libs) *~ io/*.o rts/*.o support/*.o

SUFFIXES=.occ

.occ.o:
	$(RAZOR) $(RAZOROPTS) -c -v -o $@ $<
