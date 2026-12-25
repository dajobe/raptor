/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * raptor_serialize_dot.c - Serialize RDF graph to GraphViz DOT format
 *
 * Copyright (C) 2004-2010, David Beckett http://www.dajobe.org/
 * Copyright (C) 2004-2005, University of Bristol, UK http://www.bristol.ac.uk/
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
#include <ctype.h>
#include <stdarg.h>
#ifdef HAVE_ERRNO_H
#include <errno.h>
#endif
#ifdef HAVE_STDLIB_H
#include <stdlib.h>
#endif

/* Raptor includes */
#include "raptor2.h"
#include "raptor_internal.h"

/*
 * Raptor dot serializer object
 *
 * The body of a document is written when the document ends, not as its
 * statements arrive.  A label is a URI shortened with a namespace, and a
 * namespace can be declared at any point of a document, such as by an
 * xmlns attribute on an inner element of RDF/XML.  Only at the end are
 * all of the namespaces known, so only then is a label the same for
 * every use of a URI and the same whatever the order of the statements
 * and the declarations was.
 *
 * The cost is that the statements are kept until the end.  Each is kept
 * as three references to the terms stored here, which are one copy of
 * each distinct term, so a statement costs a small fixed amount of
 * memory on top of the nodes that were already kept to the end.
 *
 * A node identifier does not use the namespaces at all: it is the type
 * letter and the term in full.  Two terms then never share a node, which
 * shortened forms cannot promise: "urn:a" may be a URI or a prefix and a
 * local name.
 */
typedef struct {
  raptor_namespace_stack *nstack;
  raptor_sequence *namespaces;

  /* One of each distinct term of the document, in the order first seen.
   * The first three are the nodes, by type. */
  raptor_sequence *resources;
  raptor_sequence *literals;
  raptor_sequence *bnodes;
  raptor_sequence *predicates;

  /* The statements of the document in order.  Their terms are references
   * to those above. */
  raptor_sequence *statements;
} raptor_dot_context;


/* add a namespace */
static int
raptor_dot_serializer_declare_namespace_from_namespace(raptor_serializer* serializer,
                                                       raptor_namespace *nspace)
{
  raptor_dot_context * context = (raptor_dot_context *)serializer->context;
  int i;

  /* A namespace with no URI, such as from xmlns="", cannot shorten any
   * URI.  Storing it would also block a later default namespace. */
  if(!nspace->uri)
    return 0;

  for(i = 0 ; i < raptor_sequence_size(context->namespaces) ; i++ ) {
    raptor_namespace * ns;
    ns = (raptor_namespace *)raptor_sequence_get_at(context->namespaces, i);

    /* If prefix is already declared, ignore it */
    if((!ns->prefix && !nspace->prefix) ||
       (ns->prefix && nspace->prefix &&
        !strcmp((const char*)ns->prefix, (const char*)nspace->prefix)) ||
       (ns->uri && nspace->uri &&
        raptor_uri_equals(ns->uri, nspace->uri)) )
      return 1;
  }

  nspace = raptor_new_namespace_from_uri(context->nstack, nspace->prefix,
                                         nspace->uri, 0);

  if(!nspace)
    return 1;
  
  raptor_sequence_push(context->namespaces, nspace);

  return 0;
}


/* add a namespace */
static int
raptor_dot_serializer_declare_namespace(raptor_serializer* serializer,
                                        raptor_uri* uri,
                                        const unsigned char *prefix)
{
  raptor_dot_context * context = (raptor_dot_context *)serializer->context;
  raptor_namespace *ns;
  int rc;

  ns = raptor_new_namespace_from_uri(context->nstack, prefix, uri, 0);
  if(!ns)
    return 1;

  rc = raptor_dot_serializer_declare_namespace_from_namespace(serializer, ns);

  raptor_free_namespace(ns);

  return rc;
}


