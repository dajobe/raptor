/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * grddl.c - Fault injection tests of the GRDDL parser
 *
 * Copyright (C) 2026, Dave Beckett https://www.dajobe.org/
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

/*
 * The parser returned success with statements missing when an allocation
 * failed in it or in a parser it runs for a link, profile, namespace or
 * transformation: https://github.com/dajobe/raptor/issues/175
 *
 * Such a failure must fail the parse.  A linked document, profile or
 * namespace that is missing or malformed is passed over as before.
 *
 * The tests write the documents that they refer to as files in the
 * current directory, remove them after, and use no network.
 */

#include "faults.h"

/* These tests need the GRDDL parser, and the RDF/XML and N-Triples parsers
 * for what it finds.  A build without them has the empty table at the end
 * of this file. */
#if defined(RAPTOR_PARSER_GRDDL) && defined(RAPTOR_PARSER_RDFXML) && \
    defined(RAPTOR_PARSER_NTRIPLES)

/* For the content type handler, which only an HTTP response calls */
#include "raptor_internal.h"


#define RDF_START \
  "<rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'" \
  " xmlns:v='http://www.w3.org/2003/g/data-view#'>"
#define RDF_ONE(name) \
  "<rdf:Description rdf:about='http://example.org/" name "'>" \
  "<rdf:value>" name "</rdf:value></rdf:Description>"
#define XSL_START(method) \
  "<xsl:stylesheet version='1.0'" \
  " xmlns:xsl='http://www.w3.org/1999/XSL/Transform'>" \
  "<xsl:output method='" method "'/><xsl:template match='/'>"
#define XSL_END "</xsl:template></xsl:stylesheet>"
#define HTML_START "<html xmlns='http://www.w3.org/1999/xhtml'"
#define VIEW " xmlns:v='http://www.w3.org/2003/g/data-view#'"
#define LINK(name) "<link type='application/rdf+xml' href='" FILE_NAME(name) "'/>"

/* An @ in a name or a document is replaced with the number of the set of
 * files, so that programs run at the same time each have their own */
#define FILE_NAME(name) "raptor_faults_grddl.@." name

static const struct {
  const char* name;
  const char* text;
} files[] = {
  { FILE_NAME("one.rdf"), RDF_START RDF_ONE("one") "</rdf:RDF>" },
  { FILE_NAME("two.nt"),
    "<http://example.org/two> <http://example.org/p> \"two\" .\n" },
  { FILE_NAME("mixed.nt"),
    "bad line\n<http://example.org/ok> <http://example.org/p> \"ok\" .\n" },
  { FILE_NAME("bad.rdf"), RDF_START RDF_ONE("bad") "</wrong>" },
  { FILE_NAME("mixed.rdf"), RDF_START
    "<rdf:Description rdf:about='http://example.org/s'><bad/>"
    "</rdf:Description>" RDF_ONE("ok") "</rdf:RDF>" },
  { FILE_NAME("unknown"), "nothing that a parser recognises" },
  /* Transformations that give RDF/XML, RDFa and N-Triples. */
#ifdef RAPTOR_PARSER_RDFA
  { FILE_NAME("html.xsl"),
    XSL_START("html") HTML_START "><body about='http://example.org/s'>"
    "<span property='http://example.org/p'>html</span></body></html>" XSL_END },
#endif
  { FILE_NAME("xml.xsl"),
    XSL_START("xml") RDF_START RDF_ONE("xml") "</rdf:RDF>" XSL_END },
  { FILE_NAME("text.xsl"),
    XSL_START("text") "&lt;http://example.org/text> "
    "&lt;http://example.org/p> \"text\" .\n" XSL_END },
  { FILE_NAME("bad.xsl"), XSL_START("xml") "<xsl:value-of/>" XSL_END },
  /* These name the transformation of the documents that refer to them */
  { FILE_NAME("profile.rdf"),
    RDF_START "<rdf:Description rdf:about=''><v:profileTransformation"
    " rdf:resource='" FILE_NAME("xml.xsl") "'/></rdf:Description></rdf:RDF>" },
  { FILE_NAME("ns.rdf"),
    RDF_START "<rdf:Description rdf:about=''><v:namespaceTransformation"
    " rdf:resource='" FILE_NAME("xml.xsl") "'/></rdf:Description></rdf:RDF>" },
  { NULL, NULL }
};

