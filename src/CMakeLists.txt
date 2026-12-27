# raptor/src/CMakeLists.txt
#
# Original listfile by Daniel Richard G. <skunk@iSKUNK.ORG>
# This file is in the public domain.
#
# Changes 01/20/15 J Kyle Medley
#

IF(RAPTOR_PARSER_RDFA)
	INCLUDE_DIRECTORIES(BEFORE ${CMAKE_CURRENT_SOURCE_DIR}/../librdfa)
ENDIF(RAPTOR_PARSER_RDFA)

# ** Parser sources **

# XML parser enabled
IF(RAPTOR_PARSER_RDFXML)
	SET(raptor_parser_rdfxml_sources raptor_rdfxml.c)
	SET(raptor_libxml_libs ${LIBXML2_LIBRARIES})
ENDIF(RAPTOR_PARSER_RDFXML)

IF(RAPTOR_NFC_ICU)
	SET(raptor_nfc_sources raptor_nfc_icu.c)
	SET(raptor_icu_libs ${RAPTOR_ICU_LIBS})
	IF(RAPTOR_ICU_PC_LIBS)
		SET(raptor_icu_pc_libs " ${RAPTOR_ICU_PC_LIBS}")
	ENDIF()
ENDIF()

# N triples parser enabled
IF(RAPTOR_PARSER_NTRIPLES OR RAPTOR_PARSER_NQUADS)
	SET(raptor_parser_ntriples_nquads_sources ntriples_parse.c)
ENDIF(RAPTOR_PARSER_NTRIPLES OR RAPTOR_PARSER_NQUADS)

# Turtle parser enabled
IF(RAPTOR_PARSER_TURTLE OR RAPTOR_PARSER_TRIG)
  ADD_DEFINITIONS(-DFSP_CONFIG)
  INCLUDE_DIRECTORIES(BEFORE
    ${CMAKE_CURRENT_SOURCE_DIR}/../libfsp
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
  )

  SET(raptor_fsp_sources ${CMAKE_CURRENT_SOURCE_DIR}/../libfsp/fsp.c)

  IF(RAPTOR_BUILD_PARSERS)
    SET(raptor_turtle_lexer_source ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.c)
    SET(raptor_turtle_parser_source ${CMAKE_CURRENT_BINARY_DIR}/turtle_parser.c)

    # Generate the turtle parser
    ADD_CUSTOM_TARGET(turtle_tables_tgt DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/turtle_parser.tab.c)
    ADD_CUSTOM_COMMAND(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/turtle_parser.tab.c
      COMMAND ${BISON_EXECUTABLE} -o ${CMAKE_CURRENT_BINARY_DIR}/turtle_parser.c ${CMAKE_CURRENT_SOURCE_DIR}/turtle_parser.y
      DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/turtle_parser.y)

    ADD_CUSTOM_TARGET(turtle_parser_tgt DEPENDS turtle_tables_tgt ${CMAKE_CURRENT_BINARY_DIR}/turtle_parser.c ${CMAKE_CURRENT_BINARY_DIR}/turtle_parser.h)
    ADD_CUSTOM_COMMAND(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/turtle_parser.c
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../libfsp/scripts/postprocess-bison.py ${CMAKE_CURRENT_BINARY_DIR}/turtle_parser.c
      DEPENDS turtle_tables_tgt)

    # Generate the turtle lexer
    ADD_CUSTOM_TARGET(turtle_lexer_tgt DEPENDS
      ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.c
      ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.h
    )
    ADD_CUSTOM_COMMAND(OUTPUT
      ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.c
      ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.h
      BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.t
      COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.c
      COMMAND ${FLEX_EXECUTABLE}
        -o ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.t
        ${CMAKE_CURRENT_SOURCE_DIR}/turtle_lexer.l
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../libfsp/scripts/postprocess-flex.py
              --fsp-rewind -c raptor_config.h -g HAVE_CONFIG_H
              -o ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.c.tmp
              ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.t
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../libfsp/scripts/postprocess-flex.py
              --fsp-rewind -c raptor_config.h -g HAVE_CONFIG_H
              -o ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.h.tmp
              ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.h
      COMMAND ${CMAKE_COMMAND} -E rename
              ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.h.tmp
              ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.h
      # Publish the primary output only after both rewrites succeed.
      COMMAND ${CMAKE_COMMAND} -E rename
              ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.c.tmp
              ${CMAKE_CURRENT_BINARY_DIR}/turtle_lexer.c
      DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/turtle_lexer.l
              ${CMAKE_CURRENT_SOURCE_DIR}/../libfsp/scripts/postprocess-flex.py
      VERBATIM)
  ELSE()
    # Use the pre-generated parser sources shipped in release tarballs
    SET(raptor_turtle_lexer_source ${CMAKE_CURRENT_SOURCE_DIR}/turtle_lexer.c)
    SET(raptor_turtle_parser_source ${CMAKE_CURRENT_SOURCE_DIR}/turtle_parser.c)
  ENDIF()

  SET(raptor_parser_turtle_trig_sources
    ${raptor_turtle_lexer_source}
    ${raptor_turtle_parser_source}
    turtle_common.c
  )
