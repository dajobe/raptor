/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * turtle_parser.y - Raptor Turtle / TRIG / N3 parsers - over tokens from turtle grammar lexer
 *
 * Copyright (C) 2003-2013, David Beckett http://www.dajobe.org/
 * Copyright (C) 2003-2005, University of Bristol, UK http://www.bristol.ac.uk/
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
 * Turtle is defined in http://www.dajobe.org/2004/01/turtle/
 *
 * Made from a subset of the terms in
 *   http://www.w3.org/DesignIssues/Notation3.html
 *
 * TRIG is defined in https://www.w3.org/TR/trig/
 */

%{
#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#undef HAVE_CONFIG_H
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

#include "raptor2.h"
#include "raptor_internal.h"

#ifdef FSP_CONFIG
#include <fsp_config.h>
#endif
#include <fsp.h>
#include <fsp_internal.h>

/* Set RAPTOR_DEBUG to 3 for super verbose parsing - watching the shift/reduces */
#if 0
#undef RAPTOR_DEBUG
#define RAPTOR_DEBUG 3
#undef YYDEBUG
#define YYDEBUG 1
#endif

#include <turtle_parser.h>

#define YY_NO_UNISTD_H 1
#undef yylex
#include <turtle_lexer.h>

#include <turtle_common.h>

/* Helper macro to get raptor_parser from fsp_context */
#define PARSER_FROM_FSP_CONTEXT(fsp_ctx) ((raptor_parser*)fsp_get_user_data(fsp_ctx))

/* Slow down the grammar operation and watch it work */
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
#undef YYDEBUG
#define YYDEBUG 1
#endif

#ifdef RAPTOR_DEBUG
const char * turtle_token_print(raptor_world* world, int token,
                                TURTLE_PARSER_STYPE *lval);
#endif


/* the lexer does not seem to track this */
#undef RAPTOR_TURTLE_USE_ERROR_COLUMNS

/* Prototypes */
int turtle_parser_error(fsp_context* fsp_ctx, void* scanner, const char *msg);
static void turtle_parser_error_simple(void* user_data, const char *msg, ...) RAPTOR_PRINTF_FORMAT(2, 3);

/* Make lex/yacc interface as small as possible */
#undef yylex
#define yylex turtle_lexer_lex

/* Prototypes for local functions */
static void raptor_turtle_emit_deferred(raptor_parser *parser);
static void raptor_turtle_discard_deferred(raptor_turtle_parser *turtle_parser);
static void raptor_turtle_end_declared_graph(raptor_parser *parser);
static int raptor_turtle_end_graphs(raptor_parser *parser, int rc);
static void raptor_turtle_generate_statement(raptor_parser *parser, raptor_statement *triple);

static void raptor_turtle_defer_statement(raptor_parser *parser, raptor_statement *triple);

static void raptor_turtle_handle_statement(raptor_parser *parser, raptor_statement *triple);
static raptor_term* raptor_turtle_new_literal(raptor_parser *parser,
                                             const unsigned char *string,
                                             size_t length, raptor_uri *datatype,
                                             const unsigned char *language);

%}


/* directives */

%require "3.0"

/* File prefix (-b) */
%file-prefix "turtle_parser"

/* Bison 2.6+ : Symbol prefix */
%define api.prefix {turtle_parser_}
/* Bison 3.4+ :  Generated header file */
%define api.header.include {<turtle_parser.h>}

/* Write parser header file with macros (bison -d) */
%defines

/* Make verbose error messages for syntax errors */
%define parse.error verbose

/* Write output file with verbose descriptions of parser states */
%verbose

/* Generate code processing locations */
 /* %locations */

/* Pure parser - want a reentrant parser  */
%define api.pure full

/* Push or pull parser? */
%define api.push-pull push

/* Pure parser argument: lexer - yylex() and parser - yyparse() */
%lex-param { yyscan_t yyscanner }
%parse-param { fsp_context* fsp_ctx } { void* yyscanner }

/* Interface between lexer and parser */
%union {
  unsigned char *string;
  struct {
    unsigned char *string;
    size_t length;
  } literal;
  raptor_term *identifier;
  raptor_sequence *sequence;
  raptor_uri *uri;
}


/* others */

%token A "a"
%token HAT "^"
%token DOT "."
%token COMMA ","
%token SEMICOLON ";"
%token LEFT_SQUARE "["
%token RIGHT_SQUARE "]"
%token LEFT_ROUND "("
%token RIGHT_ROUND ")"
%token GRAPH "GRAPH"
%token EQUALS "="
%token LEFT_CURLY "{"
%token RIGHT_CURLY "}"
%token TRUE_TOKEN "true"
%token FALSE_TOKEN "false"
%token PREFIX "@prefix"
%token BASE "@base"
%token SPARQL_PREFIX "PREFIX"
%token SPARQL_BASE "BASE"

/* literals */
%token
  <string>
    IDENTIFIER "identifier"
    LANGTAG "langtag"
    INTEGER_LITERAL "integer literal"
    FLOATING_LITERAL "floating point literal"
    DECIMAL_LITERAL "decimal literal"
    BLANK_LITERAL "blank node"
  <literal>
    STRING_LITERAL "string literal"
  <uri>
    URI_LITERAL "URI literal"
    QNAME_LITERAL "QName"

/* syntax error */
%token ERROR_TOKEN

%type <identifier> graphLabel graphHeader graphStart
%type <identifier> subject predicate object verb literal resource blankNode collection blankNodePropertyList
%type <sequence> triples objectList itemList predicateObjectList predicateObjectListOpt

/* The parser borrows the graphStart term while reducing the graph body.
 * Error recovery and abandoned push parses must drop the reference too.
 * A parse that fails inside the graph ends it here, while the term still
 * names it. */
%destructor {
  raptor_parser* parser = PARSER_FROM_FSP_CONTEXT(fsp_ctx);
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)parser->context;
  raptor_turtle_end_declared_graph(parser);
  turtle_parser->graph_name = NULL;
  raptor_turtle_discard_deferred(turtle_parser);
  parser->emitted_default_graph = 0;
  raptor_free_term($$);
} graphStart

/* tidy up tokens after errors */

%destructor {
  if($$)
    RAPTOR_FREE(char*, $$);
} <string>

%destructor {
  if($$.string)
    RAPTOR_FREE(char*, $$.string);
} <literal>

%destructor {
  if($$)
    raptor_free_uri($$);
} <uri>

%destructor {
  if($$)
    raptor_free_term($$);
} <identifier>

%destructor {
  if($$)
    raptor_free_sequence($$);
} <sequence>

%%

Document : statementList
;;


graphLabel: resource | blankNode ;

graphHeader: graphLabel LEFT_CURLY { $$ = $1; }
| GRAPH graphLabel LEFT_CURLY { $$ = $2; }
| GRAPH error
{
  /* The body of a malformed GRAPH must not become a default graph. */
  $$ = NULL;
  YYABORT;
}
| resource EQUALS LEFT_CURLY { $$ = $1; }
| resource EQUALS error
{
  raptor_free_term($1);
  $$ = NULL;
  YYABORT;
}
| error EQUALS
{
  /* A stray equals sign must not turn the following body into a default graph. */
  $$ = NULL;
  YYABORT;
}
| LEFT_CURLY { $$ = NULL; }
;

graphStart: graphHeader
{
  raptor_parser* parser = PARSER_FROM_FSP_CONTEXT(fsp_ctx);
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)parser->context;

  if(!turtle_parser->trig) {
    turtle_parser_error(fsp_ctx, yyscanner, "{ ... } is not allowed in Turtle");
    raptor_free_term($1);
    YYABORT;
  }

  $$ = $1;
  if(parser->emitted_default_graph)
    raptor_parser_end_graph(parser, NULL, 0);
  turtle_parser->graph_name = $$;
  /* The URI-only mark callback reserves NULL for the default graph. */
  if(!$$ || $$->type == RAPTOR_TERM_TYPE_URI) {
    raptor_parser_start_graph(parser, $$ ? $$->value.uri : NULL, 1);
    turtle_parser->graph_mark_open = 1;
  }
  parser->emitted_default_graph = !$$;
}
;

