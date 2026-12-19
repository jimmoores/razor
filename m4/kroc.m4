#
#	KRoC definitions for autoconf
#	Copyright (C) 2009 Adam Sampson <ats@offog.org>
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
dnl
dnl Get settings for compiling code against CCSP.
AC_DEFUN([KROC_CCSP_FLAGS],
[dnl
AC_REQUIRE([AC_CANONICAL_TARGET])
AC_REQUIRE([OCCAM_IN_TREE])
AC_REQUIRE([KROC_RMOX_BUILD])

# If you add new variables here, make sure you update bin/Makefile.am
# and bin/razor.in too.

KROC_CCSP_CFLAGS=""
KROC_CCSP_CINCPATH=""
KROC_CCSP_ASFLAGS=""
KROC_CCSP_OCCFLAGS=""
KROC_CCSP_TRANFLAGS=""
KROC_CCSP_LDFLAGS=""
KROC_CCSP_LIBPATH=""
KROC_CCSP_LIBS=""
KROC_BUILD_RPATH=""

AC_ARG_ENABLE([build-rpath],
  AS_HELP_STRING([--disable-build-rpath],
                 [do not embed build-tree library paths in in-tree binaries]),
  [KROC_BUILD_RPATH=$enableval],
  [KROC_BUILD_RPATH=yes])

kroc_ccsp_link_tests=yes

KROC_CCSP_ENABLE_PTHREADS=""
KROC_CCSP_ENABLE_MP=""
KROC_CCSP_ENABLE_CTTD=""
KROC_CCSP_ENABLE_PONY=""
KROC_CCSP_ENABLE_DYNPROC=""
KROC_CCSP_ENABLE_SSE2=""
KROC_CCSP_ENABLE_CPUTIMERS=""

if test "x$KROC_BUILD_ROOT" != "x"; then
  # We're configuring inside the Razor source tree; we need to figure out the
  # flags based on the target and configure options.

  AC_ARG_ENABLE([pthreads],
                AS_HELP_STRING([--disable-pthreads],
                               [enable pthreads support (default enabled)]),
                KROC_CCSP_ENABLE_PTHREADS=$enableval,
                KROC_CCSP_ENABLE_PTHREADS=yes)
  AC_ARG_ENABLE([mp],
                AS_HELP_STRING([--disable-mp],
                               [disable multiprocessor support (default enabled)]),
                KROC_CCSP_ENABLE_MP=$enableval,
                KROC_CCSP_ENABLE_MP=yes)
  AC_ARG_ENABLE([cttd],
                AS_HELP_STRING([--enable-cttd],
                               [enable CHAN TYPE type description support (default disabled)]),
                KROC_CCSP_ENABLE_CTTD=$enableval,
                KROC_CCSP_ENABLE_CTTD=no)
  AC_ARG_ENABLE([pony],
                AS_HELP_STRING([--enable-pony],
                               [enable pony transparent networking (default disabled)]),
                KROC_CCSP_ENABLE_PONY=$enableval,
                KROC_CCSP_ENABLE_PONY=no)
  AC_ARG_ENABLE([dynproc],
                AS_HELP_STRING([--disable-dynproc],
                               [enable dynamic process loading (default enabled)]),
                KROC_CCSP_ENABLE_DYNPROC=$enableval,
                KROC_CCSP_ENABLE_DYNPROC=yes)
  AC_ARG_ENABLE([sse2],
                AS_HELP_STRING([--disable-sse2],
                               [do not use SSE2 even if supported on build system]),
                KROC_CCSP_ENABLE_SSE2=$enableval,
                KROC_CCSP_ENABLE_SSE2=yes)
  AC_ARG_ENABLE([cpu-timers],
                AS_HELP_STRING([--enable-cpu-timers],
                               [enable CPU timers (default disabled)]),
                KROC_CCSP_ENABLE_CPUTIMERS=$enableval,
                KROC_CCSP_ENABLE_CPUTIMERS=no)

  KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -fomit-frame-pointer"

  case "$target_cpu" in
    i386|i486|i586|i686)
      # -fno-defer-pop is x86-specific (prevents deferring stack pops after calls)
      KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -fno-defer-pop"
      ;;
    x86_64)
      # -fno-defer-pop is x86-specific (no-op on x86_64 but accepted without warning)
      KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -fno-defer-pop"
      # Support both 32-bit and 64-bit modes based on target
      AC_ARG_ENABLE([64bit],
                    AS_HELP_STRING([--enable-64bit],
                                   [enable 64-bit compilation (default enabled on x86_64)]),
                    enable_64bit=$enableval,
                    enable_64bit=yes)
      if test "$enable_64bit" = "no"; then
        # Compile in 32-bit mode for compatibility
        KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -m32"
        KROC_CCSP_ASFLAGS="$KROC_CCSP_ASFLAGS --32"
        KROC_CCSP_LDFLAGS="$KROC_CCSP_LDFLAGS -m32 -Wl,-melf_i386"
      else
        # Native 64-bit compilation - need -fPIC for shared objects on x64
        KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -DTARGET_64BIT -fPIC"
        # Phase 4D unifies sp with Wptr: the dynamic linker's lazy PLT
        # resolver uses sp as a real stack, and firing it while sp=Wptr
        # scribbles over the workspace (and adjacent channel words).
        # Force eager binding so PLT entries are resolved at load time.
        # Only meaningful on GNU ld (Linux); Apple ld doesn't have -z
        # and uses bind-at-load by default for non-lazy stubs anyway.
        case "$target_os" in linux*) KROC_CCSP_LDFLAGS="$KROC_CCSP_LDFLAGS -Wl,-z,now" ;; esac
      fi
      ;;
    aarch64)
      # Support 64-bit mode (default enabled on aarch64)
      AC_ARG_ENABLE([64bit],
                    AS_HELP_STRING([--enable-64bit],
                                   [enable 64-bit compilation (default enabled on aarch64)]),
                    enable_64bit=$enableval,
                    enable_64bit=yes)
      if test "$enable_64bit" = "yes"; then
        # Native 64-bit compilation for aarch64
        KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -DTARGET_64BIT"
      fi
      # Phase 4D unifies sp with Wptr (see x86_64 branch above for
      # why -Wl,-z,now is required).  GNU-ld-only.
      case "$target_os" in linux*) KROC_CCSP_LDFLAGS="$KROC_CCSP_LDFLAGS -Wl,-z,now" ;; esac
      ;;
    wasm32)
      # WebAssembly: one thread, nothing loaded at run time and no run-time
      # library search path.  This is decided here and not by the link
      # tests below, which are run with the C compiler of whichever
      # package is being configured: that is the build machine's for the
      # compiler drivers, and for the target's own packages the WASI C
      # library has libpthread and libdl stubs that link.
      KROC_CCSP_ENABLE_PTHREADS=no
      KROC_CCSP_ENABLE_MP=no
      KROC_CCSP_ENABLE_DYNPROC=no
      KROC_BUILD_RPATH=no
      kroc_ccsp_link_tests=no
      ;;
  esac

  case "$target_os" in
    cygwin*)
      KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -DHOSTOS_CYGWIN"
      ;;
    darwin*)
      KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -DHOSTOS_DARWIN -fno-stack-protector -fno-ptrauth-calls"
      case "$target_cpu" in
        i386|i486|i586|i686|x86_64)
          # Disable automatic PIC usage on Apple's GCC for x86 only.
          KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -mdynamic-no-pic -fno-pie -no-pie"
          ;;
      esac
      ;;
    linux*)
      # Allow linking against shared libraries with unresolved symbols (GNU ld only).
      KROC_CCSP_LDFLAGS="$KROC_CCSP_LDFLAGS -Wl,--allow-shlib-undefined"
      ;;
  esac

  # If we're configuring in the tree, we also need to get our headers and
  # libraries from there.
  KROC_CCSP_CINCPATH="$KROC_CCSP_CINCPATH -I$KROC_BUILD_ROOT/runtime/ccsp/include -I$KROC_SRC_ROOT/runtime/ccsp/include -I$KROC_BUILD_ROOT/stdlib/cif/libsrc -I$KROC_SRC_ROOT/stdlib/cif/libsrc -I$KROC_BUILD_ROOT/contrib/ocuda/libsrc"
  KROC_CCSP_LIBPATH="$KROC_CCSP_LIBPATH -L$KROC_BUILD_ROOT/runtime/ccsp -L$KROC_BUILD_ROOT/runtime/libkrocif"
  if test "x$KROC_BUILD_RPATH" != xno; then
    # Embed rpath so in-tree-linked binaries (e.g. cift15, which is built
    # directly via $(CC) rather than through the razor driver) find the
    # in-tree libccsp/libkrocif at runtime instead of any stale system
    # install at /usr/local/lib.  Apple ld also accepts -rpath.
    KROC_CCSP_LIBPATH="$KROC_CCSP_LIBPATH -Wl,-rpath,$KROC_BUILD_ROOT/runtime/ccsp -Wl,-rpath,$KROC_BUILD_ROOT/runtime/libkrocif"
  fi

  AS_IF([test "x$kroc_ccsp_link_tests" = xno], [
  # The target has none of these, whatever this package's compiler links.
  have_libc_dlsym=no
  have_libdl=no
  ], [
  AC_CHECK_FUNC(dlsym, have_libc_dlsym=yes, have_libc_dlsym=no)
  AC_CHECK_LIB(dl, dlsym, have_libdl=yes, have_libdl=no)
  ])
  if test $have_libc_dlsym = yes; then
    :
  elif test $have_libdl = yes; then
    KROC_CCSP_LIBS="$KROC_CCSP_LIBS -ldl"
  else
    KROC_CCSP_ENABLE_DYNPROC=no
  fi

  AS_IF([test "x$kroc_ccsp_link_tests" = xno], [
  have_libelf=no
  have_libpthread=no
  have_librt_sem=no
  have_dashpthread=no
  ], [
  AC_CHECK_LIB(elf, elf_begin, have_libelf=yes, have_libelf=no)
  ])
  if test $have_libelf = yes; then
    KROC_CCSP_LIBS="$KROC_CCSP_LIBS -lelf"
  fi

  AS_IF([test "x$kroc_ccsp_link_tests" != xno], [
  AC_CHECK_LIB(pthread, pthread_create, have_libpthread=yes, have_libpthread=no)

  # On Solaris, sem_init is in librt.
  AC_CHECK_LIB(rt, sem_init, have_librt_sem=yes, have_librt_sem=no)

  # On FreeBSD, you need to pass -pthread to the compiler when building
  # threaded programs.
  SAVED_CFLAGS="$CFLAGS"
  CFLAGS="$CFLAGS -pthread"
  AC_CHECK_FUNC(pthread_create, have_dashpthread=yes, have_dashpthread=no)
  CFLAGS="$SAVED_CFLAGS"
  ])

  AC_MSG_CHECKING([whether to use POSIX threads])
  if test $KROC_CCSP_ENABLE_PTHREADS = yes; then
    if test $have_libpthread = yes; then
      AC_MSG_RESULT(yes)
      KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -DKROC_USES_PTHREADS"
      KROC_CCSP_LDFLAGS="$KROC_CCSP_LDFLAGS -lpthread"
      if test $have_librt_sem = yes; then
        KROC_CCSP_LDFLAGS="$KROC_CCSP_LDFLAGS -lrt"
      fi
      # if POSIX threads is supported, make sure we explicitly link in the library when building executables.
      KROC_CCSP_LIBS="$KROC_CCSP_LIBS -lpthread"
    elif test $have_dashpthread = yes; then
      AC_MSG_RESULT(yes)
      KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -DKROC_USES_PTHREADS"
      KROC_CCSP_LDFLAGS="$KROC_CCSP_LDFLAGS -pthread"
    else
      AC_MSG_RESULT(no)
    fi
  else
    AC_MSG_RESULT(no)
  fi

  # For multiprocessor support, we must have either pthreads or RMoX.
  if test $KROC_CCSP_ENABLE_PTHREADS = yes; then
    :
  elif test "x$KROC_RMOX" != "x" ; then
    :
  else
    KROC_CCSP_ENABLE_MP=no
  fi

  AC_MSG_CHECKING([whether to enable multiprocessor support])
  if test $KROC_CCSP_ENABLE_MP = yes; then
    AC_MSG_RESULT(yes)
    KROC_CCSP_TRANFLAGS="$KROC_CCSP_TRANFLAGS -mp"
  else
    AC_MSG_RESULT(no)
  fi

  AC_MSG_CHECKING([what level of CHAN TYPE type descriptions to support])
  if test $KROC_CCSP_ENABLE_PONY = yes; then
    AC_MSG_RESULT(pony)
    KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -DCHANTYPEDESC -DCHANTYPEUIO -DCHANTYPESTATE"
    KROC_CCSP_OCCFLAGS="$KROC_CCSP_OCCFLAGS -zctt -zctuio -zctknsf"
    KROC_CCSP_TRANFLAGS="$KROC_CCSP_TRANFLAGS --cttd"
  elif test $KROC_CCSP_ENABLE_CTTD = yes; then
    AC_MSG_RESULT(cttd)
    KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS -DCHANTYPEDESC"
    KROC_CCSP_OCCFLAGS="$KROC_CCSP_OCCFLAGS -zctt"
    KROC_CCSP_TRANFLAGS="$KROC_CCSP_TRANFLAGS --cttd"
  else
    AC_MSG_RESULT(none)
  fi

  AC_MSG_CHECKING([whether to enable dynamic process loading])
  AC_MSG_RESULT($KROC_CCSP_ENABLE_DYNPROC)

  # CCSP's headers are pre-C23 C (they define "bool" themselves), so whatever
  # is compiled against them must be compiled as such.  The option can only
  # be found by a package that has looked for a C compiler before this
  # point; one that has not compiles no C.
  AC_PROVIDE_IFELSE([AC_PROG_CC], [
  AC_REQUIRE([OCCAM_C_DIALECT_FLAG])
  kroc_ccsp_dialect_cflag=$OCCAM_C_DIALECT_CFLAG
  case "$target_cpu" in
    wasm32)
      # The option is for the compiler of the target, which is not this
      # package's compiler when the package is built for another machine
      # (the compiler drivers are, for the build machine): ask the
      # target's compiler then.
      if test "$host" != "$target" && test "x$TARGET_CC" != x && test "x$TARGET_CC" != xno; then
        OCCAM_C_DIALECT_TARGET_FLAG
        kroc_ccsp_dialect_cflag=$OCCAM_C_DIALECT_TARGET_CFLAG
      fi
      ;;
  esac
  if test "x$kroc_ccsp_dialect_cflag" != x; then
    KROC_CCSP_CFLAGS="$KROC_CCSP_CFLAGS $kroc_ccsp_dialect_cflag"
  fi
  ])

