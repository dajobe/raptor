# cmake/RaptorICU.cmake
#
# Detect ICU for Unicode NFC checking, probe C linkage (including sibling
# static archives when present), and compute pkg-config metadata.
#
# Outputs:
#   RAPTOR_NFC_ICU                 - TRUE if ICU NFC support is enabled
#   RAPTOR_ICU_LIBS                - Libraries to link into libraptor2
#   RAPTOR_ICU_PC_REQUIRES_PRIVATE - Package name for Requires.private (or empty)
#   RAPTOR_ICU_PC_LIBS             - Space-separated flags for Libs.private (or empty)

INCLUDE(CheckCSourceCompiles)

SET(RAPTOR_NFC_ICU FALSE)
SET(RAPTOR_ICU_LIBS)
SET(RAPTOR_ICU_PC_REQUIRES_PRIVATE "")
SET(RAPTOR_ICU_PC_LIBS "")

FUNCTION(_raptor_icu_pick_library_file OUT_VAR COMPONENT)
	SET(_picked "")
	IF(CMAKE_BUILD_TYPE MATCHES "^[Dd][Ee][Bb][Uu][Gg]$" AND ICU_${COMPONENT}_LIBRARY_DEBUG)
		SET(_picked "${ICU_${COMPONENT}_LIBRARY_DEBUG}")
	ELSEIF(ICU_${COMPONENT}_LIBRARY_RELEASE)
		SET(_picked "${ICU_${COMPONENT}_LIBRARY_RELEASE}")
	ELSEIF(ICU_${COMPONENT}_LIBRARY_DEBUG)
		SET(_picked "${ICU_${COMPONENT}_LIBRARY_DEBUG}")
	ELSEIF(ICU_${COMPONENT}_LIBRARY)
		FOREACH(_item IN LISTS ICU_${COMPONENT}_LIBRARY)
			IF(NOT _item MATCHES "^(optimized|debug|general)$")
				SET(_picked "${_item}")
				BREAK()
			ENDIF()
		ENDFOREACH()
	ENDIF()
	SET(${OUT_VAR} "${_picked}" PARENT_SCOPE)
ENDFUNCTION()

FUNCTION(_raptor_pc_quote_flag OUT_VAR VALUE)
	IF(VALUE MATCHES "[ \t]")
		SET(${OUT_VAR} "\"${VALUE}\"" PARENT_SCOPE)
	ELSE()
		SET(${OUT_VAR} "${VALUE}" PARENT_SCOPE)
	ENDIF()
ENDFUNCTION()

FUNCTION(_raptor_pc_append_lib DIRS_VAR FLAGS_VAR LIB_ITEM)
	SET(_dirs ${${DIRS_VAR}})
	SET(_flags ${${FLAGS_VAR}})
	IF(LIB_ITEM MATCHES "^-")
		_raptor_pc_quote_flag(_quoted "${LIB_ITEM}")
		LIST(APPEND _flags "${_quoted}")
	ELSEIF(EXISTS "${LIB_ITEM}" OR LIB_ITEM MATCHES "[/\\\\]")
		GET_FILENAME_COMPONENT(_dir "${LIB_ITEM}" DIRECTORY)
		GET_FILENAME_COMPONENT(_name "${LIB_ITEM}" NAME)
		IF(_name MATCHES "^lib(.+)\\.(a|so(\\.[0-9]+)*|dylib|tbd|dll\\.a)$")
			SET(_stem "${CMAKE_MATCH_1}")
		ELSEIF(_name MATCHES "^(.+)\\.lib$")
			SET(_stem "${CMAKE_MATCH_1}")
		ELSE()
			SET(_stem "")
		ENDIF()
		IF(_stem)
			IF(_dir)
				_raptor_pc_quote_flag(_dir_flag "-L${_dir}")
				LIST(FIND _dirs "${_dir_flag}" _dir_idx)
				IF(_dir_idx EQUAL -1)
					LIST(APPEND _dirs "${_dir_flag}")
				ENDIF()
			ENDIF()
			LIST(APPEND _flags "-l${_stem}")
		ELSE()
			_raptor_pc_quote_flag(_quoted "${LIB_ITEM}")
			LIST(APPEND _flags "${_quoted}")
		ENDIF()
	ELSEIF(LIB_ITEM)
		LIST(APPEND _flags "-l${LIB_ITEM}")
	ENDIF()
	SET(${DIRS_VAR} "${_dirs}" PARENT_SCOPE)
	SET(${FLAGS_VAR} "${_flags}" PARENT_SCOPE)
