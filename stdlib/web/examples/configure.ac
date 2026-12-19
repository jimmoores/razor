AC_INIT([web-examples],[0.1],[https://github.com/jimmoores/razor/issues])
AC_CANONICAL_TARGET

AM_INIT_AUTOMAKE

dnl Checks for programs.
OCCAM_OCCBUILD

dnl The checks drive the programs under node and in a browser.
AC_ARG_VAR([NODE], [node, to check the examples with (make check)])
AC_PATH_PROG([NODE], [node], [no])
AM_CONDITIONAL([WEB_HAVE_NODE], [test "x$NODE" != xno])

build_web_examples=yes
build_webraster_examples=yes

dnl Checks for occam modules.
OCCAM_INCLUDE([dom.module canvas.module webterm.module course.module], ,
              [build_web_examples=no])
OCCAM_INCLUDE([webraster.module sdlraster.module miniraster.module raster.module], ,
              [build_webraster_examples=no])
if test $build_web_examples = no; then
  build_webraster_examples=no
fi

dnl Two of the examples are programs of the SDL raster library as they are.
sdlraster_examples="$srcdir/../../../contrib/sdlraster/examples"
if test ! -f "$sdlraster_examples/mrevents.occ"; then
  build_webraster_examples=no
fi

AC_MSG_CHECKING([whether to build web examples])
AC_MSG_RESULT($build_web_examples)
AC_MSG_CHECKING([whether to build web raster examples])
AC_MSG_RESULT($build_webraster_examples)
AM_CONDITIONAL([BUILD_WEB_EXAMPLES], [test $build_web_examples = yes])
AM_CONDITIONAL([BUILD_WEBRASTER_EXAMPLES], [test $build_webraster_examples = yes])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
