## Process this file with automake to produce Makefile.in

@SET_MAKE@

AUTOMAKE_OPTIONS = foreign no-dependencies
ACLOCAL_AMFLAGS = -I ../../../m4

OCCBUILD = @OCCBUILD@

# Every program is built twice over: PROGRAM.wasm with its launcher, to run
# from the command line, and PROGRAM.html, the page that has the program
# and everything it needs in one file.
PROGRAM_OPTS = --razor-opts --html

checks = \
	checks/canvastest.mjs \
	checks/coverage.mjs \
	checks/domtest.mjs \
	checks/form.mjs \
	checks/form-node.mjs \
	checks/noask.mjs \
	checks/sketch.mjs \
	checks/terminal.mjs \
	checks/terminals.mjs

raster_checks = \
	checks/mrevents.mjs \
	checks/oldnames.mjs \
	checks/rastertest.mjs \
	checks/sdltest.mjs

EXTRA_DIST = \
	canvastest.occ \
	check.mjs \
	domtest.occ \
	form.occ \
	noask.occ \
	oldnames.occ \
	rastertest.occ \
	sketch.occ \
	terminal.occ \
	terminals.occ \
	$(checks) \
	$(raster_checks)

if BUILD_WEB_EXAMPLES
web_examples = \
	canvastest \
	domtest \
	form \
	noask \
	sketch \
	terminal \
	terminals
endif

# Programs with a raster display.  Two of them are examples of the SDL
# raster library, compiled here as they are.
if BUILD_WEBRASTER_EXAMPLES
raster_examples = \
	mrevents \
	oldnames \
	rastertest \
	sdltest

borrowed_sources = \
	mrevents.occ \
	sdltest.occ
endif

examples = $(web_examples) $(raster_examples)

all-local: $(examples)

install-exec-local: $(examples)
	$(OCCBUILD) --install-examples web --prefix "$(prefix)" --destdir "$(DESTDIR)" $(examples)

clean-local:
	-$(OCCBUILD) --clean $(examples)
	rm -f $(borrowed_sources)
	rm -rf check-profile-*

SUFFIXES = .occ

# Depend on toolchain so targets rebuild when compiler/runtime changes
TOOLCHAIN_DEPS = \
	$(KROC_BUILD_ROOT)/compiler/occ21/occ21 \
	$(KROC_BUILD_ROOT)/translator/tranx86/tranx86 \
	$(KROC_BUILD_ROOT)/runtime/ccsp/libccsp.a

# ... and on the libraries, and on the plug-in of the host that a page
# carries
WEB_DEPS = \
	$(KROC_BUILD_ROOT)/stdlib/web/libsrc/dom.lib \
	$(KROC_BUILD_ROOT)/stdlib/web/libsrc/canvas.lib \
	$(KROC_BUILD_ROOT)/stdlib/web/libsrc/webterm.lib \
	$(srcdir)/../../../runtime/wasmhost/razor-plugin-web.js

RASTER_DEPS = \
	$(KROC_BUILD_ROOT)/stdlib/web/libsrc/webraster.lib \
	$(KROC_BUILD_ROOT)/stdlib/web/libsrc/sdlraster.lib \
	$(KROC_BUILD_ROOT)/stdlib/web/libsrc/miniraster.lib

$(examples): $(TOOLCHAIN_DEPS) $(WEB_DEPS)
$(raster_examples): $(RASTER_DEPS)

.occ:
	$(OCCBUILD) $(PROGRAM_OPTS) --program $<

# The sources of the SDL raster library's examples are copied, not compiled
# where they are: the compiler takes no source whose name, with the
# directories in front of it, is longer than 123 characters.
sdlraster_examples = $(srcdir)/../../../contrib/sdlraster/examples

mrevents.occ: $(sdlraster_examples)/mrevents.occ
	cp $(sdlraster_examples)/mrevents.occ mrevents.occ

sdltest.occ: $(sdlraster_examples)/sdltest.occ
	cp $(sdlraster_examples)/sdltest.occ sdltest.occ

# While the libraries are not installed, their include files are in their
# source directories.  occbuild finds those for a source that is itself in
# a source directory; for these two they are named.
borrowed_search = \
	--search $(srcdir)/../libsrc \
	--search $(srcdir)/../../../examples/course/libsrc \
	--search $(srcdir)/../../../contrib/raster/libsrc/base

mrevents: mrevents.occ
	$(OCCBUILD) $(borrowed_search) $(PROGRAM_OPTS) --program mrevents.occ

sdltest: sdltest.occ
	$(OCCBUILD) $(borrowed_search) $(PROGRAM_OPTS) --program sdltest.occ

#{{{  make check
# Each check is a module for check.mjs, which runs the programs under node
# and, with the DevTools driver of the JavaScript host's own tests, in
# headless Chrome.  A check that needs a browser is skipped where there is
# none.
wasmhost_builddir = $(KROC_BUILD_ROOT)/runtime/wasmhost
cdp = $(srcdir)/../../../runtime/wasmhost/tests/cdp.mjs

if BUILD_WEB_EXAMPLES
if BUILD_WEBRASTER_EXAMPLES
TESTS = $(checks) $(raster_checks)
else
TESTS = $(checks)
endif
endif

TEST_EXTENSIONS = .mjs
if WEB_HAVE_NODE
MJS_LOG_COMPILER = $(NODE)
AM_MJS_LOG_FLAGS = $(srcdir)/check.mjs --build . --source $(srcdir) --host $(wasmhost_builddir) --cdp $(cdp)
else
# without node the checks cannot be made: every one is skipped
MJS_LOG_COMPILER = $(SHELL)
AM_MJS_LOG_FLAGS = -c 'echo "node was not found when the examples were configured: not run"; exit 77' skip
endif
#}}}
