/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * turtle_lexer.l - Raptor Turtle lexer - making tokens for turtle grammar generator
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
 * To generate the C files from this source, rather than use the
 * shipped turtle_lexer.c/.h needs a patched version of flex 2.5.31 such
 * as the one available in Debian GNU/Linux.   Details below
 * near the %option descriptions.
 *
 */


/* recognise 8-bits */
%option 8bit
%option warn nodefault

/* all symbols prefixed by this */
%option prefix="turtle_lexer_"

/* This is not needed, flex is invoked -oturtle_lexer.c */
/* %option outfile="turtle_lexer.c" */

/* Emit a C header file for prototypes
 * Only available in flex 2.5.13 or newer.
 * It was renamed to header-file in flex 2.5.19
 */
%option header-file="turtle_lexer.h"

/* Do not emit #include <unistd.h>
 * Only available in flex 2.5.7 or newer.
 * Broken in flex 2.5.31 without patches.
 */
%option nounistd

/* Never interactive */
/*  No isatty() check */
%option never-interactive

/* Batch scanner */
%option batch

/* Never use yyunput */
%option nounput

/* Supply our own alloc/realloc/free functions */
%option noyyalloc noyyrealloc noyyfree

/* Re-entrant scanner */
%option reentrant

%option extra-type="fsp_context*"

/* Makes yyget_lval() yyset_lval() and yylval appear */
%option bison-bridge
/* Makes yyget_lloc() yyset_lloc() and yylloc appear */
/* %option bison-locations */

  /* definitions */

%{

/* NOTE: These headers are NOT included here but are inserted by
 * fix-flex since otherwise it appears far too late in the generated C
 */

/*
#ifdef HAVE_CONFIG_H
#include <raptor_config.h>
#endif
*/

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
#include <setjmp.h>

#include "raptor2.h"
#include "raptor_internal.h"

#ifdef FSP_CONFIG
#include <fsp_config.h>
#endif
#include <fsp.h>

#include <turtle_parser.h>
#include <turtle_common.h>

#define YYSTYPE TURTLE_PARSER_STYPE

/* Prototypes */ 
static unsigned char *turtle_copy_token(unsigned char *text, size_t len);
static unsigned char *turtle_copy_string_token(raptor_parser* rdf_parser, unsigned char *text, size_t len, int delim, size_t *result_len);
void turtle_lexer_syntax_error(void* ctx, const char *message, ...) RAPTOR_PRINTF_FORMAT(2, 3);

#ifdef RAPTOR_DEBUG
const char * turtle_token_print(raptor_world* world, int token, YYSTYPE *lval);
#endif

#ifdef __cplusplus
#define INPUT_FN yyinput
#else
#define INPUT_FN input
#endif


#if FLEX_VERSION_DECIMAL < 20536
/* debian flex 2.5.35-10.1 added these column header prototypes in
 * re-entrant mode.  standard flex omits them
 */
void turtle_lexer_set_column(int column_no, yyscan_t yyscanner);
int turtle_lexer_get_column(yyscan_t yyscanner);
#endif

static void turtle_lexer_cleanup(yyscan_t yyscanner);
#undef yycleanup
#define yycleanup turtle_lexer_cleanup

/* Flex stores pointers, sizes and characters after each header.
 * Keep the payload suitably aligned without requiring C11 max_align_t. */
typedef union {
  void* pointer;
  yy_size_t size;
  long double real;
} turtle_lexer_align;

#ifdef LEXER_ALLOC_TRACKING
typedef union turtle_lexer_block_u {
  union turtle_lexer_block_u* next;
  turtle_lexer_align align;
} turtle_lexer_block;
#endif

typedef union {
  struct {
    jmp_buf recovery;
#ifdef LEXER_ALLOC_TRACKING
    turtle_lexer_block* blocks;
#endif
  } s;
  turtle_lexer_align align;
} turtle_lexer_state;

/* The first allocation must receive NULL so it can prepend a state
 * header.  The yylex_init_extra that Flex generates instead passes a
 * temporary scanner on the stack that has no such header, so it is
 * renamed out of the way and replaced below by one that uses yylex_init. */
#define LEXER_STATE(scanner) (((turtle_lexer_state*)(scanner)) - 1)
#undef yylex_init_extra
#define yylex_init_extra turtle_lexer_flex_init_extra
int turtle_lexer_lex_init_extra(fsp_context* extra, yyscan_t* scanner_p);

/* Flex creates buffers before the rules prologue, so turtle_lexer_lex
 * wraps the whole generated scanner.  Any other call that can invoke
 * YY_FATAL_ERROR (including yy_scan_buffer) needs its own live setjmp
 * on this scanner.  The saved frame expires when the wrapper returns. */
#define YY_FATAL_ERROR(msg) longjmp(LEXER_STATE(yyscanner)->s.recovery, 1)
#define YY_DECL static int turtle_scan_token(YYSTYPE* yylval_param, yyscan_t yyscanner)
int turtle_lexer_lex(YYSTYPE* value, yyscan_t scanner);
 
/* Enable streaming via libfsp */
#define YY_INPUT(buf,result,max_size) \
  result = fsp_read_input(yyextra, buf, max_size)


/* Do not feed a failed token to Bison as EOF.  The decoder reports
 * invalid input itself, while allocation failures need no diagnostic. */
#define TURTLE_LEXER_FAIL() do { \
    rdf_parser->failed = 1; \
    yyterminate(); \
} while(0)

