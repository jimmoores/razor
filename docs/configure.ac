AC_INIT([kroc-doc],[1.5],[kroc-bugs@kent.ac.uk])
AC_CANONICAL_TARGET

AM_INIT_AUTOMAKE

AC_PROG_MAKE_SET
OCCAM_ENABLE_OCCAMDOC
OCCAM_OCCAMDOC

dnl The library for web pages (stdlib/web) is built for WebAssembly only:
dnl the API documentation has its pages when that is the target.
AM_CONDITIONAL([DOC_WEB], [test "$target_cpu" = wasm32])
dnl The API documentation of a build for another machine is installed under
dnl a name of its own (like its libraries), so that it can share a prefix
dnl with a native installation: KROC_TARGET_PREFIX is empty natively.
OCCAM_TARGET_PREFIX

AC_CONFIG_FILES([Makefile sc/Makefile lib/Makefile api/Makefile])
AC_OUTPUT
