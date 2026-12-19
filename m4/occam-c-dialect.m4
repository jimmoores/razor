dnl
dnl	occam-c-dialect.m4 -- the C dialect that the C sources of the tree need
dnl	Copyright (C) 2026 The Razor developers
dnl
dnl	This program is free software; you can redistribute it and/or modify
dnl	it under the terms of the GNU General Public License as published by
dnl	the Free Software Foundation; either version 2 of the License, or
dnl	(at your option) any later version.
dnl
dnl	This program is distributed in the hope that it will be useful,
dnl	but WITHOUT ANY WARRANTY; without even the implied warranty of
dnl	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
dnl	GNU General Public License for more details.
dnl
dnl	You should have received a copy of the GNU General Public License
dnl	along with this program; if not, write to the Free Software
dnl	Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
dnl
dnl Selection of the C dialect.
dnl
dnl The C sources of this tree are written in pre-C23 C: they have K&R
dnl function definitions and define "bool", "true" and "false" themselves
dnl (CCSP's bool is word sized and is part of its interface).  Compilers
dnl and Autoconf versions that default to C23 reject that.
dnl

dnl OCCAM_C_DIALECT_FLAG
dnl --------------------
dnl Set OCCAM_C_DIALECT_CFLAG to the option that makes the C compiler
dnl accept pre-C23 C: empty when it does so as it stands (or when nothing
dnl helps), otherwise the newest earlier GNU dialect it has.
AC_DEFUN([OCCAM_C_DIALECT_FLAG],
[AC_REQUIRE([AC_PROG_CC])dnl
AC_CACHE_CHECK([for a compiler option to accept pre-C23 C], [occam_cv_c_dialect],
[_OCCAM_C_DIALECT_PROBE([$CC], [occam_cv_c_dialect])])
case $occam_cv_c_dialect in
  -*) OCCAM_C_DIALECT_CFLAG=$occam_cv_c_dialect ;;
  *)  OCCAM_C_DIALECT_CFLAG= ;;
esac
])dnl

dnl _OCCAM_C_DIALECT_PROBE(COMPILER, VARIABLE, [OPTIONS])
dnl ---------------------------------------------------
dnl Set the shell variable VARIABLE to the first of OPTIONS with which
dnl COMPILER (a command, as the value of CC is) compiles pre-C23 C: "none
dnl needed" if it does so with the empty option, "unknown" if nothing helps.
dnl OPTIONS defaults to no option at all followed by the dialects from the
dnl newest to the oldest.
m4_define([_OCCAM_C_DIALECT_PROBE],
[$2=unknown
occam_save_CC=$CC
occam_probe_CC=$1
for occam_c_flag in m4_default([$3], ["" -std=gnu17 -std=gnu11 -std=gnu99 -std=gnu89]); do
  CC="$occam_probe_CC $occam_c_flag"
  AC_COMPILE_IFELSE([AC_LANG_SOURCE([[
typedef int bool;
enum { false, true };
static int f (a) int a; { return a; }
int main (void) { bool b = true; return f (b) - 1; }
]])], [$2=${occam_c_flag:-"none needed"}])
  test "x$$2" = xunknown || break
done
CC=$occam_save_CC])dnl

dnl OCCAM_C_DIALECT_TARGET_FLAG
dnl ---------------------------
dnl The same for the target's C compiler, $TARGET_CC, where that is not the
dnl compiler of the package being configured (the compiler drivers are built
dnl for the build machine, but hand flags to the target's compiler): set
dnl OCCAM_C_DIALECT_TARGET_CFLAG.  Only compiles, so it works for a compiler
dnl whose programs cannot be run here.
dnl
dnl The option is wanted even if $TARGET_CC accepts such C as it stands:
dnl the packages that are given this flag call the compiler as their own
dnl configure scripts found it, and AC_PROG_CC may have added -std=gnu23
dnl there.  A later -std= overrides that one.
AC_DEFUN([OCCAM_C_DIALECT_TARGET_FLAG],
[AC_REQUIRE([AC_PROG_CC])dnl
AC_CACHE_CHECK([for the option that makes $TARGET_CC compile pre-C23 C], [occam_cv_c_dialect_target],
[_OCCAM_C_DIALECT_PROBE([$TARGET_CC], [occam_cv_c_dialect_target],
                        [-std=gnu17 -std=gnu11 -std=gnu99 -std=gnu89])])
case $occam_cv_c_dialect_target in
  -*) OCCAM_C_DIALECT_TARGET_CFLAG=$occam_cv_c_dialect_target ;;
  *)  OCCAM_C_DIALECT_TARGET_CFLAG= ;;
esac
])dnl

dnl OCCAM_C_DIALECT
dnl ---------------
dnl Make the C compiler accept pre-C23 C, by appending the option to CC
dnl (a later -std= overrides the one AC_PROG_CC may have added).  To be
dnl called after the C compiler has been found.
AC_DEFUN([OCCAM_C_DIALECT],
[AC_REQUIRE([OCCAM_C_DIALECT_FLAG])dnl
AS_IF([test "x$OCCAM_C_DIALECT_CFLAG" != x], [CC="$CC $OCCAM_C_DIALECT_CFLAG"])
])dnl