graph: graphStart graphBody RIGHT_CURLY
{
  raptor_parser* parser = PARSER_FROM_FSP_CONTEXT(fsp_ctx);
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)parser->context;

  raptor_turtle_end_declared_graph(parser);
  turtle_parser->graph_name = NULL;
  parser->emitted_default_graph = 0;
  raptor_free_term($1);
}
;

graphBody: triplesList
| %empty
;

triplesList: dotTriplesList
| dotTriplesList DOT
;

dotTriplesList: graphTriples
| dotTriplesList DOT graphTriples
;

graphTriples: triples
{
  raptor_parser* parser = PARSER_FROM_FSP_CONTEXT(fsp_ctx);
  int i;

  if($1) {
    for(i = 0; i < raptor_sequence_size($1); i++) {
      raptor_statement* t2 = (raptor_statement*)raptor_sequence_get_at($1, i);
      raptor_turtle_generate_statement(parser, t2);
    }
    raptor_free_sequence($1);
  }
  /* Keep the enclosing triples first, but never queue across groups. */
  raptor_turtle_emit_deferred(parser);
}
;

statementList: statementList statement
{
  raptor_turtle_parser* turtle_parser;

  turtle_parser = (raptor_turtle_parser*)PARSER_FROM_FSP_CONTEXT(fsp_ctx)->context;

  /* No buffer tracking with libfsp - just update lineno */
  turtle_parser->lineno_last_good = turtle_parser->lineno;
}
| statementList error
{
  /* A rejected statement can already have queued a list or property list. */
  raptor_parser* parser = PARSER_FROM_FSP_CONTEXT(fsp_ctx);
  raptor_turtle_discard_deferred((raptor_turtle_parser*)parser->context);
}
| %empty
;

statement: directive
| graph
| triples DOT
{
  int i;

  raptor_turtle_emit_deferred(PARSER_FROM_FSP_CONTEXT(fsp_ctx));

  if($1) {
    for(i = 0; i < raptor_sequence_size($1); i++) {
      raptor_statement* t2 = (raptor_statement*)raptor_sequence_get_at($1, i);
      raptor_turtle_generate_statement(PARSER_FROM_FSP_CONTEXT(fsp_ctx), t2);
    }
    raptor_free_sequence($1);
  }
}
;

triples: subject predicateObjectList
{
  int i;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("triples 1\n subject=");
  if($1)
    raptor_term_print_as_ntriples($1, stdout);
  else
    fputs("NULL", stdout);
  if($2) {
    printf("\n predicateObjectList (reverse order to syntax)=");
    raptor_sequence_print($2, stdout);
    printf("\n");
  } else     
    printf("\n and empty predicateObjectList\n");
#endif

  if($1 && $2) {
    /* have subject and non-empty property list, handle it  */
    for(i = 0; i < raptor_sequence_size($2); i++) {
      raptor_statement* t2 = (raptor_statement*)raptor_sequence_get_at($2, i);
      t2->subject = raptor_term_copy($1);
    }
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" after substitution predicateObjectList=");
    raptor_sequence_print($2, stdout);
    printf("\n\n");
#endif
  }

  if($1)
    raptor_free_term($1);

  $$ = $2;
}
| blankNodePropertyList predicateObjectListOpt
{
  int i;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("triples 2\n blankNodePropertyList=");
  if($1)
    raptor_term_print_as_ntriples($1, stdout);
  else
    fputs("NULL", stdout);
  if($2) {
    printf("\n predicateObjectListOpt (reverse order to syntax)=");
    raptor_sequence_print($2, stdout);
    printf("\n");
  } else     
    printf("\n and empty predicateObjectListOpt\n");
#endif

  if($1 && $2) {
    /* have subject and non-empty predicate object list, handle it  */
    for(i = 0; i < raptor_sequence_size($2); i++) {
      raptor_statement* t2 = (raptor_statement*)raptor_sequence_get_at($2, i);
      t2->subject = raptor_term_copy($1);
    }
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" after substitution predicateObjectListOpt=");
    raptor_sequence_print($2, stdout);
    printf("\n\n");
#endif
  }

  if($1)
    raptor_free_term($1);

  $$ = $2;
}
| error DOT
{
  raptor_parser* parser = PARSER_FROM_FSP_CONTEXT(fsp_ctx);
  raptor_turtle_discard_deferred((raptor_turtle_parser*)parser->context);
  $$ = NULL;
}
;


objectList: objectList COMMA object
{
  raptor_statement *triple;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("objectList 1\n");
  if($3) {
    printf(" object=\n");
    raptor_term_print_as_ntriples($3, stdout);
    printf("\n");
  } else  
    printf(" and empty object\n");
  if($1) {
    printf(" objectList=");
    raptor_sequence_print($1, stdout);
    printf("\n");
  } else
    printf(" and empty objectList\n");
#endif

  if(!$3)
    $$ = NULL;
  else {
    triple = raptor_new_statement_from_nodes(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, NULL, NULL, $3, NULL);
    if(!triple) {
      raptor_free_sequence($1);
      YYABORT;
    }
    if(raptor_sequence_push($1, triple)) {
      raptor_free_sequence($1);
      YYABORT;
    }
    $$ = $1;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" objectList is now ");
    raptor_sequence_print($$, stdout);
    printf("\n\n");
#endif
  }
}
| object
{
  raptor_statement *triple;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("objectList 2\n");
  if($1) {
    printf(" object=\n");
    raptor_term_print_as_ntriples($1, stdout);
    printf("\n");
  } else  
    printf(" and empty object\n");
#endif

  if(!$1)
    $$ = NULL;
  else {
    triple = raptor_new_statement_from_nodes(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, NULL, NULL, $1, NULL);
    if(!triple)
      YYABORT;
#ifdef RAPTOR_DEBUG
    $$ = raptor_new_sequence((raptor_data_free_handler)raptor_free_statement,
                             (raptor_data_print_handler)raptor_statement_print);
#else
    $$ = raptor_new_sequence((raptor_data_free_handler)raptor_free_statement, NULL);
#endif
    if(!$$) {
      raptor_free_statement(triple);
      YYABORT;
    }
    if(raptor_sequence_push($$, triple)) {
      raptor_free_sequence($$);
      $$ = NULL;
      YYABORT;
    }
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" objectList is now ");
    raptor_sequence_print($$, stdout);
    printf("\n\n");
#endif
  }
}
;

itemList: itemList object
{
  raptor_statement *triple;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("objectList 1\n");
  if($2) {
    printf(" object=\n");
    raptor_term_print_as_ntriples($2, stdout);
    printf("\n");
  } else  
    printf(" and empty object\n");
  if($1) {
    printf(" objectList=");
    raptor_sequence_print($1, stdout);
    printf("\n");
  } else
    printf(" and empty objectList\n");
#endif

  if(!$2)
    $$ = NULL;
  else {
    triple = raptor_new_statement_from_nodes(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, NULL, NULL, $2, NULL);
    if(!triple) {
      raptor_free_sequence($1);
      YYABORT;
    }
    if(raptor_sequence_push($1, triple)) {
      raptor_free_sequence($1);
      YYABORT;
    }
    $$ = $1;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" objectList is now ");
    raptor_sequence_print($$, stdout);
    printf("\n\n");
#endif
  }
}
| object
{
  raptor_statement *triple;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("objectList 2\n");
  if($1) {
    printf(" object=\n");
    raptor_term_print_as_ntriples($1, stdout);
    printf("\n");
  } else  
    printf(" and empty object\n");
#endif

  if(!$1)
    $$ = NULL;
  else {
    triple = raptor_new_statement_from_nodes(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, NULL, NULL, $1, NULL);
    if(!triple)
      YYABORT;
#ifdef RAPTOR_DEBUG
    $$ = raptor_new_sequence((raptor_data_free_handler)raptor_free_statement,
                             (raptor_data_print_handler)raptor_statement_print);
#else
    $$ = raptor_new_sequence((raptor_data_free_handler)raptor_free_statement, NULL);
#endif
    if(!$$) {
      raptor_free_statement(triple);
      YYABORT;
    }
    if(raptor_sequence_push($$, triple)) {
      raptor_free_sequence($$);
      $$ = NULL;
      YYABORT;
    }
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" objectList is now ");
    raptor_sequence_print($$, stdout);
    printf("\n\n");
#endif
  }
}
;

verb: predicate
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("verb predicate=");
  raptor_term_print_as_ntriples($1, stdout);
  printf("\n");
