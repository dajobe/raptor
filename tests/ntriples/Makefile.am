# -*- Mode: Makefile -*-
#
# Makefile.am - automake file for Raptor N-Triples tests
#
# Copyright (C) 2000-2009, David Beckett http://www.dajobe.org/
# Copyright (C) 2000-2004, University of Bristol, UK http://www.bristol.ac.uk/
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

NT_TURTLE_TEST_FILES = test.nt \
nt2013-ex1.nt \
nt2013-ex2.nt \
nt2013-ex3.nt \
nt2013-ex4.nt \
bug-562.nt \
bug-574.nt \
bug-577.nt \
issue77.nt \
issue92.nt \
issue133.nt \
issue137.nt \
issue193.nt

# Only the N-Triples and N-Quads readers accept the old IRI escape.
NT_TEST_FILES = $(NT_TURTLE_TEST_FILES) issue186.nt

NT_OUT_FILES = test.out \
nt2013-ex1.out \
nt2013-ex2.out \
nt2013-ex3.out \
nt2013-ex4.out \
bug-562.out \
bug-574.out \
bug-577.out \
issue77.out \
issue92.out \
issue133.out \
issue137.out \
issue186.out \
issue193.out

NT_BAD_TEST_FILES=bad-00.nt bad-02.nt bad-03.nt bad-04.nt \
bad-05.nt bad-07.nt bad-08.nt bad-09.nt bad-10.nt \
bad-11.nt bad-12.nt bad-13.nt bad-14.nt

NQ_TEST_FILES=testnq-1.nq testnq-optional-context.nq bug-481.nq \
issue133-quads.nq issue186-quads.nq issue193-quads.nq

NQ_OUT_FILES=testnq-1.out testnq-optional-context.out bug-481.out \
issue133-quads.out issue186-quads.out issue193-quads.out

# Used to make N-triples output consistent
BASE_URI=http://librdf.org/raptor/tests/

EXTRA_DIST = \
	CMakeLists.txt \
	check-rdfdiff.cmake check-rdfdiff-hub.cmake \
	cycle.nt cycle-renamed.nt cycle-different.nt \
	rdfdiff-empty.nt \
	rdfdiff-ground-from.nt rdfdiff-ground-to.nt rdfdiff-ground-lang.nt \
	rdfdiff-reordered-a.nt rdfdiff-reordered-b.nt \
	rdfdiff-named-subject-missing.nt \
	rdfdiff-incoming-swap-a.nt rdfdiff-incoming-swap-b.nt \
	rdfdiff-anchored-loops.nt rdfdiff-anchored-cycle.nt \
	rdfdiff-outgoing-swap-a.nt rdfdiff-outgoing-swap-b.nt \
	rdfdiff-nul-a.nt rdfdiff-nul-b.nt \
	rdfdiff-symmetric-a.nt rdfdiff-symmetric-b.nt \
	rdfdiff-ring.nt rdfdiff-ring-renamed.nt rdfdiff-triangles.nt \
	rdfdiff-prism.nt rdfdiff-bipartite.nt \
	rdfdiff-backtrack-a.nt rdfdiff-backtrack-b.nt \
	$(NT_TEST_FILES) \
	$(NT_OUT_FILES) \
	$(NT_BAD_TEST_FILES) \
	$(NQ_TEST_FILES) \
	$(NQ_OUT_FILES)

CLEANFILES = CMakeTests.txt CMakeTmp.txt

RAPPER = $(top_builddir)/utils/rapper
RDFDIFF = $(top_builddir)/utils/rdfdiff

build-rapper:
	@(cd $(top_builddir)/utils ; $(MAKE) rapper$(EXEEXT))

build-rdfdiff:
	@(cd $(top_builddir)/utils && $(MAKE) rdfdiff$(EXEEXT))

NT_TESTS =
if RAPTOR_PARSER_NTRIPLES
NT_TESTS += check-rdfdiff-cycles check-rdfdiff-regressions
if RAPTOR_SERIALIZER_NTRIPLES
NT_TESTS += check-nt check-bad-nt
endif
endif
if RAPTOR_PARSER_NQUADS
if RAPTOR_SERIALIZER_NQUADS
NT_TESTS += check-nq
endif
endif

check-local: build-rapper $(NT_TESTS)

check-rdfdiff-cycles: build-rdfdiff
	$(RDFDIFF) -f ntriples -t ntriples \
	  $(srcdir)/cycle.nt $(srcdir)/cycle-renamed.nt
	@status=0; message=`$(RDFDIFF) -b -f ntriples -t ntriples \
	  $(srcdir)/cycle.nt $(srcdir)/cycle-different.nt 2>&1` || status=$$?; \
	  test $$status -eq 1 && test "$$message" = "Files differ" || \
	  { echo "Unexpected rdfdiff status $$status and output: $$message"; exit 1; }