/* create a new serializer */
static int
raptor_dot_serializer_init(raptor_serializer *serializer, const char *name)
{
  raptor_dot_context * context = (raptor_dot_context *)serializer->context;

  /* Setup namespace handling */
  context->nstack = raptor_new_namespaces(serializer->world, 1);
  context->namespaces = raptor_new_sequence((raptor_data_free_handler)raptor_free_namespace, NULL);

  /* The distinct terms and the statements of a document, which are kept
   * until it ends */
  context->resources =
    raptor_new_sequence((raptor_data_free_handler)raptor_free_term, NULL);
  context->literals =
    raptor_new_sequence((raptor_data_free_handler)raptor_free_term, NULL);
  context->bnodes =
    raptor_new_sequence((raptor_data_free_handler)raptor_free_term, NULL);
  context->predicates =
    raptor_new_sequence((raptor_data_free_handler)raptor_free_term, NULL);
  context->statements =
    raptor_new_sequence((raptor_data_free_handler)raptor_free_statement,
                        NULL);

  /* On failure what was created is freed by raptor_dot_serializer_terminate */
  if(!context->nstack || !context->namespaces || !context->resources ||
     !context->literals || !context->bnodes || !context->predicates ||
     !context->statements)
    return 1;

  return 0;
}


/*
 * raptor_dot_iostream_write_string:
 * @iostr: #raptor_iostream to write to
 * @string: UTF-8 string to write
 * @is_record: non-0 if the string is part of a record
 *
 * Write an UTF-8 string inside a double quoted graphviz string.
 *
 * A double quote would end the quoted string and a backslash would
 * start an escape, either in the quoted string or in the label made
 * from it, where \N is the name of the node and \l ends a line.  Both
 * are escaped everywhere.  A record label also gives a meaning to
 * | { } < and >, which divide it into fields and name ports: a literal
 * that holds one of them unescaped is drawn in pieces, loses the text
 * between < and > or is rejected as a bad label.
 *
 * Distinct strings stay distinct, so this is used for node identifiers
 * as well as for labels.
 */
static void
raptor_dot_iostream_write_string(raptor_iostream *iostr,
                                 const unsigned char *string, int is_record)
{
  unsigned char c;

  for( ; (c = *string) ; string++ ) {
    if(c == '\n') {
      raptor_iostream_write_byte('\\', iostr);
      raptor_iostream_write_byte('n', iostr);
      continue;
    }

    if(c == '\\' || c == '"' ||
       (is_record &&
        (c == '|' || c == '{' || c == '}' || c == '<' || c == '>')))
      raptor_iostream_write_byte('\\', iostr);
    raptor_iostream_write_byte(c, iostr);
  }
}


static void
raptor_dot_serializer_write_term_type(raptor_serializer * serializer,
                                      raptor_term_type type)
{
  switch(type) {
    case RAPTOR_TERM_TYPE_LITERAL:
      raptor_iostream_write_byte('L', serializer->iostream);
      break;

    case RAPTOR_TERM_TYPE_BLANK:
      raptor_iostream_write_byte('B', serializer->iostream);
      break;

    case RAPTOR_TERM_TYPE_URI:
      raptor_iostream_write_byte('R', serializer->iostream);
      break;

    case RAPTOR_TERM_TYPE_UNKNOWN:
      raptor_iostream_write_byte('?', serializer->iostream);
      break;
  }
}


/*
 * Find the namespace to shorten a URI with and store the length of its
 * URI.
 *
 * It is the declared namespace with the longest URI that starts the URI
 * and leaves a local name after it.  The longest gives the shortest
 * label, and does not depend on the order of the declarations: with
 * "a" for http://example.org/ and "b" for http://example.org/b#, the
 * label of http://example.org/b#c is b:c and never a:b#c.  A URI that
 * is the whole of a namespace URI is not shortened, since that would
 * leave a label of a prefix alone, or of nothing for the default
 * namespace.
 *
 * Returns NULL if no namespace shortens the URI.
 */