#endif

  $$ = $1;
}
| A
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("verb predicate = rdf:type (a)\n");
#endif

  $$ = raptor_term_copy(RAPTOR_RDF_type_term(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world));
  if(!$$)
    YYABORT;
}
;


predicateObjectList: predicateObjectList SEMICOLON verb objectList
{
  int i;
  
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("predicateObjectList 1\n verb=");
  raptor_term_print_as_ntriples($3, stdout);
  printf("\n objectList=");
  raptor_sequence_print($4, stdout);
  printf("\n predicateObjectList=");
  raptor_sequence_print($1, stdout);
  printf("\n\n");
#endif
  
  if($4 == NULL) {
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" empty objectList not processed\n");
#endif
  } else if($3 && $4) {
    /* non-empty property list, handle it  */
    for(i = 0; i < raptor_sequence_size($4); i++) {
      raptor_statement* t2 = (raptor_statement*)raptor_sequence_get_at($4, i);
      t2->predicate = raptor_term_copy($3);
    }
  
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" after substitution objectList=");
    raptor_sequence_print($4, stdout);
    printf("\n");
#endif
  }

  if($1 == NULL) {
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" empty predicateObjectList not copied\n\n");
#endif
  } else if($3 && $4 && $1) {
    while(raptor_sequence_size($4)) {
      raptor_statement* t2 = (raptor_statement*)raptor_sequence_unshift($4);
      if(raptor_sequence_push($1, t2)) {
        raptor_free_sequence($1);
        raptor_free_term($3);
        raptor_free_sequence($4);
        YYABORT;
      }
    }

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" after appending objectList (reverse order)=");
    raptor_sequence_print($1, stdout);
    printf("\n\n");
#endif

    raptor_free_sequence($4);
  }

  if($3)
    raptor_free_term($3);

  $$ = $1;
}
| verb objectList
{
  int i;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("predicateObjectList 2\n verb=");
  raptor_term_print_as_ntriples($1, stdout);
  if($2) {
    printf("\n objectList=");
    raptor_sequence_print($2, stdout);
    printf("\n");
  } else
    printf("\n and empty objectList\n");
#endif

  if($1 && $2) {
    for(i = 0; i < raptor_sequence_size($2); i++) {
      raptor_statement* t2 = (raptor_statement*)raptor_sequence_get_at($2, i);
      t2->predicate = raptor_term_copy($1);
    }

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf(" after substitution objectList=");
    raptor_sequence_print($2, stdout);
    printf("\n\n");
#endif
  }

  if($1)
    raptor_free_term($1);

  $$ = $2;
}
| predicateObjectList SEMICOLON
{
  $$ = $1;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("predicateObjectList 5\n trailing semicolon returning existing list ");
  raptor_sequence_print($$, stdout);
  printf("\n\n");
#endif
}
;

directive : prefix | base
;

prefix: PREFIX IDENTIFIER URI_LITERAL DOT
{
  unsigned char *prefix = $2;
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->context);
  raptor_namespace *ns;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("directive PREFIX %s %s\n",($2 ? (char*)$2 : "(default)"), raptor_uri_as_string($3));
#endif

  if(prefix) {
    size_t len = strlen((const char*)prefix);
    if(prefix[len-1] == ':') {
      if(len == 1)
         /* declaring default namespace prefix PREFIX : ... */
        prefix = NULL;
      else
        prefix[len-1]='\0';
    }
  }

  ns = raptor_new_namespace_from_uri(&turtle_parser->namespaces, prefix, $3, 0);
  if(ns) {
    raptor_namespaces_start_namespace(&turtle_parser->namespaces, ns);
    raptor_parser_start_namespace(PARSER_FROM_FSP_CONTEXT(fsp_ctx), ns);
  }

  if($2)
    RAPTOR_FREE(char*, $2);
  raptor_free_uri($3);

  if(!ns)
    YYABORT;
}
| SPARQL_PREFIX IDENTIFIER URI_LITERAL
{
  unsigned char *prefix = $2;
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->context);
  raptor_namespace *ns;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("directive @prefix %s %s.\n",($2 ? (char*)$2 : "(default)"), raptor_uri_as_string($3));
#endif

  if(prefix) {
    size_t len = strlen((const char*)prefix);
    if(prefix[len-1] == ':') {
      if(len == 1)
         /* declaring default namespace prefix @prefix : ... */
        prefix = NULL;
      else
        prefix[len-1]='\0';
    }
  }

  ns = raptor_new_namespace_from_uri(&turtle_parser->namespaces, prefix, $3, 0);
  if(ns) {
    raptor_namespaces_start_namespace(&turtle_parser->namespaces, ns);
    raptor_parser_start_namespace(PARSER_FROM_FSP_CONTEXT(fsp_ctx), ns);
  }

  if($2)
    RAPTOR_FREE(char*, $2);
  raptor_free_uri($3);

  if(!ns)
    YYABORT;
}
;


base: BASE URI_LITERAL DOT
{
  raptor_uri *uri=$2;

  if(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->base_uri)
    raptor_free_uri(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->base_uri);
  PARSER_FROM_FSP_CONTEXT(fsp_ctx)->base_uri = uri;
}
| SPARQL_BASE URI_LITERAL
{
  raptor_uri *uri=$2;

  if(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->base_uri)
    raptor_free_uri(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->base_uri);
  PARSER_FROM_FSP_CONTEXT(fsp_ctx)->base_uri = uri;
}
;

subject: resource
{
  $$ = $1;
}
| blankNode
{
  $$ = $1;
}
| collection
{
  $$ = $1;
}
;


predicate: resource
{
  $$ = $1;
}
;


object: resource
{
  $$ = $1;
}
| blankNode
{
  $$ = $1;
}
| collection
{
  $$ = $1;
}
| blankNodePropertyList
{
  $$ = $1;
}
| literal
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("object literal=");
  raptor_term_print_as_ntriples($1, stdout);
  printf("\n");
#endif

  $$ = $1;
}
;


