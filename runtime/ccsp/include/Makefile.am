## Process this file with automake to produce Makefile.in

AUTOMAKE_OPTIONS=foreign

SCHED_SOURCE = $(top_srcdir)/kernel/sched.c
MAKE_HEADER = $(top_srcdir)/utils/make-header.py

SUBDIRS = arch i386 aarch64 x64 wasm32

razorincludedir = $(includedir)/razor

# Provided public headers.
razorinclude_HEADERS = \
	ccsp.h \
	ccsp_cif.h \
	ccsp_config.h \
	ccsp_consts.h \
	ccsp_if.h \
	ccsp_pony.h \
	ccsp_stats.h \
	ccsp_timer.h \
	dmem_if.h \
	kiface.h \
	mobile_types.h \
	mobproc.h \
	mwsync.h \
	process_desc.h \
	typedesc.h \
	ukcthreads_types.h

# The interface between the kernel and the code generated for WebAssembly.
if CCSP_WASM32
razorinclude_HEADERS += \
	ccsp_wasm.h \
	occam_wasm.h \
	occam_wasm_ops.h
endif

# Provided private headers.
noinst_HEADERS = \
	bsyscalls_if.h \
	compiler.h \
	deadlock.h \
	debug.h \
	debug_defs.h \
	dtrace.h \
	dynproc.h \
	inlining.h \
	kernel.h \
	mws_sync.h \
	rts.h \
	sched_consts.h \
	sched_types.h

# Generated public headers.
nodist_razorinclude_HEADERS = \
	ccsp_cif_stubs.h \
	kitable.h

# Generated private headers.
gen_headers = \
	$(nodist_razorinclude_HEADERS) \
	calltable.h

all-local: $(gen_headers)

kitable.h: $(SCHED_SOURCE) $(MAKE_HEADER)
	python3 $(MAKE_HEADER) --kitable kitable.h $(top_builddir)/config.h $(SCHED_SOURCE)

calltable.h: $(SCHED_SOURCE) $(MAKE_HEADER)
	python3 $(MAKE_HEADER) --calltable calltable.h $(top_builddir)/config.h $(SCHED_SOURCE)

ccsp_cif_stubs.h: $(SCHED_SOURCE) $(MAKE_HEADER)
	python3 $(MAKE_HEADER) --cif ccsp_cif_stubs.h $(top_builddir)/config.h $(SCHED_SOURCE)

CLEANFILES = $(gen_headers)