check-rdfdiff-regressions: build-rdfdiff
	$(RDFDIFF) -f ntriples -t ntriples \
	  $(srcdir)/rdfdiff-ground-from.nt $(srcdir)/rdfdiff-ground-lang.nt
	$(RDFDIFF) -f ntriples -t ntriples \
	  $(srcdir)/rdfdiff-reordered-a.nt $(srcdir)/rdfdiff-reordered-b.nt
	$(RDFDIFF) -f ntriples -t ntriples \
	  $(srcdir)/rdfdiff-reordered-b.nt $(srcdir)/rdfdiff-reordered-a.nt
	$(RDFDIFF) -f ntriples -t ntriples \
	  $(srcdir)/rdfdiff-ring.nt $(srcdir)/rdfdiff-ring-renamed.nt
	$(RDFDIFF) -f ntriples -t ntriples \
	  $(srcdir)/rdfdiff-backtrack-a.nt $(srcdir)/rdfdiff-backtrack-b.nt
	$(RDFDIFF) -f ntriples -t ntriples \
	  $(srcdir)/rdfdiff-backtrack-b.nt $(srcdir)/rdfdiff-backtrack-a.nt
	@for pair in \
	  "rdfdiff-ground-from.nt:rdfdiff-ground-to.nt" \
	  "rdfdiff-reordered-a.nt:rdfdiff-named-subject-missing.nt" \
	  "rdfdiff-incoming-swap-a.nt:rdfdiff-incoming-swap-b.nt" \
	  "rdfdiff-anchored-loops.nt:rdfdiff-anchored-cycle.nt" \
	  "rdfdiff-outgoing-swap-a.nt:rdfdiff-outgoing-swap-b.nt" \
	  "rdfdiff-nul-a.nt:rdfdiff-nul-b.nt" \
	  "rdfdiff-symmetric-a.nt:rdfdiff-symmetric-b.nt" \
	  "rdfdiff-ring.nt:rdfdiff-triangles.nt" \
	  "rdfdiff-triangles.nt:rdfdiff-ring.nt" \
	  "rdfdiff-prism.nt:rdfdiff-bipartite.nt"; do \
	  from=$${pair%%:*}; to=$${pair#*:}; \
	  status=0; message=`$(RDFDIFF) -b -f ntriples -t ntriples \
	    $(srcdir)/$$from $(srcdir)/$$to 2>&1` || status=$$?; \
	  test $$status -eq 1 && test "$$message" = "Files differ" || \
	  { echo "Unexpected rdfdiff status $$status for $$from vs $$to: $$message"; exit 1; }; \
	done
	@for pair in \
	  "bad-00.nt:rdfdiff-empty.nt" \
	  "rdfdiff-empty.nt:bad-00.nt"; do \
	  from=$${pair%%:*}; to=$${pair#*:}; \
	  status=0; message=`$(RDFDIFF) -f ntriples -t ntriples \
	    $(srcdir)/$$from $(srcdir)/$$to 2>&1` || status=$$?; \
	  case "$$message" in *"Failed to parse URI"*) ok=1 ;; *) ok=0 ;; esac; \
	  case "$$message" in *"rdfdiff-empty.nt"*) ok=0 ;; esac; \
	  test $$status -eq 1 && test $$ok -eq 1 || \
	  { echo "Unexpected rdfdiff status $$status for $$from vs $$to: $$message"; exit 1; }; \
	done
	@status=0; message=`$(RDFDIFF) -f ntriples -t ntriples \
	  $(srcdir)/cycle.nt "" 2>&1` || status=$$?; \
	  case "$$message" in *"Failed to create URI"*) ok=1 ;; *) ok=0 ;; esac; \
	  case "$$message" in *"cycle.nt"*) ok=0 ;; esac; \
	  test $$status -eq 2 && test $$ok -eq 1 || \
	  { echo "Unexpected rdfdiff status $$status for bad to_uri: $$message"; exit 1; }
	@from="rdfdiff-hub-from.nt"; to="rdfdiff-hub-to.nt"; \
	  trap 'rm -f "$$from" "$$to"' EXIT HUP INT TERM; \
	  i=1; \
	  while test $$i -le 800; do \
	    printf '_:h <http://example.org/m> _:c%d .\n_:c%d <http://example.org/v> "%d" .\n' $$i $$i $$i; \
	    i=$$((i + 1)); \
	  done > "$$from"; \
	  i=800; \
	  while test $$i -ge 1; do \
	    printf '_:n%d <http://example.org/v> "%d" .\n_:x <http://example.org/m> _:n%d .\n' $$i $$i $$i; \
	    i=$$((i - 1)); \
	  done > "$$to"; \
	  status=0; message=`$(RDFDIFF) -f ntriples -t ntriples \
	    "$$from" "$$to" 2>&1` || status=$$?; \
	  rm -f "$$from" "$$to"; \
	  if test $$status -ne 0 || test -n "$$message"; then \
	    echo "Unexpected rdfdiff status $$status for hub test: $$message"; \
	    exit 1; \
	  fi

if MAINTAINER_MODE
check_nt_deps = $(NT_TEST_FILES)
endif

