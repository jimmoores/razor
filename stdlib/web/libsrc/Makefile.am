## Process this file with automake to produce Makefile.in

@SET_MAKE@

AUTOMAKE_OPTIONS = foreign no-dependencies
ACLOCAL_AMFLAGS = -I ../../../m4

OCCBUILD = @OCCBUILD@
CFLAGS = @CFLAGS@ @DEFS@ @OCCBUILD_CFLAGS@

EXTRA_DIST = \
	canvas-c.c \
	canvas.inc \
	canvas.occ \
	dom-c.c \
	dom.inc \
	dom.occ \
	sdlcompat.occ \
	sdlkeys.inc \
	web.h \
	webraster-c.c \
	webraster.occ \
	webterm-c.c \
	webterm.inc \
	webterm.occ

if BUILD_WEB
dom_lib_objs = \
	dom.tce \
	dom-c.o

canvas_lib_objs = \
	canvas.tce \
	canvas-c.o

webterm_lib_objs = \
	webterm.tce \
	webterm-c.o

web_libs = dom.lib canvas.lib webterm.lib
web_includes = $(srcdir)/dom.inc $(srcdir)/canvas.inc $(srcdir)/webterm.inc
endif

if BUILD_WEBRASTER
webraster_lib_objs = \
	webraster.tce \
	webraster-c.o

webraster_libs = webraster.lib
endif

if BUILD_SDLCOMPAT
# The compatibility layer of the SDL raster library (the interfaces that
# came before raster.display), from that library's own sources.
sdlraster_srcdir = $(srcdir)/../../../contrib/sdlraster/libsrc

sdlraster_lib_objs = \
	sdlcompat.tce \
	sdlrcompat-c.o

sdlraster_libs = sdlraster.lib miniraster.lib
sdlraster_includes = $(srcdir)/sdlkeys.inc sdlrcompat.inc
endif

libs = $(web_libs) $(webraster_libs) $(sdlraster_libs)
includes = $(web_includes) $(sdlraster_includes)

all-local: $(libs) $(includes)

dom.lib: $(dom_lib_objs)
	$(OCCBUILD) --library dom.lib --include dom.inc $(dom_lib_objs)

canvas.lib: $(canvas_lib_objs)
	$(OCCBUILD) --library canvas.lib --need dom --include canvas.inc $(canvas_lib_objs)

webterm.lib: $(webterm_lib_objs)
	$(OCCBUILD) --library webterm.lib --need dom --include webterm.inc $(webterm_lib_objs)

webraster.lib: $(webraster_lib_objs)
	$(OCCBUILD) --library webraster.lib --need raster --need canvas $(webraster_lib_objs)

# A program that includes sdlraster.module gets webraster, the key symbols
# that it would have from occSDL, and the compatibility layer.
sdlraster.lib: $(sdlraster_lib_objs) sdlrcompat.inc
	$(OCCBUILD) --library sdlraster.lib --need webraster --include sdlkeys.inc --include sdlrcompat.inc $(sdlraster_lib_objs)

# Using miniraster.lib just gets you sdlraster, as it does with SDL.
miniraster.lib: sdlraster.lib
	$(OCCBUILD) --library miniraster.lib --need sdlraster

# The compatibility layer is written against the SDL library: it includes
# occSDL.module, for the key symbols and for the types that the display's
# own operations name, and it names the display with #USE "sdlraster".  It is
# compiled as it is, with a directory in front of the search path that has
# both: under the first name the key symbols and the types that the display
# names here, and under the second the object of webraster.  Nothing in that
# directory is installed or used for anything else.
compat/built: webraster.tce
	$(MKDIR_P) compat
	( echo '#INCLUDE "canvas.module"'; echo '#INCLUDE "sdlkeys.inc"' ) > compat/occSDL.module
	cp webraster.tce compat/sdlraster.tce
	echo timestamp > compat/built

sdlcompat.tce: $(srcdir)/sdlcompat.occ $(sdlraster_srcdir)/sdlrcompat.occ $(sdlraster_srcdir)/sdlrcompat.inc $(srcdir)/sdlkeys.inc compat/built
	$(OCCBUILD) --search compat --search $(sdlraster_srcdir) --object $(srcdir)/sdlcompat.occ

sdlrcompat-c.o: $(sdlraster_srcdir)/sdlrcompat-c.c
	$(CC) $(CFLAGS) -c -o sdlrcompat-c.o $(sdlraster_srcdir)/sdlrcompat-c.c

# sdlraster.module includes it, so it has to be where the module is.
sdlrcompat.inc: $(sdlraster_srcdir)/sdlrcompat.inc
	cp $(sdlraster_srcdir)/sdlrcompat.inc sdlrcompat.inc

install-exec-local: $(libs) $(includes)
	$(OCCBUILD) --install --prefix "$(prefix)" --destdir "$(DESTDIR)" $(libs) $(includes)

clean-local:
	-$(OCCBUILD) --clean $(libs) $(dom_lib_objs) $(canvas_lib_objs) $(webterm_lib_objs) $(webraster_lib_objs) $(sdlraster_lib_objs)
	rm -rf compat
	rm -f sdlrcompat.inc

SUFFIXES = .occ .tce .lib

.c.o:
	$(CC) $(CFLAGS) -c $<

.occ.tce:
	$(OCCBUILD) --object $<

#{{{  dependencies
dom.tce: $(srcdir)/dom.inc
dom-c.o: $(srcdir)/web.h
canvas.tce: dom.lib $(srcdir)/canvas.inc
canvas-c.o: $(srcdir)/web.h
webterm.tce: dom.lib $(srcdir)/webterm.inc
webterm-c.o: $(srcdir)/web.h
webraster.tce: canvas.lib
webraster-c.o: $(srcdir)/web.h
#}}}
