# Compare two renamed copies of a blank node with many blank neighbors.
# The run time must not grow with the cube of the number of neighbors.
# The caller sets a test timeout.
SET(from "")
SET(to "")
FOREACH(i RANGE 1 800)
	SET(from "${from}_:h <http://example.org/m> _:c${i} .\n_:c${i} <http://example.org/v> \"${i}\" .\n")
	SET(to "_:n${i} <http://example.org/v> \"${i}\" .\n_:x <http://example.org/m> _:n${i} .\n${to}")
ENDFOREACH()
SET(from_file "${WORK_DIR}/rdfdiff-hub-from.nt")
SET(to_file "${WORK_DIR}/rdfdiff-hub-to.nt")
FILE(WRITE "${from_file}" "${from}")
FILE(WRITE "${to_file}" "${to}")

EXECUTE_PROCESS(
	COMMAND "${RDFDIFF}" -f ntriples -t ntriples
		"${from_file}" "${to_file}"
	RESULT_VARIABLE status
	OUTPUT_VARIABLE message
	ERROR_VARIABLE message
)
FILE(REMOVE "${from_file}" "${to_file}")
IF(NOT "${status}" STREQUAL "0")
	MESSAGE(FATAL_ERROR "Unexpected rdfdiff status ${status} and output: ${message}")
ENDIF()
