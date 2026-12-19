AC_INIT([cgtests],[1.3],[kroc-bugs@kent.ac.uk])
AC_CANONICAL_TARGET

AM_INIT_AUTOMAKE

dnl Checks for programs.
OCCAM_OCCBUILD

dnl For a WebAssembly target "make check" does not go by the exit status of a
dnl test alone: it counts the checks the test reports (see check-count).
AM_CONDITIONAL([CGTESTS_CHECK_COUNTS], [test "x$host_cpu" = xwasm32])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