#define MAX_TEXT 1000

static int file_set;

static void
fill_in(char* to, const char* from)
{
  for(; *from; from++) {
    if(*from == '@')
      to += sprintf(to, "%d", file_set);
    else
      *to++ = *from;
  }
  *to = '\0';
}

static void
remove_files(void)
{
  char name[80];
  int i;
  for(i = 0; files[i].name; i++) {
    fill_in(name, files[i].name);
    remove(name);
  }
}

/* The file that is created first reserves the number for the others.
 * That is exclusive, so a file that is already there is never replaced. */
static int
write_files(void)
{
  char name[80];
  char text[MAX_TEXT];
  int i;
  for(file_set = 0; file_set < 100; file_set++) {
    for(i = 0; files[i].name; i++) {
      FILE* fh;
      int failed;
      fill_in(name, files[i].name);
      fh = fopen(name, i ? "w" : "wx");
      if(!fh)
        break;
      fill_in(text, files[i].text);
      failed = fputs(text, fh) < 0;
      if(fclose(fh) || failed)
        break;
    }
    if(!files[i].name)
      return 0;
    if(i)
      remove_files();
  }
  fprintf(stderr, "No GRDDL files could be written\n");
  return 1;
}


/* What a parse delivers */
typedef struct {
  int statements;
  int starts;
  int ends;
  int arm_context;      /* Fail the libxml parser made after a statement */
} grddl_counts;

static void
count_grddl_statement(void* data, raptor_statement* statement)
{
  grddl_counts* counts = (grddl_counts*)data;
  counts->statements++;
  if(counts->arm_context) {
    counts->arm_context = 0;
    armed.context = 1;
  }
}

static void
count_grddl_marks(void* data, raptor_uri* graph, int flags)
{
  grddl_counts* counts = (grddl_counts*)data;
  if(flags & RAPTOR_GRAPH_MARK_START)
    counts->starts++;
  else
    counts->ends++;
}

static raptor_uri*
new_base(raptor_world* world)
{
  unsigned char* string;
  raptor_uri* uri;
  string = raptor_uri_filename_to_uri_string("raptor_faults_grddl.html");
  if(!string)
    return NULL;
  uri = raptor_new_uri(world, string);
  raptor_free_memory(string);
  return uri;
}

static raptor_parser*
new_grddl_parser(raptor_world* world, grddl_counts* counts)
{
  raptor_parser* parser = raptor_new_parser(world, "grddl");
  if(parser) {
    raptor_parser_set_option(parser, RAPTOR_OPTION_NO_NET, NULL, 1);
    raptor_parser_set_statement_handler(parser, counts, count_grddl_statement);
    raptor_parser_set_graph_mark_handler(parser, counts, count_grddl_marks);
  }
  return parser;
}

/* Send a document in two chunks: the first starts the graph, and nothing
 * else is done before the last.  Always send that one, as a caller that
 * does not look at the first result would. */
static int
parse_document(raptor_parser* parser, raptor_uri* base, const char* doc)
{
  char text[MAX_TEXT];
  size_t half;
  int rc;

  fill_in(text, doc);
  half = strlen(text) / 2;
  if(raptor_parser_parse_start(parser, base))
    return 1;
  rc = raptor_parser_parse_chunk(parser, (const unsigned char*)text, half, 0);
  if(raptor_parser_parse_chunk(parser, (const unsigned char*)text + half,
                               strlen(text) - half, 1))
    return 1;
  if(rc)
    fprintf(stderr, "GRDDL failure was lost at the last chunk\n");
  return rc ? -1 : 0;
}


/* Fail each allocation of parsing a document in turn.  The parse must
 * fail with nothing logged and end the graph that it started.  The same
 * parser must then read the whole document.
 *
 * With @diagnosed the document has errors that are passed over or only
 * warned of.  An allocation for the text of such a message loses no
 * statement, so then a parse may instead succeed with all of them. */
