AC_INIT([wasm32-tests],[1.0],[https://github.com/jimmoores/razor/issues])
AC_CANONICAL_TARGET

AM_INIT_AUTOMAKE

dnl Checks for programs.
AC_PROG_MAKE_SET
AC_PROG_CC
OCCAM_OCCBUILD

run_wasm32_tests=yes

dnl These tests are for programs of the WebAssembly target, run by node.
if test "x$host_cpu" != xwasm32; then
  run_wasm32_tests=no
fi

dnl Checks for occam modules.
OCCAM_INCLUDE([course.module hostio.module], ,
              [run_wasm32_tests=no])

dnl The tests are Python programs.
AC_ARG_VAR([PYTHON3], [Python interpreter (version 3) that runs the tests])
AC_PATH_PROGS([PYTHON3], [python3 python], [no])
if test "x$PYTHON3" = xno; then
  run_wasm32_tests=no
fi

dnl What runs the programs: node (as for the launcher scripts of the driver:
dnl RAZOR_NODE at "make check" time takes precedence), and wasmtime when
dnl there is one.  The browser is found when the tests run (CHROME).
AC_ARG_VAR([NODE], [node, which runs WebAssembly programs])
AC_PATH_PROG([NODE], [node], [no])
AC_ARG_VAR([WASMTIME], [wasmtime, to run programs as plain WASI commands as well (optional)])
AC_PATH_PROG([WASMTIME], [wasmtime], [no])

AC_MSG_CHECKING([whether to run the tests of the WebAssembly target])
AC_MSG_RESULT($run_wasm32_tests)
AM_CONDITIONAL([RUN_WASM32_TESTS], [test $run_wasm32_tests = yes])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
