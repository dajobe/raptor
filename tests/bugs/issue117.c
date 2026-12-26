/* -*- Mode: c; c-basic-offset: 2 -*-
 *
 * issue117.c - XMP packet syntax and repeated properties.
 */

#include <stdio.h>
#include <string.h>
#include "raptor2.h"

#define EX "http://example.org/"
#define DC "http://purl.org/dc/elements/1.1/"
#define RDF "http://www.w3.org/1999/02/22-rdf-syntax-ns#"
#define TYPE RDF "type"
#define U(s) ((const unsigned char*)(s))

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

typedef struct {
  int count;
  char message[256];
  int warnings;
} error_log;

static void
count_errors(void* data, raptor_log_message* message)
{
  error_log* errors = (error_log*)data;
  if(message->level == RAPTOR_LOG_LEVEL_WARN)
    errors->warnings++;
  if(message->level >= RAPTOR_LOG_LEVEL_ERROR) {
    errors->count++;
    raptor_snprintf(errors->message, sizeof(errors->message), "%s", message->text);
  }
}

static int
add_from(raptor_world* world, raptor_serializer* serializer, const char* subject,
         const char* predicate, const char* value, const char* lang)
{
  raptor_statement st;
  int rc = 1;

  raptor_statement_init(&st, world);
  if(!strncmp(subject, "_:", 2))
    st.subject = raptor_new_term_from_blank(world, U(subject + 2));
  else
    st.subject = raptor_new_term_from_uri_string(world, U(subject));
  st.predicate = raptor_new_term_from_uri_string(world, U(predicate));
  if(!strncmp(value, "_:", 2))
    st.object = raptor_new_term_from_blank(world, U(value + 2));
  else if(*value == '<' || *value == '"')
    st.object = raptor_new_term_from_counted_string(world, U(value), 0);
  else if(!strcmp(predicate, TYPE) || !strcmp(predicate, EX "maker"))
    st.object = raptor_new_term_from_uri_string(world, U(value));
  else
    st.object = raptor_new_term_from_literal(world, U(value), NULL, U(lang));
  if(st.subject && st.predicate && st.object)
    rc = raptor_serializer_serialize_statement(serializer, &st);
  raptor_statement_clear(&st);
  return rc;
}

static int
check_abbrev(raptor_world* world, int* errors)
{
  raptor_serializer* s = raptor_new_serializer(world, "rdfxml-abbrev");
  void* buffer = NULL;
  int rc = 1;
  *errors = 0;
  if(s && !raptor_serializer_start_to_string(s, NULL, &buffer, NULL)) {
    rc = add_from(world, s, EX "a", EX "123", "bad predicate", NULL);
    rc |= add_from(world, s, EX "a", EX "p", "a-p", NULL);
    rc |= add_from(world, s, EX "b", TYPE, EX "123", NULL);
    rc |= add_from(world, s, EX "c", EX "p", "c-p", NULL);
    rc |= raptor_serializer_serialize_end(s);
    if(*errors != 2 || !buffer || !strstr((const char*)buffer, ">a-p<") ||
       !strstr((const char*)buffer, ">c-p<")) {
      fprintf(stderr, "Abbreviated RDF/XML did not recover from bad QNames\n");
      rc = 1;
    }
  }
  if(buffer)
    raptor_free_memory(buffer);
  if(s)
    raptor_free_serializer(s);
  return rc;
}

static int
add(raptor_world* world, raptor_serializer* serializer, const char* predicate,
    const char* value, const char* lang)
{
  return add_from(world, serializer, EX "doc", predicate, value, lang);
}

static int
once(const char* xml, const char* part)
{
  const char* match = strstr(xml, part);
  return match && !strstr(match + strlen(part), part);
}