ENDIF(RAPTOR_PARSER_TURTLE OR RAPTOR_PARSER_TRIG)

# RSS feed parser enabled
IF(RAPTOR_PARSER_RSS OR RAPTOR_SERIALIZER_RSS_1_0 OR RAPTOR_SERIALIZER_ATOM)
	SET(raptor_rss_common_sources raptor_rss_common.c raptor_rss.h)
ENDIF()
IF(RAPTOR_PARSER_RSS)
	SET(raptor_parser_rss_sources raptor_rss.c)
	SET(raptor_libxml_libs ${LIBXML2_LIBRARIES})
ENDIF(RAPTOR_PARSER_RSS)

# GRDDL parser enabled
IF(RAPTOR_PARSER_GRDDL)
	SET(raptor_parser_grddl_sources raptor_grddl.c)
	SET(raptor_libxml_libs ${LIBXML2_LIBRARIES})
	SET(raptor_libxslt_libs ${LIBXSLT_LIBRARIES})
ENDIF(RAPTOR_PARSER_GRDDL)

# Guess which parser to use based on context.  GRDDL uses this for linked
# documents, whether or not it is registered.
IF(RAPTOR_PARSER_GUESS OR RAPTOR_PARSER_GRDDL)
	SET(raptor_parser_guess_sources raptor_guess.c)
ENDIF()

# RDFA parser enabled
IF(RAPTOR_PARSER_RDFA)
	SET(raptor_parser_rdfa_sources raptor_librdfa.c)
ENDIF(RAPTOR_PARSER_RDFA)

# JSON parser enabled
IF(RAPTOR_PARSER_JSON)
	SET(raptor_parser_json_sources raptor_json.c)
ENDIF(RAPTOR_PARSER_JSON)

# ** Serializers **

IF(RAPTOR_SERIALIZER_RDFXML)
	SET(raptor_serializer_rdfxml_sources raptor_serialize_rdfxml.c)
ENDIF(RAPTOR_SERIALIZER_RDFXML)
# The RSS 1.0 and Atom serializers share a source file and write items with
# the abbreviated RDF/XML serializer, whether or not that is registered.
IF(RAPTOR_SERIALIZER_RSS_1_0 OR RAPTOR_SERIALIZER_ATOM)
	SET(raptor_serializer_rss_sources raptor_serialize_rss.c)
ENDIF()
IF(RAPTOR_SERIALIZER_RDFXML_ABBREV OR raptor_serializer_rss_sources)
	SET(raptor_serializer_rdfxml_abbrev_sources raptor_serialize_rdfxmla.c raptor_xmp.c)