literal: STRING_LITERAL LANGTAG
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("literal + language string=\"%s\"\n", $1.string);
#endif

  if(strlen((const char*)$2) > 255) {
    /* An error in the input and not a failure of the parser, so the
     * grammar recovers from it and goes on with the next statement.
     * YYERROR does not call the error function. */
    turtle_syntax_error(PARSER_FROM_FSP_CONTEXT(fsp_ctx),
                        "Language tag exceeds 255 bytes");
    RAPTOR_FREE(char*, $1.string);
    RAPTOR_FREE(char*, $2);
    $$ = NULL;
    YYERROR;
  }

  $$ = raptor_turtle_new_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx),
                                 $1.string, $1.length, NULL, $2);
  RAPTOR_FREE(char*, $1.string);
  RAPTOR_FREE(char*, $2);
  if(!$$)
    YYABORT;
}
| STRING_LITERAL LANGTAG HAT URI_LITERAL
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("literal + language=\"%s\" datatype string=\"%s\" uri=\"%s\"\n", $1.string, $2, raptor_uri_as_string($4));
#endif

  /* YYERROR does not call the error function, so count this one here */
  turtle_syntax_error(PARSER_FROM_FSP_CONTEXT(fsp_ctx),
                      "Language not allowed with datatyped literal");
  RAPTOR_FREE(char*, $1.string);
  RAPTOR_FREE(char*, $2);
  if($4)
    raptor_free_uri($4);
  $$ = NULL;
  YYERROR;
}
| STRING_LITERAL LANGTAG HAT QNAME_LITERAL
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("literal + language=\"%s\" datatype string=\"%s\" qname URI=<%s>\n", $1.string, $2, raptor_uri_as_string($4));
#endif

  /* YYERROR does not call the error function, so count this one here */
  turtle_syntax_error(PARSER_FROM_FSP_CONTEXT(fsp_ctx),
                      "Language not allowed with datatyped literal");
  RAPTOR_FREE(char*, $1.string);
  RAPTOR_FREE(char*, $2);
  if($4)
    raptor_free_uri($4);
  $$ = NULL;
  YYERROR;
}
| STRING_LITERAL HAT URI_LITERAL
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("literal + datatype string=\"%s\" uri=\"%s\"\n", $1.string, raptor_uri_as_string($3));
#endif

  if($3) {
    $$ = raptor_turtle_new_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx),
                                   $1.string, $1.length, $3, NULL);
    RAPTOR_FREE(char*, $1.string);
    raptor_free_uri($3);
    if(!$$)
      YYABORT;
  } else
    $$ = NULL;
    
}
| STRING_LITERAL HAT QNAME_LITERAL
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("literal + datatype string=\"%s\" qname URI=<%s>\n", $1.string, raptor_uri_as_string($3));
#endif

  if($3) {
    $$ = raptor_turtle_new_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx),
                                   $1.string, $1.length, $3, NULL);
    RAPTOR_FREE(char*, $1.string);
    raptor_free_uri($3);
    if(!$$)
      YYABORT;
  } else
    $$ = NULL;
}
| STRING_LITERAL
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("literal string=\"%s\"\n", $1.string);
#endif

  $$ = raptor_turtle_new_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx),
                                 $1.string, $1.length, NULL, NULL);
  RAPTOR_FREE(char*, $1.string);
  if(!$$)
    YYABORT;
}
| INTEGER_LITERAL
{
  raptor_uri *uri;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("resource integer=%s\n", $1);
#endif
  uri = raptor_uri_copy(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world->xsd_integer_uri);
  $$ = raptor_new_term_from_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, $1, uri, NULL);
  RAPTOR_FREE(char*, $1);
  raptor_free_uri(uri);
  if(!$$)
    YYABORT;
}
| FLOATING_LITERAL
{
  raptor_uri *uri;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("resource double=%s\n", $1);
#endif
  uri = raptor_uri_copy(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world->xsd_double_uri);
  $$ = raptor_new_term_from_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, $1, uri, NULL);
  RAPTOR_FREE(char*, $1);
  raptor_free_uri(uri);
  if(!$$)
    YYABORT;
}
| DECIMAL_LITERAL
{
  raptor_uri *uri;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("resource decimal=%s\n", $1);
#endif
  uri = raptor_uri_copy(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world->xsd_decimal_uri);
  if(!uri) {
    RAPTOR_FREE(char*, $1);
    YYABORT;
  }
  $$ = raptor_new_term_from_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, $1, uri, NULL);
  RAPTOR_FREE(char*, $1);
  raptor_free_uri(uri);
  if(!$$)
    YYABORT;
}
| TRUE_TOKEN
{
  raptor_uri *uri;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  fputs("resource boolean true\n", stderr);
#endif
  uri = raptor_uri_copy(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world->xsd_boolean_uri);
  $$ = raptor_new_term_from_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world,
                                    (const unsigned char*)"true", uri, NULL);
  raptor_free_uri(uri);
  if(!$$)
    YYABORT;
}
| FALSE_TOKEN
{
  raptor_uri *uri;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  fputs("resource boolean false\n", stderr);
#endif
  uri = raptor_uri_copy(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world->xsd_boolean_uri);
  $$ = raptor_new_term_from_literal(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world,
                                    (const unsigned char*)"false", uri, NULL);
  raptor_free_uri(uri);
  if(!$$)
    YYABORT;
}
;


resource: URI_LITERAL
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("resource URI=<%s>\n", raptor_uri_as_string($1));
#endif

  if($1) {
    $$ = raptor_new_term_from_uri(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, $1);
    raptor_free_uri($1);
    if(!$$)
      YYABORT;
  } else
    $$ = NULL;
}
| QNAME_LITERAL
{
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("resource qname URI=<%s>\n", raptor_uri_as_string($1));
#endif

  if($1) {
    $$ = raptor_new_term_from_uri(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, $1);
    raptor_free_uri($1);
    if(!$$)
      YYABORT;
  } else
    $$ = NULL;
}
;


predicateObjectListOpt: predicateObjectList
{
  $$ = $1;
}
| %empty
{
  $$ = NULL;
}
;


blankNode: LEFT_SQUARE RIGHT_SQUARE
{
  raptor_world* world = PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world;
  unsigned char* id = raptor_world_generate_bnodeid(world);
  if(!id)
    YYABORT;
  $$ = raptor_new_term_from_blank(world, id);
  RAPTOR_FREE(char*, id);
  if(!$$)
    YYABORT;
}
| BLANK_LITERAL
{
  const unsigned char *id;
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("subject blank=\"%s\"\n", $1);
#endif
  id = raptor_world_internal_generate_id(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, $1);
  if(!id)
    YYABORT;

  $$ = raptor_new_term_from_blank(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, id);
  RAPTOR_FREE(char*, id);

  if(!$$)
    YYABORT;
}
;

blankNodePropertyList: LEFT_SQUARE predicateObjectList RIGHT_SQUARE
{
  int i;
  const unsigned char *id;

  id = raptor_world_generate_bnodeid(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world);
  if(!id) {
    if($2)
      raptor_free_sequence($2);
    YYABORT;
  }

  $$ = raptor_new_term_from_blank(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, id);
  RAPTOR_FREE(char*, id);
  if(!$$) {
    if($2)
      raptor_free_sequence($2);
    YYABORT;
  }

  if($2 == NULL) {
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf("resource\n predicateObjectList=");
    raptor_term_print_as_ntriples($$, stdout);
    printf("\n");
#endif
  } else {
    /* non-empty property list, handle it  */
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
    printf("resource\n predicateObjectList=");
    raptor_sequence_print($2, stdout);
    printf("\n");
#endif

    for(i = 0; i < raptor_sequence_size($2); i++) {
      raptor_statement* t2 = (raptor_statement*)raptor_sequence_get_at($2, i);
      t2->subject = raptor_term_copy($$);
      raptor_turtle_defer_statement(PARSER_FROM_FSP_CONTEXT(fsp_ctx), t2);
    }

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1
    printf(" after substitution objectList=");
    raptor_sequence_print($2, stdout);
    printf("\n\n");
#endif

    raptor_free_sequence($2);

  }
  
}
;


collection: LEFT_ROUND itemList RIGHT_ROUND
{
  int i;
  raptor_world* world = PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world;
  raptor_term* first_identifier = NULL;
  raptor_term* rest_identifier = NULL;
  raptor_term* object = NULL;
  raptor_term* blank = NULL;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("collection\n objectList=");
  raptor_sequence_print($2, stdout);
  printf("\n");
#endif

  $$ = NULL;
  first_identifier = raptor_new_term_from_uri(world, RAPTOR_RDF_first_URI(world));
  if(!first_identifier)
    goto tidy_collection;
  rest_identifier = raptor_new_term_from_uri(world, RAPTOR_RDF_rest_URI(world));
  if(!rest_identifier)
    goto tidy_collection;
  
  /* non-empty property list, handle it  */
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("resource\n predicateObjectList=");
  raptor_sequence_print($2, stdout);
  printf("\n");
#endif

  object = raptor_new_term_from_uri(world, RAPTOR_RDF_nil_URI(world));
  if(!object)
    goto tidy_collection;

  for(i = raptor_sequence_size($2)-1; i>=0; i--) {
    raptor_term* temp;
    raptor_statement* t2 = (raptor_statement*)raptor_sequence_get_at($2, i);
    const unsigned char *blank_id;

    blank_id = raptor_world_generate_bnodeid(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world);
    if(!blank_id)
      goto tidy_collection;

    blank = raptor_new_term_from_blank(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world,
                                       blank_id);
    RAPTOR_FREE(char*, blank_id);
    if(!blank)
      goto tidy_collection;
    
    t2->subject = blank;
    t2->predicate = first_identifier;
    /* t2->object already set to the value we want */
    raptor_turtle_defer_statement((raptor_parser*)PARSER_FROM_FSP_CONTEXT(fsp_ctx), t2);
    
    temp = t2->object;
    
    t2->subject = blank;
    t2->predicate = rest_identifier;
    t2->object = object;
    raptor_turtle_defer_statement((raptor_parser*)PARSER_FROM_FSP_CONTEXT(fsp_ctx), t2);

    t2->subject = NULL;
    t2->predicate = NULL;
    t2->object = temp;

    raptor_free_term(object);
    object = blank;
    blank = NULL;
  }
  
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1
  printf(" after substitution objectList=");
  raptor_sequence_print($2, stdout);
  printf("\n\n");
#endif

  $$ = object;
  object = NULL;  /* The result now owns the head of the collection. */

  tidy_collection:
  if(blank)
    raptor_free_term(blank);
  if(object)
    raptor_free_term(object);
  if(rest_identifier)
    raptor_free_term(rest_identifier);
  if(first_identifier)
    raptor_free_term(first_identifier);
  raptor_free_sequence($2);

  if(!$$)
    YYABORT;
}
|  LEFT_ROUND RIGHT_ROUND 
{
  raptor_world* world = PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world;

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1  
  printf("collection\n empty\n");
#endif

  $$ = raptor_new_term_from_uri(world, RAPTOR_RDF_nil_URI(world));
  if(!$$)
    YYABORT;
}
;