static int
check_packet(raptor_world* world, raptor_serializer* serializer,
             raptor_uri* base)
{
  void* buffer = NULL;
  const char* xml;
  const char* def;
  const char* en;
  int rc;

  if(raptor_serializer_start_to_string(serializer, base, &buffer, NULL))
    return 1;
  rc = add(world, serializer, TYPE, EX "Article", NULL);
  rc |= add(world, serializer, TYPE, EX "Work", NULL);
  rc |= add(world, serializer, EX "maker", EX "author", NULL);
  rc |= add(world, serializer, DC "title", "Title", "en");
  rc |= add(world, serializer, DC "title", "Titre", "fr");
  rc |= add(world, serializer, DC "title", "Untitled", NULL);
  rc |= add(world, serializer, DC "subject", "one", NULL);
  rc |= add(world, serializer, DC "subject", "two", NULL);
  rc |= add(world, serializer, DC "subject", "three", NULL);
  rc |= add(world, serializer, DC "subject", "one", NULL);
  rc |= raptor_serializer_serialize_end(serializer);
  xml = buffer ? (const char*)buffer : "";
  def = strstr(xml, "<rdf:li xml:lang=\"x-default\">Untitled</rdf:li>");
  en = strstr(xml, "<rdf:li xml:lang=\"en\">Title</rdf:li>");
  if(rc || strstr(xml, "xml:base=") || !strstr(xml, "<rdf:Description") ||
     !once(xml, "rdf:about=\"\"") ||
     !once(xml, "<rdf:type") ||
     !strstr(xml, "rdf:resource=\"" EX "Article\"") ||
     !strstr(xml, "rdf:resource=\"" EX "Work\"") ||
     !strstr(xml, "rdf:resource=\"" EX "author\"") ||
     !once(xml, "<dc:subject") || !strstr(xml, "<rdf:Bag>") ||
     !once(xml, "<rdf:li>one</rdf:li>") ||
     !strstr(xml, "<rdf:li>two</rdf:li>") ||
     !strstr(xml, "<rdf:li>three</rdf:li>") ||
     !once(xml, "<dc:title") || !once(xml, "<rdf:Alt>") ||
     !def || !en || def > en ||
     !strstr(xml, "<rdf:li xml:lang=\"fr\">Titre</rdf:li>")) {
    fprintf(stderr, "Unexpected XMP packet\n%s\n", xml);
    rc = 1;
  }
  if(buffer)
    raptor_free_memory(buffer);
  return rc;
}

typedef struct {
  const char* subject;
  const char* predicate;
  const char* value;
  const char* language;
} triple;

typedef enum { PACKET, MULTIPLE_ROOTS, GRAPH_ERROR, PROPERTY_ERROR } graph_result;

typedef struct {
  const char* name;
  triple input[16];
  graph_result result;
  /* Ordered, unique XML fragments or a substring of the expected error. */
  const char* expected[8];
} graph_test;

