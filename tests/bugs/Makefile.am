TESTS=raptor_issue70a_test$(EXEEXT) raptor_issue70b_test$(EXEEXT) \
	raptor_issue88_test$(EXEEXT) raptor_issue89_test$(EXEEXT) \
	raptor_issue110_test$(EXEEXT) raptor_issue121_test$(EXEEXT) \
	raptor_issue132_test$(EXEEXT) raptor_issue135_test$(EXEEXT) \
	raptor_parser_cleanup_test$(EXEEXT) \
	raptor_turtle_streaming_test$(EXEEXT)

if RAPTOR_PARSER_TRIG
if RAPTOR_PARSER_TURTLE
TESTS += raptor_issue122_test$(EXEEXT)
endif
endif

if RAPTOR_PARSER_RDFA
TESTS += raptor_issue113_test$(EXEEXT)
endif

if RAPTOR_SERIALIZER_RDFXML_ABBREV
TESTS += raptor_issue116_test$(EXEEXT)
TESTS += raptor_issue117_test$(EXEEXT)
endif

if RAPTOR_ISSUE142_TEST
TESTS += raptor_issue142_test$(EXEEXT)
endif

AM_CPPFLAGS=-I$(top_srcdir)/src
AM_CFLAGS= -I$(top_builddir)/src @CFLAGS@ $(MEM)
AM_LDFLAGS=$(MEM_LIBS)

RAPTOR_IMPL_LIBS=$(top_builddir)/src/libraptor2_impl.la
if LIBRDFA
RAPTOR_IMPL_LIBS += $(top_builddir)/librdfa/librdfa.la
endif
RAPTOR_IMPL_LIBS += @RAPTOR_LDFLAGS@

EXTRA_PROGRAMS=$(TESTS)

CLEANFILES=$(TESTS)

EXTRA_DIST=CMakeLists.txt issue117.nt

if RAPTOR_SERIALIZER_RDFXML_ABBREV
if RAPTOR_PARSER_NTRIPLES
check-local:
	@$(MAKE) -C $(top_builddir)/utils rapper$(EXEEXT)
	@for flags in "-q" "-q -e"; do \
	  status=0; \
	  $(top_builddir)/utils/rapper$(EXEEXT) $$flags -i ntriples -o rdfxml-xmp \
	    "$(srcdir)/issue117.nt" >/dev/null 2>&1 || status=$$?; \
	  if test $$status != 1; then \
	    echo "Expected rapper $$flags to exit 1, got $$status"; exit 1; \
	  fi; \
	done
endif
endif

raptor_issue70a_test_SOURCES=issue70a.c
raptor_issue70a_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue70b_test_SOURCES=issue70b.c
raptor_issue70b_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue88_test_SOURCES=issue88.c
raptor_issue88_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue89_test_SOURCES=issue89.c
raptor_issue89_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue110_test_SOURCES=issue110.c
raptor_issue110_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue113_test_SOURCES=issue113.c
raptor_issue113_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue116_test_SOURCES=issue116.c
raptor_issue116_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue117_test_SOURCES=issue117.c
raptor_issue117_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue121_test_SOURCES=issue121.c
raptor_issue121_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue122_test_SOURCES=issue122.c
raptor_issue122_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue132_test_SOURCES=issue132.c
raptor_issue132_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue135_test_SOURCES=issue135.c
raptor_issue135_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_parser_cleanup_test_SOURCES=parser_cleanup.c
raptor_parser_cleanup_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_turtle_streaming_test_SOURCES=turtle_streaming.c
raptor_turtle_streaming_test_LDADD=$(RAPTOR_IMPL_LIBS)

# The issue 142 tests inject faults through a linker with GNU --wrap
# support.  Each part of the library has its tests in a file of its own.
# Keep the wrapped functions in sync with CMakeLists.txt.
raptor_issue142_test_SOURCES=issue142.c issue142.h
raptor_issue142_test_SOURCES+=issue142_world.c
raptor_issue142_test_SOURCES+=issue142_iostream.c
raptor_issue142_test_SOURCES+=issue142_serializer.c
raptor_issue142_test_SOURCES+=issue142_rdfxml_serializer.c
raptor_issue142_test_SOURCES+=issue142_sax2.c
raptor_issue142_test_SOURCES+=issue142_rdfxml.c
raptor_issue142_test_SOURCES+=issue142_rss.c
raptor_issue142_test_SOURCES+=issue142_rss_serializer.c
raptor_issue142_test_SOURCES+=issue142_turtle.c
raptor_issue142_test_SOURCES+=issue142_turtle_lexer.c
raptor_issue142_test_SOURCES+=issue142_turtle_serializer.c
raptor_issue142_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue142_test_LDFLAGS=$(AM_LDFLAGS) \
	-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=xmlStrdup \
	-Wl,--wrap=raptor_term_print_as_ntriples,--wrap=raptor_new_namespaces \
	-Wl,--wrap=xmlCreatePushParserCtxt,--wrap=raptor_namespace_format_as_xml \
	-Wl,--wrap=xmlNewText,--wrap=xmlParseChunk \
	-Wl,--wrap=xmlParseCtxtExternalEntity \
	-Wl,--wrap=raptor_init_parser_grddl_common \
	-Wl,--wrap=raptor_terminate_parser_grddl_common \
	-Wl,--wrap=xsltNewSecurityPrefs
