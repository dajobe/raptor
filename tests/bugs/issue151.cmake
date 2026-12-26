# raptor/tests/bugs/issue151.cmake
#
# Run RAPPER with FLAGS over SOURCE and check its exit status and how many
# triples it writes.

SEPARATE_ARGUMENTS(FLAGS UNIX_COMMAND "${FLAGS}")
EXECUTE_PROCESS(
	COMMAND ${RAPPER} -q ${FLAGS} -o ntriples ${SOURCE} http://example.org/issue151.nt
	TIMEOUT 10
	OUTPUT_VARIABLE OUTPUT
	ERROR_VARIABLE ERRORS
	RESULT_VARIABLE STATUS
)
STRING(REGEX MATCHALL "[^\n]+\n" TRIPLES "${OUTPUT}")
LIST(LENGTH TRIPLES COUNT)
IF(NOT "${STATUS}" STREQUAL "${EXPECTED_STATUS}" OR NOT COUNT EQUAL EXPECTED_TRIPLES)
	MESSAGE(FATAL_ERROR "rapper returned status ${STATUS} with ${COUNT} triples; expected ${EXPECTED_STATUS} with ${EXPECTED_TRIPLES}.\n${ERRORS}")
ENDIF()

# end raptor/tests/bugs/issue151.cmake
