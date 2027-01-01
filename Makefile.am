# -*- Mode: Makefile -*-
#
# Makefile.am - top level automake file for Raptor
#
# Copyright (C) 2000-2013 David Beckett http://www.dajobe.org/
# Copyright (C) 2000-2005 University of Bristol, UK http://www.bristol.ac.uk/
# 
# This package is Free Software and part of Redland http://librdf.org/
# 
# It is licensed under the following three licenses as alternatives:
#   1. GNU Lesser General Public License (LGPL) V2.1 or any newer version
#   2. GNU General Public License (GPL) V2 or any newer version
#   3. Apache License, V2.0 or any newer version
# 
# You may not use this file except in compliance with at least one of
# the above three licenses.
# 
# See LICENSE.html or LICENSE.txt at the top of this package for the
# complete terms and further detail along with the license texts for
# the licenses in COPYING.LIB, COPYING and LICENSE-2.0.txt respectively.
# 
# 


SUBDIRS = librdfa src utils docs data tests examples scripts

pkgconfigdir = $(libdir)/pkgconfig
pkgconfig_DATA = raptor2.pc

EXTRA_DIST=\
CMakeLists.txt \
cmake/FindYAJL.cmake \
cmake/RaptorICU.cmake \
README                README.md LICENSE.txt \
README.html NEWS.html LICENSE.html INSTALL.html \
README-cmake.md \
RELEASE.html \
LICENSE-2.0.txt NOTICE \
UPGRADING.html \
raptor2.rdf.in \
autogen.sh \
raptor2.spec.in \
raptor2.pc.in \
libfsp/fsp.c \
libfsp/fsp.h \
libfsp/fsp_internal.h \
libfsp/scripts/postprocess-flex.py \
libfsp/scripts/postprocess-bison.py

if RELEASE_VERSION
EXTRA_DIST += raptor2.spec
endif

DISTCHECK_CONFIGURE_FLAGS=--enable-gtk-doc

# Cached HTML can be up to date even when man page generation failed.
# Check the copies staged for the archive after all subdirectories ran.
dist-hook:
	@for page in utils/rapper.html docs/libraptor2.html; do \
	  if ! grep '<h2 id="DESCRIPTION">' "$(distdir)/$$page" >/dev/null; then \
	    echo "$(distdir)/$$page: missing DESCRIPTION section" >&2; \
	    exit 1; \
	  fi; \
	done

if MAINTAINER_MODE

# Create text and Markdown files from HTML sources
PANDOC=pandoc
HTML_TO_TEXT=$(PANDOC) --from=html --to=plain --wrap=auto --columns=80

SUFFIXES = .html .txt

.html.txt:
	$(HTML_TO_TEXT) $< > $@

$(srcdir)/README: $(srcdir)/README.html
	$(HTML_TO_TEXT) $< > $@

# README.md is committed for GitHub; do not reformat it by hand
README_BASE_URL = https://librdf.org/raptor/
$(srcdir)/README.md: $(srcdir)/README.html $(top_srcdir)/scripts/fix-readme-html.py \
                     $(srcdir)/Makefile.am
	@set -e; trap 'rm -f "$@.html" "$@.tmp"' 0; \
	$(PYTHON3) "$(top_srcdir)/scripts/fix-readme-html.py" \
	  --base-url "$(README_BASE_URL)" "$<" > "$@.html"; \
	$(PANDOC) --from=html --to=gfm --wrap=auto --columns=80 "$@.html" --output="$@.tmp"; \
	mv "$@.tmp" "$@"

$(srcdir)/NEWS: $(srcdir)/NEWS.html
	$(HTML_TO_TEXT) $< > $@

endif

# Some people need a little help ;-)
test: check