/* Do not need input() to to read from stdin */
#define YY_NO_INPUT 1

/* libfsp rewind support: a token cut short by the end of the available
 * input is not acted on; the lexer returns FSP_LEXER_NEED_MORE and the
 * token is rescanned after more input arrives.  See turtle_push_parse() */
#define YY_USER_ACTION FSP_LEXER_USER_ACTION(yyextra)

%}

/* Tokens from Turtle 2013 spec - lex-ifyed to remove unicode ranges */
PN_CHARS_BASE [A-Za-z\x80-\xff]
PN_CHARS {PN_CHARS_BASE}|"_"|"-"|[0-9]
BS_ESCAPES [-_~\.!$&\'()*+,;=/?#@%]
HEX [0-9A-Fa-f]
PLX "%"{HEX}{HEX})|("\\"{BS_ESCAPES}

LANGTAG "@"[A-Za-z]+([-_][A-Za-z0-9]+)*

/* flex: only 1 level of definition expansion so have to expand PLX */
BN_LABEL  ({PN_CHARS_BASE}|"_"|[0-9])(({PN_CHARS}|".")*({PN_CHARS}))*
PN_PREFIX ({PN_CHARS_BASE})(({PN_CHARS}|".")*({PN_CHARS}))*
PN_LOCAL ({PN_CHARS_BASE}|"_"|[0-9]|":"|{PLX})(({PN_CHARS}|"."|":"|{PLX})*({PN_CHARS}|":"|{PLX}))*

QNAME {PN_PREFIX}?":"{PN_LOCAL}?

UCHAR "\\u"{HEX}{HEX}{HEX}{HEX}|"\\U"{HEX}{HEX}{HEX}{HEX}{HEX}{HEX}{HEX}{HEX}
IRI "<"([^\x00-\x20<>\"{}\|^`\\]|{UCHAR})*">"

INTEGER [-+]?[0-9]+
DECIMAL [-+]?[0-9]*"."[0-9]+
DOUBLE [-+]?([0-9]+"."[0-9]*{EXPONENT}|"."[0-9]+{EXPONENT}|[0-9]+{EXPONENT})
EXPONENT [eE][+-]?[0-9]+


%x PREF LONG_DLITERAL LONG_SLITERAL


%%
  /* rules */

%{
  fsp_context *fsp_ctx = yyextra;
  raptor_parser *rdf_parser = (raptor_parser*)fsp_get_user_data(fsp_ctx);
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)rdf_parser->context;
%}
    

\r\n|\r|\n   { turtle_parser->lineno++; }
 
[\ \t\v]+   { /* empty */ }


"a" { return A; }

"."       { return DOT; } 
","       { return COMMA; } 
";"       { return SEMICOLON; }
"["       { return LEFT_SQUARE; }
"]"       { return RIGHT_SQUARE; }
"@prefix" { BEGIN(PREF); return PREFIX; }
[Pp][Rr][Ee][Ff][Ii][Xx] { BEGIN(PREF);
		return SPARQL_PREFIX; }
[Gg][Rr][Aa][Pp][Hh] { return GRAPH; }
"@base"   { return BASE; }
[Bb][Aa][Ss][Ee] { return SPARQL_BASE; }
"^^"      { return HAT; }
"("       { return LEFT_ROUND; }
")"       { return RIGHT_ROUND; }
"{"       { return LEFT_CURLY; }
"}"       { return RIGHT_CURLY; }
"true"    { return TRUE_TOKEN; }
"false"   { return FALSE_TOKEN; }


\"([^\"\\\n\r]|\\[^\n\r])*\"   { yylval->literal.string = turtle_copy_string_token(rdf_parser, (unsigned char*)yytext+1, yyleng-2, '"', &yylval->literal.length); /* ' */
                                if(!yylval->literal.string)
                                  TURTLE_LEXER_FAIL();

                                return STRING_LITERAL; }

\'([^\'\\\n\r]|\\[^\n\r])*\'   { yylval->literal.string = turtle_copy_string_token(rdf_parser, (unsigned char*)yytext+1, yyleng-2, '"', &yylval->literal.length); /* ' */
                                if(!yylval->literal.string)
                                  TURTLE_LEXER_FAIL();

                                return STRING_LITERAL; }

\"\"\"				{ BEGIN(LONG_DLITERAL); 
                                  turtle_parser->sb = raptor_new_stringbuffer();
                                  if(!turtle_parser->sb)
                                    TURTLE_LEXER_FAIL();
                          }

<LONG_DLITERAL>\"\"\"			{
		  size_t len;
     
		  BEGIN(INITIAL);
                  len = raptor_stringbuffer_length(turtle_parser->sb);
                  yylval->literal.string = RAPTOR_MALLOC(unsigned char*, len + 1);
                  if(!yylval->literal.string)
                    TURTLE_LEXER_FAIL();
                  raptor_stringbuffer_copy_to_string(turtle_parser->sb, yylval->literal.string, len + 1);
                  yylval->literal.string[len]='\0';
                  yylval->literal.length = len;

                  raptor_free_stringbuffer(turtle_parser->sb);
                  turtle_parser->sb = NULL;
                  return STRING_LITERAL; }

