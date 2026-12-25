/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * raptor_nfc_icu.c - Raptor Unicode NFC checking via ICU library
 *
 * Copyright (C) 2012, David Beckett http://www.dajobe.org/
 * 
 * This package is Free Software and part of Redland http://librdf.org/
 * 
 * It is licensed under the following three licenses as alternatives:
 *   1. GNU Lesser General Public License (LGPL) V2.1 or any newer version
 *   2. GNU General Public License (GPL) V2 or any newer version
 *   3. Apache License, V2.0 or any newer version
 * 
 * You may not use this file except in compliance with at least one of
 * the above three licenses.
 * 
 * See LICENSE.html or LICENSE.txt at the top of this package for the
 * complete terms and further detail along with the license texts for
 * the licenses in COPYING.LIB, COPYING and LICENSE-2.0.txt respectively.
 * 
 * 
 */


#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#endif

/* Raptor includes */
#include "raptor2.h"
#include "raptor_internal.h"

#include <unicode/ustring.h>
#include <unicode/uversion.h>
#if U_ICU_VERSION_MAJOR_NUM >= 56
#include <unicode/unorm2.h>
#else
#include <unicode/unorm.h>
#endif


/*
 * raptor_nfc_icu_check:
 * @string: UTF-8 string
 * @len: length of string in bytes
 *
 * INTERNAL - Unicode Normal Form C (NFC) check function via ICU
 *
 * Return value: <0 on error, 0 if is not NFC, >0 if is NFC
 **/
int
raptor_nfc_icu_check(const unsigned char* string, size_t len)
{
#if U_ICU_VERSION_MAJOR_NUM >= 56
  /* ICU owns this singleton. */
  const UNormalizer2 *norm2;
#endif
  UErrorCode error_code = U_ZERO_ERROR;
  UChar *dest; /* UTF-16 */
  int32_t dest_length;
  int rc = -1;

  if(!len)
    return 1;
  if(len > INT32_MAX || RAPTOR_SIZE_T_MUL_OVERFLOWS(sizeof(*dest), len))
    return -1;

  /* UTF-16 needs at most one code unit per UTF-8 byte. ICU takes an
   * explicit length, so there is no need to reserve a terminator. */
  dest = RAPTOR_MALLOC(UChar*, len * sizeof(*dest));
  if(!dest)
    return -1;

  (void)u_strFromUTF8(dest, (int32_t)len, &dest_length,
                      (const char *)string, (int32_t)len, &error_code);
  if(U_FAILURE(error_code))
    goto cleanup;
  error_code = U_ZERO_ERROR;

  /* A quick check can return UNORM_MAYBE even for normalized strings. */
#if U_ICU_VERSION_MAJOR_NUM >= 56
  norm2 = unorm2_getNFCInstance(&error_code);
  if(U_FAILURE(error_code))
    goto cleanup;

  rc = unorm2_isNormalized(norm2, dest, dest_length, &error_code);
#else
  rc = unorm_isNormalized(dest, dest_length, UNORM_NFC, &error_code);
#endif
  if(U_FAILURE(error_code))
    rc = -1;

cleanup:
  RAPTOR_FREE(UChar*, dest);

  return rc;
}
