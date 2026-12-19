AC_INIT([course],[1.0],[kroc-bugs@kent.ac.uk])
AC_CANONICAL_TARGET

AM_INIT_AUTOMAKE

dnl Checks for programs.
OCCAM_OCCBUILD

OCCAM_PROVIDE(course.module shared_screen.module ss.module)

dnl For a WebAssembly target the modules name the files that they include
dnl without a directory (see Makefile.am).
AM_CONDITIONAL([COURSE_WASM32], [test "x$target_cpu" = xwasm32])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