<LONG_DLITERAL>\"|(\\.|[^\"\\]|\n)*	{
		  size_t i;

		  /* yyleng is int or yy_size_t depending on the flex version */
		  for(i = 0; i < (size_t)yyleng; i++) {
                    if(yytext[i] == '\n')
                      turtle_parser->lineno++;
                  }

                  if(raptor_stringbuffer_append_turtle_string(turtle_parser->sb, (unsigned char*)yytext, yyleng, '"', (raptor_simple_message_handler)turtle_lexer_syntax_error, rdf_parser, 0)) { /* " */
                    BEGIN(INITIAL);
                    raptor_free_stringbuffer(turtle_parser->sb);
                    turtle_parser->sb = NULL;
                    TURTLE_LEXER_FAIL();
                  }
                  
   }

<LONG_DLITERAL>\\	{
     		/* this should only happen if \ is at the end of the file so the Turtle doc is illegal anyway */
                    BEGIN(INITIAL);
                    raptor_free_stringbuffer(turtle_parser->sb);
                    turtle_parser->sb = NULL;
                    turtle_syntax_error(rdf_parser, "End of file in middle of \"\"\"literal\"\"\"");
                    yyterminate();
}

<LONG_DLITERAL><<EOF>>     {
                    /* Input ran out but more is expected: rescan the
                     * literal after more data arrives */
                    if(fsp_input_would_block(fsp_ctx))
                      return FSP_LEXER_NEED_MORE;

                    BEGIN(INITIAL);
                    raptor_free_stringbuffer(turtle_parser->sb);
                    turtle_parser->sb = NULL;
                    turtle_syntax_error(rdf_parser, "End of file in middle of \"\"\"literal\"\"\"");
                    yyterminate();
}
    
\'\'\'				{ BEGIN(LONG_SLITERAL); 
                                  turtle_parser->sb = raptor_new_stringbuffer();
                                  if(!turtle_parser->sb)
                                    TURTLE_LEXER_FAIL();
                          }

<LONG_SLITERAL>\'\'\'			{
		  size_t len;
     
		  BEGIN(INITIAL);
                  len = raptor_stringbuffer_length(turtle_parser->sb);
                  yylval->literal.string = RAPTOR_MALLOC(unsigned char*, len + 1);
                  if(!yylval->literal.string)
                    TURTLE_LEXER_FAIL();
                  raptor_stringbuffer_copy_to_string(turtle_parser->sb, yylval->literal.string, len + 1);
                  yylval->literal.string[len]='\0';
                  yylval->literal.length = len;

                  raptor_free_stringbuffer(turtle_parser->sb);
                  turtle_parser->sb = NULL;
                  return STRING_LITERAL; }

<LONG_SLITERAL>\'|(\\.|[^\'\\]|\n)*	{
		  size_t i;

		  /* yyleng is int or yy_size_t depending on the flex version */
		  for(i = 0; i < (size_t)yyleng; i++) {
                    if(yytext[i] == '\n')
                      turtle_parser->lineno++;
                  }

                  if(raptor_stringbuffer_append_turtle_string(turtle_parser->sb, (unsigned char*)yytext, yyleng, '"', (raptor_simple_message_handler)turtle_lexer_syntax_error, rdf_parser, 0)) { /* " */
                    BEGIN(INITIAL);
                    raptor_free_stringbuffer(turtle_parser->sb);
                    turtle_parser->sb = NULL;
                    TURTLE_LEXER_FAIL();
                  }
                  
   }

<LONG_SLITERAL>\\	{
     		/* this should only happen if \ is at the end of the file so the Turtle doc is illegal anyway */
                    BEGIN(INITIAL);
                    raptor_free_stringbuffer(turtle_parser->sb);
                    turtle_parser->sb = NULL;
                    turtle_syntax_error(rdf_parser, "End of file in middle of '''literal'''");
                    yyterminate();
}

<LONG_SLITERAL><<EOF>>     {
                    /* Input ran out but more is expected: rescan the
                     * literal after more data arrives */
                    if(fsp_input_would_block(fsp_ctx))
                      return FSP_LEXER_NEED_MORE;

                    BEGIN(INITIAL);
                    raptor_free_stringbuffer(turtle_parser->sb);
                    turtle_parser->sb = NULL;
                    turtle_syntax_error(rdf_parser, "End of file in middle of '''literal'''");
                    yyterminate();
}
    
"_:"{BN_LABEL}	{ yylval->string = turtle_copy_token((unsigned char*)yytext+2, yyleng-2);
          if(!yylval->string)
            TURTLE_LEXER_FAIL();
                          return BLANK_LITERAL; }

{QNAME}	{ yylval->uri = turtle_qname_to_uri(rdf_parser, (unsigned char*)yytext, yyleng);
          if(!yylval->uri)
            TURTLE_LEXER_FAIL();

                          return QNAME_LITERAL; }