static const graph_test graphs[] = {
  { "mapped property with a structured blank",
    { { EX "doc", DC "creator", "_:b", NULL },
      { "_:b", EX "name", "Ada", NULL } },
    PROPERTY_ERROR, { "Expected rdf:Seq for " DC "creator" } },
  { "non-member property on a container",
    { { EX "doc", DC "subject", "_:b", NULL },
      { "_:b", TYPE, RDF "Bag", NULL },
      { "_:b", RDF "_1", "topic", NULL },
      { "_:b", EX "note", "extra", NULL } },
    PROPERTY_ERROR, { "not a membership property: " EX "note" } },
  { "invalid membership number",
    { { EX "doc", EX "custom", "_:b", NULL },
      { "_:b", TYPE, RDF "Seq", NULL },
      { "_:b", RDF "_01", "bad", NULL } },
    PROPERTY_ERROR, { "not a membership property: " RDF "_01" } },
  { "explicit default first",
    { { EX "doc", DC "description", "_:b", NULL },
      { "_:b", TYPE, RDF "Alt", NULL },
      { "_:b", RDF "_2", "Titre", "fr" },
      { "_:b", RDF "_1", "Default", "x-default" } },
    PACKET, { "<rdf:Alt>", "<rdf:li xml:lang=\"x-default\">Default</rdf:li>",
              "<rdf:li xml:lang=\"fr\">Titre</rdf:li>" } },
  { "generic alternatives preserve untagged values",
    { { EX "doc", EX "custom", "_:b", NULL },
      { "_:b", TYPE, RDF "Alt", NULL },
      { "_:b", RDF "_2", "second", NULL },
      { "_:b", RDF "_1", "first", NULL } },
    PACKET, { "<rdf:Alt>", "<rdf:li>first</rdf:li>", "<rdf:li>second</rdf:li>" } },
  { "URI language alternative",
    { { EX "doc", DC "title", "<" EX "topic>", NULL } },
    PROPERTY_ERROR, { "Unsupported XMP array value" } },
  { "typed language alternative",
    { { EX "doc", DC "title", "\"12\"^^<http://www.w3.org/2001/XMLSchema#integer>", NULL } },
    PROPERTY_ERROR, { "Unsupported XMP array value" } },
  { "nested types",
    { { EX "doc", EX "child", "_:b", NULL },
      { "_:b", TYPE, EX "A", NULL },
      { "_:b", TYPE, EX "B", NULL },
      { "_:b", TYPE, EX "C", NULL } },
    PACKET, { "<ex:A", "<rdf:type", "<rdf:Bag>", EX "B", EX "C" } },
  { "nested structures",
    { { EX "doc", EX "child", "_:a", NULL },
      { "_:a", EX "child", "_:b", NULL },
      { "_:b", EX "name", "nested", NULL } },
    PACKET, { "<ex:name>nested</ex:name>" } },
  { "URI and typed bag members",
    { { EX "doc", DC "subject", "<" EX "topic>", NULL },
      { EX "doc", DC "subject", "\"12\"^^<http://www.w3.org/2001/XMLSchema#integer>", NULL } },
    PACKET, { "<rdf:Bag>", "rdf:resource=\"" EX "topic\"",
              "rdf:datatype=\"http://www.w3.org/2001/XMLSchema#integer\">12<" } },
  { "empty graph", { { NULL, NULL, NULL, NULL } },
    PACKET, { "<?xpacket begin", "<rdf:RDF", "<?xpacket end" } },
  { "numeric sequence order",
    { { EX "doc", DC "creator", "_:b", NULL },
      { "_:b", TYPE, RDF "Seq", NULL },
      { "_:b", TYPE, RDF "Seq", NULL },
      { "_:b", RDF "_10", "last", NULL },
      { "_:b", RDF "_9", "nine", NULL },
      { "_:b", RDF "_8", "eight", NULL },
      { "_:b", RDF "_7", "seven", NULL },
      { "_:b", RDF "_6", "six", NULL },
      { "_:b", RDF "_5", "five", NULL },
      { "_:b", RDF "_4", "four", NULL },
      { "_:b", RDF "_3", "three", NULL },
      { "_:b", RDF "_2", "Anna", NULL },
      { "_:b", RDF "_1", "Zoe", NULL } },
    PACKET, { "<rdf:Seq>", "<rdf:li>Zoe</rdf:li>", "<rdf:li>Anna</rdf:li>",
      "<rdf:li>nine</rdf:li>", "<rdf:li>last</rdf:li>" } },
  { "explicit bag",
    { { EX "doc", DC "subject", "_:b", NULL },
      { "_:b", TYPE, RDF "Bag", NULL },
      { "_:b", RDF "_1", "topic", NULL } },
    PACKET, { "<rdf:Bag>", "<rdf:li>topic</rdf:li>" } },
  { "explicit language alternatives",
    { { EX "doc", DC "title", "_:b", NULL },
      { "_:b", TYPE, RDF "Alt", NULL },
      { "_:b", RDF "_1", "Title", "en" },
      { "_:b", RDF "_2", "Titre", "fr" } },
    PACKET, { "<rdf:Alt>", "<rdf:li xml:lang=\"en\">Title</rdf:li>",
      "<rdf:li xml:lang=\"fr\">Titre</rdf:li>" } },
  { "duplicate alternative language",
    { { EX "doc", DC "title", "_:b", NULL },
      { "_:b", TYPE, RDF "Alt", NULL },
      { "_:b", RDF "_1", "Title", "en" },
      { "_:b", RDF "_2", "Other", "EN" } },
    PROPERTY_ERROR, { "Duplicate XMP language" } },
  { "late default alternative",
    { { EX "doc", DC "title", "_:b", NULL },
      { "_:b", TYPE, RDF "Alt", NULL },
      { "_:b", RDF "_1", "Title", "en" },
      { "_:b", RDF "_2", "Other", "x-default" } },
    PROPERTY_ERROR, { "must put x-default first" } },
  { "untagged language alternative",
    { { EX "doc", DC "title", "_:b", NULL },
      { "_:b", TYPE, RDF "Alt", NULL },
      { "_:b", RDF "_1", "Title", NULL } },
    PROPERTY_ERROR, { "require tagged literals" } },
  { "wrong container for creator",
    { { EX "doc", DC "creator", "_:b", NULL },
      { "_:b", TYPE, RDF "Bag", NULL },
      { "_:b", RDF "_1", "Ada", NULL } },
    PROPERTY_ERROR, { "Expected rdf:Seq" } },
  { "missing first member",
    { { EX "doc", DC "creator", "_:b", NULL },
      { "_:b", TYPE, RDF "Seq", NULL },
      { "_:b", RDF "_2", "gap", NULL } },
    PROPERTY_ERROR, { "unique consecutive members" } },
  { "duplicate ordinal",
    { { EX "doc", EX "custom", "_:b", NULL },
      { "_:b", TYPE, RDF "Bag", NULL },
      { "_:b", RDF "_1", "first", NULL },
      { "_:b", RDF "_1", "other", NULL } },
    PROPERTY_ERROR, { "unique consecutive members" } },
  { "array with another type",
    { { EX "doc", EX "custom", "_:b", NULL },
      { "_:b", TYPE, RDF "Seq", NULL },
      { "_:b", TYPE, EX "A", NULL } },
    PROPERTY_ERROR, { "single container type" } },
  { "array as second type",
    { { EX "doc", EX "custom", "_:b", NULL },
      { "_:b", TYPE, EX "A", NULL },
      { "_:b", TYPE, RDF "Seq", NULL } },
    PROPERTY_ERROR, { "single container type" } },
  { "array among top-level types",
    { { EX "doc", TYPE, EX "A", NULL },
      { EX "doc", TYPE, RDF "Seq", NULL } },
    PROPERTY_ERROR, { "single container type" } },
  { "ordered scalar creator",
    { { EX "doc", DC "creator", "Ada", NULL } },
    PACKET, { "<dc:creator>", "<rdf:Seq>", "<rdf:li>Ada</rdf:li>" } },
  { "ordered scalar date",
    { { EX "doc", DC "date", "2026-12-19", NULL } },
    PACKET, { "<dc:date>", "<rdf:Seq>", "<rdf:li>2026-12-19</rdf:li>" } },
  { "unordered creators",
    { { EX "doc", DC "creator", "Ada", NULL },
      { EX "doc", DC "creator", "Charles", NULL } },
    PROPERTY_ERROR, { "Use an explicit rdf:Seq" } },
  { "unordered dates",
    { { EX "doc", DC "date", "2026-12-18", NULL },
      { EX "doc", DC "date", "2026-12-19", NULL } },
    PROPERTY_ERROR, { "Use an explicit rdf:Seq" } },
  { "duplicate languages",
    { { EX "doc", DC "title", "First", "en" },
      { EX "doc", DC "title", "Second", "EN" } },
    PROPERTY_ERROR, { "Duplicate XMP language" } },
  { "conflicting defaults",
    { { EX "doc", DC "rights", "First", NULL },
      { EX "doc", DC "rights", "Second", "x-default" } },
    PROPERTY_ERROR, { "Duplicate XMP language" } },
  { "multiple types on a blank root",
    { { "_:b", TYPE, EX "A", NULL },
      { "_:b", TYPE, EX "B", NULL } },
    PACKET, { "<rdf:type", "<rdf:Bag>", EX "A", EX "B" } },
  { "duplicate nested triples",
    { { EX "doc", EX "child", "_:b", NULL },
      { EX "doc", EX "child", "_:b", NULL },
      { "_:b", TYPE, EX "Article", NULL },
      { "_:b", TYPE, EX "Article", NULL },
      { "_:b", EX "name", "nested", NULL } },
    PACKET, { "<ex:Article", ">nested<" } },
  { "publisher bag",
    { { EX "doc", DC "publisher", "A", NULL },
      { EX "doc", DC "publisher", "B", NULL },
      { EX "doc", DC "publisher", "A", NULL } },
    PACKET, { "<dc:publisher>", "<rdf:Bag>", "<rdf:li>A</rdf:li>", "<rdf:li>B</rdf:li>" } },
  { "unknown repeated property",
    { { EX "doc", EX "custom", "first", NULL },
      { EX "doc", EX "custom", "second", NULL } },
    PROPERTY_ERROR, { "Cannot infer XMP array type" } },
  { "typed resource",
    { { EX "doc", TYPE, EX "Article", NULL } },
    PACKET, { "<rdf:Description", "<rdf:type", EX "Article" } },
  { "two URI subjects",
    { { EX "doc", EX "p", "one", NULL },
      { EX "other", EX "q", "two", NULL } },
    MULTIPLE_ROOTS, { "rdf:about=\"" EX "doc\"", ">one<",
                      "rdf:about=\"" EX "other\"", ">two<" } },
  { "URI and blank roots",
    { { EX "doc", EX "p", "one", NULL },
      { "_:b", EX "q", "two", NULL } },
    MULTIPLE_ROOTS, { "rdf:about=\"" EX "doc\"", ">one<", ">two<" } },
  { "two blank roots",
    { { "_:a", EX "p", "one", NULL },
      { "_:b", EX "q", "two", NULL } },
    MULTIPLE_ROOTS, { ">one<", ">two<" } },
  { "shared blank",
    { { EX "doc", EX "p", "_:b", NULL },
      { EX "doc", EX "q", "_:b", NULL },
      { "_:b", EX "name", "shared", NULL } },
    GRAPH_ERROR, { "shared or cyclic blank nodes" } },
  { "cycle", { { "_:b", EX "child", "_:b", NULL } },
    GRAPH_ERROR, { "shared or cyclic blank nodes" } },
  { "missing blank", { { EX "doc", EX "p", "_:b", NULL } },
    GRAPH_ERROR, { "requiring rdf:nodeID" } },
  { "unsplittable predicate",
    { { EX "doc", EX "123", "bad", NULL } },
    PROPERTY_ERROR, { "Cannot split URI" } }
};

