## -*- makefile -*-
##
## Process this file with automake to produce Makefile.in
##
## $Source:$
##
## $Id:$
##

VPATH = @srcdir@
AM_CPPFLAGS = -I.
DEFS=@DEFS@ @ARCH_DEFS@ @KROC_CCSP_CINCPATH@
EXTRALDFLAGS=@ARCH_DEFS@

AUTOMAKE_OPTIONS=foreign
ACLOCAL_AMFLAGS = -I ../../m4

EXTRA_DIST = \
	example.tdef \
	etcwasmobj.c \
	abi-version \
	tests/wasm32-ops/run-tests.sh \
	tests/wasm32-ops/run-wasm.mjs \
	tests/wasm32-ops/ops-test.c \
	tests/wasm32-ops/ops-test.h \
	tests/wasm32-ops/ops-idioms.h \
	tests/wasm32-ops/model.c \
	tests/wasm32-ops/softfp.c \
	tests/wasm32-ops/softfp.h \
	tests/wasm32-ops/softfp-test.c \
	tests/wasm32-ops/tvm-check.c \
	tests/wasm32-ops/tvm-config/tvm_config.h \
	tests/wasm32-occam/TESTS \
	tests/wasm32-occam/add-mostneg.occ \
	tests/wasm32-occam/asm-ops.occ \
	tests/wasm32-occam/asm-ops2.occ \
	tests/wasm32-occam/bit-predefines.occ \
	tests/wasm32-occam/call-chain.occ \
	tests/wasm32-occam/ccalls-c.c \
	tests/wasm32-occam/ccalls.occ \
	tests/wasm32-occam/dma-capable.occ \
	tests/wasm32-occam/edges.occ \
	tests/wasm32-occam/errors.occ \
	tests/wasm32-occam/expected/add-mostneg.txt \
	tests/wasm32-occam/expected/asm-ops.txt \
	tests/wasm32-occam/expected/asm-ops2.txt \
	tests/wasm32-occam/expected/bit-predefines.txt \
	tests/wasm32-occam/expected/call-chain.txt \
	tests/wasm32-occam/expected/ccalls.txt \
	tests/wasm32-occam/expected/dma-capable.txt \
	tests/wasm32-occam/expected/edges-debug.txt \
	tests/wasm32-occam/expected/edges.txt \
	tests/wasm32-occam/expected/errors-debug-stop.txt \
	tests/wasm32-occam/expected/errors-debug.txt \
	tests/wasm32-occam/expected/errors-nochecks.txt \
	tests/wasm32-occam/expected/errors-stop.txt \
	tests/wasm32-occam/expected/errors.txt \
	tests/wasm32-occam/expected/extended-output.txt \
	tests/wasm32-occam/expected/externals.txt \
	tests/wasm32-occam/expected/fp-overflow-debug.txt \
	tests/wasm32-occam/expected/fp-overflow.txt \
	tests/wasm32-occam/expected/killcall.txt \
	tests/wasm32-occam/expected/predefines-runtime.txt \
	tests/wasm32-occam/expected/predefines.txt \
	tests/wasm32-occam/expected/priority.txt \
	tests/wasm32-occam/expected/recursion.txt \
	tests/wasm32-occam/expected/release-process.txt \
	tests/wasm32-occam/expected/second-names-use.txt \
	tests/wasm32-occam/expected/second-names.txt \
	tests/wasm32-occam/expected/shared-claim.txt \
	tests/wasm32-occam/expected/stack-four-deep-debug.txt \
	tests/wasm32-occam/expected/stack-four-deep.txt \
	tests/wasm32-occam/expected/suspend-params.txt \
	tests/wasm32-occam/extended-output.occ \
	tests/wasm32-occam/externals-c.c \
	tests/wasm32-occam/externals.occ \
	tests/wasm32-occam/fp-overflow.occ \
	tests/wasm32-occam/killcall.occ \
	tests/wasm32-occam/predefines-runtime.occ \
	tests/wasm32-occam/predefines.occ \
	tests/wasm32-occam/priority.occ \
	tests/wasm32-occam/recursion.occ \
	tests/wasm32-occam/release-process.occ \
	tests/wasm32-occam/run-tests.sh \
	tests/wasm32-occam/second-names-lib.occ \
	tests/wasm32-occam/second-names-use.occ \
	tests/wasm32-occam/second-names.occ \
	tests/wasm32-occam/shared-claim.occ \
	tests/wasm32-occam/stack-four-deep.occ \
	tests/wasm32-occam/suspend-params.occ

bin_PROGRAMS = tranx86

# Sources are all kept in libraries in sub-directories
tranx86_SOURCES = main.c structs.h tceread.c tceread.h netcread.c netcread.h machine.h main.h support.h support.c \
	transputer.h tcoff.h trancomm.h etcdump.h etcdump.c etcrtl.h etcrtl.c tstack.h tstack.c intel.h \
	postmortem.h rtlops.h rtldump.h rtldump.c rtlops.c regcolour.h regcolour.c asm386.h \
	asm386.c optimise.c optimise.h elf.h elf.c cpuid.h cpuid.c tstate.h tstate.c etcops.h \
	etcops.c stubtable.h stubtable.c archdef.h arch386.h arch386.c mips.h archmips.h archmips.c \
	asmmips.h asmmips.c mips.h tcedump.c tcedump.h sparc.h archsparc.h archsparc.c asmsparc.h asmsparc.c \
	ppc.h archppc.h archppc.c asmppc.h asmppc.c archx64.h archx64.c archaarch64.h archaarch64.c kif.c kif.h \
	etcwasm.h etcwasm.c wasmobj.h wasmobj.c
tranx86_LDFLAGS = $(EXTRALDFLAGS)

include_HEADERS = 

