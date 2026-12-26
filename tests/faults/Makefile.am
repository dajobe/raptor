# -*- Mode: Makefile -*-
#
# Makefile.am - automake file for Raptor fault injection tests
#
# Copyright (C) 2026, Dave Beckett https://www.dajobe.org/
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

TESTS=

if RAPTOR_FAULTS_TEST
TESTS += raptor_faults_test$(EXEEXT)
endif

AM_CPPFLAGS=-I$(top_srcdir)/src
AM_CFLAGS= -I$(top_builddir)/src @CFLAGS@ $(MEM)
AM_LDFLAGS=$(MEM_LIBS)

RAPTOR_IMPL_LIBS=$(top_builddir)/src/libraptor2_impl.la
if LIBRDFA
RAPTOR_IMPL_LIBS += $(top_builddir)/librdfa/librdfa.la
endif
RAPTOR_IMPL_LIBS += @RAPTOR_LDFLAGS@

EXTRA_PROGRAMS=raptor_faults_test

CLEANFILES=$(EXTRA_PROGRAMS)

EXTRA_DIST=CMakeLists.txt

# The tests inject faults through a linker with GNU --wrap support.  Each
# part of the library has its tests in a file of its own.
# Keep the wrapped functions in sync with CMakeLists.txt.
#
# Every file is built whatever parsers and serializers there are: a file
# leaves out the tests of what the build does not have.
raptor_faults_test_SOURCES=main.c faults.h
raptor_faults_test_SOURCES+=inject.c support.c
raptor_faults_test_SOURCES+=parser_sweeps.c serializer_sweeps.c
raptor_faults_test_SOURCES+=world.c
raptor_faults_test_SOURCES+=term.c
raptor_faults_test_SOURCES+=www.c
raptor_faults_test_SOURCES+=iostream.c
raptor_faults_test_SOURCES+=serializer.c
raptor_faults_test_SOURCES+=rdfxml_serializer.c
raptor_faults_test_SOURCES+=sax2.c
raptor_faults_test_SOURCES+=rdfxml.c
raptor_faults_test_SOURCES+=rss.c
raptor_faults_test_SOURCES+=rss_serializer.c
raptor_faults_test_SOURCES+=ntriples.c
raptor_faults_test_SOURCES+=json.c
raptor_faults_test_SOURCES+=turtle.c
raptor_faults_test_SOURCES+=turtle_lexer.c
raptor_faults_test_SOURCES+=turtle_serializer.c
raptor_faults_test_SOURCES+=rdfa.c
raptor_faults_test_SOURCES+=grddl.c
raptor_faults_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_faults_test_LDFLAGS=$(AM_LDFLAGS) \
	-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=xmlStrdup \
	-Wl,--wrap=raptor_term_print_as_ntriples,--wrap=raptor_new_namespaces \
	-Wl,--wrap=xmlCreatePushParserCtxt,--wrap=raptor_namespace_format_as_xml \
	-Wl,--wrap=xmlNewText,--wrap=xmlParseChunk \
	-Wl,--wrap=xmlParseCtxtExternalEntity \
	-Wl,--wrap=yajl_alloc,--wrap=yajl_get_error \
	-Wl,--wrap=raptor_init_parser_grddl_common \
	-Wl,--wrap=raptor_terminate_parser_grddl_common \
	-Wl,--wrap=xsltNewSecurityPrefs \
	-Wl,--wrap=curl_slist_append,--wrap=curl_easy_setopt
