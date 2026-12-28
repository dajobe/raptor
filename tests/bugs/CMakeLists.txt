# raptor/tests/bugs/CMakeLists.txt
#
# CTest coverage matching tests/bugs/Makefile.am.
#

ADD_EXECUTABLE(raptor_issue61_test issue61.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue61_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_issue61_test raptor2)
ADD_TEST(bugs.issue61 raptor_issue61_test)

ADD_EXECUTABLE(raptor_issue70a_test issue70a.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue70a_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_COMPILE_DEFINITIONS(raptor_issue70a_test PRIVATE RAPTOR_INTERNAL=1)
TARGET_LINK_LIBRARIES(raptor_issue70a_test raptor2_impl)
ADD_TEST(bugs.issue70a raptor_issue70a_test)

IF(RAPTOR_PARSER_RDFA)
	ADD_EXECUTABLE(raptor_issue113_test issue113.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue113_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue113_test raptor2)
	ADD_TEST(bugs.issue113 raptor_issue113_test)
ENDIF()

IF(RAPTOR_PARSER_NTRIPLES)
	ADD_EXECUTABLE(raptor_issue70b_test issue70b.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue70b_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_COMPILE_DEFINITIONS(raptor_issue70b_test PRIVATE RAPTOR_INTERNAL=1)
	TARGET_LINK_LIBRARIES(raptor_issue70b_test raptor2_impl)
	ADD_TEST(bugs.issue70b raptor_issue70b_test)
ENDIF(RAPTOR_PARSER_NTRIPLES)

ADD_EXECUTABLE(raptor_issue110_test issue110.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue110_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_issue110_test raptor2)
ADD_TEST(bugs.issue110 raptor_issue110_test)

IF(RAPTOR_SERIALIZER_RDFXML_ABBREV)
	ADD_EXECUTABLE(raptor_issue116_test issue116.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue116_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue116_test raptor2)
	ADD_TEST(bugs.issue116 raptor_issue116_test)
	ADD_EXECUTABLE(raptor_issue117_test issue117.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue117_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue117_test raptor2)
	ADD_TEST(bugs.issue117 raptor_issue117_test)
	IF(RAPTOR_PARSER_NTRIPLES)
		# Exercise late logging and the return code with logging suppressed.
		RAPPER_EXPECT_FAIL_TEST(bugs.issue117-rapper
			"${RAPPER} -q -i ntriples -o rdfxml-xmp file:${CMAKE_CURRENT_SOURCE_DIR}/issue117.nt"
		)
		RAPPER_EXPECT_FAIL_TEST(bugs.issue117-rapper-quiet
			"${RAPPER} -q -e -i ntriples -o rdfxml-xmp file:${CMAKE_CURRENT_SOURCE_DIR}/issue117.nt"
		)
	ENDIF()
ENDIF()

IF(RAPTOR_PARSER_NTRIPLES)
	ADD_EXECUTABLE(raptor_issue121_test issue121.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue121_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue121_test raptor2)
	ADD_TEST(bugs.issue121 raptor_issue121_test)
	SET_TESTS_PROPERTIES(bugs.issue121 PROPERTIES TIMEOUT 30)
ENDIF()

IF(RAPTOR_PARSER_NTRIPLES AND RAPTOR_PARSER_NQUADS)
	ADD_EXECUTABLE(raptor_issue132_test issue132.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue132_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue132_test raptor2)
	ADD_TEST(bugs.issue132 raptor_issue132_test)

	ADD_EXECUTABLE(raptor_issue135_test issue135.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue135_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue135_test raptor2)
	ADD_TEST(bugs.issue135 raptor_issue135_test)
ENDIF(RAPTOR_PARSER_NTRIPLES AND RAPTOR_PARSER_NQUADS)

IF(RAPTOR_PARSER_TURTLE)
	ADD_EXECUTABLE(raptor_issue148_test issue148.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue148_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue148_test raptor2)
	ADD_TEST(bugs.issue148 raptor_issue148_test)
ENDIF(RAPTOR_PARSER_TURTLE)

IF(RAPTOR_PARSER_RDFXML)
	ADD_EXECUTABLE(raptor_issue143_test issue143.c)
	# Use this build's NFC configuration even after in-tree Autotools builds.
	TARGET_INCLUDE_DIRECTORIES(raptor_issue143_test BEFORE PRIVATE
		${CMAKE_BINARY_DIR}/src
		${CMAKE_SOURCE_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue143_test raptor2)
	ADD_TEST(bugs.issue143 raptor_issue143_test)
	ADD_EXECUTABLE(raptor_issue152_test issue152.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue152_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue152_test raptor2)
	ADD_TEST(bugs.issue152 raptor_issue152_test)
	ADD_EXECUTABLE(raptor_issue182_test issue182.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue182_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue182_test raptor2)
	ADD_TEST(bugs.issue182 raptor_issue182_test)
	ADD_EXECUTABLE(raptor_issue189_test issue189.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue189_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue189_test raptor2)
	ADD_TEST(bugs.issue189 raptor_issue189_test)
ENDIF(RAPTOR_PARSER_RDFXML)

IF(RAPTOR_PARSER_GRDDL)
	ADD_EXECUTABLE(raptor_issue178_test issue178.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue178_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue178_test raptor2)
	ADD_TEST(bugs.issue178 raptor_issue178_test)
ENDIF(RAPTOR_PARSER_GRDDL)

IF(RAPTOR_SERIALIZER_DOT)
	ADD_EXECUTABLE(raptor_issue149_test issue149.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue149_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue149_test raptor2)
	ADD_TEST(bugs.issue149 raptor_issue149_test)

	ADD_EXECUTABLE(raptor_issue150_test issue150.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue150_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue150_test raptor2)
	ADD_TEST(bugs.issue150 raptor_issue150_test)

	ADD_EXECUTABLE(raptor_issue159_test issue159.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue159_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue159_test raptor2)
	ADD_TEST(bugs.issue159 raptor_issue159_test)
ENDIF(RAPTOR_SERIALIZER_DOT)

IF(RAPTOR_PARSER_NTRIPLES)
	ADD_EXECUTABLE(raptor_issue157_test issue157.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue157_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue157_test raptor2)
	ADD_TEST(bugs.issue157 raptor_issue157_test)
ENDIF(RAPTOR_PARSER_NTRIPLES)

IF(RAPTOR_SERIALIZER_TURTLE)
	ADD_EXECUTABLE(raptor_issue160_test issue160.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue160_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue160_test raptor2)
	ADD_TEST(bugs.issue160 raptor_issue160_test)
ENDIF(RAPTOR_SERIALIZER_TURTLE)

IF(RAPTOR_PARSER_GUESS AND RAPTOR_PARSER_NTRIPLES)
	IF(RAPTOR_WWW STREQUAL "curl")
		ADD_EXECUTABLE(raptor_issue163_test issue163.c)
		TARGET_INCLUDE_DIRECTORIES(raptor_issue163_test PRIVATE
			${CMAKE_SOURCE_DIR}/src
			${CMAKE_BINARY_DIR}/src
		)
		TARGET_COMPILE_DEFINITIONS(raptor_issue163_test PRIVATE RAPTOR_INTERNAL=1)
		TARGET_LINK_LIBRARIES(raptor_issue163_test raptor2_impl)
		ADD_TEST(bugs.issue163 raptor_issue163_test)
	ENDIF()
	ADD_EXECUTABLE(raptor_issue164_test issue164.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue164_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue164_test raptor2)
	ADD_TEST(bugs.issue164 raptor_issue164_test)
	ADD_EXECUTABLE(raptor_issue168_test issue168.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue168_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_COMPILE_DEFINITIONS(raptor_issue168_test PRIVATE RAPTOR_INTERNAL=1)
	TARGET_LINK_LIBRARIES(raptor_issue168_test raptor2_impl)
	ADD_TEST(bugs.issue168 raptor_issue168_test)
	IF(RAPTOR_PARSER_RDFXML)
		ADD_EXECUTABLE(raptor_issue167_test issue167.c)
		TARGET_INCLUDE_DIRECTORIES(raptor_issue167_test PRIVATE
			${CMAKE_SOURCE_DIR}/src
			${CMAKE_BINARY_DIR}/src
		)
		TARGET_LINK_LIBRARIES(raptor_issue167_test raptor2)
		ADD_TEST(bugs.issue167 raptor_issue167_test)
	ENDIF()
ENDIF(RAPTOR_PARSER_GUESS AND RAPTOR_PARSER_NTRIPLES)

IF(RAPTOR_PARSER_TURTLE AND RAPTOR_PARSER_TRIG)
	ADD_EXECUTABLE(raptor_issue88_test issue88.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue88_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_COMPILE_DEFINITIONS(raptor_issue88_test PRIVATE RAPTOR_INTERNAL=1)
	TARGET_LINK_LIBRARIES(raptor_issue88_test raptor2_impl)
	ADD_TEST(bugs.issue88 raptor_issue88_test)

	ADD_EXECUTABLE(raptor_issue89_test issue89.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue89_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue89_test raptor2)
	ADD_TEST(bugs.issue89 raptor_issue89_test)

	ADD_EXECUTABLE(raptor_issue122_test issue122.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_issue122_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_issue122_test raptor2)
	ADD_TEST(bugs.issue122 raptor_issue122_test)

	ADD_EXECUTABLE(raptor_turtle_streaming_test turtle_streaming.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_turtle_streaming_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_turtle_streaming_test raptor2)
	ADD_TEST(bugs.turtle_streaming raptor_turtle_streaming_test)
	SET_TESTS_PROPERTIES(bugs.turtle_streaming PROPERTIES TIMEOUT 30)
ENDIF(RAPTOR_PARSER_TURTLE AND RAPTOR_PARSER_TRIG)

# Skips the serializers that are not built
ADD_EXECUTABLE(raptor_issue146_test issue146.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue146_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_issue146_test raptor2)
ADD_TEST(bugs.issue146 raptor_issue146_test)

# Skips itself if the N-Triples serializer is not built
ADD_EXECUTABLE(raptor_issue156_test issue156.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue156_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_issue156_test raptor2)
ADD_TEST(bugs.issue156 raptor_issue156_test)

# Uses whichever serializer and parser are the defaults
ADD_EXECUTABLE(raptor_issue158_test issue158.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue158_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_issue158_test raptor2)
ADD_TEST(bugs.issue158 raptor_issue158_test)

ADD_EXECUTABLE(raptor_issue165_test issue165.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue165_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_COMPILE_DEFINITIONS(raptor_issue165_test PRIVATE RAPTOR_INTERNAL=1)
TARGET_LINK_LIBRARIES(raptor_issue165_test raptor2_impl)
ADD_TEST(bugs.issue165 raptor_issue165_test)

# Skips the parsers that are not built
ADD_EXECUTABLE(raptor_issue190_test issue190.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue190_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_COMPILE_DEFINITIONS(raptor_issue190_test PRIVATE RAPTOR_INTERNAL=1)
TARGET_LINK_LIBRARIES(raptor_issue190_test raptor2_impl)
ADD_TEST(bugs.issue190 raptor_issue190_test)

# Skips the parsers that are not built
ADD_EXECUTABLE(raptor_issue151_test issue151.c)
TARGET_INCLUDE_DIRECTORIES(raptor_issue151_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_issue151_test raptor2)
ADD_TEST(bugs.issue151 raptor_issue151_test)

IF(RAPTOR_PARSER_GUESS AND RAPTOR_PARSER_NTRIPLES AND RAPTOR_SERIALIZER_NTRIPLES)
	# Check exit status, triples and diagnostics for a recoverable error.
	MACRO(ISSUE151_RAPPER_TEST NAME FLAGS STATUS TRIPLES ERRORS)
		ADD_TEST(NAME ${NAME}
			COMMAND ${CMAKE_COMMAND}
				-DRAPPER=$<TARGET_FILE:rapper>
				"-DFLAGS=${FLAGS}"
				-DEXPECTED_STATUS=${STATUS}
				-DEXPECTED_TRIPLES=${TRIPLES}
				-DEXPECTED_ERRORS=${ERRORS}
				-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/issue151.nt
				-P ${CMAKE_CURRENT_SOURCE_DIR}/issue151.cmake
		)
	ENDMACRO()
	ISSUE151_RAPPER_TEST(bugs.issue151-rapper "-i ntriples" 1 1 1)
	ISSUE151_RAPPER_TEST(bugs.issue151-rapper-guess "-g" 1 1 1)
	ISSUE151_RAPPER_TEST(bugs.issue151-rapper-ignore "-e -i ntriples" 0 2 0)
	ISSUE151_RAPPER_TEST(bugs.issue151-rapper-ignore-guess "-e -g" 0 2 0)
	ISSUE151_RAPPER_TEST(bugs.issue187-keep "-k -i ntriples" 1 2 1)
	ISSUE151_RAPPER_TEST(bugs.issue187-guess "-k -g" 1 2 1)
	ISSUE151_RAPPER_TEST(bugs.issue187-last-keep "-e -k -g" 1 2 1)
	ISSUE151_RAPPER_TEST(bugs.issue187-last-ignore "-k -e -g" 0 2 0)
	IF(HAVE_GETOPT_LONG)
		ISSUE151_RAPPER_TEST(bugs.issue187-long "--keep-going -g" 1 2 1)
	ENDIF()
	IF(RAPTOR_PARSER_NQUADS)
		ISSUE151_RAPPER_TEST(bugs.issue187-nquads "-k -i nquads" 1 2 1)
	ENDIF()
ENDIF()

# Uses the error handlers of libxml
IF(RAPTOR_XML STREQUAL "libxml")
	ADD_EXECUTABLE(raptor_libxml_handler_restore_test
		libxml_handler_restore.c)
	TARGET_INCLUDE_DIRECTORIES(raptor_libxml_handler_restore_test PRIVATE
		${CMAKE_SOURCE_DIR}/src
		${CMAKE_BINARY_DIR}/src
	)
	TARGET_LINK_LIBRARIES(raptor_libxml_handler_restore_test raptor2)
	ADD_TEST(bugs.libxml_handler_restore
		raptor_libxml_handler_restore_test)
ENDIF(RAPTOR_XML STREQUAL "libxml")

# Skips the parsers that are not built
ADD_EXECUTABLE(raptor_parser_cleanup_test parser_cleanup.c)
TARGET_INCLUDE_DIRECTORIES(raptor_parser_cleanup_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_parser_cleanup_test raptor2)
ADD_TEST(bugs.parser_cleanup raptor_parser_cleanup_test)

# Skips the parsers that are not built
ADD_EXECUTABLE(raptor_turtle_line_numbers_test turtle_line_numbers.c)
TARGET_INCLUDE_DIRECTORIES(raptor_turtle_line_numbers_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_turtle_line_numbers_test raptor2)
ADD_TEST(bugs.turtle_line_numbers raptor_turtle_line_numbers_test)

# Link a program against the static library with the flags from raptor2.pc
GET_PROPERTY(RAPTOR_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
IF(NOT BUILD_SHARED_LIBS AND NOT WIN32 AND NOT CMAKE_CROSSCOMPILING
   AND NOT RAPTOR_MULTI_CONFIG)
	FIND_PACKAGE(PkgConfig QUIET)
	IF(PKG_CONFIG_FOUND)
		STRING(TOUPPER "${CMAKE_BUILD_TYPE}" RAPTOR_CONFIG)
		ADD_TEST(NAME bugs.issue169
			COMMAND ${CMAKE_COMMAND}
				-DPKG_CONFIG=${PKG_CONFIG_EXECUTABLE}
				-DCC=${CMAKE_C_COMPILER}
				"-DCC_FLAGS=${CMAKE_C_COMPILER_ARG1} ${CMAKE_C_FLAGS} ${CMAKE_C_FLAGS_${RAPTOR_CONFIG}} ${CMAKE_EXE_LINKER_FLAGS}"
				-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/issue169.c
				-DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/raptor_issue169_test
				-P ${CMAKE_CURRENT_SOURCE_DIR}/issue169.cmake
			WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/src
		)
		IF(CMAKE_OSX_SYSROOT)
			SET_TESTS_PROPERTIES(bugs.issue169 PROPERTIES
				ENVIRONMENT "SDKROOT=${CMAKE_OSX_SYSROOT}")
		ENDIF()
	ENDIF()
ENDIF()

# end raptor/tests/bugs/CMakeLists.txt
