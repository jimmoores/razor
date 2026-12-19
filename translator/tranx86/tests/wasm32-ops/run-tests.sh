#!/bin/sh
#
#	run-tests.sh -- builds and runs the unit tests of occam_wasm_ops.h
#	(runtime/ccsp/include), the semantics of the ETC instructions for
#	the WebAssembly back end of tranx86
#	Copyright (C) 2026 The Razor developers
#
#	This program is free software; you can redistribute it and/or modify
#	it under the terms of the GNU General Public License as published by
#	the Free Software Foundation; either version 2 of the License, or
#	(at your option) any later version.
#
#	This program is distributed in the hope that it will be useful,
#	but WITHOUT ANY WARRANTY; without even the implied warranty of
#	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#	GNU General Public License for more details.
#
#	You should have received a copy of the GNU General Public License
#	along with this program; if not, write to the Free Software
#	Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
#

usage ()
{
	cat <<'END'
usage: run-tests.sh [options]

Builds the test program (ops-test.c and what it needs) and runs it:
  - for wasm32 with the wasi-sdk compiler, run under node;
  - for this machine with the native compiler;
each at -O0 and at -O2, with and without -fno-strict-aliasing, and with the
header in each of three configurations:
  default   as the translator uses it
  nochecks  -DOCC_NO_CHECKS (tranx86 -n)
  strict    -DOCC_CHECK_CSNGL -DOCC_FP_CHECK_MASK=0x1d
and once more per configuration for this machine with the sanitizers for
undefined behaviour and for addresses.  softfp.c, which the tests take for
the truth about floating point, is itself compared with the floating point
of this machine (softfp-test.c).  Everything is compiled with
-Wall -Wextra -Werror.  Prints the summary per instruction of one run, one
line per build, and PASSED or FAILED; the exit status is 0 only for PASSED.

options:
  --quick          a tenth of the random cases
  --native-only    no wasm32 builds
  --wasm-only      no native builds
  --no-sanitizers  no sanitizer builds
  --macros FILE    also write the names of the macros the header defines
                   to FILE, one per line
  --keep           keep the build directory (its name is printed)
  --help           this text

environment:
  WASI_SDK_PATH    where wasi-sdk is (for bin/wasm32-wasip1-clang)
  WASM_CC          the compiler for wasm32, if it is somewhere else
  CC               the native compiler (default: cc)
  RAZOR_NODE       node (default: node)
  JOBS             builds running at a time (default: 4)
  BUILD_DIR        where to build (default: a new temporary directory)
END
}

#{{{  options and tools
quick=0
do_native=1
do_wasm=1
do_sanitizers=1
keep=0
macros=

while [ $# -gt 0 ]; do
	case "$1" in
	--quick)		quick=1 ;;
	--native-only)		do_wasm=0 ;;
	--wasm-only)		do_native=0; do_sanitizers=0 ;;
	--no-sanitizers)	do_sanitizers=0 ;;
	--macros)		shift; macros=$1 ;;
	--keep)			keep=1 ;;
	--help | -h)		usage; exit 0 ;;
	*)			usage >&2; exit 2 ;;
	esac
	shift
done

here=`dirname "$0"`
here=`cd "$here" && pwd` || exit 2
top=`cd "$here/../../../.." && pwd` || exit 2
include=$top/runtime/ccsp/include
header=$include/occam_wasm_ops.h
tvm=$top/tvm/libtvm

: ${CC:=cc}
: ${RAZOR_NODE:=node}
: ${JOBS:=4}
if [ -z "$WASM_CC" ]; then
	if [ -n "$WASI_SDK_PATH" ]; then
		WASM_CC=$WASI_SDK_PATH/bin/wasm32-wasip1-clang
	else
		WASM_CC=wasm32-wasip1-clang
	fi
fi

if [ ! -f "$header" ]; then
	echo "run-tests.sh: no $header" >&2
	exit 2
fi
if [ $do_wasm = 1 ]; then
	if ! command -v "$WASM_CC" > /dev/null 2>&1; then
		echo "run-tests.sh: no compiler for wasm32 ($WASM_CC): set WASI_SDK_PATH or WASM_CC, or use --native-only" >&2
		exit 2
	fi
	if ! command -v "$RAZOR_NODE" > /dev/null 2>&1; then
		echo "run-tests.sh: no node ($RAZOR_NODE): set RAZOR_NODE, or use --native-only" >&2
		exit 2
	fi
