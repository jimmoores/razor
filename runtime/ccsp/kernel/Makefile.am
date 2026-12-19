## Process this file with automake to produce Makefile.in

@SET_MAKE@
AM_CPPFLAGS = -I@srcdir@/../include

noinst_LIBRARIES=libkernel.a

AUTOMAKE_OPTIONS=foreign

DEFS=@DEFS@ @EXTRA_DEFS@ -Wall @CCSP_PIC_CFLAGS@

# WebAssembly has no threads to run blocking calls on, and a program
# there cannot read its own code to say where it deadlocked.
if CCSP_WASM32
arch_sources = bsyscalls_wasm32.c deadlock_wasm32.c
# The kernel is part of every program, and so are the names of its source
# files that it has for its messages (__FILE__): without the directory
# that they were compiled from.
AM_CFLAGS = -fmacro-prefix-map=$(srcdir)/=
else
arch_sources = bsyscalls.c deadlock.c
endif

libkernel_a_SOURCES = $(arch_sources) dynproc.c entry.c sched.c stats.c
if CCSP_AARCH64
libkernel_a_SOURCES += aarch64_cif.S
endif
if CCSP_X64
libkernel_a_SOURCES += x64_cif.S
endif
if CCSP_I386
libkernel_a_SOURCES += i386_cif.S
endif

