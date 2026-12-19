AC_INIT([libkrocif],[1.5],[kroc-bugs@kent.ac.uk])
AC_CONFIG_HEADERS([config.h])
AC_CANONICAL_TARGET

AM_INIT_AUTOMAKE

dnl Checks for programs.
AC_PROG_CC
OCCAM_C_DIALECT
AM_PROG_AS
AC_PROG_RANLIB
AC_CHECK_TOOL(AR,ar)
AC_PROG_MAKE_SET
AC_CHECK_TOOL(LD,ld)

AC_CHECK_HEADERS(stdlib.h string.h strings.h sys/ioctl.h sys/time.h sys/types.h sys/uio.h time.h unistd.h)

AC_ARG_ENABLE([mobiles], AS_HELP_STRING([--disable-mobiles],[disable MOBILE data types (default enabled)]), [enable_mobiles=$enableval], [enable_mobiles=yes])

KROC_PROG_KROC
KROC_CCSP_FLAGS

case "$host_os" in
cygwin*)
 build_shared="no"
 LIBKROCIF="krocif.dll"
 AC_DEFINE([NO_WEAK_SYMBOLS],1,[define if weak symbols are unsupported])
 ;;
*Darwin* | *darwin*)
 build_shared="no"
 LIBKROCIF="libkrocif.dylib"
 AC_DEFINE([TARGET_OS_DARWIN],1,[define if using Darwin])
 case "$host_cpu" in
  i386|i486|i586|i686|x86_64)
   dnl Disable automatic PIC usage on Apple's GCC for x86 only.
   CFLAGS="$CFLAGS -mdynamic-no-pic"
   ;;
 esac
 ;;
wasi*)
 dnl WebAssembly modules are linked statically.
 build_shared="no"
 LIBKROCIF="libkrocif.so"
 ;;
*)
 build_shared="yes"
 SLINKFLAGS="-shared"
 LIBKROCIF="libkrocif.so"
 SONAMEFLAGS="-Wl,-soname,$LIBKROCIF"
 ;;
esac

AC_SUBST(SLINKFLAGS)
AC_SUBST(LIBKROCIF)
AC_SUBST(SONAMEFLAGS)
AM_CONDITIONAL(BUILD_SHARED, [test "$build_shared" = "yes"])

dnl The objects also go into the shared library.
KROCIF_PIC_CFLAGS="-fPIC"

dnl WebAssembly: the program is driven by its host, which also owns the
dnl terminal; there are no signals, and no processes written in C (CIF).
krocif_wasm32=no
case "$host_cpu" in
wasm32)
 krocif_wasm32=yes
 AC_DEFINE([TARGET_CPU_WASM32],1,[define if WebAssembly (wasm32) target])
 dnl Position-independent code costs an indirection on every access to
 dnl static data, and there is no shared library to put it in.
 KROCIF_PIC_CFLAGS=""
 ;;
esac

AC_SUBST(KROCIF_PIC_CFLAGS)
AM_CONDITIONAL([KROCIF_WASM32], [test x$krocif_wasm32 = xyes])

dnl Checks for libraries.

AC_CONFIG_FILES([Makefile include/Makefile io/Makefile rts/Makefile support/Makefile])
AC_OUTPUT
