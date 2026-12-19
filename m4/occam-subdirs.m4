#
#	Subdir support for cross-building
#	(Based on status.m4 from autoconf.)
#	Copyright (C) 1992, 1993, 1994, 1995, 1996, 1998, 1999, 2000, 2001,
#	2002, 2003, 2004, 2005, 2006 Free Software Foundation, Inc.
#	Copyright (C) 2009 Adam Sampson
#
#	This program is free software; you can redistribute it and/or modify
#	it under the terms of the GNU General Public License as published by
#	the Free Software Foundation; either version 2, or (at your option)
#	any later version.
#
#	This program is distributed in the hope that it will be useful,
#	but WITHOUT ANY WARRANTY; without even the implied warranty of
#	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#	GNU General Public License for more details.
#
#	You should have received a copy of the GNU General Public License
#	along with this program; if not, write to the Free Software
#	Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA
#	02110-1301, USA.

# OCCAM_CONFIG_SUBDIRS_FOR(SYSTEM, DIR ...)
# --------------------------
# Configure subdirectories for a particular system (host, target; build not yet
# supported).
#
# This is compatible with AC_CONFIG_SUBDIRS in that it defines
# _AC_LIST_SUBDIRS (so --help=recursive will work), but it defines
# occam_subdirs rather than just subdirs as a variable, and you will need to
# call OCCAM_OUTPUT_SUBDIRS explicitly.
AC_DEFUN([OCCAM_CONFIG_SUBDIRS_FOR],
[AC_REQUIRE([AC_CONFIG_AUX_DIR_DEFAULT])dnl

# Call AC_CONFIG_SUBDIRS, but undo the effect it has on subdirs. This allows
# autoreconf to detect that we're using subdirs.
ac_pop_subdirs="$subdirs"
AC_CONFIG_SUBDIRS([$2])
subdirs="$ac_pop_subdirs"

AC_SUBST([occam_subdirs], ["$occam_subdirs m4_normalize([$2])"])dnl
occam_subdirs_$1="$occam_subdirs_$1 m4_normalize([$2])"
])


# OCCAM_CONFIG_SUBDIRS(DIR ...)
# --------------------------
# Equivalent to AC_CONFIG_SUBDIRS -- i.e. configure subdirs for the host
# system.
AC_DEFUN([OCCAM_CONFIG_SUBDIRS],
[
OCCAM_CONFIG_SUBDIRS_FOR([host], [$1])dnl
])


# OCCAM_CONFIG_TARGET_SUBDIRS(DIR ...)
# --------------------------
# Configure subdirs for the target system.
AC_DEFUN([OCCAM_CONFIG_TARGET_SUBDIRS],
[
OCCAM_CONFIG_SUBDIRS_FOR([target], [$1])dnl
])


# OCCAM_WITHOUT_SUBDIRS(WHAT, DIR ...)
# --------------------------
# Take the DIRs out of the subdirs to configure (call this after the macros
# above), because the system has no WHAT; configure says so.
AC_DEFUN([OCCAM_WITHOUT_SUBDIRS],
[
occam_kept_subdirs=
for occam_dir in $occam_subdirs; do
  case " m4_normalize([$2]) " in
  *" $occam_dir "*) ;;
  *) occam_kept_subdirs="$occam_kept_subdirs $occam_dir" ;;
  esac
done
occam_subdirs=$occam_kept_subdirs
AC_MSG_NOTICE([left out for want of $1: m4_normalize([$2])])
])