ENDIF()
IF(raptor_serializer_rdfxml_abbrev_sources OR RAPTOR_SERIALIZER_TURTLE OR RAPTOR_SERIALIZER_MKR)
	SET(raptor_serializer_abbrev_sources raptor_abbrev.c)
ENDIF()
IF(RAPTOR_SERIALIZER_TURTLE OR RAPTOR_SERIALIZER_MKR)
	SET(raptor_serializer_turtle_sources raptor_serialize_turtle.c)
ENDIF(RAPTOR_SERIALIZER_TURTLE OR RAPTOR_SERIALIZER_MKR)
IF(RAPTOR_SERIALIZER_DOT)
	SET(raptor_serializer_dot_sources raptor_serialize_dot.c)
ENDIF(RAPTOR_SERIALIZER_DOT)
IF(RAPTOR_SERIALIZER_HTML)
	SET(raptor_serializer_html_sources raptor_serialize_html.c)
ENDIF(RAPTOR_SERIALIZER_HTML)
IF(RAPTOR_SERIALIZER_JSON)
	SET(raptor_serializer_json_sources raptor_serialize_json.c)
ENDIF(RAPTOR_SERIALIZER_JSON)
# yajl is used by the JSON parser (raptor_json.c), not the JSON serializer,
# so link it only when the parser is enabled (and thus yajl was found).
IF(RAPTOR_PARSER_JSON)
	SET(raptor_yajl_libs ${YAJL_LIBRARIES})
ENDIF(RAPTOR_PARSER_JSON)

IF(RAPTOR_WWW STREQUAL "curl")
	SET(raptor_www_sources raptor_www_curl.c)
	SET(raptor_www_libs ${CURL_LIBRARIES})
ENDIF(RAPTOR_WWW STREQUAL "curl")

IF(RAPTOR_XML STREQUAL "libxml")
	SET(raptor_libxml_sources raptor_libxml.c)
	SET(raptor_libxml_libs ${LIBXML2_LIBRARIES})
ENDIF(RAPTOR_XML STREQUAL "libxml")
IF(RAPTOR_PARSER_RDFA)
	SET(raptor_librdfa_sources
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/context.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/curie.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/iri.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/language.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/lists.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/namespace.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/rdfa.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/rdfa_utils.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/strtok_r.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/subject.c
		${CMAKE_CURRENT_SOURCE_DIR}/../librdfa/triple.c
# 		${CMAKE_SOURCE_DIR}/librdfa/rdfa.h
# 		${CMAKE_SOURCE_DIR}/librdfa/rdfa_utils.h
# 		${CMAKE_SOURCE_DIR}/librdfa/strtok_r.h
	)
ENDIF(RAPTOR_PARSER_RDFA)

IF(NOT HAVE_STRCASECMP AND NOT HAVE_STRICMP)
	SET(raptor_strcasecmp_sources strcasecmp.c)
ENDIF(NOT HAVE_STRCASECMP AND NOT HAVE_STRICMP)

IF(RAPTOR_PARSEDATE)
  IF(RAPTOR_BUILD_PARSERS)
    SET(raptor_parsedate_sources ${CMAKE_CURRENT_BINARY_DIR}/parsedate.c)

    # Generate the date/time parser
    ADD_CUSTOM_TARGET(parsedate_tables_tgt DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/parsedate.tab.c)
    ADD_CUSTOM_COMMAND(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/parsedate.tab.c
      COMMAND ${BISON_EXECUTABLE} -o ${CMAKE_CURRENT_BINARY_DIR}/parsedate.c ${CMAKE_CURRENT_SOURCE_DIR}/parsedate.y
      DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/parsedate.y)

    ADD_CUSTOM_TARGET(parsedate_tgt DEPENDS parsedate_tables_tgt ${CMAKE_CURRENT_BINARY_DIR}/parsedate.c ${CMAKE_CURRENT_BINARY_DIR}/parsedate.h)
    ADD_CUSTOM_COMMAND(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/parsedate.c
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../libfsp/scripts/postprocess-bison.py ${CMAKE_CURRENT_BINARY_DIR}/parsedate.c
      DEPENDS parsedate_tables_tgt)
  ELSE()
    # Use the pre-generated parser source shipped in release tarballs
    SET(raptor_parsedate_sources ${CMAKE_CURRENT_SOURCE_DIR}/parsedate.c)
  ENDIF()
