EXECUTE_PROCESS(
	COMMAND "${RDFDIFF}" -b -f ntriples -t ntriples
		"${CMAKE_CURRENT_LIST_DIR}/cycle.nt"
		"${CMAKE_CURRENT_LIST_DIR}/cycle-different.nt"
	RESULT_VARIABLE status
	OUTPUT_VARIABLE message
	ERROR_VARIABLE message
	OUTPUT_STRIP_TRAILING_WHITESPACE
	ERROR_STRIP_TRAILING_WHITESPACE
)
IF(NOT "${status}" STREQUAL "1" OR NOT "${message}" STREQUAL "Files differ")
	MESSAGE(FATAL_ERROR "Unexpected rdfdiff status ${status} and output: ${message}")
ENDIF()