static raptor_namespace*
raptor_dot_serializer_find_namespace(raptor_dot_context* context,
                                     raptor_uri* uri, size_t* ns_uri_len_p)
{
  raptor_namespace* found = NULL;
  const unsigned char* uri_string;
  size_t uri_len;
  size_t found_len = 0;
  int i;

  uri_string = raptor_uri_as_counted_string(uri, &uri_len);

  for(i = 0 ; i < raptor_sequence_size(context->namespaces) ; i++ ) {
    raptor_namespace* ns =
      (raptor_namespace*)raptor_sequence_get_at(context->namespaces, i);
    const unsigned char* ns_uri_string;
    size_t ns_uri_len;

    ns_uri_string = raptor_uri_as_counted_string(ns->uri, &ns_uri_len);

    if(ns_uri_len > found_len && ns_uri_len < uri_len &&
       !memcmp(uri_string, ns_uri_string, ns_uri_len)) {
      found = ns;
      found_len = ns_uri_len;
    }
  }

  *ns_uri_len_p = found_len;
  return found;
}


/*
 * Write a URI.
 *
 * In a label it is shortened to prefix:name with the namespace that
 * raptor_dot_serializer_find_namespace() picks.  The default namespace
 * gives :name, as in Turtle, so that the label cannot be taken for a
 * plain word or a relative URI.  In a node identifier the URI is written
 * in full, since two URIs can have the same shortened form.
 */
static void
raptor_dot_serializer_write_uri(raptor_serializer* serializer,
                                raptor_uri* uri, int is_label, int is_record)
{
  raptor_dot_context* context = (raptor_dot_context*)serializer->context;
  const unsigned char* string = raptor_uri_as_string(uri);

  if(is_label) {
    size_t ns_uri_len = 0;
    raptor_namespace* ns;

    ns = raptor_dot_serializer_find_namespace(context, uri, &ns_uri_len);
    if(ns) {
      const unsigned char* prefix = raptor_namespace_get_prefix(ns);

      if(prefix)
        raptor_dot_iostream_write_string(serializer->iostream, prefix,
                                         is_record);
      raptor_iostream_write_byte(':', serializer->iostream);

      string += ns_uri_len;
    }
  }

  raptor_dot_iostream_write_string(serializer->iostream, string, is_record);
}


/*
 * Write a term as a label or, without its type letter, as a node
 * identifier.
 *
 * A literal is written as the fields of a record in both, so that the
 * value, the language and the datatype cannot run into each other and
 * give two literals one identifier.
 */
static void
raptor_dot_serializer_write_term(raptor_serializer * serializer,
                                 raptor_term* term, int is_label)
{
  switch(term->type) {
    case RAPTOR_TERM_TYPE_LITERAL:
      raptor_dot_iostream_write_string(serializer->iostream,
                                       term->value.literal.string, 1);
      if(term->value.literal.language) {
        raptor_iostream_write_byte('|', serializer->iostream);
        raptor_iostream_string_write("Language: ", serializer->iostream);
        raptor_dot_iostream_write_string(serializer->iostream,
                                         term->value.literal.language, 1);
      }
      if(term->value.literal.datatype) {
        raptor_iostream_write_byte('|', serializer->iostream);
        raptor_iostream_string_write("Datatype: ", serializer->iostream);
        raptor_dot_serializer_write_uri(serializer,
                                        term->value.literal.datatype,
                                        is_label, 1);
      }
      break;

    case RAPTOR_TERM_TYPE_BLANK:
      raptor_iostream_counted_string_write("_:", 2, serializer->iostream);
      raptor_dot_iostream_write_string(serializer->iostream,
                                       term->value.blank.string, 0);
      break;

    case RAPTOR_TERM_TYPE_URI:
      raptor_dot_serializer_write_uri(serializer, term->value.uri,
                                      is_label, 0);
      break;

    case RAPTOR_TERM_TYPE_UNKNOWN:
    default:
      /* Not stored: see raptor_dot_serializer_store_term() */
      break;
  }
}


