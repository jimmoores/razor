#
#	WebAssembly (wasm32 with WASI) as a target of the Razor tree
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

# OCCAM_WASM_TARGET
# -----------------
# For the top-level configure script.  Sets occam_target_wasm to "yes" when
# the target is wasm32 and to "no" otherwise.
#
# A wasm32 target is built with the wasi-sdk (clang, wasm-ld and the WASI C
# library), which is not found the way a GNU cross toolchain is: it has no
# <triplet>-gcc and no <triplet>-ar.  It is named with --with-wasi-sdk=DIR
# or by the environment variable WASI_SDK_PATH; TARGET_CC, TARGET_AR and
# TARGET_RANLIB override the tools taken from it.  For such a target this
# sets what OCCAM_OUTPUT_SUBDIRS hands to the sub-directories:
#
#   occam_target_cc, occam_target_ar, occam_target_ranlib
#     the C compiler, archiver and ranlib that build for the target.  Every
#     sub-directory is told (the drivers in bin/ bake them in), and the
#     sub-directories built for the target use them as their own tools.
#   occam_target_libdir, occam_target_includedir
#     where the target's libraries and C headers are installed (unless
#     --libdir or --includedir is given): directories of their own, so that
#     this tree can be installed into the prefix of a native Razor.
#   occam_target_pkg_config_libdir
#     where pkg-config is to look when a sub-directory built for the target
#     asks it for a library (unless PKG_CONFIG_LIBDIR says where): in the
#     sysroot of the wasi-sdk, not among the build machine's libraries.
#
# CFLAGS, CPPFLAGS, LDFLAGS and LIBS given to configure are for the C
# compiler of the build machine (its tools: occ21, tranx86, ...); the
# sub-directories built for the target get TARGET_CFLAGS, TARGET_CPPFLAGS,
# TARGET_LDFLAGS and TARGET_LIBS instead (OCCAM_OUTPUT_SUBDIRS).
#
# It stops with one message when the wasi-sdk is missing.  node may be
# missing: see OCCAM_WASM_NOTES.
AC_DEFUN([OCCAM_WASM_TARGET],
[AC_REQUIRE([AC_CANONICAL_TARGET])dnl
AC_ARG_WITH([wasi-sdk],
            AS_HELP_STRING([--with-wasi-sdk=DIR],
                           [wasi-sdk to build a wasm32 target with (default: $WASI_SDK_PATH)]),
            [occam_wasi_sdk=$withval], [occam_wasi_sdk=$WASI_SDK_PATH])
AC_ARG_VAR([WASI_SDK_PATH], [directory of the wasi-sdk, for a wasm32 target (see --with-wasi-sdk)])
AC_ARG_VAR([TARGET_CFLAGS], [C compiler flags for what is built for a wasm32 target (CFLAGS are for the build machine's tools)])
AC_ARG_VAR([TARGET_CPPFLAGS], [C preprocessor flags for what is built for a wasm32 target (CPPFLAGS are for the build machine's tools)])
AC_ARG_VAR([TARGET_LDFLAGS], [linker flags for what is built for a wasm32 target (LDFLAGS are for the build machine's tools)])
AC_ARG_VAR([TARGET_LIBS], [libraries for what is built for a wasm32 target (LIBS are for the build machine's tools)])

occam_target_wasm=no
occam_target_cc=
occam_target_ar=
occam_target_ranlib=
occam_target_libdir=
occam_target_includedir=
occam_target_pkg_config_libdir=
occam_target_node=

case "$target_cpu" in
  wasm32)
    occam_target_wasm=yes

    case "$target_os" in
      wasi | wasip1)
        ;;
      *)
        AC_MSG_ERROR([a wasm32 target must be a WASI (preview 1) one: use --target=wasm32-unknown-wasi])
        ;;
    esac

    case "$occam_wasi_sdk" in
      "" | yes | no)
        AC_MSG_ERROR([building for $target_alias needs the wasi-sdk: give --with-wasi-sdk=DIR or set WASI_SDK_PATH])
        ;;
      *' '* | *'	'*)
        # Compiler names end up in configure scripts, makefiles and the
        # drivers, which all split commands at white space.
        AC_MSG_ERROR([the name of the wasi-sdk directory ($occam_wasi_sdk) contains white space: use a symbolic link without])
        ;;
    esac
    if test ! -d "$occam_wasi_sdk/bin"; then
      AC_MSG_ERROR([$occam_wasi_sdk is not a wasi-sdk (it has no bin directory): give --with-wasi-sdk=DIR or set WASI_SDK_PATH])
    fi
    occam_wasi_sdk=`cd "$occam_wasi_sdk" && pwd`

    # The compiler must produce a WebAssembly module from a C program that
    # uses the C library: that needs clang, wasm-ld and the WASI sysroot.
    AC_MSG_CHECKING([for the C compiler of the wasi-sdk])
    cat > conftest.c <<_ACEOF
#ifndef __wasm32__
#error "this compiler does not generate code for wasm32"
#endif
#include <stdio.h>
int main (void) { return puts ("hello") < 0; }
_ACEOF
    occam_wasi_tried=
    if test "x$TARGET_CC" != x; then
      occam_wasi_ccs=$TARGET_CC
    else
      occam_wasi_ccs="$occam_wasi_sdk/bin/wasm32-wasip1-clang
$occam_wasi_sdk/bin/wasm32-wasi-clang
$occam_wasi_sdk/bin/clang --target=wasm32-wasip1
$occam_wasi_sdk/bin/clang --target=wasm32-wasi"
    fi
    occam_save_IFS=$IFS
    IFS='
'
    for occam_wasi_cc in $occam_wasi_ccs; do
      IFS=$occam_save_IFS
      occam_wasi_tried="$occam_wasi_tried
    $occam_wasi_cc"
      echo "$as_me:$LINENO: $occam_wasi_cc -o conftest.wasm conftest.c" >&AS_MESSAGE_LOG_FD
      if $occam_wasi_cc -o conftest.wasm conftest.c >&AS_MESSAGE_LOG_FD 2>&1 && test -s conftest.wasm; then
        occam_target_cc=$occam_wasi_cc
        break
      fi
    done
    IFS=$occam_save_IFS
    rm -f conftest.c conftest.wasm
    if test "x$occam_target_cc" = x; then
      AC_MSG_RESULT([none])
      AC_MSG_ERROR([no usable C compiler for wasm32 in $occam_wasi_sdk (see config.log); tried:$occam_wasi_tried])
    fi
    AC_MSG_RESULT([$occam_target_cc])

    AC_MSG_CHECKING([for the archiver of the wasi-sdk])
    occam_target_ar=$TARGET_AR
    for occam_wasi_tool in llvm-ar ar; do
      test "x$occam_target_ar" = x || break
      if test -x "$occam_wasi_sdk/bin/$occam_wasi_tool"; then
        occam_target_ar=$occam_wasi_sdk/bin/$occam_wasi_tool
      fi
    done
    if test "x$occam_target_ar" = x; then
      AC_MSG_RESULT([none])
      AC_MSG_ERROR([no llvm-ar or ar in $occam_wasi_sdk/bin])
    fi
    AC_MSG_RESULT([$occam_target_ar])

    AC_MSG_CHECKING([for the ranlib of the wasi-sdk])
    occam_target_ranlib=$TARGET_RANLIB
    for occam_wasi_tool in llvm-ranlib ranlib; do
      test "x$occam_target_ranlib" = x || break
      if test -x "$occam_wasi_sdk/bin/$occam_wasi_tool"; then
        occam_target_ranlib=$occam_wasi_sdk/bin/$occam_wasi_tool
      fi
    done
    if test "x$occam_target_ranlib" = x; then
      AC_MSG_RESULT([none])
      AC_MSG_ERROR([no llvm-ranlib or ranlib in $occam_wasi_sdk/bin])
    fi
    AC_MSG_RESULT([$occam_target_ranlib])

    # The programs are run by node ("make check", razor-wasm-run), which
    # also packs them into pages (razor --html).  They can be built
    # without: OCCAM_WASM_NOTES says so when everything is configured.
    # (The sub-directories that use node look for it themselves.)
    AC_MSG_CHECKING([for node])
    AS_IF([command -v "${NODE:-node}" >/dev/null 2>&1],
          [occam_target_node=yes],
          [occam_target_node=no])
    AC_MSG_RESULT([$occam_target_node])

    # $libdir and $includedir are still unexpanded here (they refer to
    # ${exec_prefix} and ${prefix}), which is how the sub-directories
    # must get them.
    occam_target_libdir="$libdir/razor/$target_alias"
    occam_target_includedir="$includedir/razor/$target_alias"

    # What pkg-config knows by default is what is installed for the build
    # machine: a library found there cannot be linked with.
    if test "x$PKG_CONFIG_LIBDIR" = x; then
      occam_target_pkg_config_libdir="$occam_wasi_sdk/share/wasi-sysroot/lib/pkgconfig:$occam_wasi_sdk/share/wasi-sysroot/share/pkgconfig"
    fi
    ;;
esac
])# OCCAM_WASM_TARGET

# OCCAM_WASM_NOTES
# ----------------
# For the end of the top-level configure script, after the sub-directories
# are configured: what the person who asked for a wasm32 target has to
# know, where it is read.
AC_DEFUN([OCCAM_WASM_NOTES],
[if test "x$occam_target_wasm" = xyes && test "x$occam_target_node" = xno; then
  AC_MSG_WARN([node was not found.  WebAssembly programs can be built without it, but not run ("make check" will skip its tests) and not made into pages (razor --html) until the environment variable RAZOR_NODE names one])
fi
])# OCCAM_WASM_NOTES