{DECIMAL}	{ yylval->string = turtle_copy_token((unsigned char*)yytext, yyleng);
                  if(!yylval->string)
                    TURTLE_LEXER_FAIL();
                        return DECIMAL_LITERAL;
}

{DOUBLE} { yylval->string = turtle_copy_token((unsigned char*)yytext, yyleng);
                  if(!yylval->string)
                    TURTLE_LEXER_FAIL();
                        return FLOATING_LITERAL;
}

{INTEGER}        { yylval->string = turtle_copy_token((unsigned char*)yytext, yyleng);
                  if(!yylval->string)
                    TURTLE_LEXER_FAIL();
                          return INTEGER_LITERAL; }

<PREF>[\ \t\v]+ { /* eat up leading whitespace */ }
<PREF>{PN_PREFIX}":"	{ yylval->string=turtle_copy_token((unsigned char*)yytext, yyleng);
                            if(!yylval->string)
                              TURTLE_LEXER_FAIL();
                          BEGIN(INITIAL);
                          return IDENTIFIER; }
<PREF>":"	{ BEGIN(INITIAL);
		  yylval->string = turtle_copy_token((unsigned char*)yytext, 0);
      if(!yylval->string)
        TURTLE_LEXER_FAIL();
                  return IDENTIFIER; }

<PREF>(.|\n)	{ BEGIN(INITIAL);
		  if(*yytext == YY_END_OF_BUFFER_CHAR)
                    return EOF;

                  turtle_syntax_error(rdf_parser, "syntax error at '%c'", *yytext);
                  yyterminate();  }

  /* Legacy TriG permits '=' before the opening brace of an IRI graph. */
"=" { return EQUALS; }

{IRI}   {
                if(yyleng == 2)
                  yylval->uri = raptor_uri_copy(rdf_parser->base_uri);
                else {
                  raptor_stringbuffer* sb;
                  unsigned char* uri_string;

                  yytext[yyleng-1]='\0';
                  sb = raptor_new_stringbuffer();
                  if(!sb)
                    TURTLE_LEXER_FAIL();
                  if(raptor_stringbuffer_append_turtle_string(sb, (unsigned char*)yytext+1, yyleng-1, '>', (raptor_simple_message_handler)turtle_lexer_syntax_error, rdf_parser, 1)) {
                    raptor_free_stringbuffer(sb);
                    TURTLE_LEXER_FAIL();
                  }
                  uri_string = raptor_stringbuffer_as_string(sb);
                  if(!uri_string) {
                    raptor_free_stringbuffer(sb);
                    TURTLE_LEXER_FAIL();
                  }
                  yylval->uri = raptor_new_uri_relative_to_base(rdf_parser->world, rdf_parser->base_uri, uri_string);
                  if(!yylval->uri) {
                    raptor_free_stringbuffer(sb);
                    TURTLE_LEXER_FAIL();
                  }
                  raptor_free_stringbuffer(sb);
                }
                return URI_LITERAL; }

{LANGTAG}	{ yylval->string = turtle_copy_token((unsigned char*)yytext+1, yyleng-1);
                  if(!yylval->string)
                    TURTLE_LEXER_FAIL();
                          return LANGTAG; }

\#[^\r\n]*(\r\n|\r|\n)	{ /* # comment */
		turtle_parser->lineno++;
                }

\#[^\r\n]*	{ /* # comment on the last line with no terminating newline */
                }

.         	{ if(*yytext == YY_END_OF_BUFFER_CHAR)
                    return EOF;

                  turtle_syntax_error(rdf_parser, "syntax error at '%c'", *yytext);
                  yyterminate();
		}

%%
  /* user code */

int
yywrap (yyscan_t yyscanner) {
  return 1;
}


static unsigned char *
turtle_copy_token(unsigned char *text, size_t len)
{
  unsigned char *s;
  if(!len)
    len = strlen((const char*)text);
  s = RAPTOR_MALLOC(unsigned char*, len + 1);
  if(s) {
    memcpy(s, text, len);
    s[len] = '\0';
  }
  return s;
}


static unsigned char *
turtle_copy_string_token(raptor_parser* rdf_parser, 
                         unsigned char *string, size_t len, int delim,
                         size_t *result_len)
{
  raptor_stringbuffer* sb = NULL;
  int rc;
  
  if(len) {
    sb = raptor_new_stringbuffer();
    if(!sb)
      return NULL;
    
    rc = raptor_stringbuffer_append_turtle_string(sb, string, len, delim,
                                                  (raptor_simple_message_handler)turtle_lexer_syntax_error,
                                                  rdf_parser, 0);
    if(rc) {
      raptor_free_stringbuffer(sb);
      return NULL;
    }

    len = raptor_stringbuffer_length(sb);
  }
  
  string = RAPTOR_MALLOC(unsigned char*, len + 1);
  if(string) {
    if(sb) 
      raptor_stringbuffer_copy_to_string(sb, string, len+1);
    string[len]='\0';
  }

  if(sb)
    raptor_free_stringbuffer(sb);
  
  *result_len = len;
  return string;
}