%%


/* Support functions */

/* Error handler with scanner context, during parsing */
int
turtle_parser_error(fsp_context* fsp_ctx, void* scanner,
                    const char *msg)
{
  raptor_turtle_parser* turtle_parser;

  turtle_parser = (raptor_turtle_parser*)PARSER_FROM_FSP_CONTEXT(fsp_ctx)->context;

  /* Bison calls yyerror with this one message before returning 2, both
   * when it cannot allocate a larger stack and when the stack already
   * holds YYMAXDEPTH entries.  Only the second is a fault in the input:
   * an allocation failure is propagated without a diagnostic.  Telling
   * them apart needs the stack pointers kept in the push parser state. */
  if(!strcmp(msg, YY_("memory exhausted"))) {
    turtle_parser_pstate* pstate = turtle_parser->pstate;

    if(!pstate || (pstate->yyssp - pstate->yyss) + 1 < YYMAXDEPTH)
      return 0;

    msg = "Turtle syntax is nested too deeply";
  }

  if(turtle_parser->error_count++)
    return 0;

  PARSER_FROM_FSP_CONTEXT(fsp_ctx)->locator.line = turtle_parser->lineno;
#ifdef RAPTOR_TURTLE_USE_ERROR_COLUMNS
  PARSER_FROM_FSP_CONTEXT(fsp_ctx)->locator.column = turtle_lexer_get_column(yyscanner);
#endif

  raptor_log_error(PARSER_FROM_FSP_CONTEXT(fsp_ctx)->world, RAPTOR_LOG_LEVEL_ERROR,
                   &PARSER_FROM_FSP_CONTEXT(fsp_ctx)->locator, msg);

  return 0;
}


/* Error handler within raptor functions and callbacks */
static void
turtle_parser_error_simple(void* user_data, const char *msg, ...)
{
  raptor_parser* rdf_parser = (raptor_parser*)user_data;
  raptor_turtle_parser* turtle_parser;
  va_list args;

  va_start(args, msg);

  turtle_parser = (raptor_turtle_parser*)rdf_parser->context;

  if(turtle_parser->error_count++)
    goto tidy;

  rdf_parser->locator.line = turtle_parser->lineno;
#ifdef RAPTOR_TURTLE_USE_ERROR_COLUMNS
  rdf_parser->locator.column = turtle_lexer_get_column(yyscanner);
#endif

  raptor_log_error_varargs(rdf_parser->world, RAPTOR_LOG_LEVEL_ERROR,
                           &rdf_parser->locator, msg,
                           args);

tidy:
  va_end(args);
}


int
turtle_syntax_error(raptor_parser *rdf_parser, const char *message, ...)
{
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)rdf_parser->context;
  va_list arguments;

  if(!turtle_parser)
    return 1;

  if(turtle_parser->error_count++)
    return 0;

  rdf_parser->locator.line = turtle_parser->lineno;
#ifdef RAPTOR_TURTLE_USE_ERROR_COLUMNS
  rdf_parser->locator.column = turtle_lexer_get_column(yyscanner);
#endif

  va_start(arguments, message);

  raptor_parser_log_error_varargs(rdf_parser,
                                  RAPTOR_LOG_LEVEL_ERROR, message, arguments);

  va_end(arguments);

  return 0;
}


raptor_uri*
turtle_qname_to_uri(raptor_parser *rdf_parser, unsigned char *name, size_t name_len)
{
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)rdf_parser->context;
  raptor_uri* uri;
  int undeclared = 0;

  if(!turtle_parser)
    return NULL;

  rdf_parser->locator.line = turtle_parser->lineno;
#ifdef RAPTOR_TURTLE_USE_ERROR_COLUMNS
  rdf_parser->locator.column = turtle_lexer_get_column(yyscanner);
#endif

  name_len = raptor_turtle_expand_qname_escapes(name, name_len,
                                                (raptor_simple_message_handler)turtle_parser_error_simple, rdf_parser);
  if(!name_len)
    return NULL;
  
  uri = raptor_qname_string_to_uri_checked(&turtle_parser->namespaces,
                                           name, name_len, &undeclared);
  /* An error of this parse: it is counted as one and has the line */
  if(undeclared)
    raptor_parser_error(rdf_parser,
                        "The namespace prefix in \"%s\" was not declared.",
                        (const char*)name);
  return uri;
}


/* Record the end of a complete token: commit the lexer input and save
 * the line number for turtle_push_parse_rewind() */
static void
turtle_push_parse_commit(raptor_turtle_parser *turtle_parser, yyscan_t scanner)
{
  turtle_lexer_fsp_commit(scanner);
  turtle_parser->lexer_commit_lineno = turtle_parser->lineno;
}


/* Discard a token cut short by the end of the available input, so that
 * it is rescanned from its start after more input is appended */
static void
turtle_push_parse_rewind(raptor_turtle_parser *turtle_parser, yyscan_t scanner)
{
  /* partial long literal */
  if(turtle_parser->sb) {
    raptor_free_stringbuffer(turtle_parser->sb);
    turtle_parser->sb = NULL;
  }

  turtle_parser->lineno = turtle_parser->lexer_commit_lineno;
  turtle_lexer_fsp_rewind(scanner);
}


/**
 * turtle_push_parse - Parse using Bison push parser with libfsp streaming
 * @fsp_ctx: FSP context
 * @scanner: Lexer scanner
 *
 * Process tokens from lexer and push them to Bison push parser.
 * Uses libfsp for buffer management and streaming.
 * The parser state (pstate) persists across chunks.
 *
 * A token split across chunks is rescanned with libfsp rewind support:
 * when the lexer reaches the end of the available input inside a token,
 * the partial token is discarded and lexing restarts from the end of the
 * last complete token after the next chunk is appended.
 *
 * Return value: 0 on success, non-0 on failure
 */
static int
turtle_push_parse(fsp_context *fsp_ctx, yyscan_t scanner)
{
  raptor_parser *rdf_parser = (raptor_parser*)fsp_get_user_data(fsp_ctx);
  raptor_turtle_parser *turtle_parser = (raptor_turtle_parser*)rdf_parser->context;
  turtle_parser_pstate *pstate = turtle_parser->pstate;
  int rc = 0;
  int is_end = !fsp_ctx->more_chunks_expected;

  /* Create push parser state on first call */
  if(!pstate) {
    pstate = turtle_parser_pstate_new();
    if(!pstate)
      return 1;

    turtle_parser->pstate = pstate;
  }

  /* Process tokens until the lexer needs more input or at EOF */
  while(1) {
    TURTLE_PARSER_STYPE lval;
    int token;

    /* Get next token from lexer */
    token = turtle_lexer_lex(&lval, scanner);
    if(rdf_parser->failed) {
      /* The lexer returns no token when it fails the parse itself, but
       * the parse can be failed from outside while it runs, as when a
       * log handler aborts it over a diagnostic.  Bison is not given
       * a token that arrives then, so release what it holds here. */
      if(token > 0)
        turtle_token_free(rdf_parser->world, token, &lval);
      return 1;
    }

    if(token == FSP_LEXER_NEED_MORE ||
       (!token && !is_end && fsp_input_would_block(fsp_ctx))) {
      /* The input ran out, possibly inside a token.  Rescan from the
       * end of the last complete token when more data arrives. */
      turtle_push_parse_rewind(turtle_parser, scanner);
      return 0;
    }

    if(!token) {
      /* At EOF - push EOF token (0) to parser to finalize parsing */
      if(is_end) {
        rc = turtle_parser_push_parse(pstate, 0, NULL, fsp_ctx, scanner);
        if(rc) {
          turtle_parser->error_count++;
        }
        return rc;
      }
      /* Lexer stopped after an error, which consumed the bad input */
      turtle_push_parse_commit(turtle_parser, scanner);
      return 0;
    }

    turtle_push_parse_commit(turtle_parser, scanner);

    /* Push token to Bison push parser */
    rc = turtle_parser_push_parse(pstate, token, &lval, fsp_ctx, scanner);

    if(rdf_parser->failed)
      return 1;
    if(rc != YYPUSH_MORE) {
      /* Parse complete or error occurred */
      if(rc) {
        turtle_parser->error_count++;
        return rc; /* Error */
      }
      /* Parse completed successfully (YYACCEPT = 0) */
      return 0;
    }
  }

  /* Processed all available tokens - more chunks needed */
  return 0;
}


