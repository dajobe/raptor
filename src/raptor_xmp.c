/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * raptor_xmp.c - Graph and property rules for XMP packets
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
 */

#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif

#include <stdio.h>
#include <string.h>
#ifdef HAVE_STRINGS_H
#include <strings.h>
#endif
#include "raptor2.h"
#include "raptor_internal.h"


/* Check the graph is a tree with one root.  XMP has no rdf:nodeID so a
 * blank node must be written inside the single property that refers to
 * it.
 */
int
raptor_xmp_check_graph(raptor_world* world, raptor_avltree* subjects,
                       raptor_avltree* nodes)
{
  int roots = raptor_avltree_size(subjects);
  raptor_avltree_iterator* iter;

  iter = raptor_new_avltree_iterator(nodes, NULL, NULL, 1);
  if(!iter)
    return 1;

  while(!raptor_avltree_iterator_is_end(iter)) {
    raptor_abbrev_node* node = (raptor_abbrev_node*)raptor_avltree_iterator_get(iter);

    if(node->term->type == RAPTOR_TERM_TYPE_BLANK &&
       !raptor_abbrev_node_can_inline(node)) {
      if(node->count_as_object) {
        raptor_log_error(world, RAPTOR_LOG_LEVEL_ERROR, NULL,
                         node->count_as_subject ?
                         "XMP cannot represent shared or cyclic blank nodes" :
                         "XMP cannot represent a blank node requiring rdf:nodeID");
        raptor_free_avltree_iterator(iter);
        return 1;
      }
      if(node->count_as_subject)
        roots++;
    }

    raptor_avltree_iterator_next(iter);
  }
  raptor_free_avltree_iterator(iter);

  if(roots > 1) {
    raptor_log_error(world, RAPTOR_LOG_LEVEL_ERROR, NULL,
                     "XMP cannot merge multiple top-level subjects");
    return 1;
  }

  return 0;
}


/* XMP requires the root element to be rdf:Description. */
int
raptor_xmp_prepare_subject(raptor_world* world, raptor_avltree* nodes,
                           raptor_abbrev_subject* subject, int depth)
{
  raptor_abbrev_node* type;

  if(depth || !subject->node_type)
    return 0;

  type = raptor_abbrev_node_lookup(nodes, RAPTOR_RDF_type_term(world));
  if(!type || raptor_abbrev_subject_add_property(subject, type,
                                                subject->node_type) < 0)
    return 1;

  raptor_free_abbrev_node(subject->node_type);
  subject->node_type = NULL;
  return 0;
}


/* Array types of the Dublin Core properties that XMP defines as arrays */
static const struct {
  const char* name;
  raptor_rdf_ns_term_id array_type;
} raptor_xmp_dc_arrays[] = {
  { "contributor", RDF_NS_Bag },
  { "creator",     RDF_NS_Seq },
  { "date",        RDF_NS_Seq },
  { "description", RDF_NS_Alt },
  { "language",    RDF_NS_Bag },
  { "publisher",   RDF_NS_Bag },
  { "relation",    RDF_NS_Bag },
  { "rights",      RDF_NS_Alt },
  { "subject",     RDF_NS_Bag },
  { "title",       RDF_NS_Alt },
  { "type",        RDF_NS_Bag }
};

#define RAPTOR_XMP_COUNT(array) (sizeof(array) / sizeof((array)[0]))


/* Get the array type XMP defines for a property.
 *
 * Return value: RDF namespace term ID or <0 if the property is not an array
 */
static int
raptor_xmp_property_array_type(raptor_uri* uri)
{
  static const char dc[] = RAPTOR_DC_ELEMENTS_NAMESPACE_URI;
  const char* name = (const char*)raptor_uri_as_string(uri);
  size_t i;

  if(strncmp(name, dc, sizeof(dc) - 1))
    return -1;
  name += sizeof(dc) - 1;

  for(i = 0; i < RAPTOR_XMP_COUNT(raptor_xmp_dc_arrays); i++) {
    if(!strcmp(name, raptor_xmp_dc_arrays[i].name))
      return (int)raptor_xmp_dc_arrays[i].array_type;
  }

  return -1;
}


#define RAPTOR_XMP_DEFAULT_LANGUAGE "x-default"

/* XMP language alternatives have at most one value per language.  An
 * untagged value supplies the default, which must be written first. */