void
turtle_lexer_syntax_error(void* ctx, const char *message, ...)
{
  raptor_parser* rdf_parser = (raptor_parser *)ctx;
  raptor_turtle_parser* turtle_parser = (raptor_turtle_parser*)rdf_parser->context;
  va_list arguments;
  
  rdf_parser->locator.line = turtle_parser->lineno;
#ifdef RAPTOR_TURTLE_USE_ERROR_COLUMNS
  rdf_parser->locator.column = turtle_lexer_get_column(yyscanner);
#endif

  va_start(arguments, message);
  raptor_parser_log_error_varargs(((raptor_parser*)rdf_parser),
                                  RAPTOR_LOG_LEVEL_ERROR, message, arguments);

  va_end(arguments);

#ifdef STANDALONE
  /* No grammar runs after the lexer here to fail on the missing token */
  turtle_parser->error_count++;
#endif
}


/*
 * turtle_lexer_lex:
 * @value: address to store the value of the token
 * @scanner: scanner
 *
 * INTERNAL - Get the next token, recovering from a fatal error in Flex.
 *
 * Flex reports what it cannot carry on from, such as a buffer that it
 * could not allocate, through YY_FATAL_ERROR.  That jumps back to here
 * from inside the scanner, and the parser is marked as failed and the
 * token for the end of input is returned.  The caller tells this from
 * a real end of input by the failed flag of the parser.
 *
 * Return value: the token, or 0 at the end of input or on failure
 */
int
turtle_lexer_lex(YYSTYPE* value, yyscan_t scanner)
{
  if(setjmp(LEXER_STATE(scanner)->s.recovery)) {
    fsp_context* ctx = turtle_lexer_get_extra(scanner);
    raptor_parser* parser = (raptor_parser*)fsp_get_user_data(ctx);
    parser->failed = 1;
    return 0;
  }
  return turtle_scan_token(value, scanner);
}


/*
 * turtle_lexer_lex_init_extra:
 * @extra: user data for the scanner
 * @scanner_p: address to store the new scanner
 *
 * INTERNAL - Make a scanner that has user data.
 *
 * Replaces the initializer that Flex generates, for the reason in the
 * note at LEXER_STATE.  The scanner is made first, which allocates it
 * with its state header, and is then given @extra.
 *
 * Return value: non-0 on failure
 */
int
turtle_lexer_lex_init_extra(fsp_context* extra, yyscan_t* scanner_p)
{
  if(turtle_lexer_lex_init(scanner_p))
    return 1;
  turtle_lexer_set_extra(extra, *scanner_p);
  return 0;
}


/* Define LEXER_ALLOC_TRACKING to make each scanner track its Flex
 * allocations.  The Flex destructor frees every buffer that the scanner
 * still refers to, so normal cleanup does not need this.  Tracking
 * reclaims what Flex loses when one of its own allocations fails: a
 * buffer that yy_create_buffer is still building, or a buffer or buffer
 * stack whose pointer Flex overwrites after a failed resize.  Without it
 * those blocks leak.  Tracking adds a header to each block and a list
 * search to each resize and free.
 */

/*
 * turtle_lexer_cleanup:
 * @scanner: scanner
 *
 * INTERNAL - Free the blocks that the scanner still tracks.
 *
 * Called as yycleanup by the destructor of the scanner, just before it
 * frees the scanner itself.  Flex has freed the buffers it refers to
 * by then, so what is left on the list is what it lost to a failed
 * allocation.  Does nothing without LEXER_ALLOC_TRACKING.
 */
static void
turtle_lexer_cleanup(yyscan_t scanner)
{
#ifdef LEXER_ALLOC_TRACKING
  turtle_lexer_state* state = LEXER_STATE(scanner);
  while(state->s.blocks) {
    turtle_lexer_block* block = state->s.blocks;
    state->s.blocks = block->next;
    free(block);
  }
#else
  (void)scanner;
#endif
}


/*
 * turtle_lexer_alloc:
 * @size: size of the block
 * @scanner: scanner, or NULL when the block is the scanner itself
 *
 * INTERNAL - Allocate a block for Flex, as its yyalloc.
 *
 * The scanner is given the state header in front of it.  With
 * LEXER_ALLOC_TRACKING every other block is given a link in front of
 * it that puts it on the list of blocks of the scanner.
 *
 * Return value: the block or NULL on failure
 */
void*
turtle_lexer_alloc(yy_size_t size, yyscan_t scanner)
{
#ifdef LEXER_ALLOC_TRACKING
  turtle_lexer_block* block;
#endif

  if(!scanner) {
    /* The scanner itself, which carries the state header */
    turtle_lexer_state* state;
    if(RAPTOR_SIZE_T_ADD_OVERFLOWS(size, sizeof(*state)))
      return NULL;
    state = (turtle_lexer_state*)calloc(1, sizeof(*state) + size);
    return state ? state + 1 : NULL;
  }
#ifdef LEXER_ALLOC_TRACKING
  if(RAPTOR_SIZE_T_ADD_OVERFLOWS(size, sizeof(*block)))
    return NULL;
  block = (turtle_lexer_block*)malloc(sizeof(*block) + size);
  if(!block)
    return NULL;
  block->next = LEXER_STATE(scanner)->s.blocks;
  LEXER_STATE(scanner)->s.blocks = block;
  return block + 1;
#else
  return malloc(size);
#endif
}