ENDIF(RAPTOR_PARSEDATE)

IF(BUILD_SHARED_LIBS)
	SET(LIB_TYPE SHARED)
ELSE(BUILD_SHARED_LIBS)
	SET(LIB_TYPE STATIC)
ENDIF(BUILD_SHARED_LIBS)

SET(raptor2_sources
	raptor_avltree.c
	raptor_concepts.c
	raptor_escaped.c
	raptor_general.c
	raptor_iostream.c
	raptor_json_writer.c
	raptor_locator.c
	raptor_log.c
	raptor_memstr.c
	raptor_namespace.c
	raptor_ntriples.c
	raptor_option.c
	raptor_parse.c
	raptor_qname.c
	raptor_rfc2396.c
	raptor_sax2.c
	raptor_sequence.c
	raptor_serialize.c
	raptor_serialize_ntriples.c
	raptor_set.c
	raptor_statement.c
	raptor_stringbuffer.c
	raptor_syntax_description.c
	raptor_term.c
	raptor_turtle_writer.c
	raptor_unicode.c
	raptor_uri.c
	raptor_www.c
	raptor_xml.c
	raptor_xml_writer.c
	snprintf.c
	sort_r.c
	${raptor_fsp_sources}
	${raptor_parser_rdfxml_sources}
	${raptor_nfc_sources}
	${raptor_parser_ntriples_nquads_sources}
	${raptor_parser_turtle_trig_sources}
	${raptor_rss_common_sources}
	${raptor_parser_rss_sources}
	${raptor_parser_grddl_sources}
	${raptor_parser_guess_sources}
	${raptor_parser_rdfa_sources}
	${raptor_parser_json_sources}
	${raptor_serializer_rdfxml_sources}
	${raptor_serializer_abbrev_sources}
	${raptor_serializer_rdfxml_abbrev_sources}
	${raptor_serializer_turtle_sources}
	${raptor_serializer_rss_sources}
	${raptor_serializer_dot_sources}
	${raptor_serializer_html_sources}
	${raptor_serializer_json_sources}
	${raptor_www_sources}
	${raptor_libxml_sources}
	${raptor_librdfa_sources}
	${raptor_strcasecmp_sources}
	${raptor_parsedate_sources}
)

# Compile the implementation once.  The installed library consumes the
# objects directly, while standalone tests use the non-installed archive so
# internal symbols remain linkable without becoming shared-library exports.
ADD_LIBRARY(raptor2_objects OBJECT ${raptor2_sources})
IF(RAPTOR_NFC_ICU)
	TARGET_INCLUDE_DIRECTORIES(raptor2_objects PRIVATE ${ICU_INCLUDE_DIRS})