/* Write the quoted identifier of the node of a term */
static void
raptor_dot_serializer_write_node_id(raptor_serializer* serializer,
                                    raptor_term* term)
{
  raptor_iostream_write_byte('"', serializer->iostream);
  raptor_dot_serializer_write_term_type(serializer, term->type);
  raptor_dot_serializer_write_term(serializer, term, 0);
  raptor_iostream_write_byte('"', serializer->iostream);
}


/*
 * Find the stored term that is equal to a term of a statement, storing
 * a reference to the term if there is none.
 *
 * Every use of a term in a document is written from the one stored
 * term, so a node has one identifier however many statements use it,
 * and the statements share the terms instead of each keeping its own.
 *
 * Returns the stored term, which the document owns, or NULL on failure.
 */
static raptor_term*
raptor_dot_serializer_store_term(raptor_serializer* serializer,
                                 raptor_term* term, int is_predicate)
{
  raptor_dot_context* context = (raptor_dot_context*)serializer->context;
  raptor_sequence* seq = NULL;
  int i;

  if(term) {
    switch(term->type) {
      case RAPTOR_TERM_TYPE_URI:
        seq = context->resources;
        break;

      case RAPTOR_TERM_TYPE_BLANK:
        seq = context->bnodes;
        break;

      case RAPTOR_TERM_TYPE_LITERAL:
        seq = context->literals;
        break;

      case RAPTOR_TERM_TYPE_UNKNOWN:
      default:
        break;
    }
  }

  if(!seq) {
    raptor_log_error_formatted(serializer->world, RAPTOR_LOG_LEVEL_ERROR,
                               NULL, "Triple has unsupported term type %u",
                               term ? (unsigned int)term->type : 0U);
    return NULL;
  }

  /* A predicate is an edge and not a node */
  if(is_predicate)
    seq = context->predicates;

  for(i = 0 ; i < raptor_sequence_size(seq) ; i++ ) {
    raptor_term* stored = (raptor_term*)raptor_sequence_get_at(seq, i);

    if(raptor_term_equals(stored, term))
      return stored;
  }

  /* On failure the sequence frees the reference it was given */
  term = raptor_term_copy(term);
  if(raptor_sequence_push(seq, term))
    return NULL;

  return term;
}


/* Free the terms in a sequence and keep the sequence */
static void
raptor_dot_serializer_empty_terms(raptor_sequence* seq)
{
  while(raptor_sequence_size(seq) > 0)
    raptor_free_term((raptor_term*)raptor_sequence_pop(seq));
}


/* Free the statements and the terms of a document.  The sequences and
 * the namespaces, which belong to the serializer, are kept. */
static void
raptor_dot_serializer_empty_document(raptor_dot_context* context)
{
  raptor_sequence* statements = context->statements;

  while(raptor_sequence_size(statements) > 0)
    raptor_free_statement((raptor_statement*)raptor_sequence_pop(statements));

  raptor_dot_serializer_empty_terms(context->predicates);
  raptor_dot_serializer_empty_terms(context->resources);
  raptor_dot_serializer_empty_terms(context->literals);
  raptor_dot_serializer_empty_terms(context->bnodes);
}


/* start a serialize */
static int
raptor_dot_serializer_start(raptor_serializer* serializer)
{
  raptor_dot_context* context = (raptor_dot_context*)serializer->context;

  /* A new document does not continue an earlier one.  The statements and
   * the nodes of that one are still here if it was started and did not
   * end.  The namespaces belong to the serializer and are kept. */
  raptor_dot_serializer_empty_document(context);

  raptor_iostream_string_write((const unsigned char*)"digraph {\n\trankdir = LR;\n\tcharset=\"utf-8\";\n\n",
                               serializer->iostream);

  return 0;
}


