#!/bin/sh
#
#	run-tests.sh -- builds occam programs with known answers for the
#	WebAssembly target with the real driver, runs them and compares what
#	they print and how they end with the texts in expected/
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
usage: run-tests.sh [options] [TEST ...]

Builds and runs the tests listed in the file TESTS (all of them, or those
named).  The programs are those that the CG tests do not reach: the rarer
instructions and kernel entries, calls of C functions, call chains and
recursion deeper than the nesting of C calls, the run-time errors in every
error mode, and the instructions at the edges of their definitions.

A line of TESTS is
    name | sources | compiler options | driver options | inputs
where the first source is the program, further .occ files are modules it
uses and .c files are compiled with the C compiler of the target, which
finds the kernel's headers; "inputs" is "-" for one run that reads
nothing, or a list of words for one run each with that word as its
standard input.  The text compared with expected/NAME.txt is, for every
run, the standard output, the standard error and the exit status.  The
build must print nothing but the occam compiler's own warnings.

The expected texts are what the wasm32 target prints.  Where a native target
of this tree differs, the difference is one that is recorded for the port
(the address in an unlocated range error, the place where a floating-point
overflow is reported, the last place of some REAL results) or a defect of
that native back end.

options:
  --in-tree DIR    use the build tree DIR (its bin/occbuild and bin/razor,
                   its course library and its host program for node)
  --list           print the names of the tests and stop
  --keep           keep the build directory (its name is printed)
  --help           this text

environment:
  OCCBUILD         the occbuild command with its options, if neither
                   "occbuild --toolchain=kroc" nor --in-tree is right
  RAZOR            the driver, for its --cc, --cflags and --ccincpath
                   (default: razor)
  RAZOR_NODE       node (default: node), with --in-tree
  RUN_LIMIT        seconds a run may take (default: 60)
  BUILD_DIR        where to build (default: a new temporary directory)

The tools of an installed wasm32 toolchain have the target in their names:
without --in-tree, set both OCCBUILD and RAZOR, for example
    OCCBUILD="wasm32-unknown-wasi-occbuild --toolchain=kroc"
    RAZOR=wasm32-unknown-wasi-razor
END
}

here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../../../.." && pwd)
intree=
keep=no
list=no
names=
while [ $# -gt 0 ]; do
	case "$1" in
	--in-tree)
		intree=$2
		shift
		;;
	--list)
		list=yes
		;;
	--keep)
		keep=yes
		;;
	--help)
		usage
		exit 0
		;;
	-*)
		usage >&2
		exit 2
		;;
	*)
		names="$names $1"
		;;
	esac
	shift
done

field ()
{
	# field N LINE: the Nth field of a line of TESTS, without the blanks around it
	echo "$2" | cut -d'|' -f"$1" | sed 's/^[ 	]*//; s/[ 	]*$//'
}

if [ $list = yes ]; then
	grep -v '^[ 	]*#' "$here/TESTS" | grep '|' | cut -d'|' -f1 | sed 's/[ 	]*$//'
	exit 0
fi

if [ -n "$intree" ]; then
	intree=$(cd "$intree" && pwd) || exit 2
	: "${OCCBUILD:=$intree/bin/occbuild --in-tree $intree --toolchain=kroc --search $intree/examples/course/libsrc --search $top/examples/course/libsrc}"
	: "${RAZOR:=$intree/bin/razor --in-tree $intree}"
	if [ -z "$RAZOR_WASM_RUNNER" ] && [ -f "$intree/runtime/wasmhost/razor-node.mjs" ]; then
		RAZOR_WASM_RUNNER="${RAZOR_NODE:-node} $intree/runtime/wasmhost/razor-node.mjs"
		export RAZOR_WASM_RUNNER
	fi
fi
: "${OCCBUILD:=occbuild --toolchain=kroc}"
: "${RAZOR:=razor}"
: "${RUN_LIMIT:=60}"

if [ -n "$BUILD_DIR" ]; then
	mkdir -p "$BUILD_DIR" || exit 2
	build=$(cd "$BUILD_DIR" && pwd)
else
	build=$(mktemp -d "${TMPDIR:-/tmp}/wasm32-occam.XXXXXX") || exit 2
fi

