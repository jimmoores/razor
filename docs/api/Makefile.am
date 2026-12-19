## process this file with automake to produce Makefile.in

@SET_MAKE@
OCCAMDOC = @OCCAMDOC@

docsrc = \
	$(KROC_SRC_ROOT)/stdlib/*/libsrc \
	$(KROC_SRC_ROOT)/contrib/*/libsrc \
	$(KROC_BUILD_ROOT)/stdlib/*/libsrc \
	$(KROC_BUILD_ROOT)/contrib/*/libsrc

if OCCAMDOC_ENABLED
all-local: output.stamp
endif

if DOC_WEB
docskip =
else
docskip = -path '*/stdlib/web/libsrc' -prune -or
endif

output.stamp:
	-$(OCCAMDOC) -v -f html -d output `find $(docsrc) $(docskip) \( -name '*.occ' -or -name '*.inc' \) -print`
	touch output.stamp

if OCCAMDOC_ENABLED
apidir = $(prefix)/share/razor/doc/$(KROC_TARGET_PREFIX)api
install-data-local:
	@$(mkdir_p) $(DESTDIR)$(apidir)
	@cd output && for f in *; do \
		$(INSTALL_DATA) $$f $(DESTDIR)$(apidir)/$$f; \
	done
endif

clean-local:
	rm -fr output

CLEANFILES = output.stamp