ENDFUNCTION()

FUNCTION(_raptor_icu_probe_link OK_VAR EXTRA_VAR CACHE_PREFIX TEST_LIBS)
	SET(_sys_libs)
	FOREACH(_lib IN LISTS CMAKE_DL_LIBS)
		IF(_lib)
			LIST(APPEND _sys_libs "${_lib}")
		ENDIF()
	ENDFOREACH()
	IF(CMAKE_THREAD_LIBS_INIT)
		LIST(APPEND _sys_libs "${CMAKE_THREAD_LIBS_INIT}")
	ENDIF()
	IF(UNIX AND NOT APPLE)
		LIST(APPEND _sys_libs "-lm")
	ENDIF()

	SET(_cxx_candidates)
	IF(APPLE OR CMAKE_SYSTEM_NAME MATCHES "FreeBSD|OpenBSD|NetBSD")
		SET(_cxx_candidates "-lc++" "-lstdc++")
	ELSEIF(UNIX)
		SET(_cxx_candidates "-lstdc++" "-lc++")
	ENDIF()

	SET(_candidates "NONE")
	IF(_sys_libs)
		STRING(JOIN "|" _cand ${_sys_libs})
		LIST(APPEND _candidates "${_cand}")
	ENDIF()
	FOREACH(_cxx IN LISTS _cxx_candidates)
		LIST(APPEND _candidates "${_cxx}")
		IF(_sys_libs)
			STRING(JOIN "|" _cand "${_cxx}" ${_sys_libs})
			LIST(APPEND _candidates "${_cand}")
		ENDIF()
	ENDFOREACH()
	LIST(REMOVE_DUPLICATES _candidates)

	# Cache probe results by headers, libraries, and build type.
	SET(_sig "${ICU_INCLUDE_DIRS}|${TEST_LIBS}|${CMAKE_BUILD_TYPE}")
	IF(NOT DEFINED ${CACHE_PREFIX}_SIG OR NOT ${CACHE_PREFIX}_SIG STREQUAL "${_sig}")
		SET(_idx 0)
		WHILE(_idx LESS 12)
			UNSET(${CACHE_PREFIX}_${_idx} CACHE)
			MATH(EXPR _idx "${_idx} + 1")
		ENDWHILE()
		SET(${CACHE_PREFIX}_SIG "${_sig}" CACHE INTERNAL "ICU link probe signature")
	ENDIF()

	SET(_test_src "
#include <unicode/ustring.h>
#include <unicode/uversion.h>
#if U_ICU_VERSION_MAJOR_NUM >= 56
#include <unicode/unorm2.h>
#else
#include <unicode/unorm.h>
#endif
int main(void) {
  UErrorCode ec = U_ZERO_ERROR;
  UChar dest[4];
  int32_t dest_len = 0;
  u_strFromUTF8(dest, 4, &dest_len, \"a\", 1, &ec);
#if U_ICU_VERSION_MAJOR_NUM >= 56
  const UNormalizer2 *norm2 = unorm2_getNFCInstance(&ec);
  return unorm2_isNormalized(norm2, dest, dest_len, &ec) ? 0 : 1;
#else
  return unorm_isNormalized(dest, dest_len, UNORM_NFC, &ec) ? 0 : 1;
#endif
}
")

	SET(_ok FALSE)
	SET(_extra)
	SET(_idx 0)
	FOREACH(_cand IN LISTS _candidates)
		IF(_cand STREQUAL "NONE")
			SET(_try_extra)
		ELSE()
			STRING(REPLACE "|" ";" _try_extra "${_cand}")
		ENDIF()
		SET(CMAKE_REQUIRED_INCLUDES ${ICU_INCLUDE_DIRS})
		SET(CMAKE_REQUIRED_LIBRARIES ${TEST_LIBS} ${_try_extra})
		CHECK_C_SOURCE_COMPILES("${_test_src}" ${CACHE_PREFIX}_${_idx})
		IF(${CACHE_PREFIX}_${_idx})
			SET(_ok TRUE)
			SET(_extra ${_try_extra})
			BREAK()
		ENDIF()
		MATH(EXPR _idx "${_idx} + 1")
	ENDFOREACH()
	SET(CMAKE_REQUIRED_INCLUDES)
	SET(CMAKE_REQUIRED_LIBRARIES)

	SET(${OK_VAR} "${_ok}" PARENT_SCOPE)
	SET(${EXTRA_VAR} "${_extra}" PARENT_SCOPE)
ENDFUNCTION()

IF(RAPTOR_PARSER_RDFXML)
	FIND_PACKAGE(ICU QUIET COMPONENTS uc OPTIONAL_COMPONENTS data)
	IF(ICU_FOUND)
		FIND_PACKAGE(Threads QUIET)
		_raptor_icu_probe_link(_raptor_icu_link_ok _raptor_icu_extra_libs
			"RAPTOR_ICU_LINK_PROBE" "${ICU_LIBRARIES}")

		IF(_raptor_icu_link_ok)
			SET(RAPTOR_NFC_ICU TRUE)
			SET(RAPTOR_ICU_LIBS ${ICU_LIBRARIES} ${_raptor_icu_extra_libs})

			_raptor_icu_pick_library_file(_raptor_icu_uc_file UC)
			SET(_raptor_icu_data_file "")
			IF(ICU_DATA_FOUND)
				_raptor_icu_pick_library_file(_raptor_icu_data_file DATA)
			ENDIF()

			GET_FILENAME_COMPONENT(_raptor_icu_uc_dir "${_raptor_icu_uc_file}" DIRECTORY)
			GET_FILENAME_COMPONENT(_raptor_icu_uc_name "${_raptor_icu_uc_file}" NAME)
			SET(_raptor_icu_uc_stem "")
			IF(_raptor_icu_uc_name MATCHES "^lib(.+)\\.(a|so(\\.[0-9]+)*|dylib|tbd|dll\\.a)$")
				SET(_raptor_icu_uc_stem "${CMAKE_MATCH_1}")
			ELSEIF(_raptor_icu_uc_name MATCHES "^(.+)\\.lib$")
				SET(_raptor_icu_uc_stem "${CMAKE_MATCH_1}")
			ENDIF()

			# Probe sibling static archive when linking shared ICU so
			# raptor2.pc records private dependencies needed by static consumers.
			SET(_raptor_icu_pc_extra_libs ${_raptor_icu_extra_libs})
			IF(_raptor_icu_uc_stem AND NOT _raptor_icu_uc_name MATCHES "\\.a$" AND
			   EXISTS "${_raptor_icu_uc_dir}/lib${_raptor_icu_uc_stem}.a")
				SET(_static_probe_libs "${_raptor_icu_uc_dir}/lib${_raptor_icu_uc_stem}.a")
				IF(_raptor_icu_data_file)
					GET_FILENAME_COMPONENT(_data_dir "${_raptor_icu_data_file}" DIRECTORY)
					GET_FILENAME_COMPONENT(_data_name "${_raptor_icu_data_file}" NAME)
					IF(_data_name MATCHES "^lib(.+)\\.(a|so(\\.[0-9]+)*|dylib|tbd|dll\\.a)$")
						SET(_static_data "${_data_dir}/lib${CMAKE_MATCH_1}.a")
						IF(EXISTS "${_static_data}")
							LIST(APPEND _static_probe_libs "${_static_data}")
						ENDIF()
					ENDIF()
				ENDIF()
				_raptor_icu_probe_link(_static_ok _static_extra
					"RAPTOR_ICU_STATIC_PROBE" "${_static_probe_libs}")
				IF(_static_ok)
					SET(_raptor_icu_pc_extra_libs ${_static_extra})
				ENDIF()
			ENDIF()

			SET(_raptor_pc_icu_matches FALSE)
			SET(_raptor_pc_missing_extra)
			FIND_PACKAGE(PkgConfig QUIET)
			IF(PKG_CONFIG_FOUND)
				PKG_CHECK_MODULES(RAPTOR_PC_ICU QUIET icu-uc)
				IF(RAPTOR_PC_ICU_FOUND AND _raptor_icu_uc_stem)
					PKG_GET_VARIABLE(_pc_icu_inc icu-uc includedir)
					PKG_GET_VARIABLE(_pc_icu_lib icu-uc libdir)
					IF(_pc_icu_inc AND _pc_icu_lib)
						GET_FILENAME_COMPONENT(_real_icu_inc "${ICU_INCLUDE_DIR}" REALPATH)
						GET_FILENAME_COMPONENT(_real_pc_inc "${_pc_icu_inc}" REALPATH)
						GET_FILENAME_COMPONENT(_real_icu_lib "${_raptor_icu_uc_dir}" REALPATH)
						GET_FILENAME_COMPONENT(_real_pc_lib "${_pc_icu_lib}" REALPATH)
						LIST(FIND RAPTOR_PC_ICU_LIBRARIES "${_raptor_icu_uc_stem}" _uc_in_pc)
						SET(_data_ok TRUE)
						IF(NOT ICU_DATA_FOUND)
							LIST(FIND RAPTOR_PC_ICU_STATIC_LIBRARIES "icudata" _data_in_pc)
							LIST(FIND RAPTOR_PC_ICU_STATIC_LIBRARIES "icudt" _dt_in_pc)
							IF(NOT _data_in_pc EQUAL -1 OR NOT _dt_in_pc EQUAL -1)
								SET(_data_ok FALSE)
							ENDIF()
						ENDIF()
						IF(_real_icu_inc STREQUAL _real_pc_inc AND
						   _real_icu_lib STREQUAL _real_pc_lib AND
						   NOT _uc_in_pc EQUAL -1 AND _data_ok)
							SET(_raptor_pc_icu_matches TRUE)
							FOREACH(_extra IN LISTS _raptor_icu_pc_extra_libs)
								IF(_extra MATCHES "^-")
									SET(_extra_flag "${_extra}")
								ELSE()
									SET(_extra_flag "-l${_extra}")
								ENDIF()
								LIST(FIND RAPTOR_PC_ICU_STATIC_LDFLAGS "${_extra_flag}" _extra_in_pc)
								IF(_extra_in_pc EQUAL -1)
									LIST(APPEND _raptor_pc_missing_extra "${_extra_flag}")
								ENDIF()
							ENDFOREACH()
						ENDIF()
					ENDIF()
				ENDIF()
			ENDIF()

			SET(_raptor_pc_icu_default_path FALSE)
			IF(_raptor_pc_icu_matches AND NOT _raptor_pc_missing_extra AND PKG_CONFIG_EXECUTABLE)
				EXECUTE_PROCESS(
					COMMAND ${CMAKE_COMMAND} -E env PKG_CONFIG_PATH= ${PKG_CONFIG_EXECUTABLE} --exists icu-uc
					RESULT_VARIABLE _pc_default_rc
					OUTPUT_QUIET ERROR_QUIET
				)
				IF(_pc_default_rc EQUAL 0)
					SET(_raptor_pc_icu_default_path TRUE)
				ENDIF()
			ENDIF()

			IF(_raptor_pc_icu_matches AND NOT _raptor_pc_missing_extra AND _raptor_pc_icu_default_path)
				SET(RAPTOR_ICU_PC_REQUIRES_PRIVATE "icu-uc")
			ELSEIF(_raptor_pc_icu_matches)
				SET(_pc_tokens)
				FOREACH(_tok IN LISTS RAPTOR_PC_ICU_STATIC_LDFLAGS _raptor_pc_missing_extra)
					_raptor_pc_quote_flag(_quoted "${_tok}")
					LIST(APPEND _pc_tokens "${_quoted}")
				ENDFOREACH()
				STRING(JOIN " " RAPTOR_ICU_PC_LIBS ${_pc_tokens})
			ELSE()
				SET(_pc_dirs)
				SET(_pc_flags)
				IF(_raptor_icu_uc_file)
					_raptor_pc_append_lib(_pc_dirs _pc_flags "${_raptor_icu_uc_file}")
				ENDIF()
				IF(_raptor_icu_data_file)
					_raptor_pc_append_lib(_pc_dirs _pc_flags "${_raptor_icu_data_file}")
				ENDIF()
				FOREACH(_extra IN LISTS _raptor_icu_pc_extra_libs)
					_raptor_pc_append_lib(_pc_dirs _pc_flags "${_extra}")
				ENDFOREACH()
				SET(_pc_tokens ${_pc_dirs} ${_pc_flags})
				STRING(JOIN " " RAPTOR_ICU_PC_LIBS ${_pc_tokens})
			ENDIF()

			MESSAGE(STATUS "NFC check library: ICU UC ${ICU_VERSION}")
		ELSE()
			MESSAGE(WARNING "ICU ${ICU_VERSION} found but failed link test; disabling ICU NFC check")
		ENDIF()
	ENDIF()
ENDIF()

IF(NOT RAPTOR_NFC_ICU)
	MESSAGE(STATUS "NFC check library: none")
ENDIF()