/*
 * raptor_turtle_parse_init - Initialise the Raptor Turtle parser
 *
 * Return value: non 0 on failure
 */

static int
raptor_turtle_parse_init(raptor_parser* rdf_parser, const char *name) {
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)rdf_parser->context;

  turtle_parser->trig = !strcmp(name, "trig");

  return 0;
}


/* PUBLIC FUNCTIONS */


/*
 * raptor_turtle_parse_terminate - Free the Raptor Turtle parser
 * 
 */
static void
raptor_turtle_parse_terminate(raptor_parser *rdf_parser) {
  raptor_turtle_parser *turtle_parser = (raptor_turtle_parser*)rdf_parser->context;

  /* Marks belong to a parse: none is delivered while it is discarded */
  turtle_parser->graph_mark_open = 0;

  if(turtle_parser->pstate) {
    turtle_parser_pstate *pstate = turtle_parser->pstate;

    /* Bison's pstate_delete frees the stack storage, but does not run
     * destructors for symbols left by an unfinished push parse.  Pop
     * them as Bison's normal return cleanup does.  Do not push EOF here:
     * that could run grammar actions and call application handlers.
     * A completed parse already has an empty stack. */
    /* Bison before 3.6 used integer symbol numbers without this macro. */
#ifndef YY_ACCESSING_SYMBOL
#define YY_ACCESSING_SYMBOL(state) yystos[state]
#endif
    while(pstate->yyssp != pstate->yyss) {
      yydestruct("Cleanup: popping", YY_ACCESSING_SYMBOL(+*pstate->yyssp),
                 pstate->yyvsp, turtle_parser->fsp_ctx, turtle_parser->scanner);
      pstate->yyssp--;
      pstate->yyvsp--;
    }
    turtle_parser_pstate_delete(pstate);
    turtle_parser->pstate = NULL;
  }

  raptor_turtle_discard_deferred(turtle_parser);

  if(turtle_parser->sb) {
    raptor_free_stringbuffer(turtle_parser->sb);
    turtle_parser->sb = NULL;
  }

  raptor_namespaces_clear(&turtle_parser->namespaces);

  if(turtle_parser->scanner_set) {
    turtle_lexer_lex_destroy(turtle_parser->scanner);
    turtle_parser->scanner = NULL;
    turtle_parser->scanner_set = 0;
  }

  if(turtle_parser->fsp_ctx) {
    fsp_destroy(turtle_parser->fsp_ctx);
    turtle_parser->fsp_ctx = NULL;
  }
}


static raptor_term*
raptor_turtle_new_literal(raptor_parser *parser, const unsigned char *string,
                          size_t length, raptor_uri *datatype,
                          const unsigned char *language)
{
  /* The grammar has rejected a language of more than 255 bytes, so a
   * missing term here is a failed allocation */
  size_t language_len = language ? strlen((const char*)language) : 0;

  return raptor_new_term_from_counted_literal(parser->world, string, length,
                                               datatype, language,
                                               (unsigned char)language_len);
}


static void
raptor_turtle_clone_statement(raptor_parser *parser, raptor_statement *t)
{
  raptor_turtle_parser *turtle_parser = (raptor_turtle_parser*)parser->context;
  raptor_statement *statement = &parser->statement;

  if(!t->subject || !t->predicate || !t->object)
    return;

  if(turtle_parser->trig && turtle_parser->graph_name)
    statement->graph = raptor_term_copy(turtle_parser->graph_name);

  if(!parser->emitted_default_graph && !turtle_parser->graph_name) {
    /* for non-TRIG - start default graph at first triple */
    raptor_parser_start_graph(parser, NULL, 0);
    parser->emitted_default_graph++;
  }
  
  /* Two choices for subject for Turtle */
  if(t->subject->type == RAPTOR_TERM_TYPE_BLANK) {
    statement->subject = raptor_new_term_from_blank(parser->world,
                                                    t->subject->value.blank.string);
  } else {
    /* RAPTOR_TERM_TYPE_URI */
    RAPTOR_ASSERT(t->subject->type != RAPTOR_TERM_TYPE_URI,
                  "subject type is not resource");
    statement->subject = raptor_new_term_from_uri(parser->world,
                                                  t->subject->value.uri);
  }

  statement->predicate = raptor_new_term_from_uri(parser->world,
                                                  t->predicate->value.uri);
  

  /* Three choices for object for Turtle */
  if(t->object->type == RAPTOR_TERM_TYPE_URI) {
    statement->object = raptor_new_term_from_uri(parser->world,
                                                 t->object->value.uri);
  } else if(t->object->type == RAPTOR_TERM_TYPE_BLANK) {
    statement->object = raptor_new_term_from_blank(parser->world,
                                                   t->object->value.blank.string);
  } else {
    /* RAPTOR_TERM_TYPE_LITERAL */
    RAPTOR_ASSERT(t->object->type != RAPTOR_TERM_TYPE_LITERAL,
                  "object type is not literal");
    statement->object = raptor_new_term_from_counted_literal(
        parser->world, t->object->value.literal.string,
        t->object->value.literal.string_len, t->object->value.literal.datatype,
        t->object->value.literal.language, t->object->value.literal.language_len);
  }
}

static void
raptor_turtle_handle_statement(raptor_parser *parser, raptor_statement *t)
{
  if(!t->subject || !t->predicate || !t->object)
    return;

  if(!parser->statement_handler)
    return;

  /* Generate the statement */
  (*parser->statement_handler)(parser->user_data, t);
}

static void
raptor_turtle_generate_statement(raptor_parser *parser, raptor_statement *t)
{
  raptor_turtle_clone_statement(parser, t);
  raptor_turtle_handle_statement(parser, &parser->statement);
  /* clear resources */
  raptor_statement_clear(&parser->statement);
}

/*
 * raptor_turtle_end_declared_graph:
 * @parser: parser
 *
 * INTERNAL - End the declared graph whose start mark was delivered.
 *
 * Does nothing when no such graph is open.  The grammar calls this at
 * the closing brace of a graph.  A parse that fails inside the graph
 * does not get that far, so the chunk that fails calls it as well,
 * while the graph term is still on the parser stack to name the graph
 * in the end mark.
 */
static void
raptor_turtle_end_declared_graph(raptor_parser *parser)
{
  raptor_turtle_parser *turtle_parser = (raptor_turtle_parser*)parser->context;
  raptor_term *name = turtle_parser->graph_name;

  if(!turtle_parser->graph_mark_open)
    return;

  /* a declared default graph is the one that this flag refers to */
  turtle_parser->graph_mark_open = 0;
  parser->emitted_default_graph = 0;
  raptor_parser_end_graph(parser, name ? name->value.uri : NULL, 1);
}


/*
 * raptor_turtle_end_graphs:
 * @parser: parser
 * @rc: result of the parse so far, non-0 if it failed
 *
 * INTERNAL - End the graphs that are open at the end of a parse.
 *
 * The end of a parse is the last chunk or a chunk that failed.  A
 * failed parse can stop inside a declared graph, which is ended here.
 * Otherwise the default graph is ended if its start mark was
 * delivered.  Every start mark that a handler saw is matched by an end
 * mark this way, however the parse ended.
 *
 * Return value: @rc, or non-0 if the handler of a graph mark aborted
 * the parse
 */
static int
raptor_turtle_end_graphs(raptor_parser *parser, int rc)
{
  raptor_turtle_parser *turtle_parser = (raptor_turtle_parser*)parser->context;

  if(rc) {
    raptor_turtle_end_declared_graph(parser);
    /* The graph has ended.  Its name is borrowed from the parser stack,
     * which still holds the term and releases it. */
    turtle_parser->graph_name = NULL;
  }

  if(parser->emitted_default_graph) {
    raptor_parser_end_graph(parser, NULL, 0);
    parser->emitted_default_graph = 0;
  }

  return parser->failed ? 1 : rc;
}


