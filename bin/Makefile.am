## process this file with automake to produce Makefile.in

@SET_MAKE@

AUTOMAKE_OPTIONS = foreign no-dependencies
ACLOCAL_AMFLAGS = -I ../m4

EXTRA_DIST = \
	razor-setup.sh.in \
	razor-setup.csh.in \
	razor.in \
	razor-wasm-run.in \
	occbuild.in

if OCCBUILD_KROC
razor_generated_scripts = \
	razor

razor_scripts = \
	kmakef

razor_mans = \
	kmakef.1 \
	razor.1
endif

if OCCAM_TARGET_WASM
wasm_generated_scripts = \
	razor-wasm-run
endif

generated_scripts = \
	$(razor_generated_scripts) \
	$(wasm_generated_scripts) \
	razor-setup.csh \
	razor-setup.sh \
	occbuild

bin_SCRIPTS = \
	$(generated_scripts)

dist_bin_SCRIPTS = \
	$(razor_scripts)

dist_man1_MANS = \
	$(razor_mans)

xsltdir = $(KROC_KROCDIR)/xslt
dist_xslt_DATA = \
	cspx2cspm.xsl

CLEANFILES = $(generated_scripts)

# The setup scripts of a build for WebAssembly put its tools on PATH and its
# manual pages on MANPATH, and nothing else: they leave out what is between
# @LIBRARIES_BEGIN@ and @LIBRARIES_END@ in the templates (the dynamic
# linker's library path, pkg-config's and aclocal's).  Its libraries are not
# the build machine's, and installed in the prefix of a native Razor (as
# docs/wasm.md describes) they must not hide the native ones.
if OCCAM_TARGET_WASM
libraries_edit = -e '/^@LIBRARIES_BEGIN[@]$$/,/^@LIBRARIES_END[@]$$/d'
else
libraries_edit = -e '/^@LIBRARIES_BEGIN[@]$$/d' -e '/^@LIBRARIES_END[@]$$/d'
endif

