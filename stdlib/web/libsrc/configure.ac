AC_INIT([web],[0.1],[https://github.com/jimmoores/razor/issues])
AC_CANONICAL_TARGET

AM_INIT_AUTOMAKE

dnl Checks for programs.
AC_PROG_CC
AC_PROG_MKDIR_P
OCCAM_OCCBUILD

CFLAGS="$CFLAGS $OCCBUILD_CFLAGS"

build_web=yes
build_webraster=yes
build_sdlcompat=yes

dnl The libraries are the occam side of the page that a WebAssembly program
dnl runs in (the other side is runtime/wasmhost/razor-plugin-web.js): there
dnl is nothing to build them on for another target.
AC_MSG_CHECKING([whether the target has a web page])
case "$host_cpu" in
  wasm32)
    ;;
  *)
    build_web=no
    ;;
esac
AC_MSG_RESULT($build_web)

dnl webraster is the raster display on a canvas.
OCCAM_INCLUDE([raster.module], , [build_webraster=no])
if test $build_web = no; then
  build_webraster=no
fi

dnl Programs written for the SDL raster display use it under the names
dnl sdlraster and miniraster, and through the compatibility layer of the SDL
dnl library, which is built from that library's own sources.
sdlraster_srcdir="$srcdir/../../../contrib/sdlraster/libsrc"
AC_MSG_CHECKING([for the sdlraster compatibility layer])
if test $build_webraster = yes && test -f "$sdlraster_srcdir/sdlrcompat.occ"; then
  :
else
  build_sdlcompat=no
fi
AC_MSG_RESULT($build_sdlcompat)

AM_CONDITIONAL([BUILD_WEB], [test $build_web = yes])
AM_CONDITIONAL([BUILD_WEBRASTER], [test $build_webraster = yes])
AM_CONDITIONAL([BUILD_SDLCOMPAT], [test $build_sdlcompat = yes])

OCCAM_PROVIDE(dom.module, , none, [test $build_web = yes])
OCCAM_PROVIDE(canvas.module webterm.module, , dom.module, [test $build_web = yes])
OCCAM_PROVIDE(webraster.module, , raster.module canvas.module, [test $build_webraster = yes])
OCCAM_PROVIDE(sdlraster.module, , webraster.module, [test $build_sdlcompat = yes])
OCCAM_PROVIDE(miniraster.module, , sdlraster.module, [test $build_sdlcompat = yes])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