static void
raptor_turtle_discard_deferred(raptor_turtle_parser *turtle_parser)
{
  if(turtle_parser->deferred) {
    raptor_free_sequence(turtle_parser->deferred);
    turtle_parser->deferred = NULL;
  }
}

/* Emit property lists and collections while their graph is still active. */
static void
raptor_turtle_emit_deferred(raptor_parser *parser)
{
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)parser->context;
  raptor_sequence* deferred = turtle_parser->deferred;
  int i;

  if(deferred) {
    for(i = 0; i < raptor_sequence_size(deferred); i++)
      raptor_turtle_handle_statement(parser,
          (raptor_statement*)raptor_sequence_get_at(deferred, i));
    raptor_turtle_discard_deferred(turtle_parser);
  }
}

static void
raptor_turtle_defer_statement(raptor_parser *parser, raptor_statement *t)
{
  raptor_statement* st;
  raptor_turtle_parser* turtle_parser;

  raptor_turtle_clone_statement(parser, t);
  st = raptor_new_statement(parser->world);
  if(!st) {
    return;
  }
  /* copy static to dynamic statement, it's a move really */
  st->subject = parser->statement.subject, parser->statement.subject = NULL;
  st->predicate = parser->statement.predicate, parser->statement.predicate = NULL;
  st->object = parser->statement.object, parser->statement.object = NULL;
  st->graph = parser->statement.graph, parser->statement.graph = NULL;

  /* prep deferred list */
  turtle_parser = (raptor_turtle_parser*)parser->context;
  if(!turtle_parser->deferred) {
    turtle_parser->deferred = raptor_new_sequence((raptor_data_free_handler)raptor_free_statement, NULL);
    if(!turtle_parser->deferred) {
      goto free_seq;
    }
  }
  /* append to deferred list */
  if(raptor_sequence_push(turtle_parser->deferred, st)) {
  free_seq:
    raptor_free_statement(st);
  }
}



/**
 * raptor_turtle_parse_chunk - Parse a chunk of Turtle/TriG using libfsp streaming
 * @rdf_parser: Raptor parser
 * @s: Input buffer
 * @len: Length of input
 * @is_end: Non-zero if this is the final chunk
 *
 * Uses libfsp for buffer management and streaming token processing.
 * After an unfinished token reaches libfsp's retry cutoff, rescanning
 * waits for retained, uncommitted input to double. Statement callbacks
 * may therefore be delayed until more input arrives. A final chunk
 * always processes the pending input.
 *
 * Return value: 0 on success, non-0 on failure
 */
static int
raptor_turtle_parse_chunk(raptor_parser *rdf_parser, 
                          const unsigned char *s, size_t len,
                          int is_end)
{
  raptor_turtle_parser *turtle_parser = (raptor_turtle_parser*)rdf_parser->context;
  fsp_context *fsp_ctx = turtle_parser->fsp_ctx;
  int rc = 0;

  /* A new push after YYABORT would restart Bison on the unread input.
   * A parse that failed in an earlier chunk has ended its graphs; one
   * that was aborted since then has not. */
  if(rdf_parser->failed)
    return raptor_turtle_end_graphs(rdf_parser, 1);

#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 1
  RAPTOR_DEBUG2("adding %d bytes to FSP buffer\n", (int)len);
#endif

  if(!len && !is_end) {
    /* nothing to do */
    return 0;
  }

  /* Safety check: fsp_ctx should be initialized by parse_start */
  if(!fsp_ctx) {
    raptor_parser_error(rdf_parser, "Parser not initialized - call parse_start first");
    return 1;
  }

  /* Append the chunk and signal EOF through libfsp. */
  if(fsp_parse_chunk(fsp_ctx, (const char*)s, len, is_end) ==
     FSP_STATUS_NO_MEMORY)
    rc = 1;
  else if(fsp_input_ready(fsp_ctx))
    rc = turtle_push_parse(fsp_ctx, turtle_parser->scanner);
  /* A syntax error fails the chunk even where the grammar recovered from
   * it and went on to the end of the chunk, and the parse ends here. */
  if(rdf_parser->failed || turtle_parser->error_count > 0)
    rc = 1;
  if(rc)
    rdf_parser->failed = 1;

  if(is_end || rc)
    rc = raptor_turtle_end_graphs(rdf_parser, rc);

  return rc;
}


/**
 * raptor_turtle_parse_start - Initialize Turtle/TriG parser for streaming
 * @rdf_parser: Raptor parser
 *
 * Initializes FSP context and lexer for streaming parse.
 *
 * Return value: 0 on success, non-0 on failure
 */
static int
raptor_turtle_parse_start(raptor_parser *rdf_parser) 
{
  raptor_locator *locator = &rdf_parser->locator;
  raptor_turtle_parser *turtle_parser = (raptor_turtle_parser*)rdf_parser->context;

  /* base URI required for Turtle */
  if(!rdf_parser->base_uri)
    return 1;

  locator->line = 1;
  locator->column = -1; /* No column info */
  locator->byte = -1; /* No bytes info */

  /* A previous document may have stopped in the middle of a production.
   * Discard it without feeding EOF or emitting any more statements. */
  raptor_turtle_parse_terminate(rdf_parser);
  rdf_parser->emitted_default_graph = 0;
  turtle_parser->error_count = 0;
  turtle_parser->lineno = 1;
  turtle_parser->lineno_last_good = 0;

  if(raptor_namespaces_init(rdf_parser->world, &turtle_parser->namespaces, 0))
    return 1;

  /* Initialize FSP context */
  turtle_parser->fsp_ctx = fsp_create();
  if(!turtle_parser->fsp_ctx)
    return 1;

  /* Set parser as user data so grammar actions can access it */
  fsp_set_user_data(turtle_parser->fsp_ctx, rdf_parser);

  /* Initialize lexer */
  if(turtle_lexer_lex_init(&turtle_parser->scanner)) {
    fsp_destroy(turtle_parser->fsp_ctx);
    turtle_parser->fsp_ctx = NULL;
    return 1;
  }
  turtle_parser->scanner_set = 1;

  /* Set FSP context as lexer extra data for YY_INPUT */
  turtle_lexer_set_extra(turtle_parser->fsp_ctx, turtle_parser->scanner);

  /* Enable libfsp rewind support so a token split across chunks can be
   * rescanned */
  turtle_push_parse_commit(turtle_parser, turtle_parser->scanner);

  return 0;
}


static int
raptor_turtle_parse_recognise_syntax(raptor_parser_factory* factory, 
                                     const unsigned char *buffer, size_t len,
                                     const unsigned char *identifier, 
                                     const unsigned char *suffix, 
                                     const char *mime_type)
{
  int score= 0;
  
  if(suffix) {
    if(!strcmp((const char*)suffix, "ttl"))
      score = 8;
    if(!strcmp((const char*)suffix, "n3"))
      score = 3;
  }
  
  if(mime_type) {
    if(strstr((const char*)mime_type, "turtle"))
      score += 6;
    if(strstr((const char*)mime_type, "n3"))
      score += 3;
  }

  /* Do this as long as N3 is not supported since it shares the same syntax */
  if(buffer && len) {
#define  HAS_TURTLE_PREFIX (raptor_memstr((const char*)buffer, len, "@prefix ") != NULL)
/* The following could also be found with N-Triples but not with @prefix */
#define  HAS_TURTLE_RDF_URI (raptor_memstr((const char*)buffer, len, ": <http://www.w3.org/1999/02/22-rdf-syntax-ns#>") != NULL)

    if(HAS_TURTLE_PREFIX) {
      score = 6;
      if(HAS_TURTLE_RDF_URI)
        score += 2;
    }
  }
  
  return score;
}


static raptor_uri*
raptor_turtle_get_graph(raptor_parser *rdf_parser)
{
  raptor_turtle_parser *turtle_parser;

  turtle_parser = (raptor_turtle_parser*)rdf_parser->context;
  if(turtle_parser->graph_name &&
     turtle_parser->graph_name->type == RAPTOR_TERM_TYPE_URI)
    return raptor_uri_copy(turtle_parser->graph_name->value.uri);

  return NULL;
}