static int
raptor_dot_serializer_write_colors(raptor_serializer* serializer,
                                   raptor_term_type type)
{
  char* value;
  
  switch(type) {
    case RAPTOR_TERM_TYPE_URI:
      value = RAPTOR_OPTIONS_GET_STRING(serializer,
                                        RAPTOR_OPTION_RESOURCE_BORDER);
      if(value) {
        raptor_iostream_string_write((const unsigned char*)", color=",
                                     serializer->iostream);
        raptor_iostream_string_write((const unsigned char*)value,
                                     serializer->iostream);
      }
      else
        raptor_iostream_string_write((const unsigned char*)", color = blue",
                                     serializer->iostream);

      value = RAPTOR_OPTIONS_GET_STRING(serializer,
                                        RAPTOR_OPTION_RESOURCE_FILL);
      if(value) {
        raptor_iostream_string_write((const unsigned char*)", style = filled, fillcolor=",
                                     serializer->iostream);
        raptor_iostream_string_write((const unsigned char*)value,
                                     serializer->iostream);
      }

      break;

    case RAPTOR_TERM_TYPE_BLANK:
      value = RAPTOR_OPTIONS_GET_STRING(serializer,
                                        RAPTOR_OPTION_BNODE_BORDER);
      if(value) {
        raptor_iostream_string_write((const unsigned char*)", color=",
                                     serializer->iostream);
        raptor_iostream_string_write((const unsigned char*)value,
                                     serializer->iostream);
      }
      else
        raptor_iostream_string_write((const unsigned char*)", color = green",
                                     serializer->iostream);

      value = RAPTOR_OPTIONS_GET_STRING(serializer,
                                        RAPTOR_OPTION_BNODE_FILL);
      if(value) {
        raptor_iostream_string_write((const unsigned char*)", style = filled, fillcolor=",
                                     serializer->iostream);
        raptor_iostream_string_write((const unsigned char*)value,
                                     serializer->iostream);
      }

      break;

    case RAPTOR_TERM_TYPE_LITERAL:
      value = RAPTOR_OPTIONS_GET_STRING(serializer,
                                        RAPTOR_OPTION_LITERAL_BORDER);
      if(value) {
        raptor_iostream_string_write((const unsigned char*)", color=",
                                     serializer->iostream);
        raptor_iostream_string_write((const unsigned char*)value,
                                     serializer->iostream);
      }

      value = RAPTOR_OPTIONS_GET_STRING(serializer,
                                        RAPTOR_OPTION_LITERAL_FILL);
      if(value) {
        raptor_iostream_string_write((const unsigned char*)", style = filled, fillcolor=",
                                     serializer->iostream);
        raptor_iostream_string_write((const unsigned char*)value,
                                     serializer->iostream);
      }

      break;

    case RAPTOR_TERM_TYPE_UNKNOWN:
    default:
      break;
  }

  return 0;
}