# OCCAM_OUTPUT_SUBDIRS
# ------------------
# This should be called after AC_OUTPUT.
m4_define([OCCAM_OUTPUT_SUBDIRS],
[
#
# CONFIG_SUBDIRS section.
#
if test "$no_recursion" != yes; then

  # Remove --cache-file and --srcdir arguments so they do not pile up.
  ac_sub_configure_args=
  ac_prev=
  occam_given_libdir=no
  occam_given_includedir=no
  eval "set x $ac_configure_args"
  shift
  for ac_arg
  do
    if test -n "$ac_prev"; then
      ac_prev=
      continue
    fi
    # Note which installation directories were asked for (they are passed
    # on below like any other argument).
    case $ac_arg in
    -libdir | --libdir | --libdi | --libd \
    | -libdir=* | --libdir=* | --libdi=* | --libd=*)
      occam_given_libdir=yes ;;
    -includedir | --includedir | --includedi | --included | --include \
    | --includ | --inclu | --incl | --inc \
    | -includedir=* | --includedir=* | --includedi=* | --included=* | --include=* \
    | --includ=* | --inclu=* | --incl=* | --inc=*)
      occam_given_includedir=yes ;;
    esac
    case $ac_arg in
    -cache-file | --cache-file | --cache-fil | --cache-fi \
    | --cache-f | --cache- | --cache | --cach | --cac | --ca | --c)
      ac_prev=cache_file ;;
    -cache-file=* | --cache-file=* | --cache-fil=* | --cache-fi=* \
    | --cache-f=* | --cache-=* | --cache=* | --cach=* | --cac=* | --ca=* \
    | --c=*)
      ;;
    --config-cache | -C)
      ;;
    -srcdir | --srcdir | --srcdi | --srcd | --src | --sr)
      ac_prev=srcdir ;;
    -srcdir=* | --srcdir=* | --srcdi=* | --srcd=* | --src=* | --sr=*)
      ;;
    -prefix | --prefix | --prefi | --pref | --pre | --pr | --p)
      ac_prev=prefix ;;
    -prefix=* | --prefix=* | --prefi=* | --pref=* | --pre=* | --pr=* | --p=*)
      ;;
    -with-wasi-sdk=* | --with-wasi-sdk=*)
      # Only the top level looks for the wasi-sdk; the sub-directories are
      # given the tools found in it (below).
      ;;
    *)
      case $ac_arg in
      *\'*) ac_arg=`echo "$ac_arg" | sed "s/'/'\\\\\\\\''/g"` ;;
      esac
      ac_sub_configure_args="$ac_sub_configure_args '$ac_arg'" ;;
    esac
  done

  # Always prepend --prefix to ensure using the same prefix
  # in subdir configurations.
  ac_arg="--prefix=$prefix"
  case $ac_arg in
  *\'*) ac_arg=`echo "$ac_arg" | sed "s/'/'\\\\\\\\''/g"` ;;
  esac
  ac_sub_configure_args="'$ac_arg' $ac_sub_configure_args"

  # Pass --silent
  if test "$silent" = yes; then
    ac_sub_configure_args="--silent $ac_sub_configure_args"
  fi

  # Pass KROC_BUILD_ROOT and KROC_SRC_ROOT down to subdirs.
  ac_sub_configure_args="$ac_sub_configure_args 'KROC_BUILD_ROOT=$KROC_BUILD_ROOT' 'KROC_SRC_ROOT=$KROC_SRC_ROOT'"

  # When the top level has found the tools that build for the target itself
  # (OCCAM_WASM_TARGET: they cannot be found by the target's name), tell
  # every subdir which they are, and where the target's libraries and C
  # headers are to be installed unless the user said where.  Subdirs built
  # for the target are also made to use the tools (occam_target_tools,
  # below), with the flags given for them (occam_target_flags) instead of
  # those given for the build machine's compiler.
  occam_target_tools=
  occam_target_flags=
  if test "x$occam_target_cc" != "x"; then
    occam_target_args="TARGET_CC=$occam_target_cc
TARGET_AR=$occam_target_ar
TARGET_RANLIB=$occam_target_ranlib"
    if test "x$occam_target_libdir" != "x" && test "$occam_given_libdir" = no; then
      occam_target_args="$occam_target_args
--libdir=$occam_target_libdir"
    fi
    if test "x$occam_target_includedir" != "x" && test "$occam_given_includedir" = no; then
      occam_target_args="$occam_target_args
--includedir=$occam_target_includedir"
    fi
    occam_target_tools="--build=$build
build_alias=$build
CC=$occam_target_cc
AR=$occam_target_ar
RANLIB=$occam_target_ranlib"
    if test "x$occam_target_pkg_config_libdir" != "x"; then
      occam_target_tools="$occam_target_tools
PKG_CONFIG_LIBDIR=$occam_target_pkg_config_libdir
PKG_CONFIG_PATH="
    fi
    occam_save_IFS=$IFS
    IFS='
