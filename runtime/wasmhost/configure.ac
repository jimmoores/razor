AC_INIT([razor-wasmhost],[1.6.1-pre0],[https://github.com/jimmoores/razor/issues])

AM_INIT_AUTOMAKE

AC_PROG_MAKE_SET
AC_PROG_LN_S

dnl "make check" runs the host's own tests, with node; their stand-in for a
dnl compiled program is built with the target's C compiler, which the
dnl top-level configure script names.
AC_ARG_VAR([NODE], [node, to run the tests of "make check" with])
AC_PATH_PROG([NODE], [node], [no])
AC_ARG_VAR([TARGET_CC], [C compiler for wasm32, for the tests of "make check"])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