static int
sweep_grddl(raptor_world* world, const char* name, const char* doc,
            int statements, int diagnosed)
{
  raptor_uri* base = new_base(world);
  int failed = !base;
  int failures = 0;
  int index;

  if(write_files()) {
    if(base)
      raptor_free_uri(base);
    return 1;
  }

  /* The first pass, at index 0, has no failure */
  for(index = 0; !failed; index++) {
    grddl_counts counts = { 0, 0, 0, 0 };
    raptor_parser* parser = new_grddl_parser(world, &counts);
    int was_injected;
    int rc;

    if(!parser) {
      failed = 1;
      break;
    }
    reset_faults();
    remaining = index;
    rc = parse_document(parser, base, doc);
    remaining = 0;
    was_injected = injected;
    if(was_injected && rc) {
      failures++;
      failed = rc < 0 || counts.statements > statements;
    } else
      failed = rc || counts.statements != statements ||
               (was_injected && !diagnosed);
    if(failed || logs ||
       counts.starts != 1 || counts.ends != 1) {
      fprintf(stderr, "GRDDL %s allocation %d: rc %d injected %d logs %d %s "
              "statements %d of %d starts %d ends %d\n", name, index, rc,
              was_injected, logs, log_text, counts.statements, statements,
              counts.starts, counts.ends);
      failed = 1;
    }
    if(!failed && was_injected && rc) {
      memset(&counts, 0, sizeof(counts));
      reset_faults();
      rc = parse_document(parser, base, doc);
      if(rc || logs || counts.statements != statements ||
         counts.starts != 1 || counts.ends != 1) {
        fprintf(stderr, "GRDDL %s reuse after allocation %d: rc %d logs %d %s "
                "statements %d of %d starts %d ends %d\n", name, index, rc,
                logs, log_text, counts.statements, statements, counts.starts,
                counts.ends);
        failed = 1;
      }
    }
    raptor_free_parser(parser);
    if(index && !was_injected)
      break;
  }
  remove_files();
  raptor_free_uri(base);
  return failed || !failures;
}


static int
test_new_parser(raptor_world* world)
{
  int index;
  for(index = 1; ; index++) {
    raptor_parser* parser;
    int was_injected;

    reset_faults();
    remaining = index;
    parser = raptor_new_parser(world, "grddl");
    was_injected = injected;
    remaining = 0;
    if(parser)
      raptor_free_parser(parser);
    if((parser == NULL) != was_injected || logs) {
      fprintf(stderr, "GRDDL constructor allocation %d gave %s, logs %d\n",
              index, parser ? "a parser" : "none", logs);
      return 1;
    }
    if(!was_injected)
      return index == 1;
  }
}


/* The parser is made again for each link */
static int
test_links(raptor_world* world)
{
  return sweep_grddl(world, "links",
                     HTML_START "><head><title>T</title>"
                     LINK("one.rdf") LINK("two.nt")
                     "</head><body/></html>", 2, 0);
}

/* Links to no file, to one that no parser knows and to one that is not
 * well-formed XML after its first statement */
static int
test_bad_links(raptor_world* world)
{
  return sweep_grddl(world, "bad links",
                     HTML_START "><head><title>T</title>"
                     LINK("missing.rdf") LINK("one.rdf") LINK("bad.rdf")
                     "</head><body/></html>", 2, 1) ||
         sweep_grddl(world, "recoverable error before a statement",
                     HTML_START "><head><title>T</title>"
                     LINK("mixed.nt")
                     "</head><body/></html>", 1, 1) ||
         sweep_grddl(world, "recoverable RDF/XML error before a statement",
                     HTML_START "><head><title>T</title>"
                     LINK("mixed.rdf")
                     "</head><body/></html>", 1, 1) ||
         sweep_grddl(world, "unknown link",
                     HTML_START "><head><title>T</title>"
                     LINK("one.rdf") LINK("unknown")
                     "</head><body/></html>", 1, 1);
}