run_limited ()
{
	# run_limited INPUT OUTPUT ERRORS PROGRAM: the exit status is the program's,
	# or 124 if it had to be stopped
	"$4" < "$1" > "$2" 2> "$3" &
	rl_pid=$!
	( sleep "$RUN_LIMIT"; kill -9 $rl_pid ) > /dev/null 2>&1 &
	rl_dog=$!
	wait $rl_pid 2> /dev/null
	rl_status=$?
	if kill $rl_dog 2> /dev/null; then
		wait $rl_dog 2> /dev/null
	else
		rl_status=124
	fi
	return $rl_status
}

one_test ()
{
	# one_test LINE: prints nothing and returns 0 if the test passes
	t_name=$(field 1 "$1")
	t_sources=$(field 2 "$1")
	t_copts=$(field 3 "$1")
	t_ropts=$(field 4 "$1")
	t_inputs=$(field 5 "$1")
	t_dir=$build/$t_name
	rm -rf "$t_dir"
	mkdir -p "$t_dir" || return 1
	cd "$t_dir" || return 1
	t_prog=
	t_objs=
	: > build.log
	for s in $t_sources; do
		cp "$here/$s" . || return 1
		case "$s" in
		*.c)
			# shellcheck disable=SC2046
			$($RAZOR --cc) $($RAZOR --cflags) $($RAZOR --ccincpath) -c "$s" -o "${s%.c}.o" >> build.log 2>&1 || { echo "$t_name: $s not compiled (see $t_dir/build.log)"; return 1; }
			t_objs="$t_objs ${s%.c}.o"
			;;
		*)
			if [ -z "$t_prog" ]; then
				t_prog=${s%.occ}
			else
				$OCCBUILD ${t_copts:+--occ21-opts "$t_copts"} ${t_ropts:+--razor-opts "$t_ropts"} --object "$s" >> build.log 2>&1 || { echo "$t_name: $s not compiled (see $t_dir/build.log)"; return 1; }
				t_objs="$t_objs ${s%.occ}.o"
			fi
			;;
		esac
	done
	# shellcheck disable=SC2086
	$OCCBUILD ${t_copts:+--occ21-opts "$t_copts"} ${t_ropts:+--razor-opts "$t_ropts"} --program "$t_prog.occ" $t_objs >> build.log 2>&1 || { echo "$t_name: not built (see $t_dir/build.log)"; return 1; }
	if grep -v '^Warning-occ21' build.log | grep -v '^[^ :]*: warning: disabling run-time checks$' | grep -i 'warning' > diagnostics.txt; then
		echo "$t_name: the build printed $(grep -c '' diagnostics.txt) diagnostics (see $t_dir/diagnostics.txt)"
		return 1
	fi
	: > transcript.txt
	for i in $t_inputs; do
		if [ "$i" = "-" ]; then
			: > input.txt
		else
			printf '%s' "$i" > input.txt
			echo "=== input $i" >> transcript.txt
		fi
		run_limited input.txt stdout.txt stderr.txt "./$t_prog"
		t_status=$?
		{
			echo "--- stdout"
			cat stdout.txt
			echo "--- stderr"
			cat stderr.txt
			echo "--- status $t_status"
		} >> transcript.txt
	done
	if cmp -s transcript.txt "$here/expected/$t_name.txt"; then
		return 0
	fi
	if [ ! -f "$here/expected/$t_name.txt" ]; then
		echo "$t_name: there is no expected/$t_name.txt"
		return 1
	fi
	echo "$t_name: not as expected:"
	diff "$here/expected/$t_name.txt" transcript.txt | sed -n '1,20s/^/    /p'
	return 1
}

passed=0
failed=0
failures=
tab=$(printf '\t')
while IFS= read -r line; do
	case "$line" in
	"#"*|"$tab#"*|"")
		continue
		;;
	esac
	name=$(field 1 "$line")
	if [ -n "$names" ]; then
		case " $names " in
		*" $name "*)
			;;
		*)
			continue
			;;
		esac
	fi
	if (one_test "$line") < /dev/null; then
		passed=$((passed + 1))
		echo "$name: ok"
	else
		failed=$((failed + 1))
		failures="$failures $name"
	fi
done < "$here/TESTS"

if [ $keep = yes ] || [ -n "$BUILD_DIR" ]; then
	echo "build directory: $build"
else
	rm -rf "$build"
fi
echo "$passed passed, $failed failed"
if [ $failed -ne 0 ] || [ $passed -eq 0 ]; then
	echo "FAILED:$failures"
	exit 1
fi
echo "PASSED"
exit 0
