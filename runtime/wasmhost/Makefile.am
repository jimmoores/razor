## process this file with automake to produce Makefile.in

@SET_MAKE@

AUTOMAKE_OPTIONS = foreign no-dependencies

# The JavaScript host of Razor WebAssembly programs: what runs a program
# under node (razor-node.mjs), what runs one in a browser page, and what
# packs a program into such a page (razor-pack.mjs).
#
# FILES names the files that make up the host, one per line (empty lines and
# lines that start with "#" are ignored).  They are installed side by side
# and find each other by relative name.
wasmdir = $(datadir)/razor/wasm

EXTRA_DIST = FILES README \
	tests/run.mjs \
	tests/cdp.mjs \
	tests/test-term.mjs \
	tests/test-core.mjs \
	tests/test-node.mjs \
	tests/test-pty.mjs \
	tests/test-pack.mjs \
	tests/test-browser.mjs \
	tests/fake.c \
	tests/ptyrun.py \
	tests/razor-plugin-test.js

# Before the host is installed it is used from the build directory (by
# "razor --html", "occbuild --run" and "make check" in the rest of the
# tree), so in a build directory of its own the files are linked in.
all-local: host-files.stamp

host-files.stamp: $(srcdir)/FILES Makefile
	@if test "$(srcdir)" != .; then \
	  while read f rest; do \
	    case "$$f" in \
	      "" | \#*) continue ;; \
	    esac; \
	    rm -f "$$f"; \
	    echo " $(LN_S) $(abs_srcdir)/$$f $$f"; \
	    $(LN_S) "$(abs_srcdir)/$$f" "$$f" || exit 1; \
	  done < $(srcdir)/FILES; \
	fi
	@echo timestamp > $@

install-data-local:
	@$(NORMAL_INSTALL)
	$(MKDIR_P) "$(DESTDIR)$(wasmdir)"
	@while read f rest; do \
	  case "$$f" in \
	    "" | \#*) continue ;; \
	  esac; \
	  echo " $(INSTALL_DATA) $(srcdir)/$$f $(DESTDIR)$(wasmdir)/$$f"; \
	  $(INSTALL_DATA) "$(srcdir)/$$f" "$(DESTDIR)$(wasmdir)/$$f" || exit 1; \
	done < $(srcdir)/FILES

uninstall-local:
	@$(NORMAL_UNINSTALL)
	@while read f rest; do \
	  case "$$f" in \
	    "" | \#*) continue ;; \
	  esac; \
	  echo " rm -f $(DESTDIR)$(wasmdir)/$$f"; \
	  rm -f "$(DESTDIR)$(wasmdir)/$$f"; \
	done < $(srcdir)/FILES

# Automake cannot read the list, so the files it names are put into a
# distribution here.
dist-hook:
	@while read f rest; do \
	  case "$$f" in \
	    "" | \#*) continue ;; \
	  esac; \
	  echo " cp -p $(srcdir)/$$f $(distdir)/$$f"; \
	  cp -p "$(srcdir)/$$f" "$(distdir)/$$f" || exit 1; \
	done < $(srcdir)/FILES

# The host's own tests.  tests/run.mjs says what they are; it skips those
# that need Chrome or python where there is none.
check-local:
	@if test "x$(NODE)" = xno; then \
	  echo "SKIP: the tests of the WebAssembly host: node was not found when this directory was configured"; \
	elif test "x$(TARGET_CC)" = x; then \
	  echo "SKIP: the tests of the WebAssembly host: no C compiler for wasm32 is known here (TARGET_CC)"; \
	else \
	  echo " $(NODE) $(srcdir)/tests/run.mjs --cc \"$(TARGET_CC)\""; \
	  $(NODE) "$(srcdir)/tests/run.mjs" --cc "$(TARGET_CC)" || exit 1; \
	fi

clean-local:
	@if test "$(srcdir)" != .; then \
	  while read f rest; do \
	    case "$$f" in \
	      "" | \#*) continue ;; \
	    esac; \
	    rm -f "$$f"; \
	  done < $(srcdir)/FILES; \
	fi
	rm -f host-files.stamp