static int
test_transforms(raptor_world* world)
{
  return sweep_grddl(world, "transforms",
                     HTML_START VIEW " v:transformation='"
                     FILE_NAME("xml.xsl") " " FILE_NAME("text.xsl")
                     "'><head><title>T</title></head><body/></html>", 2, 0);
}

#ifdef RAPTOR_PARSER_RDFA
static int
test_html_transform(raptor_world* world)
{
  return sweep_grddl(world, "html-transform",
                     HTML_START VIEW " v:transformation='" FILE_NAME("html.xsl")
                     "'><head><title>T</title></head><body/></html>", 1, 0);
}
#endif

/* One transformation is named by the document and one by its profile */
static int
test_profile(raptor_world* world)
{
  return sweep_grddl(world, "profile",
                     HTML_START "><head profile='"
                     "http://www.w3.org/2003/g/data-view "
                     FILE_NAME("profile.rdf") "'><title>T</title>"
                     "<link rel='transformation' href='" FILE_NAME("text.xsl")
                     "'/></head><body/></html>", 2, 0);
}

/* libxml warns that the namespace URI is relative */
static int
test_namespace(raptor_world* world)
{
  return sweep_grddl(world, "namespace",
                     "<doc xmlns='" FILE_NAME("ns.rdf") "'/>", 1, 1);
}

static int
test_rdf_root(raptor_world* world)
{
  return sweep_grddl(world, "RDF/XML root",
                     RDF_START RDF_ONE("root") "</rdf:RDF>", 1, 0);
}

/* This is only read as HTML.  The transformation for the microformat is on
 * the network, which is not allowed, so there is a warning. */
static int
test_tag_soup(raptor_world* world)
{
  return sweep_grddl(world, "tag soup",
                     "<html><head><title>T</title><body>"
                     "<p class='vcard'>one<br>two</html>", 0, 1);
}


