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

# Skips the parsers that are not built
ADD_EXECUTABLE(raptor_parser_cleanup_test parser_cleanup.c)
TARGET_INCLUDE_DIRECTORIES(raptor_parser_cleanup_test PRIVATE
	${CMAKE_SOURCE_DIR}/src
	${CMAKE_BINARY_DIR}/src
)
TARGET_LINK_LIBRARIES(raptor_parser_cleanup_test raptor2)
ADD_TEST(bugs.parser_cleanup raptor_parser_cleanup_test)

# The issue 142 tests inject faults through a linker with GNU --wrap
# support.  Each part of the library has its tests in a file of its own.
# Keep the wrapped functions in sync with Makefile.am.
IF(RAPTOR_XML STREQUAL "libxml" AND RAPTOR_PARSER_RDFXML
   AND RAPTOR_PARSER_TURTLE AND RAPTOR_PARSER_RSS
   AND RAPTOR_SERIALIZER_RDFXML AND RAPTOR_SERIALIZER_RDFXML_ABBREV
   AND RAPTOR_SERIALIZER_TURTLE AND RAPTOR_SERIALIZER_RSS_1_0 AND RAPTOR_SERIALIZER_ATOM)
	INCLUDE(CheckCSourceCompiles)
	INCLUDE(CMakePushCheckState)
	CMAKE_PUSH_CHECK_STATE(RESET)
	SET(CMAKE_REQUIRED_LINK_OPTIONS "-Wl,--wrap=raptor_probe")
	CHECK_C_SOURCE_COMPILES("int raptor_probe(void);
		int __wrap_raptor_probe(void) { return 0; }
		int main(void) { return raptor_probe(); }" RAPTOR_HAVE_LD_WRAP)
	CMAKE_POP_CHECK_STATE()
	# Link-time optimization can inline a library function into its
	# caller in the library, past the wrapper that the linker puts
	# between the two, so the tests are left out of such a build.
	#
	# A configuration, whose name can be empty, is built that way when
	# the last such option that the compiler is given turns it on, or
	# when CMake is asked for it, where the setting of a configuration
	# overrides the general one.
	FUNCTION(RAPTOR_ISSUE142_CONFIG_HAS_LTO config result)
		STRING(TOUPPER "${config}" config)
		SET(lto FALSE)
		SEPARATE_ARGUMENTS(args UNIX_COMMAND
			"${CMAKE_C_COMPILER_ARG1} ${CMAKE_C_FLAGS} ${CMAKE_C_FLAGS_${config}}")
		FOREACH(arg ${args})
			IF(arg MATCHES "^-flto(=.*)?$")
				SET(lto TRUE)
			ELSEIF(arg STREQUAL "-fno-lto")
				SET(lto FALSE)
			ENDIF()
		ENDFOREACH()
		IF(DEFINED CMAKE_INTERPROCEDURAL_OPTIMIZATION_${config})
			IF(CMAKE_INTERPROCEDURAL_OPTIMIZATION_${config})
				SET(lto TRUE)
			ENDIF()
		ELSEIF(CMAKE_INTERPROCEDURAL_OPTIMIZATION)
			SET(lto TRUE)
		ENDIF()
		SET(${result} ${lto} PARENT_SCOPE)
	ENDFUNCTION()
	# A generator with several configurations has one list of tests, so
	# any configuration it builds that is optimized so counts.
	GET_PROPERTY(RAPTOR_ISSUE142_MULTI GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
	SET(RAPTOR_ISSUE142_LTO FALSE)
	IF(RAPTOR_ISSUE142_MULTI)
		FOREACH(RAPTOR_ISSUE142_CONFIG ${CMAKE_CONFIGURATION_TYPES})
			RAPTOR_ISSUE142_CONFIG_HAS_LTO("${RAPTOR_ISSUE142_CONFIG}"
				RAPTOR_ISSUE142_CONFIG_LTO)
			IF(RAPTOR_ISSUE142_CONFIG_LTO)
				SET(RAPTOR_ISSUE142_LTO TRUE)
			ENDIF()
		ENDFOREACH()
	ELSE()
		RAPTOR_ISSUE142_CONFIG_HAS_LTO("${CMAKE_BUILD_TYPE}" RAPTOR_ISSUE142_LTO)
	ENDIF()
	IF(RAPTOR_HAVE_LD_WRAP AND NOT RAPTOR_ISSUE142_LTO)
		ADD_EXECUTABLE(raptor_issue142_test
			issue142.c
			issue142_world.c
			issue142_iostream.c
			issue142_serializer.c
			issue142_rdfxml_serializer.c
		)
		# The build directory comes first, as it does for the library:
		# the source directory can hold a raptor_config.h from an
		# Autotools build of another configuration
		TARGET_INCLUDE_DIRECTORIES(raptor_issue142_test PRIVATE
			${CMAKE_BINARY_DIR}/src
			${CMAKE_SOURCE_DIR}/src
		)
		TARGET_COMPILE_DEFINITIONS(raptor_issue142_test PRIVATE RAPTOR_INTERNAL=1)
		TARGET_LINK_LIBRARIES(raptor_issue142_test raptor2_impl)
		TARGET_LINK_OPTIONS(raptor_issue142_test PRIVATE
			-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=xmlStrdup
			-Wl,--wrap=raptor_term_print_as_ntriples,--wrap=raptor_new_namespaces
			-Wl,--wrap=xmlCreatePushParserCtxt,--wrap=raptor_namespace_format_as_xml
			-Wl,--wrap=xmlNewText,--wrap=xmlParseChunk
			-Wl,--wrap=xmlParseCtxtExternalEntity
			-Wl,--wrap=raptor_init_parser_grddl_common
			-Wl,--wrap=raptor_terminate_parser_grddl_common
			-Wl,--wrap=xsltNewSecurityPrefs)
		ADD_TEST(bugs.issue142 raptor_issue142_test)
		# The program does not run its tests with a libxml2 that is linked
		# statically, whose own allocations the linker wraps as well.
		SET_TESTS_PROPERTIES(bugs.issue142 PROPERTIES SKIP_RETURN_CODE 77)
	ENDIF()
ENDIF()

# end raptor/tests/bugs/CMakeLists.txt