#ifdef LEXER_ALLOC_TRACKING
/*
 * turtle_lexer_find_block:
 * @ptr: block as Flex holds it
 * @scanner: scanner
 *
 * INTERNAL - Find a block on the list of blocks of the scanner.
 *
 * Return value: the address of the link to the block, which holds NULL
 * if the block is not on the list
 */
static turtle_lexer_block**
turtle_lexer_find_block(void* ptr, yyscan_t scanner)
{
  turtle_lexer_block** link = &LEXER_STATE(scanner)->s.blocks;
  while(*link && *link + 1 != ptr)
    link = &(*link)->next;
  return link;
}
#endif


/*
 * turtle_lexer_realloc:
 * @ptr: block to resize, or NULL to allocate one
 * @size: new size of the block
 * @scanner: scanner
 *
 * INTERNAL - Resize a block for Flex, as its yyrealloc.
 *
 * On failure the block is left as it was.  With LEXER_ALLOC_TRACKING
 * it is still on the list of blocks of the scanner, so it is freed
 * with the scanner when Flex overwrites its only pointer to it.
 *
 * Return value: the block or NULL on failure
 */
void*
turtle_lexer_realloc(void* ptr, yy_size_t size, yyscan_t scanner)
{
#ifdef LEXER_ALLOC_TRACKING
  turtle_lexer_block** link;
  turtle_lexer_block* block;

  if(!ptr)
    return turtle_lexer_alloc(size, scanner);
  link = turtle_lexer_find_block(ptr, scanner);
  if(!*link || RAPTOR_SIZE_T_ADD_OVERFLOWS(size, sizeof(*block)))
    return NULL;
  block = (turtle_lexer_block*)realloc(*link, sizeof(*block) + size);
  if(!block)
    return NULL;
  *link = block;
  return block + 1;
#else
  (void)scanner;
  return realloc(ptr, size);
#endif
}


/*
 * turtle_lexer_free:
 * @ptr: block to free or NULL
 * @scanner: scanner
 *
 * INTERNAL - Free a block for Flex, as its yyfree.
 *
 * The scanner itself is freed with its state header.  With
 * LEXER_ALLOC_TRACKING any other block is taken off the list of blocks
 * of the scanner, and a block that is not on the list is left alone.
 */
void
turtle_lexer_free(void* ptr, yyscan_t scanner)
{
#ifdef LEXER_ALLOC_TRACKING
  turtle_lexer_block** link;
#endif

  if(!ptr)
    return;
  if(ptr == scanner) {
    /* The libfsp postprocessor calls yycleanup just before this free. */
    free(LEXER_STATE(scanner));
    return;
  }
#ifdef LEXER_ALLOC_TRACKING
  link = turtle_lexer_find_block(ptr, scanner);
  if(*link) {
    turtle_lexer_block* block = *link;
    *link = block->next;
    free(block);
  }
#else
  free(ptr);
#endif
}


#ifdef RAPTOR_DEBUG

const char *
turtle_token_print(raptor_world* world, int token, YYSTYPE *lval)
{
  #define TTP_DEBUG_BUFFER_SIZE 2048
  static char buffer[TTP_DEBUG_BUFFER_SIZE];

  if(!token)
    return "<<EOF>>";
  
  switch(token) {
    case PREFIX:
      return "PREFIX";

    case BASE:
      return "BASE";

    case SPARQL_PREFIX:
      return "SPARQL_PREFIX";

    case SPARQL_BASE:
      return "SPARQL_BASE";

    case A:
      return "A";

    case DOT:
      return "DOT";

    case COMMA:
      return "COMMA";

    case SEMICOLON:
      return "SEMICOLON";

    case LEFT_SQUARE:
      return "LEFT_SQUARE";

    case RIGHT_SQUARE:
      return "RIGHT_SQUARE";

    case LEFT_ROUND:
      return "LEFT_ROUND";

    case RIGHT_ROUND:
      return "RIGHT_ROUND";

    case TRUE_TOKEN:
      return "TRUE";

    case FALSE_TOKEN:
      return "FALSE";

    case HAT:
      return "HAT";

    case STRING_LITERAL:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "STRING_LITERAL(%s)",
                      lval->literal.string);
      return buffer;

    case URI_LITERAL:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "URI_LITERAL(%s)",
                      (lval->uri ?
                       (char*)raptor_uri_as_string(lval->uri) : ""));
      return buffer;

    case BLANK_LITERAL:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "BLANK_LITERAL(%s)",
                      lval->string);
      return buffer;

    case QNAME_LITERAL:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "QNAME_LITERAL(%s)",
                      (lval->uri ?
                       (char*)raptor_uri_as_string(lval->uri) : ""));
      return buffer;

    case INTEGER_LITERAL:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "INTEGER_LITERAL(%s)",
                      lval->string);
      return buffer;

    case FLOATING_LITERAL:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "FLOATING_LITERAL(%s)",
                      lval->string);
      return buffer;

    case IDENTIFIER:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "IDENTIFIER(%s)",
                      (lval->string ? (char*)lval->string : ""));
      return buffer;

    case LANGTAG:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "LANGTAG(%s)",
                      (lval->string ? (char*)lval->string : ""));
      return buffer;

    case DECIMAL_LITERAL:
      raptor_snprintf(buffer, TTP_DEBUG_BUFFER_SIZE, "DECIMAL_LITERAL(%s)",
                      lval->string);
      return buffer;

    case ERROR_TOKEN:
      return "ERROR";

    case LEFT_CURLY:
      return "{";
    
    case RIGHT_CURLY:
      return "}";

    case GRAPH:
      return "GRAPH";

    case EQUALS:
      return "=";

   default:
     RAPTOR_DEBUG2("UNKNOWN token %d - add a new case\n", token);
     return "(UNKNOWN)";
  }
}
#endif



