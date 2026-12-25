# raptor/tests/bugs/issue169.cmake
#
# Compile, link and run SOURCE as PROGRAM, using only the flags that
# pkg-config gives for the raptor2.pc of a static build.
#
# Runs in the directory of raptor2.pc, raptor2.h and the library.  Relative
# paths replace the installed ones, so that nothing has to be installed and
# the build directory can have spaces in its name.

SET(ENV{PKG_CONFIG_PATH} .)
EXECUTE_PROCESS(
	COMMAND ${PKG_CONFIG} --define-variable=libdir=. --define-variable=includedir=.
		--cflags --static --libs raptor2
	OUTPUT_VARIABLE PC_FLAGS
	OUTPUT_STRIP_TRAILING_WHITESPACE
	RESULT_VARIABLE STATUS
)
IF(NOT STATUS EQUAL 0)
	MESSAGE(FATAL_ERROR "pkg-config failed with status ${STATUS}.")
ENDIF()
MESSAGE(STATUS "pkg-config flags: ${PC_FLAGS}")

SEPARATE_ARGUMENTS(CC_FLAGS UNIX_COMMAND "${CC_FLAGS}")
SEPARATE_ARGUMENTS(PC_FLAGS UNIX_COMMAND "${PC_FLAGS}")

# The program must also find shared libraries outside the default directories
# when it runs, as CMake arranges for the other tests.
SET(RPATH_FLAGS)
FOREACH(FLAG IN LISTS PC_FLAGS)
	IF(FLAG MATCHES "^-L(/.*)$")
		LIST(APPEND RPATH_FLAGS "-Wl,-rpath,${CMAKE_MATCH_1}")
	ENDIF()
ENDFOREACH()
LIST(REMOVE_DUPLICATES RPATH_FLAGS)

EXECUTE_PROCESS(
	COMMAND ${CC} ${CC_FLAGS} -o ${PROGRAM} ${SOURCE} ${PC_FLAGS} ${RPATH_FLAGS}
	RESULT_VARIABLE STATUS
)
IF(NOT STATUS EQUAL 0)
	MESSAGE(FATAL_ERROR "Linking with the pkg-config flags failed.")
ENDIF()

EXECUTE_PROCESS(COMMAND ${PROGRAM} RESULT_VARIABLE STATUS)
IF(NOT STATUS EQUAL 0)
	MESSAGE(FATAL_ERROR "The program failed with status ${STATUS}.")
ENDIF()

# end raptor/tests/bugs/issue169.cmake
