TESTS=raptor_issue70a_test$(EXEEXT) \
	raptor_issue61_test$(EXEEXT) raptor_issue110_test$(EXEEXT) \
	raptor_issue146_test$(EXEEXT) raptor_issue151_test$(EXEEXT) \
	raptor_issue156_test$(EXEEXT) \
	raptor_issue158_test$(EXEEXT) raptor_issue165_test$(EXEEXT) \
	raptor_issue190_test$(EXEEXT) \
	raptor_parser_cleanup_test$(EXEEXT) \
	raptor_turtle_line_numbers_test$(EXEEXT)

if RAPTOR_PARSER_RDFXML
TESTS += raptor_issue143_test$(EXEEXT)
TESTS += raptor_issue152_test$(EXEEXT)
TESTS += raptor_issue182_test$(EXEEXT)
TESTS += raptor_issue189_test$(EXEEXT)
endif

if RAPTOR_PARSER_TURTLE
TESTS += raptor_issue148_test$(EXEEXT)
endif

if RAPTOR_PARSER_NTRIPLES
TESTS += raptor_issue70b_test$(EXEEXT)
TESTS += raptor_issue121_test$(EXEEXT)
TESTS += raptor_issue157_test$(EXEEXT)
if RAPTOR_PARSER_NQUADS
TESTS += raptor_issue132_test$(EXEEXT)
TESTS += raptor_issue135_test$(EXEEXT)
endif
endif

if RAPTOR_PARSER_GUESS
if RAPTOR_PARSER_NTRIPLES
if RAPTOR_WWW_LIBCURL
TESTS += raptor_issue163_test$(EXEEXT)
endif
TESTS += raptor_issue164_test$(EXEEXT)
TESTS += raptor_issue168_test$(EXEEXT)
if RAPTOR_PARSER_RDFXML
TESTS += raptor_issue167_test$(EXEEXT)
endif
endif
endif

if RAPTOR_PARSER_TRIG
if RAPTOR_PARSER_TURTLE
TESTS += raptor_issue88_test$(EXEEXT)
TESTS += raptor_issue89_test$(EXEEXT)
TESTS += raptor_issue122_test$(EXEEXT)
TESTS += raptor_turtle_streaming_test$(EXEEXT)
endif
endif

if RAPTOR_PARSER_RDFA
TESTS += raptor_issue113_test$(EXEEXT)
endif

if RAPTOR_PARSER_GRDDL
TESTS += raptor_issue178_test$(EXEEXT)
endif

if RAPTOR_SERIALIZER_RDFXML_ABBREV
TESTS += raptor_issue116_test$(EXEEXT)
TESTS += raptor_issue117_test$(EXEEXT)
endif

if RAPTOR_SERIALIZER_DOT
TESTS += raptor_issue149_test$(EXEEXT)
TESTS += raptor_issue150_test$(EXEEXT)
TESTS += raptor_issue159_test$(EXEEXT)
endif

if RAPTOR_SERIALIZER_TURTLE
TESTS += raptor_issue160_test$(EXEEXT)
endif

if RAPTOR_XML_LIBXML
TESTS += raptor_libxml_handler_restore_test$(EXEEXT)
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

EXTRA_DIST=CMakeLists.txt issue117.nt issue151.cmake issue151.nt \
	issue169.c issue169.cmake

RAPPER_CHECKS=

if RAPTOR_SERIALIZER_RDFXML_ABBREV
if RAPTOR_PARSER_NTRIPLES
RAPPER_CHECKS += check-rapper-issue117
endif
endif

if RAPTOR_PARSER_GUESS
if RAPTOR_PARSER_NTRIPLES
if RAPTOR_SERIALIZER_NTRIPLES
RAPPER_CHECKS += check-rapper-issue151
endif
endif
endif

check-local: $(RAPPER_CHECKS)

.PHONY: check-rapper check-rapper-issue117 check-rapper-issue151

