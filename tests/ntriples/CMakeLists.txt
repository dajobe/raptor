# raptor/tests/ntriples/CMakeLists.txt
#
# Original listfile by Daniel Richard G. <skunk@iSKUNK.ORG>
# This file is in the public domain.
#

IF(RAPTOR_PARSER_NTRIPLES)

ADD_TEST(NAME rdfdiff.cycle COMMAND rdfdiff -f ntriples -t ntriples
	${CMAKE_CURRENT_SOURCE_DIR}/cycle.nt
	${CMAKE_CURRENT_SOURCE_DIR}/cycle-renamed.nt)
ADD_TEST(NAME rdfdiff.cycle-different COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff> -P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.ground-lang COMMAND rdfdiff -f ntriples -t ntriples
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-ground-from.nt
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-ground-lang.nt)
ADD_TEST(NAME rdfdiff.brief-from-only COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-ground-from.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-ground-to.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.bad-from COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DBRIEF=0
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/bad-00.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-empty.nt
	-DEXPECT_STATUS=1
	-DEXPECT_SUBSTR=Failed\ to\ parse\ URI
	-DFORBID_SUBSTR=rdfdiff-empty.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.bad-to COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DBRIEF=0
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-empty.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/bad-00.nt
	-DEXPECT_STATUS=1
	-DEXPECT_SUBSTR=Failed\ to\ parse\ URI
	-DFORBID_SUBSTR=rdfdiff-empty.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.bad-to-uri COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DBRIEF=0
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/cycle.nt
	-DTO_FILE=
	-DEXPECT_STATUS=2
	-DEXPECT_SUBSTR=Failed\ to\ create\ URI
	-DFORBID_SUBSTR=cycle.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.reordered COMMAND rdfdiff -f ntriples -t ntriples
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-reordered-a.nt
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-reordered-b.nt)
ADD_TEST(NAME rdfdiff.reordered-rev COMMAND rdfdiff -f ntriples -t ntriples
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-reordered-b.nt
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-reordered-a.nt)
ADD_TEST(NAME rdfdiff.named-subject-missing COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-reordered-a.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-named-subject-missing.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.incoming-swap COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-incoming-swap-a.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-incoming-swap-b.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.anchored-cycle COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-anchored-loops.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-anchored-cycle.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.outgoing-swap COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-outgoing-swap-a.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-outgoing-swap-b.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.ground-nul COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-nul-a.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-nul-b.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.symmetric COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-symmetric-a.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-symmetric-b.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.ring-renamed COMMAND rdfdiff -f ntriples -t ntriples
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-ring.nt
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-ring-renamed.nt)
ADD_TEST(NAME rdfdiff.ring-triangles COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-ring.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-triangles.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.ring-triangles-rev COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-triangles.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-ring.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.prism-bipartite COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DFROM_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-prism.nt
	-DTO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-bipartite.nt
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff.cmake)
ADD_TEST(NAME rdfdiff.backtrack COMMAND rdfdiff -f ntriples -t ntriples
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-backtrack-a.nt
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-backtrack-b.nt)
ADD_TEST(NAME rdfdiff.backtrack-rev COMMAND rdfdiff -f ntriples -t ntriples
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-backtrack-b.nt
	${CMAKE_CURRENT_SOURCE_DIR}/rdfdiff-backtrack-a.nt)
ADD_TEST(NAME rdfdiff.hub COMMAND ${CMAKE_COMMAND}
	-DRDFDIFF=$<TARGET_FILE:rdfdiff>
	-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check-rdfdiff-hub.cmake)
SET_TESTS_PROPERTIES(
	rdfdiff.cycle rdfdiff.cycle-different
	rdfdiff.ground-lang rdfdiff.brief-from-only
	rdfdiff.bad-from rdfdiff.bad-to rdfdiff.bad-to-uri
	rdfdiff.reordered rdfdiff.reordered-rev
	rdfdiff.named-subject-missing rdfdiff.incoming-swap
	rdfdiff.anchored-cycle rdfdiff.outgoing-swap
	rdfdiff.ground-nul rdfdiff.symmetric rdfdiff.hub
	rdfdiff.ring-renamed rdfdiff.ring-triangles rdfdiff.ring-triangles-rev
	rdfdiff.prism-bipartite rdfdiff.backtrack rdfdiff.backtrack-rev
	PROPERTIES TIMEOUT 10)

ENDIF(RAPTOR_PARSER_NTRIPLES)

IF(RAPTOR_PARSER_NTRIPLES AND RAPTOR_SERIALIZER_NTRIPLES)

RAPPER_TEST(ntriples.test
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/test.nt http://librdf.org/raptor/tests/test.nt"
	test.res
	${CMAKE_CURRENT_SOURCE_DIR}/test.out
)