else
  # We're not in the Razor source tree, so we can just call razor to get the
  # arguments.
  AC_REQUIRE([KROC_PROG_KROC])
  eval `$KROC --autovars`
fi

AC_SUBST(KROC_CCSP_CFLAGS)
AC_SUBST(KROC_CCSP_CINCPATH)
AC_SUBST(KROC_CCSP_OCCFLAGS)
AC_SUBST(KROC_CCSP_TRANFLAGS)
AC_SUBST(KROC_CCSP_ASFLAGS)
AC_SUBST(KROC_CCSP_LDFLAGS)
AC_SUBST(KROC_CCSP_LIBPATH)
AC_SUBST(KROC_CCSP_LIBS)
AC_SUBST(KROC_BUILD_RPATH)

AC_SUBST(KROC_CCSP_ENABLE_PTHREADS)
AC_SUBST(KROC_CCSP_ENABLE_MP)
AC_SUBST(KROC_CCSP_ENABLE_CTTD)
AC_SUBST(KROC_CCSP_ENABLE_PONY)
AC_SUBST(KROC_CCSP_ENABLE_DYNPROC)
AC_SUBST(KROC_CCSP_ENABLE_SSE2)

])dnl
dnl
dnl Find the "razor" script, and define KROC for the existing build macros.
AC_DEFUN([KROC_PROG_KROC],
[dnl
AC_REQUIRE([OCCAM_IN_TREE])
AC_ARG_VAR(RAZOR, [Path to razor])
if test "x$KROC_BUILD_ROOT" != "x"; then
  RAZOR="$KROC_BUILD_ROOT/bin/razor --in-tree $KROC_BUILD_ROOT"
  KROC="$RAZOR"
else
  if test "x$RAZOR" = "x"; then
    AC_CHECK_PROG(RAZOR, razor, razor, no)
  fi
  if test $RAZOR = no; then
    AC_MSG_ERROR([razor not found; set \$RAZOR or \$PATH appropriately])
  fi
  KROC="$RAZOR"
fi
AC_SUBST(RAZOR)
AC_SUBST(KROC)
])dnl
dnl
dnl Settings for the RMoX specific build of KRoC
AC_DEFUN([KROC_RMOX_BUILD],
[dnl
AC_REQUIRE([OCCAM_IN_TREE])

KROC_RMOX=""

if test "x$KROC_BUILD_ROOT" != "x"; then
  # We're configuring inside the Razor source tree; we need to figure out the
  # flags based on the target and configure options.

  AC_ARG_WITH([rmox],
              AS_HELP_STRING([--with-rmox=...],
                             [location of RMoX source tree (building for RMoX only)]),
              KROC_RMOX="$withval",
              KROC_RMOX="")
fi

AC_SUBST(KROC_RMOX)

])dnl

AC_DEFUN([OCCAM_HOST_OS],
[dnl
AC_CANONICAL_HOST
AC_MSG_CHECKING([for host OS])
AC_MSG_RESULT([$host_os])
AM_CONDITIONAL(HOSTOS_DARWIN, [echo "$host_os" | grep -q darwin])
if echo "$host_os" | grep -q darwin; then
  AC_DEFINE(HOSTOS_DARWIN, 1, [Define if host OS is Darwin])
fi
])dnl