check-rapper:
	@$(MAKE) -C $(top_builddir)/utils rapper$(EXEEXT)

check-rapper-issue117: check-rapper
	@for flags in "-q" "-q -e" "-q -k"; do \
	  status=0; \
	  $(top_builddir)/utils/rapper$(EXEEXT) $$flags -i ntriples -o rdfxml-xmp \
	    "$(srcdir)/issue117.nt" >/dev/null 2>&1 || status=$$?; \
	  if test $$status != 1; then \
	    echo "Expected rapper $$flags to exit 1, got $$status"; exit 1; \
	  fi; \
	done

# Check exit status, triples and diagnostics for a recoverable error.
check-rapper-issue151: check-rapper
	@for case in "-i ntriples:1:1:1" "-g:1:1:1" \
	             "-e -i ntriples:0:2:0" "-e -g:0:2:0" \
	             "-k -i ntriples:1:2:1" "-k -g:1:2:1" \
	             "-e -k -g:1:2:1" "-k -e -g:0:2:0"; do \
	  flags=`echo "$$case" | sed "s/:.*//"`; \
	  expected=`echo "$$case" | sed "s/^[^:]*://"`; \
	  status=0; \
	  $(top_builddir)/utils/rapper$(EXEEXT) -q $$flags -o ntriples \
	    "$(srcdir)/issue151.nt" http://example.org/issue151.nt \
	    >issue151.res 2>issue151.err || status=$$?; \
	  got="$$status:`grep -c example issue151.res`:`grep -c 'Error -' issue151.err`"; \
	  rm -f issue151.res issue151.err; \
	  if test "$$got" != "$$expected"; then \
	    echo "Expected rapper $$flags to give $$expected, got $$got"; \
	    exit 1; \
	  fi; \
	done

raptor_issue61_test_SOURCES=issue61.c
raptor_issue61_test_LDADD=$(RAPTOR_IMPL_LIBS)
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
raptor_issue143_test_SOURCES=issue143.c
raptor_issue143_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue146_test_SOURCES=issue146.c
raptor_issue146_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue148_test_SOURCES=issue148.c
raptor_issue148_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue149_test_SOURCES=issue149.c
raptor_issue149_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue150_test_SOURCES=issue150.c
raptor_issue150_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue151_test_SOURCES=issue151.c
raptor_issue151_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue152_test_SOURCES=issue152.c
raptor_issue152_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue182_test_SOURCES=issue182.c
raptor_issue182_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue189_test_SOURCES=issue189.c
raptor_issue189_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue190_test_SOURCES=issue190.c
raptor_issue190_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue156_test_SOURCES=issue156.c
raptor_issue156_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue157_test_SOURCES=issue157.c
raptor_issue157_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue158_test_SOURCES=issue158.c
raptor_issue158_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue159_test_SOURCES=issue159.c
raptor_issue159_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue160_test_SOURCES=issue160.c
raptor_issue160_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue163_test_SOURCES=issue163.c
raptor_issue163_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue164_test_SOURCES=issue164.c
raptor_issue164_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue165_test_SOURCES=issue165.c
raptor_issue165_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue167_test_SOURCES=issue167.c
raptor_issue167_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue168_test_SOURCES=issue168.c
raptor_issue168_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_libxml_handler_restore_test_SOURCES=libxml_handler_restore.c
raptor_libxml_handler_restore_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_parser_cleanup_test_SOURCES=parser_cleanup.c
raptor_parser_cleanup_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_turtle_line_numbers_test_SOURCES=turtle_line_numbers.c
raptor_turtle_line_numbers_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_turtle_streaming_test_SOURCES=turtle_streaming.c
raptor_turtle_streaming_test_LDADD=$(RAPTOR_IMPL_LIBS)
raptor_issue178_test_SOURCES=issue178.c
raptor_issue178_test_LDADD=$(RAPTOR_IMPL_LIBS)