/* end a serialize */
static int
raptor_dot_serializer_end(raptor_serializer* serializer)
{
  raptor_dot_context* context = (raptor_dot_context*)serializer->context;
  raptor_term* node;
  int i;

  /* Print the edges.  All of the namespaces of the document have been
   * declared by now, so each label is shortened with the same ones. */
  for(i = 0 ; i < raptor_sequence_size(context->statements) ; i++ ) {
    raptor_statement* statement;

    statement = (raptor_statement*)raptor_sequence_get_at(context->statements,
                                                          i);
    raptor_iostream_write_byte('\t', serializer->iostream);
    raptor_dot_serializer_write_node_id(serializer, statement->subject);
    raptor_iostream_string_write((const unsigned char*)" -> ",
                                 serializer->iostream);
    raptor_dot_serializer_write_node_id(serializer, statement->object);
    raptor_iostream_string_write((const unsigned char*)" [ label=\"",
                                 serializer->iostream);
    raptor_dot_serializer_write_term(serializer, statement->predicate, 1);
    raptor_iostream_string_write((const unsigned char*)"\" ];\n",
                                 serializer->iostream);
  }

  /* Print our nodes. */
  raptor_iostream_string_write((const unsigned char*)"\n\t// Resources\n",
                               serializer->iostream);
  for(i = 0 ; i < raptor_sequence_size(context->resources) ; i++ ) {
    node = (raptor_term*)raptor_sequence_get_at(context->resources, i);
    raptor_iostream_write_byte('\t', serializer->iostream);
    raptor_dot_serializer_write_node_id(serializer, node);
    raptor_iostream_string_write((const unsigned char*)" [ label=\"",
                                 serializer->iostream);
    raptor_dot_serializer_write_term(serializer, node, 1);
    raptor_iostream_string_write((const unsigned char*)"\", shape = ellipse",
                                 serializer->iostream);
    raptor_dot_serializer_write_colors(serializer, RAPTOR_TERM_TYPE_URI);
    raptor_iostream_string_write((const unsigned char*)" ];\n",
                                 serializer->iostream);

  }

  raptor_iostream_string_write((const unsigned char*)"\n\t// Anonymous nodes\n",
                               serializer->iostream);
  for(i = 0 ; i < raptor_sequence_size(context->bnodes) ; i++ ) {
    node = (raptor_term *)raptor_sequence_get_at(context->bnodes, i);
    raptor_iostream_write_byte('\t', serializer->iostream);
    raptor_dot_serializer_write_node_id(serializer, node);
    raptor_iostream_string_write((const unsigned char*)" [ label=\"",
                                 serializer->iostream);
    raptor_iostream_string_write((const unsigned char*)"\", shape = circle",
                                 serializer->iostream);
    raptor_dot_serializer_write_colors(serializer, RAPTOR_TERM_TYPE_BLANK);
    raptor_iostream_string_write((const unsigned char*)" ];\n",
                                 serializer->iostream);
  }

  raptor_iostream_string_write((const unsigned char*)"\n\t// Literals\n",
                               serializer->iostream);
  for(i = 0 ; i < raptor_sequence_size(context->literals) ; i++ ) {
    node = (raptor_term*)raptor_sequence_get_at(context->literals, i);
    raptor_iostream_write_byte('\t', serializer->iostream);
    raptor_dot_serializer_write_node_id(serializer, node);
    raptor_iostream_string_write((const unsigned char*)" [ label=\"",
                                 serializer->iostream);
    raptor_dot_serializer_write_term(serializer, node, 1);
    raptor_iostream_string_write((const unsigned char*)"\", shape = record",
                                 serializer->iostream);
    raptor_dot_serializer_write_colors(serializer, RAPTOR_TERM_TYPE_LITERAL);
    raptor_iostream_string_write((const unsigned char*)" ];\n",
                                 serializer->iostream);
  }

  /* The document is written and is not needed for the next one */
  raptor_dot_serializer_empty_document(context);

  raptor_iostream_string_write((const unsigned char*)"\n\tlabel=\"\\n\\nModel:\\n",
                               serializer->iostream);
  if(serializer->base_uri)
    raptor_dot_iostream_write_string(serializer->iostream,
                                     raptor_uri_as_string(serializer->base_uri),
                                     0);
  else
    raptor_iostream_string_write("(Unknown)", serializer->iostream);

  if(raptor_sequence_size(context->namespaces)) {
    raptor_iostream_string_write((const unsigned char*)"\\n\\nNamespaces:\\n",
                                 serializer->iostream);

    for(i = 0 ; i < raptor_sequence_size(context->namespaces) ; i++ ) {
      raptor_namespace* ns;
      const unsigned char* prefix;

      ns = (raptor_namespace*)raptor_sequence_get_at(context->namespaces, i);

      /* The default namespace is listed as it is used in a label, with
       * a colon and no prefix */
      prefix = raptor_namespace_get_prefix(ns);
      if(prefix)
        raptor_dot_iostream_write_string(serializer->iostream, prefix, 0);
      raptor_iostream_string_write((const unsigned char*)": ",
                                   serializer->iostream);
      raptor_dot_iostream_write_string(serializer->iostream,
                                       raptor_uri_as_string(ns->uri), 0);
      raptor_iostream_string_write((const unsigned char*)"\\n",
                                   serializer->iostream);
    }
  }

  raptor_iostream_string_write((const unsigned char*)"\";\n",
                               serializer->iostream);

  raptor_iostream_string_write((const unsigned char*) "}\n",
                               serializer->iostream);

  return 0;
}