static int
check_graph(raptor_world* world, raptor_serializer* s, const graph_test* test,
            error_log* errors)
{
  void* buffer = NULL;
  const char* xml;
  size_t i;
  int rc = 0;
  int status;

  errors->count = 0;
  errors->warnings = 0;
  errors->message[0] = '\0';
  if(raptor_serializer_start_to_string(s, NULL, &buffer, NULL))
    return 1;
  for(i = 0; i < COUNT(test->input) && test->input[i].subject; i++) {
    const triple* t = &test->input[i];
    rc |= add_from(world, s, t->subject, t->predicate, t->value, t->language);
  }
  status = raptor_serializer_serialize_end(s);
  xml = buffer ? (const char*)buffer : "";
  if(test->result == GRAPH_ERROR || test->result == PROPERTY_ERROR) {
    rc |= !status || errors->count != 1 ||
          !strstr(errors->message, test->expected[0]);
    if(test->result == GRAPH_ERROR && *xml)
      rc = 1;
  } else {
    const char* pos = xml;
    rc |= status || errors->count || !buffer || strstr(xml, "rdf:nodeID") ||
          strstr(xml, "xml:base=");
    if(test->result == MULTIPLE_ROOTS)
      rc |= errors->warnings != 1 || strstr(xml, "rdf:about=\"\"") ||
            !once(xml, "<x:xmpmeta") || !once(xml, "</x:xmpmeta>");
    else
      rc |= errors->warnings != 0;
    for(i = 0; i < COUNT(test->expected) && test->expected[i]; i++) {
      const char* part = test->expected[i];
      pos = strstr(pos, part);
      if(!pos || !once(xml, part)) {
        rc = 1;
        break;
      }
      pos += strlen(part);
    }
  }
  if(rc)
    fprintf(stderr, "XMP graph failed (%s) %s\n%s\n", test->name,
            errors->message, xml);
  if(buffer)
    raptor_free_memory(buffer);
  return rc;
}

int
main(void)
{
  raptor_world* world = raptor_new_world();
  raptor_serializer* serializer;
  raptor_uri* base;
  raptor_uri* dc;
  error_log errors = { 0, "", 0 };
  int rc = 1;

  if(!world || raptor_world_open(world))
    return 1;
  raptor_world_set_log_handler(world, &errors, count_errors);
  serializer = raptor_new_serializer(world, "rdfxml-xmp");
  base = raptor_new_uri(world, U(EX));
  dc = raptor_new_uri(world, U(DC));
  if(serializer && base && dc &&
     !raptor_serializer_set_namespace(serializer, dc, U("dc")) &&
     !raptor_serializer_set_namespace(serializer, base, U("ex"))) {
    size_t i;
    rc = check_abbrev(world, &errors.count);
    for(i = 0; i < COUNT(graphs); i++)
      rc |= check_graph(world, serializer, &graphs[i], &errors);
    errors.count = 0;
    errors.warnings = 0;
    rc |= check_packet(world, serializer, base);
    rc |= errors.count || errors.warnings;
  }
  if(dc)
    raptor_free_uri(dc);
  if(base)
    raptor_free_uri(base);
  if(serializer)
    raptor_free_serializer(serializer);
  raptor_free_world(world);
  return rc;
}