RAPPER_EXPECT_FAIL_TEST(ntriples.bad-00
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-00.nt http://librdf.org/raptor/tests/bad-00.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-01
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-01.nt http://librdf.org/raptor/tests/bad-01.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-02
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-02.nt http://librdf.org/raptor/tests/bad-02.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-03
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-03.nt http://librdf.org/raptor/tests/bad-03.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-04
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-04.nt http://librdf.org/raptor/tests/bad-04.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-05
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-05.nt http://librdf.org/raptor/tests/bad-05.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-07
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-07.nt http://librdf.org/raptor/tests/bad-07.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-08
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-08.nt http://librdf.org/raptor/tests/bad-08.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-09
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-09.nt http://librdf.org/raptor/tests/bad-09.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-10
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-10.nt http://librdf.org/raptor/tests/bad-10.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-11
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-11.nt http://librdf.org/raptor/tests/bad-11.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-12
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-12.nt http://librdf.org/raptor/tests/bad-12.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-13
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-13.nt http://librdf.org/raptor/tests/bad-13.nt"
)
RAPPER_EXPECT_FAIL_TEST(ntriples.bad-14
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/bad-14.nt http://librdf.org/raptor/tests/bad-14.nt"
)

ENDIF(RAPTOR_PARSER_NTRIPLES AND RAPTOR_SERIALIZER_NTRIPLES)

IF(RAPTOR_PARSER_NQUADS AND RAPTOR_SERIALIZER_NQUADS)

RAPPER_TEST(ntriples.testnq-1
	"${RAPPER} -q -i nquads -o nquads file:${CMAKE_CURRENT_SOURCE_DIR}/testnq-1.nq http://librdf.org/raptor/tests/testnq-1.nq"
	testnq-1.res
	${CMAKE_CURRENT_SOURCE_DIR}/testnq-1.out
)

RAPPER_TEST(ntriples.testnq-optional-context
	"${RAPPER} -q -i nquads -o nquads file:${CMAKE_CURRENT_SOURCE_DIR}/testnq-optional-context.nq http://librdf.org/raptor/tests/testnq-optional-context.nq"
	testnq-optional-context.res
	${CMAKE_CURRENT_SOURCE_DIR}/testnq-optional-context.out
)

RAPPER_TEST(ntriples.bug-481
	"${RAPPER} -q -i nquads -o nquads file:${CMAKE_CURRENT_SOURCE_DIR}/bug-481.nq http://librdf.org/raptor/tests/bug-481.nq"
	bug-481.res
	${CMAKE_CURRENT_SOURCE_DIR}/bug-481.out
)

ENDIF(RAPTOR_PARSER_NQUADS AND RAPTOR_SERIALIZER_NQUADS)

IF(RAPTOR_PARSER_NTRIPLES AND RAPTOR_SERIALIZER_NTRIPLES)

RAPPER_TEST(ntriples.issue-77
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/issue77.nt http://librdf.org/raptor/tests/issue77.nt"
	check-nt.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue77.out
)

RAPPER_TEST(ntriples.issue-92
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/issue92.nt http://librdf.org/raptor/tests/issue92.nt"
	issue92.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue92.out
)

RAPPER_TEST(ntriples.issue-133
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/issue133.nt http://librdf.org/raptor/tests/issue133.nt"
	issue133.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue133.out
)

RAPPER_TEST(ntriples.issue-137
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/issue137.nt http://librdf.org/raptor/tests/issue137.nt"
	issue137.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue137.out
)

RAPPER_TEST(ntriples.issue-186
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/issue186.nt http://librdf.org/raptor/tests/issue186.nt"
	issue186.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue186.out
)

RAPPER_TEST(ntriples.issue-193
	"${RAPPER} -q -i ntriples -o ntriples file:${CMAKE_CURRENT_SOURCE_DIR}/issue193.nt http://librdf.org/raptor/tests/issue193.nt"
	issue193.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue193.out
)

ENDIF(RAPTOR_PARSER_NTRIPLES AND RAPTOR_SERIALIZER_NTRIPLES)

IF(RAPTOR_PARSER_NQUADS AND RAPTOR_SERIALIZER_NQUADS)

RAPPER_TEST(ntriples.issue-133-quads
	"${RAPPER} -q -i nquads -o nquads file:${CMAKE_CURRENT_SOURCE_DIR}/issue133-quads.nq http://librdf.org/raptor/tests/issue133-quads.nq"
	issue133-quads.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue133-quads.out
)

RAPPER_TEST(ntriples.issue-186-quads
	"${RAPPER} -q -i nquads -o nquads file:${CMAKE_CURRENT_SOURCE_DIR}/issue186-quads.nq http://librdf.org/raptor/tests/issue186-quads.nq"
	issue186-quads.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue186-quads.out
)

RAPPER_TEST(ntriples.issue-193-quads
	"${RAPPER} -q -i nquads -o nquads file:${CMAKE_CURRENT_SOURCE_DIR}/issue193-quads.nq http://librdf.org/raptor/tests/issue193-quads.nq"
	issue193-quads.res
	${CMAKE_CURRENT_SOURCE_DIR}/issue193-quads.out
)

ENDIF(RAPTOR_PARSER_NQUADS AND RAPTOR_SERIALIZER_NQUADS)

# end raptor/tests/ntriples/CMakeLists.txt