/* destroy a serializer */
static void
raptor_dot_serializer_terminate(raptor_serializer* serializer)
{
  raptor_dot_context* context = (raptor_dot_context*)serializer->context;

  /* Everything that raptor_dot_serializer_init created is freed here,
   * whether or not a document was started or ended.  Members are NULL
   * if init failed. */
  if(context->namespaces) {
    raptor_free_sequence(context->namespaces);
    context->namespaces = NULL;
  }

  if(context->statements) {
    raptor_free_sequence(context->statements);
    context->statements = NULL;
  }

  if(context->predicates) {
    raptor_free_sequence(context->predicates);
    context->predicates = NULL;
  }

  if(context->resources) {
    raptor_free_sequence(context->resources);
    context->resources = NULL;
  }

  if(context->literals) {
    raptor_free_sequence(context->literals);
    context->literals = NULL;
  }

  if(context->bnodes) {
    raptor_free_sequence(context->bnodes);
    context->bnodes = NULL;
  }

  if(context->nstack) {
    raptor_free_namespaces(context->nstack);
    context->nstack = NULL;
  }
}

/* serialize a statement */
static int
raptor_dot_serializer_statement(raptor_serializer* serializer,
                                raptor_statement *statement)
{
  raptor_dot_context* context = (raptor_dot_context*)serializer->context;
  raptor_term* subject;
  raptor_term* predicate;
  raptor_term* object;
  raptor_statement* edge;

  /* Nothing is written here: the edge is kept for
   * raptor_dot_serializer_end(), when all of the namespaces that shorten
   * its label are known. */
  subject = raptor_dot_serializer_store_term(serializer, statement->subject,
                                             0);
  predicate = raptor_dot_serializer_store_term(serializer,
                                               statement->predicate, 1);
  object = raptor_dot_serializer_store_term(serializer, statement->object, 0);
  if(!subject || !predicate || !object)
    return 1;

  /* The edge takes a reference to each stored term, and frees them if
   * it cannot be made or kept */
  edge = raptor_new_statement_from_nodes(serializer->world,
                                         raptor_term_copy(subject),
                                         raptor_term_copy(predicate),
                                         raptor_term_copy(object), NULL);
  if(!edge)
    return 1;

  return raptor_sequence_push(context->statements, edge);
}


static const char* const dot_names[2] = { "dot", NULL};

static const char* const dot_uri_strings[2] = {
  "http://www.graphviz.org/doc/info/lang.html",
  NULL
};

#define DOT_TYPES_COUNT 1
static const raptor_type_q dot_types[DOT_TYPES_COUNT + 1] = {
  { "text/x-graphviz", 15, 5},
  { NULL, 0, 0}
};

static int
raptor_dot_serializer_register_factory(raptor_serializer_factory *factory)
{
  factory->desc.names = dot_names;
  factory->desc.mime_types = dot_types;

  factory->desc.label = "GraphViz DOT format";
  factory->desc.uri_strings = dot_uri_strings;;

  factory->context_length = sizeof(raptor_dot_context);

  factory->init = raptor_dot_serializer_init;
  factory->declare_namespace = raptor_dot_serializer_declare_namespace;
  factory->declare_namespace_from_namespace =
    raptor_dot_serializer_declare_namespace_from_namespace;
  factory->serialize_start     = raptor_dot_serializer_start;
  factory->serialize_statement = raptor_dot_serializer_statement;
  factory->serialize_end       = raptor_dot_serializer_end;
  factory->finish_factory      = NULL;
  factory->terminate           = raptor_dot_serializer_terminate;

  return 0;
}


int
raptor_init_serializer_dot(raptor_world* world)
{
  return !raptor_serializer_register_factory(world,
                                             &raptor_dot_serializer_register_factory);
}