ENDIF()
SET_TARGET_PROPERTIES(raptor2_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
ADD_LIBRARY(raptor2 ${LIB_TYPE} $<TARGET_OBJECTS:raptor2_objects>)
ADD_LIBRARY(raptor2_impl STATIC $<TARGET_OBJECTS:raptor2_objects>)

# Static-library consumers must not import the public API from a Windows DLL.
IF(NOT BUILD_SHARED_LIBS)
  TARGET_COMPILE_DEFINITIONS(raptor2 INTERFACE RAPTOR_STATIC)
ENDIF()
TARGET_COMPILE_DEFINITIONS(raptor2_impl INTERFACE RAPTOR_STATIC)

IF(RAPTOR_PARSER_TURTLE OR RAPTOR_PARSER_TRIG)
  IF(RAPTOR_BUILD_PARSERS)
    add_dependencies(raptor2_objects turtle_parser_tgt turtle_lexer_tgt)
  ENDIF()
ENDIF()
IF(RAPTOR_PARSEDATE)
  IF(RAPTOR_BUILD_PARSERS)
    add_dependencies(raptor2_objects parsedate_tgt)
  ENDIF()
ENDIF()

SET(raptor2_libraries
	${raptor_libxslt_libs}
	${raptor_libxml_libs}
	${raptor_yajl_libs}
	${raptor_www_libs}
	${raptor_icu_libs}
)
TARGET_LINK_LIBRARIES(raptor2 ${raptor2_libraries})
TARGET_LINK_LIBRARIES(raptor2_impl ${raptor2_libraries})

SET_TARGET_PROPERTIES(
	raptor2_objects
	PROPERTIES
	COMPILE_DEFINITIONS "LIBRDFA_IN_RAPTOR;RAPTOR_INTERNAL;${LIBXML2_DEFINITIONS};${LIBXSLT_DEFINITIONS}"
)
IF(BUILD_SHARED_LIBS)
	# Match libtool -version-info 1:0:1 (current:revision:age).
	# Linux uses (current - age).age.revision, keeping the soname at 0.
	# On macOS both Mach-O versions start at current + 1.
	SET_TARGET_PROPERTIES(
		raptor2
		PROPERTIES
		VERSION 0.1.0
		SOVERSION 0
		MACHO_COMPATIBILITY_VERSION 2.0.0
		MACHO_CURRENT_VERSION 2.0.0
	)
ENDIF(BUILD_SHARED_LIBS)

IF(RAPTOR_PARSER_TURTLE OR RAPTOR_PARSER_TRIG)
	ADD_EXECUTABLE(turtle_lexer_test ${raptor_turtle_lexer_source})
	TARGET_LINK_LIBRARIES(turtle_lexer_test raptor2_impl)
	SET_TARGET_PROPERTIES(
		turtle_lexer_test
		PROPERTIES
		COMPILE_DEFINITIONS "RAPTOR_INTERNAL;STANDALONE"
	)
ENDIF()

IF((RAPTOR_PARSER_TURTLE OR RAPTOR_PARSER_TRIG) AND
   (NOT WIN32 OR NOT BUILD_SHARED_LIBS))
	# This currently cannot be built on Windows with DLL linkage
	ADD_EXECUTABLE(turtle_parser_test ${raptor_turtle_parser_source})
	TARGET_LINK_LIBRARIES(turtle_parser_test raptor2_impl)
	SET_TARGET_PROPERTIES(
		turtle_parser_test
		PROPERTIES
		COMPILE_DEFINITIONS "RAPTOR_INTERNAL;STANDALONE"
	)
ENDIF()

ADD_EXECUTABLE(raptor_parse_test raptor_parse.c)
TARGET_LINK_LIBRARIES(raptor_parse_test raptor2_impl)
ADD_TEST(raptor_parse_test raptor_parse_test)

ADD_EXECUTABLE(raptor_rfc2396_test raptor_rfc2396.c)
TARGET_LINK_LIBRARIES(raptor_rfc2396_test raptor2_impl)
ADD_TEST(raptor_rfc2396_test raptor_rfc2396_test)

ADD_EXECUTABLE(raptor_uri_test raptor_uri.c)
TARGET_LINK_LIBRARIES(raptor_uri_test raptor2_impl)
ADD_TEST(raptor_uri_test raptor_uri_test)

ADD_EXECUTABLE(raptor_namespace_test raptor_namespace.c)
TARGET_LINK_LIBRARIES(raptor_namespace_test raptor2_impl)
ADD_TEST(raptor_namespace_test raptor_namespace_test)

ADD_EXECUTABLE(strcasecmp_test strcasecmp.c)
TARGET_LINK_LIBRARIES(strcasecmp_test raptor2_impl)
ADD_TEST(strcasecmp_test strcasecmp_test)

ADD_EXECUTABLE(raptor_www_test raptor_www_test.c)
TARGET_LINK_LIBRARIES(raptor_www_test raptor2_impl)
ADD_TEST(raptor_www_test raptor_www_test)

ADD_EXECUTABLE(raptor_sequence_test raptor_sequence.c)
TARGET_LINK_LIBRARIES(raptor_sequence_test raptor2_impl)
ADD_TEST(raptor_sequence_test raptor_sequence_test)

ADD_EXECUTABLE(raptor_stringbuffer_test raptor_stringbuffer.c)
TARGET_LINK_LIBRARIES(raptor_stringbuffer_test raptor2_impl)
ADD_TEST(raptor_stringbuffer_test raptor_stringbuffer_test)

ADD_EXECUTABLE(raptor_iostream_test raptor_iostream.c)
TARGET_LINK_LIBRARIES(raptor_iostream_test raptor2_impl)
ADD_TEST(raptor_iostream_test raptor_iostream_test)

ADD_EXECUTABLE(raptor_xml_writer_test raptor_xml_writer.c)
TARGET_LINK_LIBRARIES(raptor_xml_writer_test raptor2_impl)
ADD_TEST(raptor_xml_writer_test raptor_xml_writer_test)

ADD_EXECUTABLE(raptor_turtle_writer_test raptor_turtle_writer.c)
TARGET_LINK_LIBRARIES(raptor_turtle_writer_test raptor2_impl)
ADD_TEST(raptor_turtle_writer_test raptor_turtle_writer_test)

ADD_EXECUTABLE(raptor_avltree_test raptor_avltree.c)
TARGET_LINK_LIBRARIES(raptor_avltree_test raptor2_impl)
ADD_TEST(raptor_avltree_test raptor_avltree_test)

ADD_EXECUTABLE(raptor_term_test raptor_term.c)
TARGET_LINK_LIBRARIES(raptor_term_test raptor2_impl)
ADD_TEST(raptor_term_test raptor_term_test)

ADD_EXECUTABLE(raptor_escaped_test raptor_escaped_test.c)
TARGET_LINK_LIBRARIES(raptor_escaped_test raptor2_impl)
ADD_TEST(raptor_escaped_test raptor_escaped_test)

ADD_EXECUTABLE(raptor_permute_test raptor_permute_test.c)
TARGET_LINK_LIBRARIES(raptor_permute_test raptor2_impl)
ADD_TEST(raptor_permute_test raptor_permute_test)

ADD_EXECUTABLE(raptor_snprintf_test snprintf.c)
TARGET_LINK_LIBRARIES(raptor_snprintf_test raptor2_impl)
ADD_TEST(raptor_snprintf_test raptor_snprintf_test)

ADD_EXECUTABLE(raptor_sort_r_test sort_r.c)
TARGET_LINK_LIBRARIES(raptor_sort_r_test raptor2_impl)
ADD_TEST(raptor_sort_r_test raptor_sort_r_test)

SET_TARGET_PROPERTIES(
	raptor_parse_test
	raptor_rfc2396_test
	raptor_uri_test
	raptor_namespace_test
	strcasecmp_test
	raptor_www_test
	raptor_sequence_test
	raptor_stringbuffer_test
	raptor_iostream_test
	raptor_xml_writer_test
	raptor_turtle_writer_test
	raptor_avltree_test
	raptor_term_test
	raptor_permute_test
	raptor_snprintf_test
	raptor_sort_r_test
	PROPERTIES
	COMPILE_DEFINITIONS "RAPTOR_INTERNAL;STANDALONE"
)

TARGET_COMPILE_DEFINITIONS(raptor_parse_test PRIVATE
	RAPTOR_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../tests")
TARGET_COMPILE_DEFINITIONS(raptor_www_test PRIVATE
	RAPTOR_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../tests")

IF(RAPTOR_PARSER_RDFXML)
	ADD_EXECUTABLE(raptor_set_test raptor_set.c)
	TARGET_LINK_LIBRARIES(raptor_set_test raptor2_impl)
	ADD_TEST(raptor_set_test raptor_set_test)

	ADD_EXECUTABLE(raptor_xml_test raptor_xml.c)
	TARGET_LINK_LIBRARIES(raptor_xml_test raptor2_impl)
	ADD_TEST(raptor_xml_test raptor_xml_test)

	SET_TARGET_PROPERTIES(
		raptor_set_test
		raptor_xml_test
		PROPERTIES
		COMPILE_DEFINITIONS "RAPTOR_INTERNAL;STANDALONE"
	)
ENDIF(RAPTOR_PARSER_RDFXML)

# Generate pkg-config metadata file
#
# Libs.private has the enabled dependencies in link order.  A list from a
# find module can name both a debug and a release library, or a target.
SET(raptor_pc_libs ${raptor_libxslt_libs} ${raptor_libxml_libs}
	${raptor_yajl_libs} ${raptor_www_libs})
STRING(REGEX REPLACE "(^|;)debug;[^;]*" "" raptor_pc_libs "${raptor_pc_libs}")
# Removing a leading debug library leaves an empty item in its place.
LIST(REMOVE_ITEM raptor_pc_libs optimized general "")
SET(raptor_pc_dirs)
SET(raptor_pc_flags)
FOREACH(raptor_pc_lib IN LISTS raptor_pc_libs)
	IF(TARGET ${raptor_pc_lib})
		GET_TARGET_PROPERTY(raptor_pc_lib ${raptor_pc_lib} LOCATION)
	ENDIF()
	IF(raptor_pc_lib)
		_raptor_pc_append_lib(raptor_pc_dirs raptor_pc_flags "${raptor_pc_lib}")
	ELSE()
		MESSAGE(WARNING "raptor2.pc omits a dependency with no library file")
	ENDIF()
ENDFOREACH()
# A -L for a default directory could hide a library of a later directory.
FOREACH(raptor_pc_dir IN LISTS CMAKE_C_IMPLICIT_LINK_DIRECTORIES)
	LIST(REMOVE_ITEM raptor_pc_dirs "-L${raptor_pc_dir}")
ENDFOREACH()
STRING(JOIN " " raptor_pc_libs ${raptor_pc_dirs} ${raptor_pc_flags})

SET(raptor_pc_requires_private_line "")
IF(RAPTOR_ICU_PC_REQUIRES_PRIVATE)
	SET(raptor_pc_requires_private_line "Requires.private: ${RAPTOR_ICU_PC_REQUIRES_PRIVATE}\n")
ENDIF()
FILE(WRITE ${CMAKE_CURRENT_BINARY_DIR}/raptor2.pc
"prefix=${CMAKE_INSTALL_PREFIX}
exec_prefix=\${prefix}
libdir=${CMAKE_INSTALL_FULL_LIBDIR}
includedir=${CMAKE_INSTALL_FULL_INCLUDEDIR}/raptor2

Name: Raptor RDF Parsing Library
Description: RDF Parser Toolkit Library
Version: ${VERSION}
Libs: -L\${libdir} -lraptor2
Libs.private: ${raptor_pc_libs}${raptor_icu_pc_libs}
Cflags: -I\${includedir}
${raptor_pc_requires_private_line}")

INSTALL(FILES
	raptor.h
	${CMAKE_CURRENT_BINARY_DIR}/raptor2.h
	DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/raptor2
)

INSTALL(FILES
	${CMAKE_CURRENT_BINARY_DIR}/raptor2.pc
	DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig
)

INSTALL(
	TARGETS raptor2
	EXPORT  Raptor2Config
	ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
	LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
	RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

INSTALL(EXPORT Raptor2Config DESTINATION  ${CMAKE_INSTALL_LIBDIR}/cmake)

# end raptor/src/CMakeLists.txt