edit = sed \
	-e 's|@prefix[@]|$(prefix)|g' \
	-e 's|@target_alias[@]|$(target_alias)|g' \
	-e 's|@CC[@]|$(CC)|g' \
	-e 's|@LD[@]|$(LD)|g' \
	-e 's|@TARGET_CC[@]|$(TARGET_CC)|g' \
	-e 's|@TARGET_AR[@]|$(TARGET_AR)|g' \
	-e 's|@TARGET_RANLIB[@]|$(TARGET_RANLIB)|g' \
	-e 's|@VERSION[@]|$(VERSION)|g' \
	-e 's|@KROC_TARGET_PREFIX[@]|$(KROC_TARGET_PREFIX)|g' \
	-e 's|@KROC_CANONICAL_TARGET[@]|$(KROC_CANONICAL_TARGET)|g' \
	-e 's|@KROC_TARGET_OS[@]|$(KROC_TARGET_OS)|g' \
	-e 's|@KROC_TARGET_CPU[@]|$(KROC_TARGET_CPU)|g' \
	-e 's|@OCCBUILD_TOOLCHAIN[@]|$(OCCBUILD_TOOLCHAIN)|g' \
	-e 's|@SED[@]|$(SED)|g' \
	-e 's|@KROC_CCSP_CFLAGS[@]|$(KROC_CCSP_CFLAGS)|g' \
	-e 's|@KROC_CCSP_CINCPATH[@]|$(KROC_CCSP_CINCPATH)|g' \
	-e 's|@KROC_CCSP_ASFLAGS[@]|$(KROC_CCSP_ASFLAGS)|g' \
	-e 's|@KROC_CCSP_OCCFLAGS[@]|$(KROC_CCSP_OCCFLAGS)|g' \
	-e 's|@KROC_CCSP_TRANFLAGS[@]|$(KROC_CCSP_TRANFLAGS)|g' \
	-e 's|@KROC_CCSP_LDFLAGS[@]|$(KROC_CCSP_LDFLAGS)|g' \
	-e 's|@KROC_CCSP_LIBPATH[@]|$(KROC_CCSP_LIBPATH)|g' \
	-e 's|@KROC_CCSP_LIBS[@]|$(KROC_CCSP_LIBS)|g' \
	-e 's|@KROC_BUILD_RPATH[@]|$(KROC_BUILD_RPATH)|g' \
	-e 's|@KROC_CCSP_ENABLE_PTHREADS[@]|$(KROC_CCSP_ENABLE_PTHREADS)|g' \
	-e 's|@KROC_CCSP_ENABLE_MP[@]|$(KROC_CCSP_ENABLE_MP)|g' \
	-e 's|@KROC_CCSP_ENABLE_CTTD[@]|$(KROC_CCSP_ENABLE_CTTD)|g' \
	-e 's|@KROC_CCSP_ENABLE_PONY[@]|$(KROC_CCSP_ENABLE_PONY)|g' \
	-e 's|@KROC_CCSP_ENABLE_DYNPROC[@]|$(KROC_CCSP_ENABLE_DYNPROC)|g' \
	-e 's|@KROC_CCSP_ENABLE_SSE2[@]|$(KROC_CCSP_ENABLE_SSE2)|g' \
	-e 's|@KROC_CCSP_ENABLE_CPUTIMERS[@]|$(KROC_CCSP_ENABLE_CPUTIMERS)|g' \
	-e 's|@KROC_RMOX[@]|$(KROC_RMOX)|g' \
	-e 's|@NOCCHOME[@]|$(NOCCHOME)|g' \
	-e 's|@KROC_ARCHBINDIR[@]|$(KROC_ARCHBINDIR)|g' \
	-e 's|@KROC_ARCHLIBDIR[@]|$(KROC_ARCHLIBDIR)|g' \
	-e 's|@KROC_ARCHINCDIR[@]|$(KROC_ARCHINCDIR)|g' \
	-e 's|@KROC_MANDIR[@]|$(KROC_MANDIR)|g' \
	-e 's|@KROC_KROCDIR[@]|$(KROC_KROCDIR)|g' \
	-e 's|@KROC_WASMDIR[@]|$(KROC_WASMDIR)|g' \
	-e 's|@NODE[@]|$(NODE)|g' \
	-e 's|@KROC_CONFIGDIR[@]|$(KROC_CONFIGDIR)|g' \
	-e 's|@KROC_EXAMPLESDIR[@]|$(KROC_EXAMPLESDIR)|g' \
	-e 's|@TVM_ARCHINCDIR[@]|$(TVM_ARCHINCDIR)|g' \
	-e 's|@TVM_BINDIR[@]|$(TVM_BINDIR)|g' \
	-e 's|@TVM_LIBDIR[@]|$(TVM_LIBDIR)|g' \
	-e 's|@TVM_TVMDIR[@]|$(TVM_TVMDIR)|g' \
	-e 's|@TVM_EXAMPLESDIR[@]|$(TVM_EXAMPLESDIR)|g' \
	-e 's|@ACLOCALDIR[@]|$(ACLOCALDIR)|g' \
	-e 's|@CONFFILEPREFIX[@]|$(CONFFILEPREFIX)|g' \
	-e 's|@ENV_LIBRARY_PATH[@]|$(ENV_LIBRARY_PATH)|g' \
	$(libraries_edit)

$(generated_scripts): Makefile
	rm -f $@ $@.tmp
	$(edit) '$(srcdir)/$@.in' >$@.tmp
	chmod +x $@.tmp
	chmod a-w $@.tmp
	mv $@.tmp $@

razor-setup.csh: $(srcdir)/razor-setup.csh.in
razor-setup.sh: $(srcdir)/razor-setup.sh.in
razor: $(srcdir)/razor.in
razor-wasm-run: $(srcdir)/razor-wasm-run.in
occbuild: $(srcdir)/occbuild.in

if OCCAM_TARGET_WASM
if OCCBUILD_KROC
# The driver in the build tree knows where the kernel's headers and libraries
# are in this build (for --in-tree).  The one that is installed must not name
# the directories of a build: it gets those of the installation instead,
# once the scripts are installed.
install-exec-local: install-binSCRIPTS
	rm -f razor.inst
	sed -e 's|@KROC_CCSP_CINCPATH[@]|-I$$razor_archincdir|g' \
	    -e 's|@KROC_CCSP_LIBPATH[@]|-L$$razor_archlibdir|g' \
	    '$(srcdir)/razor.in' | $(edit) >razor.inst
	$(INSTALL_SCRIPT) razor.inst "$(DESTDIR)$(bindir)/`echo razor | sed '$(transform)'`"
	rm -f razor.inst
endif
endif
