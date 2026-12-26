# raptor/tests/faults/CMakeLists.txt
#
# CTest coverage matching tests/faults/Makefile.am.
#

# The tests inject faults through a linker with GNU --wrap
# support.  Each part of the library has its tests in a file of its own.
# Keep the wrapped functions in sync with Makefile.am.
#
# The program wraps functions of libxml.  Every file is built whatever
# parsers and serializers there are: a file leaves out the tests of what
# the build does not have.
IF(RAPTOR_XML STREQUAL "libxml")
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
	FUNCTION(RAPTOR_FAULTS_CONFIG_HAS_LTO config result)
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
	GET_PROPERTY(RAPTOR_FAULTS_MULTI GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
	SET(RAPTOR_FAULTS_LTO FALSE)
	IF(RAPTOR_FAULTS_MULTI)
		FOREACH(RAPTOR_FAULTS_CONFIG ${CMAKE_CONFIGURATION_TYPES})
			RAPTOR_FAULTS_CONFIG_HAS_LTO("${RAPTOR_FAULTS_CONFIG}"
				RAPTOR_FAULTS_CONFIG_LTO)
			IF(RAPTOR_FAULTS_CONFIG_LTO)
				SET(RAPTOR_FAULTS_LTO TRUE)
			ENDIF()
		ENDFOREACH()
	ELSE()
		RAPTOR_FAULTS_CONFIG_HAS_LTO("${CMAKE_BUILD_TYPE}" RAPTOR_FAULTS_LTO)
	ENDIF()
	IF(RAPTOR_HAVE_LD_WRAP AND NOT RAPTOR_FAULTS_LTO)
		ADD_EXECUTABLE(raptor_faults_test
			main.c
			inject.c
			support.c
			parser_sweeps.c
			serializer_sweeps.c
			world.c
			term.c
			www.c
			iostream.c
			serializer.c
			rdfxml_serializer.c
			sax2.c
			rdfxml.c
			rss.c
			rss_serializer.c
			ntriples.c
			json.c
			turtle.c
			turtle_lexer.c
			turtle_serializer.c
			rdfa.c
			grddl.c
		)
		# The build directory comes first, as it does for the library:
		# the source directory can hold a raptor_config.h from an
		# Autotools build of another configuration
		TARGET_INCLUDE_DIRECTORIES(raptor_faults_test PRIVATE
			${CMAKE_BINARY_DIR}/src
			${CMAKE_SOURCE_DIR}/src
		)
		TARGET_COMPILE_DEFINITIONS(raptor_faults_test PRIVATE RAPTOR_INTERNAL=1)
		TARGET_LINK_LIBRARIES(raptor_faults_test raptor2_impl)
		TARGET_LINK_OPTIONS(raptor_faults_test PRIVATE
			-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=xmlStrdup
			-Wl,--wrap=raptor_term_print_as_ntriples,--wrap=raptor_new_namespaces
			-Wl,--wrap=xmlCreatePushParserCtxt,--wrap=raptor_namespace_format_as_xml
			-Wl,--wrap=xmlNewText,--wrap=xmlParseChunk
			-Wl,--wrap=xmlParseCtxtExternalEntity
			-Wl,--wrap=yajl_alloc,--wrap=yajl_get_error
			-Wl,--wrap=raptor_init_parser_grddl_common
			-Wl,--wrap=raptor_terminate_parser_grddl_common
			-Wl,--wrap=xsltNewSecurityPrefs
			-Wl,--wrap=curl_slist_append,--wrap=curl_easy_setopt)
		ADD_TEST(faults raptor_faults_test)
		# The program does not run its tests with a libxml2 that is linked
		# statically, whose own allocations the linker wraps as well.
		SET_TESTS_PROPERTIES(faults PROPERTIES SKIP_RETURN_CODE 77)
	ENDIF()
ENDIF()

# end raptor/tests/faults/CMakeLists.txt
