## Process this file with automake to produce Makefile.in

@SET_MAKE@
AM_CPPFLAGS = -I@srcdir@/../include

noinst_LIBRARIES=libcommon.a

AUTOMAKE_OPTIONS=foreign

DEFS=@DEFS@ @EXTRA_DEFS@ -Wall @CCSP_PIC_CFLAGS@

EXTRA_DIST = \
	nmem.c

# WebAssembly has no signals, no pipes and one thread; and its code can call
# the instructions of occam_wasm_ops.h as functions.
if CCSP_WASM32
arch_sources = userproc_wasm32.c occam_wasm_rt.c
else
arch_sources = userproc.c
endif

libcommon_a_SOURCES=dmem.c $(arch_sources) rtsmain.c mobproc.c dtrace.c timercal.c