void
turtle_token_free(raptor_world* world, int token, YYSTYPE *lval)
{
  if(!token)
    return;

  switch(token) {
    case STRING_LITERAL:
      if(lval->literal.string)
        RAPTOR_FREE(char*, lval->literal.string);
      break;
    case BLANK_LITERAL:
    case IDENTIFIER:
    case LANGTAG:
    case INTEGER_LITERAL:
    case DECIMAL_LITERAL:
    case FLOATING_LITERAL:
      if(lval->string)
        RAPTOR_FREE(char*, lval->string);
      break;

    case URI_LITERAL:
    case QNAME_LITERAL:
      if(lval->uri)
        raptor_free_uri(lval->uri);
      break;
    default:
      break;
  }
}


#ifdef STANDALONE

#define FILE_READ_BUF_SIZE 4096

int
main(int argc, char *argv[]) 
{
  char *turtle_string = NULL;
  raptor_parser rdf_parser;
  raptor_turtle_parser turtle_parser;
  yyscan_t scanner;
  fsp_context *fsp_ctx;
  int token = EOF;
  YYSTYPE lval;
  const unsigned char *uri_string;
  const char *filename = NULL;
  char *buf = NULL;
  size_t len;
  raptor_world* world;
  FILE *fh;
  volatile int scan_failed = 0;
  unsigned char *prefix = NULL;
  /* 1 after a prefix keyword, 2 after its name, 3 after a base keyword */
  int directive_state = 0;
  
  world = raptor_new_world();
  if(!world) {
    fprintf(stderr, "%s: Failed to create world\n", argv[0]);
    return 1;
  }
  
  if(argc > 1) {
    filename = argv[1];
    fh = fopen(filename, "r");
    if(!fh) {
      fprintf(stderr, "%s: Cannot open file %s - %s\n", argv[0], filename,
              strerror(errno));
      exit(1);
    }
  } else {
    filename="<stdin>";
    fh = (FILE*)stdin;
  }

  turtle_string = RAPTOR_CALLOC(char*, FILE_READ_BUF_SIZE + 1, 1);
  if(!turtle_string) {
    fprintf(stderr, "%s: Failed to allocate input buffer\n", argv[0]);
    fclose(fh);
    raptor_free_world(world);
    return 1;
  }

  len = fread(turtle_string, 1, FILE_READ_BUF_SIZE, fh);
  if(ferror(fh)) {
    fprintf(stderr, "%s: Failed to read %s\n", argv[0], filename);
    fclose(fh);
    RAPTOR_FREE(char*, turtle_string);
    raptor_free_world(world);
    return 1;
  }
  turtle_string[len] = '\0';
  fclose(fh);

  memset(&rdf_parser, 0, sizeof(rdf_parser));
  memset(&turtle_parser, 0, sizeof(turtle_parser));

  rdf_parser.world = world;

  /* The token loop below declares the prefixes it sees, as the lexer
   * needs them to turn a prefixed name into a URI. */
  if(raptor_namespaces_init(rdf_parser.world, &turtle_parser.namespaces, 0)) {
    fprintf(stderr, "%s: Failed to create namespaces\n", argv[0]);
    raptor_namespaces_clear(&turtle_parser.namespaces);
    RAPTOR_FREE(char*, turtle_string);
    raptor_free_world(world);
    return 1;
  }

  if(yylex_init(&turtle_parser.scanner)) {
    fprintf(stderr, "%s: Failed to create scanner\n", argv[0]);
    raptor_namespaces_clear(&turtle_parser.namespaces);
    RAPTOR_FREE(char*, turtle_string);
    raptor_free_world(world);
    return 1;
  }
  scanner = turtle_parser.scanner;

  buf =  RAPTOR_MALLOC(char*, len + 3);
  if(!buf) {
    fprintf(stderr, "%s: Failed to allocate scanner buffer\n", argv[0]);
    yylex_destroy(scanner);
    raptor_namespaces_clear(&turtle_parser.namespaces);
    RAPTOR_FREE(char*, turtle_string);
    raptor_free_world(world);
    return 1;
  }

  memcpy(buf, turtle_string, len);
  buf[len] =  ' ';
  buf[len + 1] =  buf[len + 2] = '\0'; /* YY_END_OF_BUFFER_CHAR; */
  /* Flex reports a failed buffer allocation through YY_FATAL_ERROR, so
   * the recovery point must exist before the first buffer is made. */
  if(setjmp(LEXER_STATE(scanner)->s.recovery))
    scan_failed = 1;
  else if(!turtle_lexer__scan_buffer(buf, len + 3, scanner))
    scan_failed = 1;
  if(scan_failed) {
    fprintf(stderr, "%s: Failed to create scanner buffer\n", argv[0]);
    RAPTOR_FREE(char*, buf);
    yylex_destroy(scanner);
    raptor_namespaces_clear(&turtle_parser.namespaces);
    RAPTOR_FREE(char*, turtle_string);
    raptor_free_world(world);
    return 1;
  }

  /* The lexer finds the parser via the FSP context user data */
  fsp_ctx = fsp_create();
  if(!fsp_ctx) {
    fprintf(stderr, "%s: Failed to create FSP context\n", argv[0]);
    RAPTOR_FREE(char*, buf);
    yylex_destroy(scanner);
    raptor_namespaces_clear(&turtle_parser.namespaces);
    RAPTOR_FREE(char*, turtle_string);
    raptor_free_world(world);
    return 1;
  }
  fsp_set_user_data(fsp_ctx, &rdf_parser);
  turtle_parser.fsp_ctx = fsp_ctx;

  turtle_lexer_set_extra(fsp_ctx, scanner);

  /* Initialise enough of the parser and locator to get error messages */
  rdf_parser.context = &turtle_parser;
  turtle_parser.lineno = 1;
  rdf_parser.locator.file = filename;
  rdf_parser.locator.column = -1;

  uri_string = raptor_uri_filename_to_uri_string(filename);
  if(uri_string) {
    rdf_parser.base_uri = raptor_new_uri(world, uri_string);
    RAPTOR_FREE(char*, uri_string);
  }
  if(!rdf_parser.base_uri) {
    fprintf(stderr, "%s: Failed to create base URI\n", argv[0]);
    rdf_parser.failed = 1;
  }
  
  while(!rdf_parser.failed) {
    memset(&lval, 0, sizeof(YYSTYPE));
    if(turtle_lexer_get_text(scanner) != NULL)
      printf("yyinput '%s'\n", turtle_lexer_get_text(scanner));
    token = yylex(&lval, scanner);
#ifdef RAPTOR_DEBUG
    printf("token %s\n", turtle_token_print(world, token, &lval));
#else
    printf("token %d\n", token);
#endif

    /* No grammar runs here to act on a prefix or base declaration, so
     * follow its keyword, name and URI tokens and declare it.  A
     * prefixed name whose prefix was never declared still fails the
     * scan. */
    if(token == PREFIX || token == SPARQL_PREFIX ||
       token == BASE || token == SPARQL_BASE) {
      /* a name still waiting for its URI belongs to no declaration */
      if(prefix) {
        RAPTOR_FREE(char*, prefix);
        prefix = NULL;
      }
      directive_state = (token == PREFIX || token == SPARQL_PREFIX) ? 1 : 3;
    } else if(directive_state == 1 && token == IDENTIFIER) {
      /* the name is kept until the URI arrives */
      prefix = lval.string;
      lval.string = NULL;
      directive_state = 2;
    } else {
      if(directive_state == 2 && token == URI_LITERAL) {
        size_t prefix_len = strlen((const char*)prefix);

        if(prefix_len && prefix[prefix_len - 1] == ':')
          prefix[--prefix_len] = '\0';
        if(raptor_namespaces_start_namespace_full(&turtle_parser.namespaces,
                                                  prefix_len ? prefix : NULL,
                                                  raptor_uri_as_string(lval.uri),
                                                  0)) {
          fprintf(stderr, "%s: Failed to declare prefix\n", argv[0]);
          rdf_parser.failed = 1;
        }
      } else if(directive_state == 3 && token == URI_LITERAL) {
        /* the scanner resolves the URIs that follow against this one */
        raptor_free_uri(rdf_parser.base_uri);
        rdf_parser.base_uri = raptor_uri_copy(lval.uri);
      }
      if(prefix) {
        RAPTOR_FREE(char*, prefix);
        prefix = NULL;
      }
      directive_state = 0;
    }

    turtle_token_free(world, token, &lval);
    if(!token || token == EOF || token == ERROR_TOKEN)
      break;
  }

  if(prefix)
    RAPTOR_FREE(char*, prefix);

  /* A failed token ends the loop with token 0, as the end of input does,
   * and can leave a long literal unfinished. */
  if(turtle_parser.sb)
    raptor_free_stringbuffer(turtle_parser.sb);

  if(buf)
    RAPTOR_FREE(char*, buf);
  
  yylex_destroy(scanner);

  fsp_destroy(fsp_ctx);

  raptor_namespaces_clear(&turtle_parser.namespaces);
  
  raptor_free_uri(rdf_parser.base_uri);

  RAPTOR_FREE(char*, turtle_string);

  raptor_free_world(world);


  if(token == ERROR_TOKEN || rdf_parser.failed || turtle_parser.error_count)
    return 1;
 
  return 0;
}
#endif