static const unsigned char*
raptor_xmp_language(const raptor_abbrev_node* object)
{
  const unsigned char* lang = object->term->value.literal.language;
  return lang ? lang : (const unsigned char*)RAPTOR_XMP_DEFAULT_LANGUAGE;
}


static int
raptor_xmp_compare_languages(const void* a, const void* b)
{
  const char* left = (const char*)raptor_xmp_language(*(raptor_abbrev_node* const*)a);
  const char* right = (const char*)raptor_xmp_language(*(raptor_abbrev_node* const*)b);
  int left_default = !raptor_strcasecmp(left, RAPTOR_XMP_DEFAULT_LANGUAGE);
  int right_default = !raptor_strcasecmp(right, RAPTOR_XMP_DEFAULT_LANGUAGE);
  if(left_default != right_default)
    return right_default - left_default;
  return raptor_strcasecmp(left, right);
}


/* Sort the literals in @values into the order of a language alternative
 * array and check each language is used once.
 */
static int
raptor_xmp_check_languages(raptor_world* world, raptor_sequence* values)
{
  const char* previous = NULL;
  int i;
  raptor_sequence_sort(values, raptor_xmp_compare_languages);
  for(i = 0; i < raptor_sequence_size(values); i++) {
    raptor_abbrev_node* object = (raptor_abbrev_node*)raptor_sequence_get_at(values, i);
    const char* lang = (const char*)raptor_xmp_language(object);
    if(previous && !raptor_strcasecmp(previous, lang)) {
      raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR,
                                 NULL, "Duplicate XMP language %s", lang);
      return 1;
    }
    previous = lang;
  }
  return 0;
}


/* The caller has advanced @iter past @object. Consume the remaining
 * values for @predicate, leaving @iter at the next property or the end.
 * On success array->items is NULL for a scalar, otherwise the caller owns the
 * sequence and the subject retains ownership of its members.
 */
int
raptor_xmp_collect_property(raptor_world* world, raptor_abbrev_node* predicate,
                            raptor_abbrev_node* object,
                            raptor_avltree_iterator* iter,
                            raptor_xmp_array* array)
{
  raptor_uri* uri = predicate->term->value.uri;
  raptor_abbrev_node** next = (raptor_abbrev_node**)raptor_avltree_iterator_get(iter);
  int repeated = next && next[0] == predicate;
  int is_type = raptor_uri_equals(uri, RAPTOR_RDF_type_URI(world));
  int type = is_type && repeated ? (int)RDF_NS_Bag :
             raptor_xmp_property_array_type(uri);
  raptor_sequence* values;

  array->items = NULL;
  if(repeated && type < 0) {
    raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, NULL,
                               "Cannot infer XMP array type for repeated property %s",
                               raptor_uri_as_string(uri));
    return 1;
  }
  if(repeated && type == RDF_NS_Seq) {
    raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, NULL,
                               "Use an explicit rdf:Seq to order values of %s",
                               raptor_uri_as_string(uri));
    return 1;
  }
  if(!repeated && (type < 0 || object->term->type == RAPTOR_TERM_TYPE_BLANK))
    return 0;

  values = raptor_new_sequence(NULL, NULL);
  if(!values)
    return 1;
  for(;;) {
    raptor_term* term = object->term;
    if(term->type == RAPTOR_TERM_TYPE_BLANK ||
       (type == RDF_NS_Alt && (term->type != RAPTOR_TERM_TYPE_LITERAL ||
                               term->value.literal.datatype))) {
      raptor_log_error_formatted(world, RAPTOR_LOG_LEVEL_ERROR, NULL,
                                 "Unsupported XMP array value for %s",
                                 raptor_uri_as_string(uri));
      goto fail;
    }
    if(raptor_sequence_push(values, object))
      goto fail;
    if(!next || next[0] != predicate)
      break;
    object = next[1];
    raptor_avltree_iterator_next(iter);
    next = (raptor_abbrev_node**)raptor_avltree_iterator_get(iter);
  }
  if(type == RDF_NS_Alt && raptor_xmp_check_languages(world, values))
    goto fail;

  array->default_language = type == RDF_NS_Alt ?
      (const unsigned char*)RAPTOR_XMP_DEFAULT_LANGUAGE : NULL;
  array->items = values;
  array->type = (raptor_rdf_ns_term_id)type;
  return 0;

fail:
  raptor_free_sequence(values);
  return 1;
}