#ifdef RAPTOR_PARSER_TRIG
static int
raptor_trig_parse_recognise_syntax(raptor_parser_factory* factory, 
                                   const unsigned char *buffer, size_t len,
                                   const unsigned char *identifier, 
                                   const unsigned char *suffix, 
                                   const char *mime_type)
{
  int score= 0;
  
  if(suffix) {
    if(!strcmp((const char*)suffix, "trig"))
      score = 9;
#ifndef RAPTOR_PARSER_TURTLE
    if(!strcmp((const char*)suffix, "ttl"))
      score = 8;
    if(!strcmp((const char*)suffix, "n3"))
      score = 3;
#endif
  }
  
  if(mime_type) {
    if(strstr((const char*)mime_type, "trig"))
      score = 6;
#ifndef RAPTOR_PARSER_TURTLE
    if(strstr((const char*)mime_type, "turtle"))
      score += 6;
    if(strstr((const char*)mime_type, "n3"))
      score += 3;
#endif
  }

#ifndef RAPTOR_PARSER_TURTLE
  /* Do this as long as N3 is not supported since it shares the same syntax */
  if(buffer && len) {
#define  HAS_TRIG_PREFIX (raptor_memstr((const char*)buffer, len, "@prefix ") != NULL)
/* The following could also be found with N-Triples but not with @prefix */
#define  HAS_TRIG_RDF_URI (raptor_memstr((const char*)buffer, len, ": <http://www.w3.org/1999/02/22-rdf-syntax-ns#>") != NULL)

    if(HAS_TRIG_PREFIX) {
      score = 6;
      if(HAS_TRIG_RDF_URI)
        score += 2;
    }
  }
#endif
  
  return score;
}
#endif


#ifdef RAPTOR_PARSER_TURTLE
static const char* const turtle_names[4] = { "turtle", "ntriples-plus", "n3", NULL };

static const char* const turtle_uri_strings[3] = {
  "http://www.w3.org/ns/formats/Turtle",
  "http://www.dajobe.org/2004/01/turtle/",
  NULL
};
  
#define TURTLE_TYPES_COUNT 6
static const raptor_type_q turtle_types[TURTLE_TYPES_COUNT + 1] = {
  /* first one is the default */
  { "text/turtle", 11, 10},
  { "application/x-turtle", 20, 10},
  { "application/turtle", 18, 10},
  { "text/n3", 7, 3},
  { "text/rdf+n3", 11, 3},
  { "application/rdf+n3", 18, 3},
  { NULL, 0}
};

static int
raptor_turtle_parser_register_factory(raptor_parser_factory *factory) 
{
  int rc = 0;

  factory->desc.names = turtle_names;

  factory->desc.mime_types = turtle_types;

  factory->desc.label = "Turtle Terse RDF Triple Language";
  factory->desc.uri_strings = turtle_uri_strings;

  factory->desc.flags = RAPTOR_SYNTAX_NEED_BASE_URI;
  
  factory->context_length     = sizeof(raptor_turtle_parser);
  
  factory->init      = raptor_turtle_parse_init;
  factory->terminate = raptor_turtle_parse_terminate;
  factory->start     = raptor_turtle_parse_start;
  factory->chunk     = raptor_turtle_parse_chunk;
  factory->recognise_syntax = raptor_turtle_parse_recognise_syntax;
  factory->get_graph = raptor_turtle_get_graph;

  return rc;
}
#endif


#ifdef RAPTOR_PARSER_TRIG
static const char* const trig_names[2] = { "trig", NULL };
  
static const char* const trig_uri_strings[2] = {
  "https://www.w3.org/TR/trig/",
  NULL
};
  
#define TRIG_TYPES_COUNT 1
static const raptor_type_q trig_types[TRIG_TYPES_COUNT + 1] = {
  /* first one is the default */
  { "application/x-trig", 18, 10},
  { NULL, 0, 0}
};

static int
raptor_trig_parser_register_factory(raptor_parser_factory *factory) 
{
  int rc = 0;

  factory->desc.names = trig_names;

  factory->desc.mime_types = trig_types;

  factory->desc.label = "TriG - Turtle with Named Graphs";
  factory->desc.uri_strings = trig_uri_strings;

  factory->desc.flags = RAPTOR_SYNTAX_NEED_BASE_URI;
  
  factory->context_length     = sizeof(raptor_turtle_parser);
  
  factory->init      = raptor_turtle_parse_init;
  factory->terminate = raptor_turtle_parse_terminate;
  factory->start     = raptor_turtle_parse_start;
  factory->chunk     = raptor_turtle_parse_chunk;
  factory->recognise_syntax = raptor_trig_parse_recognise_syntax;
  factory->get_graph = raptor_turtle_get_graph;

  return rc;
}
#endif


#ifdef RAPTOR_PARSER_TURTLE
int
raptor_init_parser_turtle(raptor_world* world)
{
  return !raptor_world_register_parser_factory(world,
                                               &raptor_turtle_parser_register_factory);
}
#endif

#ifdef RAPTOR_PARSER_TRIG
int
raptor_init_parser_trig(raptor_world* world)
{
  return !raptor_world_register_parser_factory(world,
                                               &raptor_trig_parser_register_factory);
}
#endif


#ifdef STANDALONE
#include <stdio.h>
#include <locale.h>

#define TURTLE_FILE_BUF_SIZE 2048

static void
turtle_parser_print_statement(void *user,
                              raptor_statement *statement) 
{
  FILE* stream = (FILE*)user;
  raptor_statement_print(statement, stream);
  putc('\n', stream);
}
  


int
main(int argc, char *argv[]) 
{
  char string[TURTLE_FILE_BUF_SIZE];
  raptor_parser rdf_parser; /* static */
  raptor_turtle_parser turtle_parser; /* static */
  raptor_locator *locator = &rdf_parser.locator;
  FILE *fh;
  const char *filename;
  size_t nobj;
  const char *parser_name = "turtle";
  
#if defined(RAPTOR_DEBUG) && RAPTOR_DEBUG > 2
  turtle_parser_debug = 1;
#endif

  if(argc > 1) {
    size_t filename_len;;

    filename = argv[1];
    fh = fopen(filename, "r");
    if(!fh) {
      fprintf(stderr, "%s: Cannot open file %s - %s\n", argv[0], filename,
              strerror(errno));
      exit(1);
    }
    filename_len = strlen(filename);
    if(!strcmp(filename + filename_len - 5, ".trig"))
      parser_name = "trig";
    else
      parser_name = "turtle";

  } else {
    filename="<stdin>";
    fh = stdin;
  }

  memset(string, 0, TURTLE_FILE_BUF_SIZE);
  nobj = fread(string, TURTLE_FILE_BUF_SIZE, 1, fh);
  if(nobj < TURTLE_FILE_BUF_SIZE) {
    if(ferror(fh)) {
      fprintf(stderr, "%s: file '%s' read failed - %s\n",
              argv[0], filename, strerror(errno));
      fclose(fh);
      return(1);
    }
  }
  
  if(argc > 1)
    fclose(fh);

  fprintf(stderr, "file '%s' parser '%s'\n", filename, parser_name);

  memset(&rdf_parser, 0, sizeof(rdf_parser));
  memset(&turtle_parser, 0, sizeof(turtle_parser));

  locator->line= locator->column = -1;
  locator->file= filename;

  turtle_parser.lineno= 1;

  rdf_parser.world = raptor_new_world();
  rdf_parser.context = &turtle_parser;
  rdf_parser.base_uri = raptor_new_uri(rdf_parser.world,
                                       (const unsigned char*)"http://example.org/fake-base-uri/");

  raptor_parser_set_statement_handler(&rdf_parser, stdout,
                                      turtle_parser_print_statement);
  raptor_turtle_parse_init(&rdf_parser, parser_name);
  raptor_turtle_parse_start(&rdf_parser);
  
  turtle_parser.error_count = 0;

  /* Parse with streaming API */
  raptor_turtle_parse_chunk(&rdf_parser, (unsigned char*)string, strlen(string), 1);

  raptor_turtle_parse_terminate(&rdf_parser);
  
  raptor_free_uri(rdf_parser.base_uri);

  raptor_free_world(rdf_parser.world);
  
  return (0);
}
#endif