check-nt: build-rapper $(check_nt_deps)
	@set +e; result=0; \
	$(RECHO) "Testing N-Triples"; \
	base="$@" ; \
	for test in $(NT_TEST_FILES); do \
	  name=`basename $$test .nt` ; \
	  expected="$(srcdir)/$$name.out"; \
	  $(RECHO) $(RECHO_N) "Checking $$test $(RECHO_C)"; \
	  $(RAPPER) -q -i ntriples -o ntriples file:$(srcdir)/$$test $(BASE_URI)$$test > $$base.res 2> $$base.err; \
	  status=$$?; \
	  if test $$status -ne 0 ; then \
	    $(RECHO) "FAILED"; \
	    cat $$base.err; \
	  elif cmp $$expected $$base.res >/dev/null 2>&1; then \
	    $(RECHO) "ok"; \
	  else \
	    $(RECHO) "FAILED"; \
	    diff $$expected $$base.res; result=1; \
	  fi; \
	  printf 'RAPPER_TEST(%s\n\t"%s"\n\t%s\n\t%s\n)\n\n' \
		ntriples.$$name \
		"\$${RAPPER} -q -i ntriples -o ntriples file:\$${CMAKE_CURRENT_SOURCE_DIR}/$$test $(BASE_URI)$$test" \
		$$base.res \
		"\$${CMAKE_CURRENT_SOURCE_DIR}/$$name.out" >>CMakeTests.txt; \
	done; \
	rm -f $$base.res $$base.err ; \
	set -e; exit $$result

if MAINTAINER_MODE
check_bad_nt_deps = $(NT_BAD_TEST_FILES)
endif

check-bad-nt: build-rapper $(check_bad_nt_deps)
	@set +e; result=0; \
	$(RECHO) "Testing that bad N-Triples fails"; \
	base="$@" ; \
	for test in $(NT_BAD_TEST_FILES); do \
	  name=`basename $$test .nt` ; \
	  baseuri=$(BASE_URI)$$name.nt; \
	  $(RECHO) $(RECHO_N) "Checking $$test $(RECHO_C)"; \
	  $(RAPPER) -q -i ntriples -o ntriples file:$(srcdir)/$$test $$baseuri > $$base.res 2> $$base.err; \
	  status=$$?; \
	  if test $$status -eq 1 ; then \
	    $(RECHO) "ok"; \
	  elif test $$status -eq 2 ; then \
	    $(RECHO) "FAILED - parsing succeeded with a warning"; \
	    cat $$base.res; grep Warning $$base.err; result=1; \
	  elif test $$status -eq 0 ; then \
	    $(RECHO) "FAILED - parsing succeeded but should have failed"; \
	    cat $$base.res; result=1; \
	  else \
	    $(RECHO) "FAILED - parsing failed with unknown status $$status"; \
	    cat $$base.res; result=1; \
	  fi; \
	  printf 'ADD_TEST(%s %s) # WILL_FAIL\n' \
		ntriples.$$name \
		"\$${RAPPER} -q -i ntriples -o ntriples file:\$${CMAKE_CURRENT_SOURCE_DIR}/$$test $$baseuri" >>CMakeTests.txt; \
	  printf '\t%s\n' ntriples.$$name >>CMakeTmp.txt; \
	done; \
	(printf '\nSET_TESTS_PROPERTIES(\n'; \
	 cat CMakeTmp.txt; \
	 printf '\tPROPERTIES\n\tWILL_FAIL TRUE\n)\n\n') >>CMakeTests.txt; \
	rm -f CMakeTmp.txt; \
	rm -f $$base.res $$base.err ; \
	set -e; exit $$result

if MAINTAINER_MODE
check_nq_deps = $(NQ_TEST_FILES)
endif

check-nq: build-rapper $(check_nq_deps)
	@set +e; result=0; \
	$(RECHO) "Testing N-Quads"; \
	base="$@" ; \
	for test in $(NQ_TEST_FILES); do \
	  name=`basename $$test .nq` ; \
	  expected="$(srcdir)/$$name.out"; \
	  $(RECHO) $(RECHO_N) "Checking $$test $(RECHO_C)"; \
	  $(RAPPER) -q -i nquads -o nquads file:$(srcdir)/$$test $(BASE_URI)$$test > $$base.res 2>/dev/null; \
	  if cmp $$expected $$base.res >/dev/null 2>&1; then \
	    $(RECHO) "ok"; \
	  else \
	    $(RECHO) "FAILED"; \
	    diff $$expected $$base.res; result=1; \
	  fi; \
	  printf 'RAPPER_TEST(%s\n\t"%s"\n\t%s\n\t%s\n)\n\n' \
		ntriples.$$name \
		"\$${RAPPER} -q -i nquads -o nquads file:\$${CMAKE_CURRENT_SOURCE_DIR}/$$test $(BASE_URI)$$test" \
		$$base.res \
		"\$${CMAKE_CURRENT_SOURCE_DIR}/$$name.out" >>CMakeTests.txt; \
	done; \
	rm -f $$base.res ; \
	set -e; exit $$result

print-nt-test-files:
	@echo $(NT_TURTLE_TEST_FILES) | tr ' ' '\012'