fi

if [ $quick = 1 ]; then
	counts="2000 200000"
	softfp_count=20000
else
	counts="20000 2000000"
	softfp_count=200000
fi

if [ -z "$BUILD_DIR" ]; then
	BUILD_DIR=`mktemp -d "${TMPDIR:-/tmp}/wasm32-ops.XXXXXX"` || exit 2
	made_build_dir=1
else
	mkdir -p "$BUILD_DIR" || exit 2
	made_build_dir=0
fi
#}}}
#{{{  the macros the header defines
#
#	Everything it defines for others to use starts with OCC_; OCC_OPS_ is
#	its own.
#
all_macros ()
{
	sed -n 's/^#[ 	]*define[ 	][ 	]*\(OCC_[A-Za-z0-9_]*\).*/\1/p' "$header" | grep -v '^OCC_OPS_' | sort -u
}

# those written like a function, one per instruction (the two that translate addresses are not instructions)
instruction_macros ()
{
	sed -n 's/^#[ 	]*define[ 	][ 	]*\(OCC_[A-Za-z0-9_]*\)(.*/\1/p' "$header" \
		| grep -v -e '^OCC_OPS_' -e '^OCC_ADDR_TO_PTR$' -e '^OCC_PTR_TO_ADDR$' | sort -u
}

if [ -n "$macros" ]; then
	all_macros > "$macros" || exit 2
fi
#}}}
#{{{  one build: compile, link, run
#
#	build NAME TARGET FLAGS...
#	TARGET is wasm, native or sanitize for the test program, softfp for
#	softfp-test.c; FLAGS are the optimisation and the configuration of
#	the header.  Everything goes to $BUILD_DIR/NAME, what the program
#	prints to .../log, and "ok" to .../status if it passed.
#
build ()
{
	name=$1
	target=$2
	shift 2
	dir=$BUILD_DIR/$name
	rm -rf "$dir"
	mkdir -p "$dir" || return 1
	(
		warn="-std=gnu17 -Wall -Wextra -Werror"
		quiet="-std=gnu17 -w -O1 -fwrapv"
		case $target in
		wasm)
			cc=$WASM_CC
			extra=
			link=
			;;
		native | softfp)
			cc=$CC
			extra="-ffp-contract=off"
			link=
			;;
		sanitize)
			cc=$CC
			extra="-ffp-contract=off -g -fsanitize=undefined,float-cast-overflow,address -fno-sanitize-recover=all -fno-omit-frame-pointer"
			link="-fsanitize=undefined,float-cast-overflow,address"
			;;
		esac
		if [ $target = softfp ]; then
			# the reference for the floating point against this machine's own
			"$cc" $warn $extra "$@" -I"$here" -o "$dir/softfp-test" "$here/softfp-test.c" "$here/softfp.c" -lm || exit 1
			"$dir/softfp-test" $softfp_count > "$dir/log" 2>&1 || exit 1
			echo ok > "$dir/status"
			exit 0
		fi
		objects=
		for f in softfp model ops-test; do
			"$cc" $warn $extra "$@" -I"$include" -I"$here" -c "$here/$f.c" -o "$dir/$f.o" || exit 1
			objects="$objects $dir/$f.o"
		done
		if [ -f "$tvm/ins_sec.c" ]; then
			# the Transterpreter's instructions, as a further opinion: they are not ours to make free of warnings,
			# and they rely on signed arithmetic that wraps
			"$cc" $warn $extra "$@" -DWITH_TVM -DTVM_INTERNALS -I"$here/tvm-config" -I"$tvm" -I"$here" \
				-c "$here/tvm-check.c" -o "$dir/tvm-check.o" || exit 1
			objects="$objects $dir/tvm-check.o"
			for f in ins_sec ins_t800 ins_t9000 ins_float; do
				"$cc" $quiet -DTVM_INTERNALS -I"$here/tvm-config" -I"$tvm" -c "$tvm/$f.c" -o "$dir/tvm-$f.o" || exit 1
				objects="$objects $dir/tvm-$f.o"
			done
		else
			"$cc" $warn $extra "$@" -I"$here" -c "$here/tvm-check.c" -o "$dir/tvm-check.o" || exit 1
			objects="$objects $dir/tvm-check.o"
		fi
		if [ $target = wasm ]; then
			"$cc" -o "$dir/ops-test.wasm" $objects -lm || exit 1
			"$RAZOR_NODE" --no-warnings "$here/run-wasm.mjs" "$dir/ops-test.wasm" $counts > "$dir/log" 2>&1 || exit 1
		else
			"$cc" $link -o "$dir/ops-test" $objects -lm || exit 1
			"$dir/ops-test" $counts > "$dir/log" 2>&1 || exit 1
		fi
		echo ok > "$dir/status"
	) > "$dir/build.log" 2>&1
}
#}}}
#{{{  all the builds, $JOBS at a time
names=
running=0