'
    for ac_arg in $occam_target_args; do
      IFS=$occam_save_IFS
      case $ac_arg in
      *\'*) ac_arg=`echo "$ac_arg" | sed "s/'/'\\\\\\\\''/g"` ;;
      esac
      ac_sub_configure_args="$ac_sub_configure_args '$ac_arg'"
    done
    IFS=$occam_save_IFS

    # CFLAGS, CPPFLAGS, LDFLAGS and LIBS given to configure (as arguments,
    # or in the environment, which configure passes on as arguments too)
    # are for the build machine's compiler.  A subdir built for the target
    # gets none of them, also not from the environment (below), but
    # TARGET_CFLAGS and so on as its CFLAGS and so on.  For those that are
    # not given it gets what its configure would choose without them:
    # CFLAGS=-g -O2 (an empty CFLAGS would take the compiler's -g -O2
    # away) and empty CPPFLAGS, LDFLAGS and LIBS.  All four are arguments
    # of its configure, so that its config.status records them, and runs
    # the configure again (--recheck) with them, not with what is in the
    # environment then.
    occam_target_sub_configure_args=
    eval "set x $ac_sub_configure_args"
    shift
    for ac_arg
    do
      case $ac_arg in
      CFLAGS=* | CPPFLAGS=* | LDFLAGS=* | LIBS=*)
        continue ;;
      *\'*) ac_arg=`echo "$ac_arg" | sed "s/'/'\\\\\\\\''/g"` ;;
      esac
      occam_target_sub_configure_args="$occam_target_sub_configure_args '$ac_arg'"
    done
    for occam_flags in CFLAGS CPPFLAGS LDFLAGS LIBS; do
      eval ac_arg=\$TARGET_$occam_flags
      if test "x$ac_arg" = x && test $occam_flags = CFLAGS; then
        ac_arg='-g -O2'
      fi
      ac_arg="$occam_flags=$ac_arg"
      case $ac_arg in
      *\'*) ac_arg=`echo "$ac_arg" | sed "s/'/'\\\\\\\\''/g"` ;;
      esac
      occam_target_flags="$occam_target_flags '$ac_arg'"
    done
  fi

  ac_popdir=`pwd`
  for ac_dir in : $occam_subdirs; do test "x$ac_dir" = x: && continue

    # Do not complain, so a configure script can configure whichever
    # parts of a large source tree are present.
    test -d "$srcdir/$ac_dir" || continue

    ac_configure_for=""
    occam_sub_configure_args=$ac_sub_configure_args
    occam_unset_flags=no
    occam_share_cache=yes
    for ac_subdir in : $occam_subdirs_target; do test "x$ac_subdir" = x: && continue
      if test "x$ac_dir" = "x$ac_subdir"; then
        # This is where this differs from AC_CONFIG_SUBDIRS: use the current
        # target as the host in the subdir, if one was specified.
        if test "x$target_alias" != "x"; then
          ac_configure_for="'--host=$target_alias' 'host_alias=$target_alias'"
          # These come after the user's arguments, so a CC given to the
          # top level (the compiler for the build machine's tools) does not
          # become the compiler of a subdir built for the target.
          occam_save_IFS=$IFS
          IFS='
'
          for ac_arg in $occam_target_tools; do
            IFS=$occam_save_IFS
            case $ac_arg in
            *\'*) ac_arg=`echo "$ac_arg" | sed "s/'/'\\\\\\\\''/g"` ;;
            esac
            ac_configure_for="$ac_configure_for '$ac_arg'"
          done
          IFS=$occam_save_IFS
          if test "x$occam_target_cc" != "x"; then
            occam_sub_configure_args=$occam_target_sub_configure_args
            ac_configure_for="$ac_configure_for$occam_target_flags"
            occam_unset_flags=yes
            # It gets no cache file (-C): that holds what was found for the
            # build machine's compiler, and the subdir's configure would
            # stop, finding a CC and a host_alias other than those in it.
            occam_share_cache=no
          fi
        fi
      fi
    done

    ac_msg="=== configuring in $ac_dir (`pwd`/$ac_dir)"
    _AS_ECHO_LOG([$ac_msg])
    _AS_ECHO([$ac_msg])
    AS_MKDIR_P(["$ac_dir"])
    _AC_SRCDIRS(["$ac_dir"])

    cd "$ac_dir"

    # Check for guested configure; otherwise get Cygnus style configure.
    if test -f "$ac_srcdir/configure.gnu"; then
      ac_sub_configure=$ac_srcdir/configure.gnu
    elif test -f "$ac_srcdir/configure"; then
      ac_sub_configure=$ac_srcdir/configure
    elif test -f "$ac_srcdir/configure.in"; then
      # This should be Cygnus configure.
      ac_sub_configure=$ac_aux_dir/configure
    else
      AC_MSG_WARN([no configuration information is in $ac_dir])
      ac_sub_configure=
    fi

    # The recursion is here.
    if test -n "$ac_sub_configure"; then
      # Make the cache file name correct relative to the subdirectory.
      case $cache_file in
      [[\\/]]* | ?:[[\\/]]* ) ac_sub_cache_file=$cache_file ;;
      *) # Relative name.
	ac_sub_cache_file=$ac_top_build_prefix$cache_file ;;
      esac
      if test $occam_share_cache = no; then
        ac_sub_cache_file=/dev/null
      fi

      AC_MSG_NOTICE([running $SHELL $ac_sub_configure $occam_sub_configure_args $ac_configure_for --cache-file=$ac_sub_cache_file --srcdir=$ac_srcdir])
      # The eval makes quoting arguments work.  The subshell runs it without
      # the build machine's flags in the environment where those are not
      # for the subdir (above).
      (
        if test $occam_unset_flags = yes; then
          AS_UNSET([CFLAGS])
          AS_UNSET([CPPFLAGS])
          AS_UNSET([LDFLAGS])
          AS_UNSET([LIBS])
        fi
        eval "\$SHELL \"\$ac_sub_configure\" $occam_sub_configure_args $ac_configure_for \
	     --cache-file=\"\$ac_sub_cache_file\" --srcdir=\"\$ac_srcdir\""
      ) ||
	AC_MSG_ERROR([$ac_sub_configure failed for $ac_dir])
    fi

    cd "$ac_popdir"
  done
fi
])# OCCAM_OUTPUT_SUBDIRS