/* Parse with a fault armed that is not one of the counted allocations */
static int
check_libxml_fault(raptor_world* world, const char* name, const char* doc,
                   int* trigger, int arm_context, int statements)
{
  grddl_counts counts = { 0, 0, 0, 0 };
  raptor_uri* base = new_base(world);
  raptor_parser* parser = new_grddl_parser(world, &counts);
  int failed = 1;

  if(!write_files()) {
    if(base && parser) {
      int rc;
      reset_faults();
      counts.arm_context = arm_context;
      if(trigger)
        *trigger = 1;
      rc = parse_document(parser, base, doc);
      failed = rc != 1 || !injected || logs ||
               counts.statements != statements ||
               counts.starts != 1 || counts.ends != 1;
      if(failed)
        fprintf(stderr, "GRDDL %s: rc %d injected %d logs %d %s statements %d "
                "starts %d ends %d\n", name, rc, injected, logs, log_text,
                counts.statements, counts.starts, counts.ends);
    }
    remove_files();
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}

/* When libxml has no memory to read the document as XML, it must not be
 * read as HTML instead.  The last fault is for the second stylesheet,
 * after the statement of the first. */
static int
test_libxml_memory(raptor_world* world)
{
  static const char doc[] =
    HTML_START VIEW " v:transformation='" FILE_NAME("xml.xsl") " "
    FILE_NAME("text.xsl") "'><head><title>T</title></head><body/></html>";

  return check_libxml_fault(world, "document context", doc, &armed.context,
                            0, 0) ||
         check_libxml_fault(world, "document chunk", doc, &armed.chunk,
                            0, 0) ||
         check_libxml_fault(world, "stylesheet context", doc, NULL, 1, 1);
}


/* A stylesheet that is wrong still fails the parse with an error */
static int
test_bad_transform(raptor_world* world)
{
  grddl_counts counts = { 0, 0, 0, 0 };
  raptor_uri* base = new_base(world);
  raptor_parser* parser = new_grddl_parser(world, &counts);
  int failed = 1;

  if(!write_files()) {
    if(base && parser) {
      reset_faults();
      failed = parse_document(parser, base,
                              HTML_START VIEW " v:transformation='"
                              FILE_NAME("bad.xsl") "'><head><title>T</title>"
                              "</head><body/></html>") != 1 ||
               !logs || strncmp(log_text, "Failed to parse stylesheet", 26) ||
               counts.starts != 1 || counts.ends != 1;
      if(failed)
        fprintf(stderr, "GRDDL bad stylesheet logs %d %s starts %d ends %d\n",
                logs, log_text, counts.starts, counts.ends);
    }
    remove_files();
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* An application that refuses a URI need not report it.  That must not be
 * taken for a lack of memory. */
static int
refuse_two(void* data, raptor_uri* uri)
{
  (*(int*)data)++;
  return strstr((const char*)raptor_uri_as_string(uri), "two.nt") != NULL;
}

static int
test_refused_link(raptor_world* world)
{
  grddl_counts counts = { 0, 0, 0, 0 };
  raptor_uri* base = new_base(world);
  raptor_parser* parser = new_grddl_parser(world, &counts);
  int asked = 0;
  int failed = 1;

  if(!write_files()) {
    if(base && parser) {
      reset_faults();
      raptor_parser_set_uri_filter(parser, refuse_two, &asked);
      failed = parse_document(parser, base,
                              HTML_START "><head><title>T</title>"
                              LINK("two.nt") LINK("one.rdf")
                              "</head><body/></html>") ||
               logs || asked < 2 || counts.statements != 1;
      if(failed)
        fprintf(stderr, "GRDDL refused link logs %d %s asked %d "
                "statements %d\n", logs, log_text, asked, counts.statements);
    }
    remove_files();
  }
  if(parser)
    raptor_free_parser(parser);
  if(base)
    raptor_free_uri(base);
  return failed;
}


/* The content type decides how a document is read, so it is needed.  The
 * guess parser is given it for links, but need not be in the build. */
static int
test_content_type(raptor_world* world)
{
  static const char* const names[] = { "grddl", "guess", NULL };
  static const char doc[] = RDF_START RDF_ONE("type") "</rdf:RDF>";
  raptor_uri* base = new_base(world);
  int failed = !base;
  int i;

  for(i = 0; names[i] && !failed; i++) {
    grddl_counts counts = { 0, 0, 0, 0 };
    raptor_parser* parser;
    int pass;

    if(!raptor_world_is_parser_name(world, names[i]))
      continue;
    parser = raptor_new_parser(world, names[i]);
    if(!parser) {
      failed = 1;
      break;
    }
    raptor_parser_set_statement_handler(parser, &counts,
                                        count_grddl_statement);
    /* The parser is used again after the failure */
    for(pass = 0; pass < 2 && !failed; pass++) {
      int rc;
      reset_faults();
      failed = raptor_parser_parse_start(parser, base);
      remaining = !pass;
      parser->factory->content_type_handler(parser, "application/rdf+xml");
      remaining = 0;
      rc = raptor_parser_parse_chunk(parser, (const unsigned char*)doc,
                                     sizeof(doc) - 1, 1);
      failed = failed || !!rc != injected || injected != !pass || logs ||
               counts.statements != pass;
      if(failed)
        fprintf(stderr, "%s content type pass %d: rc %d injected %d logs %d "
                "statements %d\n", names[i], pass, rc, injected, logs,
                counts.statements);
    }
    raptor_free_parser(parser);
  }
  if(base)
    raptor_free_uri(base);
  return failed;
}


const fault_test tests_grddl[] = {
  { "new-parser", test_new_parser },
  { "links", test_links },
  { "bad-links", test_bad_links },
  { "transforms", test_transforms },
#ifdef RAPTOR_PARSER_RDFA
  { "html-transform", test_html_transform },
#endif
  { "profile", test_profile },
  { "namespace", test_namespace },
  { "rdf-root", test_rdf_root },
  { "tag-soup", test_tag_soup },
  { "libxml-memory", test_libxml_memory },
  { "bad-transform", test_bad_transform },
  { "refused-link", test_refused_link },
  { "content-type", test_content_type },
  TEST_END
};

#else

const fault_test tests_grddl[] = {
  TEST_END
};

#endif