start ()
{
	names="$names $1"
	build "$@" &
	running=`expr $running + 1`
	if [ $running -ge $JOBS ]; then
		wait
		running=0
	fi
}

for config in default nochecks strict; do
	case $config in
	default)	cflags= ;;
	nochecks)	cflags="-DOCC_NO_CHECKS=1" ;;
	strict)		cflags="-DOCC_CHECK_CSNGL -DOCC_FP_CHECK_MASK=0x1d" ;;
	esac
	for opt in O2 O0; do
		for alias in strict-aliasing no-strict-aliasing; do
			if [ $do_wasm = 1 ]; then
				start wasm32-$opt-$alias-$config wasm -$opt -f$alias $cflags
			fi
			if [ $do_native = 1 ]; then
				start native-$opt-$alias-$config native -$opt -f$alias $cflags
			fi
		done
	done
	if [ $do_sanitizers = 1 ]; then
		start native-sanitizers-$config sanitize -O1 $cflags
	fi
done
if [ $do_native = 1 ]; then
	start native-softfp softfp -O1
fi
wait
#}}}
#{{{  report
failed=0
first=
for name in $names; do
	if [ -z "$first" ] && [ $name != native-softfp ] && [ -f "$BUILD_DIR/$name/log" ]; then
		first=$name
	fi
done

if [ -n "$first" ]; then
	echo "summary of $first:"
	echo
	sed -e '/^PASSED$/d' -e '/^FAILED$/d' "$BUILD_DIR/$first/log"
	echo

	# every instruction the header defines must have been run
	instruction_macros > "$BUILD_DIR/defined"
	echo OCC_LOCALS >> "$BUILD_DIR/defined"
	missing=
	for m in `cat "$BUILD_DIR/defined"`; do
		if ! awk -v m="$m" '$1 == m && $2 > 0 { found = 1 } END { exit !found }' "$BUILD_DIR/$first/log"; then
			missing="$missing $m"
		fi
	done
	n=`wc -l < "$BUILD_DIR/defined" | tr -d ' '`
	if [ -n "$missing" ]; then
		echo "FAILED: defined by the header but not tested:$missing"
		failed=1
	else
		echo "all $n macros that the header defines for instructions (and OCC_LOCALS) were tested"
	fi
	echo
fi

for name in $names; do
	dir=$BUILD_DIR/$name
	if [ -f "$dir/status" ] && [ $name = native-softfp ]; then
		total=`awk '$1 == "softfp" { for (i = 2; i <= NF; i++) if ($i == "cases") n += $(i - 1) } END { print n }' "$dir/log"`
		echo "PASSED  $name: softfp.c agrees with the floating point of this machine in $total cases"
	elif [ -f "$dir/status" ]; then
		total=`awk '$1 == "(all" && $2 == "instructions)" { print $3 }' "$dir/log"`
		sequences=`awk '$3 == "(all" && $4 == "sequences)" { print $1 }' "$dir/log"`
		echo "PASSED  $name: $total cases of instructions, $sequences of sequences"
	else
		failed=1
		echo "FAILED  $name:"
		if [ -f "$dir/log" ]; then
			grep -e '^FAILED' -e 'runtime error' -e 'ERROR: AddressSanitizer' "$dir/log" | sed -e 's/^/        /' | sed -n '1,12p'
			keep=1
		fi
		sed -e 's/^/        /' "$dir/build.log" | sed -n '1,20p'
	fi
done
echo

if [ $keep = 1 ] || [ $made_build_dir = 0 ]; then
	echo "build directory: $BUILD_DIR"
else
	rm -rf "$BUILD_DIR"
fi

if [ $failed = 0 ] && [ -n "$names" ]; then
	echo PASSED
	exit 0
fi
echo FAILED
exit 1
#}}}
