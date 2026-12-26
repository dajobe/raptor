/**
 * Copyright 2008-2011 Digital Bazaar, Inc.
 *
 * This file is part of librdfa.
 *
 * librdfa is Free Software, and can be licensed under any of the
 * following three licenses:
 *
 *   1. GNU Lesser General Public License (LGPL) V2.1 or any
 *      newer version
 *   2. GNU General Public License (GPL) V2 or any newer version
 *   3. Apache License, V2.0 or any newer version
 *
 * You may not use this file except in compliance with at least one of
 * the above three licenses.
 *
 * See LICENSE-* at the top of this software distribution for more
 * information regarding the details of each license.
 *
 * The librdfa library is the Fastest RDFa Parser in the Universe. It is
 * a stream parser, meaning that it takes an XML data as input and spits
 * out RDF triples as it comes across them in the stream. Due to this
 * processing approach, librdfa has a very, very small memory footprint.
 * It is also very fast and can operate on hundreds of gigabytes of XML
 * data without breaking a sweat.
 *
 * Usage:
 *
 *    rdfacontext* context = rdfa_create_context(BASE_URI);
 *    context->callback_data = your_user_data;
 *    rdfa_set_default_graph_triple_handler(context, &default_graph_triple);
 *    rdfa_set_processor_graph_triple_handler(context, &processor_graph_triple);
 *    rdfa_set_buffer_filler(context, &fill_buffer);
 *    rdfa_parse(context);
 *    rdfa_free_context(context);
 *
 * @author Manu Sporny
 */
#ifdef HAVE_CONFIG_H
#  include <config.h>
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef HAVE_STRINGS_H
#  include <strings.h>
#endif
#include <ctype.h>
#include <libxml/SAX2.h>
#include "rdfa_utils.h"
#include "rdfa.h"
#include "strtok_r.h"

#define READ_BUFFER_SIZE 4096
#define RDFA_DOCTYPE_STRING_LENGTH 103

/**
 * Read the head of the XHTML document and determines the base IRI for
 * the document.
 *
 * @param context the current working context.
 * @param working_buffer the current working buffer.
 * @param wb_allocated the number of bytes that have been allocated to
 *                     the working buffer.
 *
 * @return the size of the data available in the working buffer.
 */
static size_t rdfa_init_base(
   rdfacontext* context, char** working_buffer, size_t* working_buffer_size,
   char* temp_buffer, size_t bytes_read)
{
   char* head_end = NULL;
   size_t offset = context->wb_position;
   size_t needed_size = 0;

   if((offset + bytes_read) > *working_buffer_size)
   {
      needed_size = (offset + bytes_read) - *working_buffer_size;
   }

   /* search for the end of <head>, stop if <head> was found */

   /* extend the working buffer size */
   if(needed_size > 0)
   {
      size_t temp_buffer_size = sizeof(char) * READ_BUFFER_SIZE;
      size_t new_buffer_size;
      char* new_buffer;

      if((size_t)needed_size > temp_buffer_size)
         temp_buffer_size += needed_size;

      new_buffer_size = *working_buffer_size + temp_buffer_size;
      /* +1 for NUL at end, to allow strstr() etc. to work */
      new_buffer = (char*)realloc(*working_buffer, new_buffer_size + 1);
      if(new_buffer == NULL)
      {
         /* the buffer is as it was, without the new data */
         rdfa_set_failed(context);
         return 0;
      }
      *working_buffer = new_buffer;
      *working_buffer_size = new_buffer_size;
   }

   /* append to the working buffer */
   memmove(*working_buffer + offset, temp_buffer, bytes_read);
   /* ensure the buffer is a NUL-terminated string */
   *(*working_buffer + offset + bytes_read) = '\0';

   /* Sniff the beginning of the document for any document information */
   if(strstr(*working_buffer, "-//W3C//DTD XHTML+RDFa 1.0//EN") != NULL)
   {
      context->host_language = HOST_LANGUAGE_XHTML1;
      context->rdfa_version = RDFA_VERSION_1_0;
   }
   else if(strstr(*working_buffer, "-//W3C//DTD XHTML+RDFa 1.1//EN") != NULL)
   {
      context->host_language = HOST_LANGUAGE_XHTML1;
      context->rdfa_version = RDFA_VERSION_1_1;
   }
   else if(strstr(*working_buffer, "<html") != NULL)
   {
      context->host_language = HOST_LANGUAGE_HTML;
      context->rdfa_version = RDFA_VERSION_1_1;
   }
   else
   {
      context->host_language = HOST_LANGUAGE_XML1;
      context->rdfa_version = RDFA_VERSION_1_1;
   }

#ifdef LIBRDFA_IN_RAPTOR
   if(context->raptor_rdfa_version == 10) {
      context->host_language = HOST_LANGUAGE_XHTML1;
      context->rdfa_version = RDFA_VERSION_1_0;
   } else if(context->raptor_rdfa_version == 11)
     context->rdfa_version = RDFA_VERSION_1_1;
#endif

   /* search for the end of </head> in */
   head_end = strstr(*working_buffer, "</head>");
   if(head_end == NULL)
      head_end = strstr(*working_buffer, "</HEAD>");

   context->wb_position += bytes_read;

   if(head_end == NULL)
      return bytes_read;

   /* if </head> was found, search for <base and extract the base URI */
   if(head_end != NULL)
   {
      char* base_start = strstr(*working_buffer, "<base ");
      char* href_start = NULL;
      if(base_start == NULL)
         base_start = strstr(*working_buffer, "<BASE ");
      if(base_start != NULL)
        href_start = strstr(base_start, "href=");
      
      if(href_start != NULL)
      {
         char sep = href_start[5];
         char* uri_start = href_start + 6;
         char* uri_end = strchr(uri_start, sep);

         if(uri_end != NULL)
         {
            if(*uri_start != sep)
            {
               size_t uri_size = uri_end - uri_start;
               char* temp_uri = (char*)malloc(sizeof(char) * uri_size + 1);
	       char* cleaned_base;
               if(temp_uri == NULL)
               {
                  rdfa_set_failed(context);
                  return bytes_read;
               }
               strncpy(temp_uri, uri_start, uri_size);
               temp_uri[uri_size] = '\0';

               /* TODO: This isn't in the processing rules, should it
                *       be? Setting current_object_resource will make
                *       sure that the BASE element is inherited by all
                *       subcontexts. */
	       cleaned_base = rdfa_iri_get_base(temp_uri);
               if(cleaned_base == NULL)
               {
                  /* keep the base that the context has, which it frees */
                  free(temp_uri);
                  rdfa_set_failed(context);
                  return bytes_read;
               }
               context->current_object_resource =
                  rdfa_replace_string(
                     context, context->current_object_resource, cleaned_base);

	       /* clean up the base context */
               context->base =
                  rdfa_replace_string(context, context->base, cleaned_base);
               free(cleaned_base);
               free(temp_uri);
            }
         }
      }
   }

   return bytes_read;
}

#ifdef LIBRDFA_IN_RAPTOR
static int
raptor_nspace_compare(const void *a, const void *b)
{
  raptor_namespace* ns_a=*(raptor_namespace**)a;
  raptor_namespace* ns_b=*(raptor_namespace**)b;
  if(!ns_a->prefix)
    return 1;
  else if(!ns_b->prefix)
    return -1;
  else
    return strcmp((const char*)ns_b->prefix, (const char*)ns_a->prefix);
}
#endif

#define SET_ENTITY(s) do { entity = (s); entity_length = sizeof(s) - 1; } while(0)

/* SAX supplies decoded text. Escape only the XML copy, never the plain
 * literal or markup already serialized by a child element. */
static void append_xml_value(rdfacontext* context, const char* value,
                             size_t length, int attribute)
{
   size_t start = 0;
   size_t i;
   for(i = 0; i < length; i++)
   {
      const char* entity = NULL;
      size_t entity_length = 0;
      switch(value[i])
      {
         case '&': SET_ENTITY("&amp;"); break;
         case '<': SET_ENTITY("&lt;"); break;
         case '>': if(!attribute) SET_ENTITY("&gt;"); break;
         case '\r': SET_ENTITY("&#xD;"); break;
         case '"': if(attribute) SET_ENTITY("&quot;"); break;
         case '\t': if(attribute) SET_ENTITY("&#x9;"); break;
         case '\n': if(attribute) SET_ENTITY("&#xA;"); break;
      }
      if(!entity)
         continue;

      if(i > start)
         context->xml_literal = rdfa_n_append_string(
            context, context->xml_literal, &context->xml_literal_size,
            value + start, i - start);
      context->xml_literal = rdfa_n_append_string(
         context, context->xml_literal, &context->xml_literal_size,
         entity, entity_length);
      start = i + 1;
   }
   if(length > start)
      context->xml_literal = rdfa_n_append_string(
         context, context->xml_literal, &context->xml_literal_size,
         value + start, length - start);
}

static void append_xml_attribute(rdfacontext* context, const char* name,
                                 const char* value)
{
   context->xml_literal = rdfa_n_append_string(
      context, context->xml_literal, &context->xml_literal_size, " ", 1);
   context->xml_literal = rdfa_n_append_string(
      context, context->xml_literal, &context->xml_literal_size, name,
      strlen(name));
   context->xml_literal = rdfa_n_append_string(
      context, context->xml_literal, &context->xml_literal_size, "=\"", 2);
   append_xml_value(context, value, strlen(value), 1);
   context->xml_literal = rdfa_n_append_string(
      context, context->xml_literal, &context->xml_literal_size, "\"", 1);
}

/* Escape counted SAX strings according to HTML fragment serialization.
 * Attribute values need not be NUL-terminated. */
static void html_escape(xmlBufferPtr out, const xmlChar* s, int len,
   int attribute, int encoded_amp)
{
   int i, start = 0;
   for(i = 0; i < len; i++)
   {
      const char* entity = NULL;
      int entity_length = 0;
      if(s[i] == '&')
         SET_ENTITY("&amp;");
      else if(s[i] == '<')
         SET_ENTITY("&lt;");
      else if(s[i] == '>')
         SET_ENTITY("&gt;");
      else if(attribute && s[i] == '"')
         SET_ENTITY("&quot;");
      else if(s[i] == 0xc2 && i + 1 < len && s[i + 1] == 0xa0)
         SET_ENTITY("&nbsp;");
      if(entity)
      {
         xmlBufferAdd(out, s + start, i - start);
         xmlBufferAdd(out, (const xmlChar*)entity, entity_length);
         if(s[i] == 0xc2)
            i++;
         /* Without entity substitution, libxml2 reports attribute
          * ampersands as the five bytes "&#38;". */
         else if(encoded_amp && len - i >= 5 && !memcmp(s + i, "&#38;", 5))
            i += 4;
         start = i + 1;
      }
   }
   xmlBufferAdd(out, s + start, len - start);
}

#undef SET_ENTITY

static int html_name_in(const char* name, const char* const* names)
{
   for(; *names; names++)
      if(!strcasecmp(name, *names))
         return 1;
   return 0;
}

/* Raptor supplies a qualified name, libxml2 a local name. HTML fragment
 * serialization uses the local name for HTML, SVG and MathML only. */
static void html_tag(xmlBufferPtr out, const char* name,
   const char* prefix, const char* uri)
{
   const char* colon = prefix ? strchr(name, ':') : NULL;
   const char* local = colon ? colon + 1 : name;
   if(prefix && uri && strcmp(uri, "http://www.w3.org/1999/xhtml") &&
      strcmp(uri, "http://www.w3.org/2000/svg") &&
      strcmp(uri, "http://www.w3.org/1998/Math/MathML"))
   {
      xmlBufferCCat(out, prefix);
      xmlBufferCCat(out, ":");
   }
   xmlBufferCCat(out, local);
}

static void html_attribute(xmlBufferPtr out, const char* prefix,
   const char* name, const char* value, int length, int encoded_amp)
{
   xmlBufferCCat(out, " ");
   if(prefix)
   {
      xmlBufferCCat(out, prefix);
      xmlBufferCCat(out, ":");
   }
   xmlBufferCCat(out, name);
   xmlBufferCCat(out, "=\"");
   html_escape(out, (const xmlChar*)value, length, 1, encoded_amp);
   xmlBufferCCat(out, "\"");
}

static void html_sax_attribute(xmlBufferPtr out, const char** attr, int encoded_amp)
{
   const char* prefix = attr[1];
   if(attr[2] && !strcmp(attr[2], "http://www.w3.org/1999/xlink"))
      prefix = "xlink";
   html_attribute(out, prefix, attr[0], attr[3], (int)(attr[4] - attr[3]),
      encoded_amp);
}

#ifdef LIBRDFA_IN_RAPTOR
/* Match SAX2's separate namespace list by emitting local declarations first.
 * Raptor consumes xml* attributes before passing on the ordinary attributes. */
static void html_raptor_attributes(rdfacontext* context, const char** attrs)
{
   const unsigned char** pairs = context->sax2->start_element_attributes;
   int declarations;
   for(declarations = 1; declarations >= 0; declarations--)
   {
      const unsigned char** pair;
      for(pair = pairs; pair && *pair; pair += 2)
      {
         const char* name = (const char*)pair[0];
         int is_decl = !strcmp(name, "xmlns") || !strncmp(name, "xmlns:", 6);
         if(declarations != is_decl)
            continue;
         if(!strncmp(name, "xml", 3))
            html_attribute(context->html_buffer, NULL, name,
               (const char*)pair[1], xmlStrlen(pair[1]), 0);
         else
         {
            html_sax_attribute(context->html_buffer, attrs, 0);
            attrs += 5;
         }
      }
   }
}
#endif

static void html_start(rdfacontext* context, const char* name,
   const char* prefix, const char* uri, int ns_count, const char** namespaces,
   int count, const char** attrs, int encoded_amp)
{
   static const char* const raw[] = {
      "script", "style", "xmp", "iframe", "noembed", "noframes", "plaintext", NULL
   };
   xmlBufferPtr out = context->html_buffer;
   const char* colon = prefix ? strchr(name, ':') : NULL;
   if(out)
   {
      xmlBufferCCat(out, "<");
      html_tag(out, name, prefix, uri);
#ifdef LIBRDFA_IN_RAPTOR
      (void)ns_count;
      (void)namespaces;
      (void)count;
      (void)encoded_amp;
      html_raptor_attributes(context, attrs);
#else
      for(; ns_count > 0; ns_count--, namespaces += 2)
      {
         const char* value = namespaces[1] ? namespaces[1] : "";
         html_attribute(out, namespaces[0] ? "xmlns" : NULL,
            namespaces[0] ? namespaces[0] : "xmlns", value,
            (int)strlen(value), encoded_amp);
      }
      for(; count > 0; count--, attrs += 5)
         html_sax_attribute(out, attrs, encoded_amp);
#endif
      xmlBufferCCat(out, ">");
   }

   if(context->property && context->property->num_items && context->datatype &&
      context->rdfa_version == RDFA_VERSION_1_1 &&
      context->host_language == HOST_LANGUAGE_HTML &&
      !strcmp(context->datatype, "http://www.w3.org/1999/02/22-rdf-syntax-ns#HTML"))
   {
      if(!out)
      {
         context->html_buffer = out = xmlBufferCreate();
         context->html_buffer_owner = out != NULL;
         if(out == NULL)
         {
            rdfa_set_failed(context);
         }
      }
      if(out)
      {
         context->html_property = 1;
         context->html_offset = xmlBufferLength(out);
      }
   }
   if(out && (!uri || !strcmp(uri, "http://www.w3.org/1999/xhtml")))
      context->html_raw_text = html_name_in(colon ? colon + 1 : name, raw);
}

#ifdef LIBRDFA_IN_RAPTOR
/* Stops the XML parser after an allocation has failed, so that it calls
 * no more handlers and does not report the input that it leaves unread
 * as an error.  Each handler does this as it returns, and not before:
 * stopping the XML parser can free what it passed to the handler. */
static void raptor_rdfa_stop_if_failed(rdfacontext* root)
{
   if(rdfa_has_failed(root) && root->sax2)
      raptor_sax2_parse_abort(root->sax2);
}
#endif

static void html_comment(void* user_data,
#ifdef LIBRDFA_IN_RAPTOR
   raptor_xml_element* element,
#endif
   const xmlChar* text)
{
   rdfalist* stack = (rdfalist*)((rdfacontext*)user_data)->context_stack;
   rdfacontext* context = (rdfacontext*)stack->items[stack->num_items - 1]->data;
#ifdef LIBRDFA_IN_RAPTOR
   rdfacontext* root = (rdfacontext*)user_data;
#endif
   if(rdfa_has_failed(context))
   {
#ifdef LIBRDFA_IN_RAPTOR
      raptor_rdfa_stop_if_failed(root);
#endif
      return;
   }
#ifdef LIBRDFA_IN_RAPTOR
   if(root->embedded && root->embedded->comment_handler)
      root->embedded->comment_handler(root->embedded->user_data, element, text);
#endif
   if(context->html_buffer)
   {
      xmlBufferCCat(context->html_buffer, "<!--");
      xmlBufferCat(context->html_buffer, text);
      xmlBufferCCat(context->html_buffer, "-->");
   }
#ifdef LIBRDFA_IN_RAPTOR
   raptor_rdfa_stop_if_failed(root);
#endif
}

/* Copy a counted SAX2 attribute or namespace value. Without entity
 * substitution libxml2 represents each ampersand as &#38;. Decode that
 * representation once, leaving any literal reference in the result alone. */
static char* copy_sax_value(const rdfacontext* root_context,
                            const char* input, size_t length)
{
   char* value = (char*)malloc(length + 1);
   if(!value)
      return NULL;
#ifdef LIBRDFA_IN_RAPTOR
   (void)root_context;
#else
   if(root_context->parser && !root_context->parser->replaceEntities)
   {
      size_t i = 0;
      size_t used = 0;
      while(i < length)
      {
         if(length - i >= 5 && !memcmp(input + i, "&#38;", 5))
         {
            value[used++] = '&';
            i += 5;
         }
         else
            value[used++] = input[i++];
      }
      value[used] = '\0';
      return value;
   }
#endif
   memcpy(value, input, length);
   value[length] = '\0';
   return value;
}

/**
 * Handles the start_element call
 */
static void start_element(void *parser_context, const char* name,
   const char* prefix, const char* URI, int nb_namespaces,
   const char** namespaces, int nb_attributes, int nb_defaulted,
   const char** attributes)
{
   rdfacontext* root_context = (rdfacontext*)parser_context;
   rdfalist* context_stack = (rdfalist*)root_context->context_stack;
   rdfacontext* context = rdfa_has_failed(root_context) ? NULL :
      rdfa_create_new_element_context(context_stack);
   char* xml_lang = NULL;
   const char* about_curie = NULL;
   char* about = NULL;
   const char* src_curie = NULL;
   char* src = NULL;
   const char* type_of_curie = NULL;
   rdfalist* type_of = NULL;
   const char* rel_curie = NULL;
   rdfalist* rel = NULL;
   const char* rev_curie = NULL;
   rdfalist* rev = NULL;
   const char* property_curie = NULL;
   rdfalist* property = NULL;
   const char* resource_curie = NULL;
   char* resource = NULL;
   const char* href_curie = NULL;
   char* href = NULL;
   char* content = NULL;
   char* datetime = NULL;
   int datatype_present = 0;
   char* datatype = NULL;
   int encoded_amp = 0;

#ifdef LIBRDFA_IN_RAPTOR
   int insert_namespaces = context && !context->xml_literal_namespaces_defined;
#else
   encoded_amp = root_context->parser && !root_context->parser->replaceEntities;
#endif

   /* Nothing is processed once an allocation has failed.  The contexts
    * of the open elements stay on the stack until it is freed. */
   if(context == NULL)
   {
      rdfa_set_failed(root_context);
      return;
   }

#ifdef LIBRDFA_IN_RAPTOR
   if(1) {
        raptor_parser* rdf_parser = (raptor_parser*)context->callback_data;
        /* SAX2 has already resolved xml:base against the enclosing scope.
         * Apply it before resolving even the implicit root about="". */
        if(URI && !strcmp(URI, "http://www.w3.org/2000/svg")) {
          raptor_xml_element* el = context->sax2->current_element;
          /* Cross non-SVG ancestors, but retain the HTML base when
           * there is no explicit xml:base anywhere in scope. */
          while(el && !el->base_uri)
            el = el->parent;
          if(el)
            context->base = rdfa_replace_string(context, context->base,
              (const char*)raptor_uri_as_string(el->base_uri));
        }
        raptor_sax2_update_document_locator(context->sax2,
                                            &rdf_parser->locator);
    }
#endif

   if(rdfa_push_item(
      root_context, context_stack, context, RDFALIST_FLAG_CONTEXT))
   {
      rdfa_free_context(context);
      return;
   }

   /* the stack owns the context from here on, and nothing else has been
    * allocated for the element yet */
   if(rdfa_has_failed(context))
   {
      return;
   }

#if defined(DEBUG) && DEBUG > 0
   if(1) {
      int i;

      /* dump all arguments sent to this callback */
      fprintf(stdout, "DEBUG: SAX.startElementNs(%s", (char *) name);
      if (prefix == NULL)
          fprintf(stdout, ", NULL");
      else
          fprintf(stdout, ", %s", (char *) prefix);
      if (URI == NULL)
          fprintf(stdout, ", NULL");
      else
          fprintf(stdout, ", '%s'", (char *) URI);
      fprintf(stdout, ", %d", nb_namespaces);

      /* dump all namespaces */
      if (namespaces != NULL) {
          for (i = 0;i < nb_namespaces * 2;i++) {
              fprintf(stdout, ", xmlns");
              if (namespaces[i] != NULL)
                  fprintf(stdout, ":%s", namespaces[i]);
              i++;
              fprintf(stdout, "='%s'", namespaces[i]);
          }
      }

      /* dump all attributes */
      fprintf(stdout, ", %d, %d", nb_attributes, nb_defaulted);
      if (attributes != NULL) {
          for (i = 0;i < nb_attributes * 5;i += 5) {
              if (attributes[i + 1] != NULL)
                  fprintf(
                     stdout, ", %s:%s='", attributes[i + 1], attributes[i]);
              else
                  fprintf(stdout, ", %s='", attributes[i]);
              fprintf(stdout, "%.4s...', %d", attributes[i + 3],
                      (int)(attributes[i + 4] - attributes[i + 3]));
          }
      }
      fprintf(stdout, ")\n");
   }
#endif

   /* start the XML Literal text */
   if(context->xml_literal == NULL)
   {
      context->xml_literal = rdfa_replace_string(
         context, context->xml_literal, "<");
      context->xml_literal_size = 1;
   }
   else
   {
      context->xml_literal = rdfa_n_append_string(
         context, context->xml_literal, &context->xml_literal_size, "<", 1);
   }
   context->xml_literal = rdfa_n_append_string(
      context, context->xml_literal, &context->xml_literal_size,
      name, strlen(name));

   if(!context->xml_literal_namespaces_defined)
   {
      /* append namespaces to XML Literal */
#ifdef LIBRDFA_IN_RAPTOR
      raptor_namespace_stack* nstack = &context->sax2->namespaces;
      raptor_namespace* ns;
      raptor_namespace** ns_list = NULL;
      size_t ns_size;
      const char* umap_key = NULL;
#else
      void** umap = context->uri_mappings;
      char* umap_key = NULL;
#endif
      void* umap_value = NULL;

      /* if the namespaces are not defined, then neither is the xml:lang */
      context->xml_literal_xml_lang_defined = 0;

#ifdef LIBRDFA_IN_RAPTOR
      ns_size = 0;
      ns_list = raptor_namespace_stack_to_array(nstack, &ns_size);
      if(ns_list == NULL)
      {
         /* an array of no namespaces can be NULL without having failed */
         if(nstack->size > 0)
         {
            rdfa_set_failed(context);
            return;
         }
         ns_size = 0;
      }
      else
      {
         qsort((void*)ns_list, ns_size, sizeof(raptor_namespace*),
               raptor_nspace_compare);
      }

      while(ns_size > 0)
#else
      while(*umap != NULL)
#endif
      {
         unsigned char insert_xmlns_definition = 1;
         const char* attr = NULL;

         /* get the next mapping to process */
#ifdef LIBRDFA_IN_RAPTOR
         ns=ns_list[--ns_size];

         umap_key = (const char*)raptor_namespace_get_prefix(ns);
         if(!umap_key)
           umap_key=(const char*)XMLNS_DEFAULT_MAPPING;
         /* a namespace with no URI, such as xmlns="", has no value */
         if(raptor_namespace_get_uri(ns))
           umap_value = (char*)raptor_uri_as_string(raptor_namespace_get_uri(ns));
         else
           umap_value = (char*)"";
#else
         rdfa_next_mapping(umap++, &umap_key, &umap_value);
         umap++;
#endif

         /* check to make sure that the namespace isn't already
          * defined in the current element. */
         if(attributes != NULL)
         {
            const char** attrs = attributes;
            while((*attrs != NULL) && insert_xmlns_definition)
            {
               attr = *attrs++;

               /* if the attribute is a umap_key, skip the definition
                * of the attribute. */
               if(strcmp(attr, umap_key) == 0)
               {
                  insert_xmlns_definition = 0;
               }
            }
         }

         /* if the namespace isn't already defined on the element,
          * copy it to the XML Literal string. */
         if(insert_xmlns_definition)
         {
            /* append the namespace attribute to the XML Literal */
            context->xml_literal = rdfa_n_append_string(
               context, context->xml_literal, &context->xml_literal_size,
               " xmlns", strlen(" xmlns"));

            /* check to see if we're dumping the standard XHTML namespace or
             * a user-defined XML namespace */
            if(strcmp(umap_key, XMLNS_DEFAULT_MAPPING) != 0)
            {
               context->xml_literal = rdfa_n_append_string(
                  context, context->xml_literal, &context->xml_literal_size,
                  ":", 1);
               context->xml_literal = rdfa_n_append_string(
                  context, context->xml_literal, &context->xml_literal_size,
                  umap_key, strlen(umap_key));
            }

            /* append the namespace value */
            context->xml_literal = rdfa_n_append_string(
               context, context->xml_literal, &context->xml_literal_size, "=\"",
               2);
            append_xml_value(context, (const char*)umap_value,
                             strlen((const char*)umap_value), 1);
            context->xml_literal = rdfa_n_append_string(
               context, context->xml_literal, &context->xml_literal_size, "\"",
               1);
         }

      } /* end while umap not NULL */
      context->xml_literal_namespaces_defined = 1;

#ifdef LIBRDFA_IN_RAPTOR
      if(ns_list)
        raptor_free_memory(ns_list);
#endif
   } /* end if namespaces inserted */

#ifdef LIBRDFA_IN_RAPTOR
   /* Capture the original qualified attributes before the other grammar
    * consumes them. Leave property and new_subject unset so end_element
    * only appends literal content to the enclosing context. */
   if(root_context->embedded_root)
   {
      const unsigned char** pair = context->sax2->start_element_attributes;
      for(; pair && *pair; pair += 2)
      {
         const char* attr = (const char*)pair[0];
         if(insert_namespaces &&
            (!strcmp(attr, "xmlns") || !strncmp(attr, "xmlns:", 6)))
            continue;
         append_xml_attribute(context, attr, (const char*)pair[1]);
         if(!strcmp(attr, "xml:lang"))
            context->xml_literal_xml_lang_defined = 1;
      }
      if(context->language && !context->xml_literal_xml_lang_defined &&
         !raptor_sax2_inscope_xml_language(context->sax2))
      {
         append_xml_attribute(context, "xml:lang", context->language);
         context->xml_literal_xml_lang_defined = 1;
      }
      context->xml_literal = rdfa_n_append_string(
         context, context->xml_literal, &context->xml_literal_size, ">", 1);
      html_start(context, name, prefix, URI, nb_namespaces, namespaces,
         nb_attributes, attributes, encoded_amp);
      return;
   }
#else
   /* 3. For backward compatibility, RDFa Processors should also permit the
    * definition of mappings via @xmlns. In this case, the value to be mapped
    * is set by the XML namespace prefix, and the value to map is the value of
    * the attribute - an IRI. (Note that prefix mapping via @xmlns is
    * deprecated, and may be removed in a future version of this
    * specification.) When xmlns is supported, such mappings must be processed
    * before processing any mappings from @prefix on the same element. */
   if(namespaces != NULL)
   {
      int ni;

      for(ni = 0; ni < nb_namespaces * 2; ni += 2)
      {
         const char* ns = namespaces[ni];
         const char* uri = namespaces[ni + 1] ? namespaces[ni + 1] : "";
         char* value = copy_sax_value(root_context, uri, strlen(uri));
         /* Regardless of how the mapping is declared, the value to be mapped
          * must be converted to lower case, and the IRI is not processed in
          * any way; in particular if it is a relative path it must not be
          * resolved against the current base. */
         char* lcns = NULL;
         if(!value)
         {
            rdfa_set_failed(context);
            break;
         }
         if(ns != NULL)
         {
            /* convert the namespace string to lowercase */
            unsigned int i;
            size_t ns_length = strlen(ns);
            lcns = (char*)malloc(ns_length + 1);
            if(lcns == NULL)
            {
               free(value);
               rdfa_set_failed(context);
               break;
            }
            for(i = 0; i <= ns_length; i++)
            {
               lcns[i] = tolower(ns[i]);
            }
         }

         /* update the URI mappings */
         rdfa_update_uri_mappings(context, lcns, value);
         free(value);

         if(lcns != NULL)
         {
            free(lcns);
         }
      }
   }
#endif

   /* detect the RDFa version of the document, if specified */
   if(attributes != NULL)
   {
      int ci;

      /* search for a version attribute */
      for(ci = 0; ci < nb_attributes * 5; ci += 5)
      {
         const char* attr;
         char* value;
         attr = attributes[ci];

         if(strcmp(attr, "version") == 0)
         {
            value = copy_sax_value(root_context, attributes[ci + 3],
               attributes[ci + 4] - attributes[ci + 3]);
            if(!value)
            {
               rdfa_set_failed(context);
               break;
            }
            if(strstr(value, "RDFa 1.0") != NULL)
            {
               context->rdfa_version = RDFA_VERSION_1_0;
            }
            else if(strstr(value, "RDFa 1.1") != NULL)
            {
               context->rdfa_version = RDFA_VERSION_1_1;
            }

            free(value);
         }
      }
   }

#ifdef LIBRDFA_IN_RAPTOR
   if(context->sax2) 
   {
       /* Raptor handles xml:lang itself but not 'lang' */
       xml_lang = (char*)raptor_sax2_inscope_xml_language(context->sax2);
       xml_lang = rdfa_replace_string(context, NULL, xml_lang);
   }
#endif

   if(rdfa_has_failed(context))
   {
      goto cleanup;
   }

   /* prepare all of the RDFa-specific attributes we are looking for.
    * scan all of the attributes for the RDFa-specific attributes */
   if(attributes != NULL)
   {
      int ci;

      if(context->rdfa_version == RDFA_VERSION_1_1)
      {
         /* process all vocab and prefix attributes */
         for(ci = 0; ci < nb_attributes * 5; ci += 5)
         {
            const char* attr;
            char* value;

            attr = attributes[ci];
            value = copy_sax_value(root_context, attributes[ci + 3],
               attributes[ci + 4] - attributes[ci + 3]);
            if(!value)
            {
               rdfa_set_failed(context);
               goto cleanup;
            }

            /* 2. Next the current element is examined for any change to the
             * default vocabulary via @vocab. */
            if(strcmp(attr, "vocab") == 0)
            {
               if(strlen(value) < 1)
               {
                  /* If the value is empty, then the local default vocabulary
                   * must be reset to the Host Language defined default
                   * (if any). */
                  free(context->default_vocabulary);
                  context->default_vocabulary = NULL;
               }
               else
               {
                  char* resolved_uri;
                  rdftriple* triple;

                  /* If @vocab is present and contains a value, the local
                   * default vocabulary is updated according to the
                   * section on CURIE and IRI Processing. */
                  resolved_uri = rdfa_resolve_uri(context, value);
                  context->default_vocabulary = rdfa_replace_string(
                     context, context->default_vocabulary, resolved_uri);

                  /* The value of @vocab is used to generate a triple */
                  triple = rdfa_create_triple(
                     context->base, "http://www.w3.org/ns/rdfa#usesVocabulary",
                     resolved_uri, RDF_TYPE_IRI, NULL, NULL);
                  rdfa_emit_triple(context, triple);

                  free(resolved_uri);
               }
            }
            else if(strcmp(attr, "prefix") == 0)
            {
               /* Mappings are defined via @prefix. */
               char* working_string = NULL;
               char* atprefix = NULL;
               char* iri = NULL;
               char* saveptr = NULL;

               working_string =
                  rdfa_replace_string(context, working_string, value);
               if(working_string == NULL)
               {
                  free(value);
                  goto cleanup;
               }

               /* Values in this attribute are evaluated from beginning to
                * end (e.g., left to right in typical documents). */
               atprefix = strtok_r(working_string, ":", &saveptr);
               while(atprefix != NULL)
               {
                  /* Some strtok_r implementations clear saveptr when the
                   * final token has no delimiter. */
                  iri = saveptr ? strtok_r(NULL, RDFA_WHITESPACE, &saveptr) : NULL;
                  if(!iri || !*iri)
                  {
#ifdef LIBRDFA_IN_RAPTOR
                     raptor_parser_warning((raptor_parser*)context->callback_data,
                        "Ignoring incomplete RDFa prefix mapping for %s", atprefix);
#endif
                     break;
                  }
                  rdfa_update_uri_mappings(context, atprefix, iri);

                  if(!saveptr)
                     break;
                  saveptr += strspn(saveptr, RDFA_WHITESPACE);

                  /* get the next prefix to process */
                  atprefix = strtok_r(NULL, ":", &saveptr);
               }

               free(working_string);
            }
            else if(strcmp(attr, "inlist") == 0)
            {
               context->inlist_present = 1;
            }
            free(value);
         }
      }

      /* resolve all of the other RDFa values */
      for(ci = 0; ci < nb_attributes * 5; ci += 5)
      {
         const char* attr;
         char* value;
         char* attrns;

         attr = attributes[ci];
         attrns = (char*)attributes[ci + 1];
         value = copy_sax_value(root_context, attributes[ci + 3],
            attributes[ci + 4] - attributes[ci + 3]);
         if(!value)
         {
            rdfa_set_failed(context);
            goto cleanup;
         }

         /* append the attribute-value pair to the XML literal */
         append_xml_attribute(context, attr, value);

         /* if xml:lang is defined, ensure that it is not overwritten */
         if(attrns != NULL && strcmp(attrns, "xml") == 0 &&
            strcmp(attr, "lang") == 0)
         {
            context->xml_literal_xml_lang_defined = 1;
         }

         /* process all of the RDFa attributes */
         if(strcmp(attr, "about") == 0)
         {
            about_curie = value;
            free(about);
            about = rdfa_resolve_curie(
               context, about_curie, CURIE_PARSE_ABOUT_RESOURCE);
         }
         else if(strcmp(attr, "src") == 0)
         {
            src_curie = value;
            free(src);
            src = rdfa_resolve_curie(context, src_curie, CURIE_PARSE_HREF_SRC);
         }
         else if(strcmp(attr, "typeof") == 0)
         {
            type_of_curie = value;
            rdfa_free_list(type_of);
            type_of = rdfa_resolve_curie_list(
               context, type_of_curie,
               CURIE_PARSE_INSTANCEOF_DATATYPE);
         }
         else if(strcmp(attr, "rel") == 0)
         {
            context->rel_present = 1;
            rel_curie = value;
            rdfa_free_list(rel);
            rel = rdfa_resolve_curie_list(
               context, rel_curie, CURIE_PARSE_RELREV);
         }
         else if(strcmp(attr, "rev") == 0)
         {
            context->rev_present = 1;
            rev_curie = value;
            rdfa_free_list(rev);
            rev = rdfa_resolve_curie_list(
               context, rev_curie, CURIE_PARSE_RELREV);
         }
         else if(strcmp(attr, "property") == 0)
         {
            property_curie = value;
            rdfa_free_list(property);
            property =
               rdfa_resolve_curie_list(
                  context, property_curie, CURIE_PARSE_PROPERTY);
         }
         else if(strcmp(attr, "resource") == 0)
         {
            resource_curie = value;
            free(resource);
            resource = rdfa_resolve_curie(
               context, resource_curie, CURIE_PARSE_ABOUT_RESOURCE);
         }
         else if(strcmp(attr, "href") == 0)
         {
            href_curie = value;
            free(href);
            href =
               rdfa_resolve_curie(context, href_curie, CURIE_PARSE_HREF_SRC);
         }
         else if(attrns == NULL && strcmp(attr, "content") == 0)
         {
            content = rdfa_replace_string(context, content, value);
         }
         else if(attrns == NULL && strcmp(attr, "datetime") == 0)
         {
            free(datetime);
            datetime = value;
            value = NULL;
         }
         else if(attrns == NULL && strcmp(attr, "datatype") == 0)
         {
            datatype_present = 1;

            if(strlen(value) == 0)
            {
               datatype = rdfa_replace_string(context, datatype, "");
            }
            else
            {
               free(datatype);
               datatype = rdfa_resolve_curie(context, value,
                  CURIE_PARSE_INSTANCEOF_DATATYPE);
            }
         }
         else if((attrns == NULL && strcmp(attr, "lang") == 0) ||
            (attrns != NULL && strcmp(attrns, "xml") == 0 &&
               strcmp(attr, "lang") == 0))
         {
            xml_lang = rdfa_replace_string(context, xml_lang, value);
         }

         free(value);

         /* an attribute that could not be resolved is not one that the
          * element does not have */
         if(rdfa_has_failed(context))
         {
            goto cleanup;
         }
      }
   }

   /* The root element has an implicit @about declaration */
   if(context->depth == 1 && about == NULL && resource == NULL &&
      href == NULL && src == NULL)
   {
      about_curie = "";
      about = rdfa_resolve_curie(
         context, about_curie, CURIE_PARSE_ABOUT_RESOURCE);
   }

   /* The HEAD and BODY element in XHTML and HTML has an implicit
    * about="" on it.
    */
   if(about == NULL && resource == NULL && href == NULL && src == NULL &&
      (context->parent_subject == NULL || type_of != NULL) &&
      ((context->host_language == HOST_LANGUAGE_XHTML1 ||
      context->host_language == HOST_LANGUAGE_HTML) &&
      (strcasecmp(name, "head") == 0 || strcasecmp(name, "body") == 0)))
   {
      about_curie = "";
      about = rdfa_resolve_curie(
         context, about_curie, CURIE_PARSE_ABOUT_RESOURCE);
   }

   /* check to see if we should append an xml:lang to the XML Literal
    * if one is defined in the context and does not exist on the
    * element. */
   if((xml_lang == NULL) && (context->language != NULL) &&
      !context->xml_literal_xml_lang_defined)
   {
      context->xml_literal = rdfa_n_append_string(
         context, context->xml_literal, &context->xml_literal_size,
         " xml:lang=\"", strlen(" xml:lang=\""));
      append_xml_value(context, context->language, strlen(context->language), 1);
      context->xml_literal = rdfa_n_append_string(
         context, context->xml_literal, &context->xml_literal_size, "\"", 1);

      /* ensure that the lang isn't set in a subtree (unless it's overwritten) */
      context->xml_literal_xml_lang_defined = 1;
   }

   /* A '>' inside an attribute is not the end of the start tag. */
   context->xml_literal = rdfa_n_append_string(
      context, context->xml_literal, &context->xml_literal_size, ">", 1);
   context->xml_literal_content_start = context->xml_literal_size;

   /* 3. The [current element] is also parsed for any language
    *    information, and [language] is set in the [current
    *    evaluation context]; */
   rdfa_update_language(context, xml_lang);

   if(rdfa_has_failed(context))
   {
      goto cleanup;
   }

   /***************** FOR DEBUGGING PURPOSES ONLY ******************/
#if defined(DEBUG) && DEBUG > 0
      printf("DEBUG: depth = %u\n", context->depth);
      if(about != NULL)
      {
         printf("DEBUG: @about = %s\n", about);
      }
      if(src != NULL)
      {
         printf("DEBUG: @src = %s\n", src);
      }
      if(type_of != NULL)
      {
         printf("DEBUG: @type_of = ");
         rdfa_print_list(type_of);
      }
      if(context->inlist_present)
      {
         printf("DEBUG: @inlist = true\n");
      }
      if(rel != NULL)
      {
         printf("DEBUG: @rel = ");
         rdfa_print_list(rel);
      }
      if(rev != NULL)
      {
         printf("DEBUG: @rev = ");
         rdfa_print_list(rev);
      }
      if(property != NULL)
      {
         printf("DEBUG: @property = ");
         rdfa_print_list(property);
      }
      if(resource != NULL)
      {
         printf("DEBUG: @resource = %s\n", resource);
      }
      if(href != NULL)
      {
         printf("DEBUG: @href = %s\n", href);
      }
      if(content != NULL)
      {
         printf("DEBUG: @content = %s\n", content);
      }
      if(datatype != NULL)
      {
         printf("DEBUG: @datatype = %s\n", datatype);
      }
      if(xml_lang != NULL)
      {
         printf("DEBUG: @xml:lang = %s\n", xml_lang);
      }
#endif

   /* TODO: This isn't part of the processing model, it needs to be
    * included and is a correction for the last item in step #4. */
   if((about == NULL) && (src == NULL) && (type_of == NULL) &&
      (rel == NULL) && (rev == NULL) && (property == NULL) &&
      (resource == NULL) && (href == NULL) &&
      (context->default_vocabulary == NULL) && (prefix == NULL))
   {
      context->skip_element = 1;
   }

   if((rel == NULL) && (rev == NULL))
   {
      if(context->rdfa_version == RDFA_VERSION_1_0)
      {
         /* 4. If the [current element] contains no valid @rel or @rev
          * URI, obtained according to the section on CURIE and URI
          * Processing, then the next step is to establish a value for
          * [new subject]. Any of the attributes that can carry a
          * resource can set [new subject]; */
         rdfa_establish_new_1_0_subject(
            context, name, about, src, resource, href, type_of);
      }
      else
      {
         rdfa_establish_new_1_1_subject(
            context, name, about, src, resource, href, type_of, property,
            content, datatype);
      }
   }
   else
   {
      if(context->rdfa_version == RDFA_VERSION_1_0)
      {
         /* 5. If the [current element] does contain a valid @rel or @rev
          * URI, obtained according to the section on CURIE and URI
          * Processing, then the next step is to establish both a value
          * for [new subject] and a value for [current object resource]: */
         rdfa_establish_new_1_0_subject_with_relrev(
            context, name, about, src, resource, href, type_of);
      }
      else
      {
         rdfa_establish_new_1_1_subject_with_relrev(
            context, name, about, src, resource, href, type_of);
      }
   }

   /* a subject that could not be set is not one that is not there */
   if(rdfa_has_failed(context))
   {
      goto cleanup;
   }

   if(context->new_subject != NULL)
   {
#if defined(DEBUG) && DEBUG > 0
     printf("DEBUG: new_subject = %s\n", context->new_subject);
#endif

      /* RDFa 1.0: 6. If in any of the previous steps a [new subject] was set
       * to a non-null value, it is now used to provide a subject for
       * type values; */
      /* RDFa 1.1: 7. If in any of the previous steps a typed resource was set
       * to a non-null value, it is now used to provide a subject for type
       * values;
       */
      if(type_of != NULL)
      {
         rdfa_complete_type_triples(context, type_of);
      }

      /* Note that none of this block is executed if there is no
       * [new subject] value, i.e., [new subject] remains null. */
   }

   if(context->current_object_resource != NULL)
   {
      /* If the element contains both the @inlist and the @rel attributes:
       * the @rel may contain one or more resources, obtained according to
       * the section on CURIE and IRI Processing each of which is used to
       * add an entry to the list mapping as follows:
       * if the local list mapping does not contain a list associated with
       * the IRI, instantiate a new list and add to local list mappings
       * add the current object resource to the list associated with the
       * resource in the local list mapping */
      if(context->rdfa_version == RDFA_VERSION_1_1 && (rel != NULL) &&
         context->inlist_present)
      {
         rdfresource_t object_type = RDF_TYPE_IRI;
         if((property != NULL) || (content != NULL))
         {
            object_type = RDF_TYPE_PLAIN_LITERAL;
            if(datatype != NULL)
            {
               object_type = RDF_TYPE_TYPED_LITERAL;
            }
         }
         rdfa_establish_new_inlist_triples(
            context, rel, context->current_object_resource, object_type);
      }

      /* 7. If in any of the previous steps a [current object  resource]
       * was set to a non-null value, it is now used to generate triples */
      rdfa_complete_relrev_triples(context, rel, rev);
   }

   if((context->current_object_resource == NULL) &&
      context->rdfa_version == RDFA_VERSION_1_1  && (rel != NULL) &&
      context->inlist_present)
   {
      rdfa_save_incomplete_list_triples(context, rel);
   }
   else if((context->current_object_resource == NULL) &&
      ((rel != NULL) || (rev != NULL)))
   {
      /* 8. If however [current object resource] was set to null, but
       * there are predicates present, then they must be stored as
       * [incomplete triple]s, pending the discovery of a subject that
       * can be used as the object. Also, [current object resource]
       * should be set to a newly created [bnode] */
      rdfa_save_incomplete_triples(context, rel, rev);
   }

   /* Ensure to re-insert XML Literal namespace information from this
    * point on... */
   if(property != NULL)
   {
      context->xml_literal_namespaces_defined = 0;
   }

   if(rdfa_has_failed(context))
   {
      goto cleanup;
   }

   /* save these for processing steps #9 and #10 */
   context->about = rdfa_replace_string(context, context->about, about);
   context->resource = rdfa_replace_string(
      context, context->resource, resource);
   context->href = rdfa_replace_string(context, context->href, href);
   context->src = rdfa_replace_string(context, context->src, src);
   /* HTML+RDFa 1.1 section 3.1, rules 9 and 10 modify only step 11.
    * Keep @content (even empty) ahead of @datetime in either order. */
   if(property && !content && context->rdfa_version == RDFA_VERSION_1_1 &&
      context->host_language == HOST_LANGUAGE_HTML &&
      (!URI || !strcmp(URI, "http://www.w3.org/1999/xhtml")))
   {
      /* Raptor passes a qualified name for XML serialization, while
       * libxml2's SAX callback supplies the local name directly. */
      const char* colon = prefix ? strchr(name, ':') : NULL;
      const char* local = colon ? colon + 1 : name;
      context->use_time_text = !datetime &&
         (URI ? !strcmp(local, "time") : !strcasecmp(local, "time"));
      context->infer_datetime = !datatype_present &&
         (datetime || context->use_time_text);
      content = datetime;
      datetime = NULL;
   }
   free(datetime);
   datetime = NULL;
   context->content = content;
   content = NULL;
   context->datatype = rdfa_replace_string(
      context, context->datatype, datatype);
   context->property = property;
   property = NULL;
   html_start(context, name, prefix, URI, nb_namespaces, namespaces,
      nb_attributes, attributes, encoded_amp);

cleanup:
   /* free what the context did not take, which is all of it if an
    * allocation failed */
   free(content);
   free(datetime);
   rdfa_free_list(property);

   /* free the resolved CURIEs */
   free(about);
   free(src);
   rdfa_free_list(type_of);
   rdfa_free_list(rel);
   rdfa_free_list(rev);
   free(xml_lang);
   free(resource);
   free(href);
   free(datatype);
}

static void character_data(
      void *parser_context, const xmlChar *s, int len)
{
   rdfalist* context_stack =
      (rdfalist*)((rdfacontext*)parser_context)->context_stack;
   rdfacontext* context = (rdfacontext*)
      context_stack->items[context_stack->num_items - 1]->data;

   if(len <= 0 || rdfa_has_failed(context))
      return;

   context->plain_literal = rdfa_n_append_string(
      context, context->plain_literal, &context->plain_literal_size,
      (const char*)s, len);
   append_xml_value(context, (const char*)s, len, 0);
   if(context->html_buffer)
   {
      if(context->html_raw_text)
         xmlBufferAdd(context->html_buffer, s, len);
      else
         html_escape(context->html_buffer, s, len, 0, 0);
   }

}

/* XML Schema 1.1 lexical forms. Keep the original text, including any
 * timezone, and do not normalize whitespace before matching. */
static int rdfa_two_digits(const char* p)
{
   if(p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9')
      return -1;
   return (p[0] - '0') * 10 + (p[1] - '0');
}

static int rdfa_valid_timezone(const char* p)
{
   int h, m;
   if(!*p || !strcmp(p, "Z"))
      return 1;
   if((*p != '+' && *p != '-') || (h = rdfa_two_digits(p + 1)) < 0 ||
      p[3] != ':' || (m = rdfa_two_digits(p + 4)) < 0 || p[6])
      return 0;
   return (h < 14 && m < 60) || (h == 14 && m == 0);
}

static int rdfa_valid_time(const char* p)
{
   int h = rdfa_two_digits(p);
   int m, s;
   if(h < 0 || h > 24 || p[2] != ':' ||
      (m = rdfa_two_digits(p + 3)) < 0 || m > 59 || p[5] != ':' ||
      (s = rdfa_two_digits(p + 6)) < 0 || s > 59 ||
      (h == 24 && (m || s)))
      return 0;
   p += 8;
   if(*p == '.')
   {
      size_t digits = strspn(++p, h == 24 ? "0" : "0123456789");
      if(!digits)
         return 0;
      p += digits;
   }
   return rdfa_valid_timezone(p);
}

static int rdfa_valid_duration(const char* p)
{
   const char* units = "YMD";
   int time_part = 0;
   if(!*p)
      return 0;
   while(*p)
   {
      size_t digits;
      if(*p == 'T' && !time_part)
      {
         time_part = 1;
         units = "HMS";
         p++;
      }
      digits = strspn(p, "0123456789");
      p += digits;
      if(*p == '.' && time_part && strchr(units, 'S'))
      {
         size_t fraction = strspn(++p, "0123456789");
         return (digits || fraction) && !strcmp(p + fraction, "S");
      }
      if(!digits || !*p || !(units = strchr(units, *p)))
         return 0;
      /* Each unit may occur only once, in order. */
      units++;
      p++;
   }
   return 1;
}

static const char* rdfa_datetime_type(const char* value)
{
   static const int days[] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
   const char* p = value;
   const char* year;
   int y = 0, month, day, leap;

   if(rdfa_two_digits(p) >= 0 && p[2] == ':')
      return rdfa_valid_time(p) ? "time" : NULL;
   if(*p == '-')
      p++;
   if(*p == 'P')
      return rdfa_valid_duration(p + 1) ? "duration" : NULL;

   /* Years have no length limit. The Gregorian calendar repeats every
    * 400 years, so only the remainder is needed for leap days. */
   year = p;
   while(*p >= '0' && *p <= '9')
      y = (10 * y + (*p++ - '0')) % 400;
   if(p - year < 4 || (p - year > 4 && *year == '0'))
      return NULL;
   if(rdfa_valid_timezone(p))
      return "gYear";
   if(*p != '-' || (month = rdfa_two_digits(p + 1)) < 1 || month > 12)
      return NULL;
   p += 3;
   if(rdfa_valid_timezone(p))
      return "gYearMonth";
   leap = month == 2 && !(y % 4) && ((y % 100) || !y);
   if(*p != '-' || (day = rdfa_two_digits(p + 1)) < 1 || day > days[month] + leap)
      return NULL;
   p += 3;
   if(*p == 'T')
      return rdfa_valid_time(p + 1) ? "dateTime" : NULL;
   return rdfa_valid_timezone(p) ? "date" : NULL;
}

#if defined(DEBUG) && DEBUG > 0
static void rdfa_print_mapping_triple_list(void* value)
{
   rdfa_print_triple_list((rdfalist*)value);
}
#endif

static void* rdfa_copy_mapping_list(void* old_val, void* new_val)
{
   return rdfa_replace_list(NULL, (rdfalist*)old_val, (rdfalist*)new_val);
}

static void rdfa_free_mapping_list(void* value)
{
   rdfa_free_list((rdfalist*)value);
}

static void end_element(void* parser_context, const char* name,
   const char* prefix,const xmlChar* URI)
{
   /*xmlParserCtxtPtr parser = (xmlParserCtxtPtr)parser_context;*/
   rdfacontext* root_context = (rdfacontext*)parser_context;
   rdfalist* context_stack = (rdfalist*)root_context->context_stack;
   rdfacontext* context;
   rdfacontext* parent_context;
   size_t content_end;
   size_t name_len;
   char* buffer;

   /* Nothing is processed once an allocation has failed.  The contexts
    * of the open elements stay on the stack until it is freed. */
   if(rdfa_has_failed(root_context))
   {
      return;
   }

   context = (rdfacontext*)rdfa_pop_item(context_stack);
   parent_context = (rdfacontext*)
      context_stack->items[context_stack->num_items - 1]->data;

   /* append the text to the current context's XML literal */
   content_end = context->xml_literal_size;
   name_len = strlen(name);
   buffer = (char*)malloc(name_len + 3 + 1);
   if(buffer == NULL)
   {
      rdfa_set_failed(context);
      goto cleanup;
   }

#if defined(DEBUG) && DEBUG > 0
   printf("DEBUG: </%s>\n", name);
   printf("context->local_list_mappings (start of end_element): ");
   rdfa_print_mapping(context->local_list_mappings,
         rdfa_print_mapping_triple_list);
#endif

   buffer[0] = '<';
   buffer[1] = '/';
   memcpy(buffer + 2, name, name_len);
   buffer[name_len + 2] = '>';
   buffer[name_len + 3] = '\0';
   if(context->xml_literal == NULL)
   {
      context->xml_literal =
         rdfa_replace_string(context, context->xml_literal, buffer);
      context->xml_literal_size = strlen(buffer);
   }
   else
   {
      context->xml_literal = rdfa_n_append_string(
         context, context->xml_literal, &context->xml_literal_size,
         buffer, strlen(buffer));
   }
   free(buffer);

   if(rdfa_has_failed(context))
   {
      goto cleanup;
   }

   /* 9. The next step of the iteration is to establish any
    * [current object literal]; */

   /* generate the complete object literal triples */
   if(context->property != NULL)
   {
      /* Expose only the inner XML while emitting this element's triples.
       * Use offsets because appending child markup can move the buffer. */
      char* saved_xml_literal = context->xml_literal;
      if(saved_xml_literal)
      {
         context->xml_literal = saved_xml_literal + context->xml_literal_content_start;
         saved_xml_literal[content_end] = '\0';
      }

      /* update the plain literal if the XML Literal is an empty string */
      if(context->xml_literal && !*context->xml_literal)
      {
         context->plain_literal =
            rdfa_replace_string(context, context->plain_literal, "");
      }

      /* process data between first tag and last tag
       * this needs the xml literal to be null terminated */
      if(context->rdfa_version == RDFA_VERSION_1_0)
      {
         rdfa_complete_object_literal_triples(context);
      }
      else
      {
         /* An explicit datatype suppresses inference, but even an unresolved
          * datatype must not let @href override the implicit @datetime. */
         if(context->use_time_text)
            context->content = rdfa_replace_string(context, NULL,
               context->plain_literal ? context->plain_literal : "");
         if(context->infer_datetime && context->content)
         {
            const char* type = rdfa_datetime_type(context->content);
            if(type)
               context->datatype = rdfa_join_string(
                  context, "http://www.w3.org/2001/XMLSchema#", type);
         }
         rdfa_complete_current_property_value_triples(context);
      }

      if(saved_xml_literal)
      {
         saved_xml_literal[content_end] = '<';
         context->xml_literal = saved_xml_literal;
      }
   }

   if(rdfa_has_failed(context))
   {
      goto cleanup;
   }

   if(parent_context && parent_context->html_buffer)
   {
      static const char* const void_elements[] = {
         "area", "base", "basefont", "bgsound", "br", "col", "embed", "frame",
         "hr", "img", "input", "keygen", "link", "meta", "param", "source",
         "track", "wbr", NULL
      };
      const char* colon = prefix ? strchr(name, ':') : NULL;
      if((URI && strcmp((const char*)URI, "http://www.w3.org/1999/xhtml")) ||
         !html_name_in(colon ? colon + 1 : name, void_elements))
      {
         xmlBufferCCat(parent_context->html_buffer, "</");
         html_tag(parent_context->html_buffer, name, prefix, (const char*)URI);
         xmlBufferCCat(parent_context->html_buffer, ">");
      }
   }

   /*printf(context->plain_literal);*/

   if(parent_context != NULL) {
       /* append the XML literal and plain text literals to the parent
        * literals */
       if(context->xml_literal != NULL)
       {
          if(parent_context->xml_literal == NULL)
          {
             parent_context->xml_literal =
                rdfa_replace_string(
                   context, parent_context->xml_literal, context->xml_literal);
             parent_context->xml_literal_size = context->xml_literal_size;
          }
          else
          {
             parent_context->xml_literal =
                rdfa_n_append_string(
                   context, parent_context->xml_literal,
                   &parent_context->xml_literal_size,
                   context->xml_literal, context->xml_literal_size);
          }

          /* if there is an XML literal, there is probably a plain literal */
          if(context->plain_literal != NULL)
          {
             if(parent_context->plain_literal == NULL)
             {
                parent_context->plain_literal =
                   rdfa_replace_string(
                      context, parent_context->plain_literal,
                      context->plain_literal);
                parent_context->plain_literal_size =
                   context->plain_literal_size;
             }
             else
             {
                parent_context->plain_literal =
                   rdfa_n_append_string(
                      context, parent_context->plain_literal,
                      &parent_context->plain_literal_size,
                      context->plain_literal,
                      context->plain_literal_size);
             }
          }
       }
   }

   if(rdfa_has_failed(context))
   {
      goto cleanup;
   }

   /* 10. If the [ skip element ] flag is 'false', and [ new subject ]
    * was set to a non-null value, then any [ incomplete triple ]s
    * within the current context should be completed: */
   if((context->skip_element == 0) && (context->new_subject != NULL))
   {
      rdfa_complete_incomplete_triples(context);
   }

   /* 14. Once all the child elements have been traversed, list triples are
    * generated, if necessary. */
   if(context->rdfa_version == RDFA_VERSION_1_1 && (context->new_subject != NULL))
   {
      rdfa_complete_list_triples(context);

      /* a list that was not completed is not copied to the parent */
      if(rdfa_has_failed(context))
      {
         goto cleanup;
      }

      if(parent_context != NULL)
      {
         /* copy the current mapping to the parent mapping */
         rdfa_free_mapping(parent_context->local_list_mappings,
            rdfa_free_mapping_list);
         parent_context->local_list_mappings = rdfa_copy_mapping(
            context, (void**)context->local_list_mappings,
            rdfa_copy_mapping_list);

#if defined(DEBUG) && DEBUG > 0
         printf("parent_context->local_list_mappings (after copy): ");
         rdfa_print_mapping(context->local_list_mappings,
               rdfa_print_mapping_triple_list);
#endif
         rdfa_free_mapping(context->local_list_mappings,
            rdfa_free_mapping_list);
         context->local_list_mappings = NULL;
      }
   }

   /* Completing a list allocates blank nodes for its remaining cells.
    * Pass the final count to the parent so siblings cannot reuse them. */
   if(parent_context != NULL)
   {
      parent_context->bnode_count = context->bnode_count;
      parent_context->underscore_colon_bnode_name =
         rdfa_replace_string(
            context, parent_context->underscore_colon_bnode_name,
                             context->underscore_colon_bnode_name);
   }

cleanup:
   /* free the context */
   rdfa_free_context(context);

#if defined(DEBUG) && DEBUG > 0
   printf("-------------------------------------------------------------\n");
#endif
}

void rdfa_set_default_graph_triple_handler(
   rdfacontext* context, triple_handler_fp th)
{
   context->default_graph_triple_callback = th;
}

void rdfa_set_processor_graph_triple_handler(
   rdfacontext* context, triple_handler_fp th)
{
   context->processor_graph_triple_callback = th;
}

void rdfa_set_buffer_filler(rdfacontext* context, buffer_filler_fp bf)
{
   context->buffer_filler_callback = bf;
}

#ifdef LIBRDFA_IN_RAPTOR
/* Raptor reports its errors a different way */
#else
static void rdfa_report_error(void* parser_context, char* msg, ...)
{
   char error[1024];
   char* eptr;
   va_list args;
   rdfacontext* context = (rdfacontext*)parser_context;

   /* format the error message */
   va_start(args, msg);
   vsprintf(error, msg, args);
   va_end(args);

   /* Remove any newlines from the libxml2 error */
   eptr = error;
   while(*eptr != '\0')
   {
      if(*eptr == '\n')
      {
         *eptr = '.';
      }
      eptr++;
   }

   /* Generate the processor error */
   rdfa_processor_triples(context, RDFA_PROCESSOR_ERROR, error);
}
#endif

#ifdef LIBRDFA_IN_RAPTOR

static void raptor_rdfa_start_host_element(void *user_data,
                                      raptor_xml_element *xml_element)
{
  raptor_qname* qname = raptor_xml_element_get_name(xml_element);
  int nb_attributes = raptor_xml_element_get_attributes_count(xml_element);
  raptor_qname** attrs = raptor_xml_element_get_attributes(xml_element);
  unsigned char* localname = raptor_qname_to_counted_name(qname, NULL);
  const raptor_namespace* qname_ns = raptor_qname_get_namespace(qname);
  int nb_namespaces = 0;
  const char** namespaces = NULL;
  int nb_defaulted = 0;
  char** attr = NULL;
  int i;
  const char* ns_name = NULL;
  const char* ns_uri = NULL;

  if(!localname) {
    rdfa_set_failed((rdfacontext*)user_data);
    return;
  }

  if(nb_attributes > 0) {
    /* Everything written into 'attr' is a shared pointer into
     * xml_element or contained objects - qnames, namespaces, uris
     * and values
     */
    attr = (char**)malloc(sizeof(char*) * (1 + (nb_attributes * 5)));
    if(!attr) {
      raptor_free_memory(localname);
      rdfa_set_failed((rdfacontext*)user_data);
      return;
    }
    for(i = 0; i < nb_attributes; i++) {
      const raptor_namespace* attr_ns = attrs[i]->nspace;
      char** attri = &attr[5 * i];
      /* 5 tuple: (localname, prefix, URI, value, end) */
      attri[0] = (char*)attrs[i]->local_name;
      attri[1] = attr_ns ? (char*)attr_ns->prefix : NULL;
      attri[2] = (attr_ns && attr_ns->uri) ?
        (char*)raptor_uri_as_string(attr_ns->uri) : NULL;
      attri[3] = (char*)attrs[i]->value;
      attri[4] = attri[3] + attrs[i]->value_length;
    }
    attr[5 * i] = NULL;
  }

/*
 * @ctx:  the user data (XML parser context)
 * @localname:  the local name of the element
 * @prefix:  the element namespace prefix if available
 * @URI:  the element namespace name if available
 * @nb_namespaces:  number of namespace definitions on that node
 * @namespaces:  pointer to the array of prefix/URI pairs namespace definitions
 * @nb_attributes:  the number of attributes on that node
 * @nb_defaulted:  the number of defaulted attributes. The defaulted
 *                  ones are at the end of the array
 * @attributes:  pointer to the array of (localname/prefix/URI/value/end)
 *               attribute values.
 */
  if(qname_ns) {
    ns_name = (const char*)raptor_namespace_get_prefix(qname_ns);
    /* the namespace has no URI when declared as xmlns="" */
    if(qname_ns->uri)
      ns_uri = (const char*)raptor_uri_as_string(qname_ns->uri);
  }

  start_element(user_data, (const char*)localname,
                ns_name,
                ns_uri,
                nb_namespaces,
                (const char**)namespaces,
                nb_attributes,
                nb_defaulted,
                (const char**)attr);
  if(attr)
    free(attr);
  raptor_free_memory(localname);
}

static void raptor_rdfa_start_element(void *user_data,
                                      raptor_xml_element* element)
{
  rdfacontext* root = (rdfacontext*)user_data;
  raptor_parser* parser = (raptor_parser*)root->callback_data;
  if(!root->embedded_root && root->start_embedded &&
     root->start_embedded(root->callback_data, element, &root->embedded)) {
    rdfalist* stack = root->context_stack;
    size_t i;
    root->embedded_root = element;
    /* Avoid buffering metadata when no RDFa property can use it. */
    for(i = stack->num_items; i > 0; i--) {
      rdfacontext* ancestor = (rdfacontext*)stack->items[i - 1]->data;
      if(ancestor->property) {
        root->capture_embedded = 1;
        break;
      }
    }
  }

  /* Report unbound names before RDFa can emit start-tag statements. */
  if(!root->embedded_root || root->embedded) {
    unsigned int i;
    for(i = 0; !parser->failed && i <= element->attribute_count; i++) {
      raptor_qname* q = i ? element->attributes[i - 1] : element->name;
      if(!q->nspace && strchr((const char*)q->local_name, ':')) {
        raptor_sax2_update_document_locator(root->sax2, &parser->locator);
        raptor_parser_error(parser, "Undeclared XML prefix in '%s'", q->local_name);
        if(root->embedded)
          raptor_parser_parse_abort(parser);
      }
    }
  }

  /* Even after an abort, balance the context popped by the end handler. */
  if(!root->embedded_root || root->capture_embedded)
    raptor_rdfa_start_host_element(user_data, element);
  if(root->embedded) {
    if(parser->failed) {
      if(root->end_embedded)
        root->end_embedded(root->callback_data);
    } else if(root->embedded->start_element_handler)
      root->embedded->start_element_handler(root->embedded->user_data, element);
  }
  raptor_rdfa_stop_if_failed(root);
}

static void raptor_rdfa_end_host_element(void *user_data,
                                    raptor_xml_element* xml_element)
{
  raptor_qname* qname = raptor_xml_element_get_name(xml_element);
  unsigned char* localname = raptor_qname_to_counted_name(qname, NULL);
  const raptor_namespace* qname_ns = raptor_qname_get_namespace(qname);

  if(!localname) {
    rdfa_set_failed((rdfacontext*)user_data);
    return;
  }

  /* the namespace has no URI when declared as xmlns="" */
  if(qname_ns && qname_ns->uri)
    end_element(user_data, (const char*)localname,
                (const char*)qname_ns->prefix,
                (const xmlChar*)raptor_uri_as_string(qname_ns->uri));
  else if(qname_ns)
    end_element(user_data, (const char*)localname,
                (const char*)qname_ns->prefix, NULL);
  else
    end_element(user_data, (const char*)localname, NULL, NULL);

  raptor_free_memory(localname);
}

static void raptor_rdfa_end_element(void *user_data,
                                    raptor_xml_element* element)
{
  rdfacontext* root = (rdfacontext*)user_data;
  if(!root->embedded_root || root->capture_embedded)
    raptor_rdfa_end_host_element(user_data, element);
  if(root->embedded_root) {
    if(root->embedded && root->embedded->end_element_handler)
      root->embedded->end_element_handler(root->embedded->user_data, element);
    if(root->embedded_root == element) {
      root->embedded_root = NULL;
      root->embedded = NULL;
      root->capture_embedded = 0;
      if(root->end_embedded)
        root->end_embedded(root->callback_data);
    }
  }
  raptor_namespaces_end_for_depth(root->prefixes,
                                  raptor_sax2_get_depth(root->sax2));
  raptor_rdfa_stop_if_failed(root);
}

static void raptor_rdfa_character_data(void *user_data,
                                       raptor_xml_element* xml_element,
                                       const unsigned char *s, int len)
{
  rdfacontext* root = (rdfacontext*)user_data;
  if(!root->embedded_root || root->capture_embedded)
    character_data(user_data, (const xmlChar *)s, len);
  if(root->embedded && root->embedded->characters_handler)
    root->embedded->characters_handler(root->embedded->user_data, xml_element, s, len);
  raptor_rdfa_stop_if_failed(root);
}

static void raptor_rdfa_cdata(void *user_data, raptor_xml_element* element,
                              const unsigned char *s, int len)
{
  rdfacontext* root = (rdfacontext*)user_data;
  if(!root->embedded_root || root->capture_embedded)
    character_data(user_data, (const xmlChar *)s, len);
  if(root->embedded && root->embedded->cdata_handler)
    root->embedded->cdata_handler(root->embedded->user_data, element, s, len);
  raptor_rdfa_stop_if_failed(root);
}

static void raptor_rdfa_namespace_handler(void *user_data,
                                          raptor_namespace* nspace)
{
  rdfacontext* context = (rdfacontext*)user_data;

  /* SAX2 reports xmlns before the element's @prefix is processed.
   * A later @prefix overrides it only for CURIE expansion. */
  if(nspace->prefix &&
     raptor_namespace_stack_start_namespace(context->prefixes, nspace,
                                            nspace->depth))
    rdfa_set_failed(context);
  else if(context->namespace_handler)
    (*context->namespace_handler)(context->namespace_handler_user_data,
                                  nspace);
  raptor_rdfa_stop_if_failed(context);
}

#endif

int rdfa_parse_start(rdfacontext* context)
{
   /* create the buffers and expat parser */
   int rval = RDFA_PARSE_SUCCESS;

   context->wb_allocated = sizeof(char) * READ_BUFFER_SIZE;
   /* +1 for NUL at end, to allow strstr() etc. to work
    * malloc - only the first char needs to be NUL */
   context->working_buffer = (char*)malloc(context->wb_allocated + 1);
   if(context->working_buffer == NULL)
   {
      rdfa_set_failed(context);
      return RDFA_PARSE_FAILED;
   }
   *context->working_buffer = '\0';
   context->done = 0;
   context->context_stack = rdfa_create_list(context, 32);

   /* initialize the context stack */
   if(context->context_stack == NULL ||
      rdfa_push_item(context, context->context_stack, context,
         RDFALIST_FLAG_CONTEXT))
   {
      return RDFA_PARSE_FAILED;
   }

#ifdef LIBRDFA_IN_RAPTOR
   context->sax2 = raptor_new_sax2(context->world, context->locator,
                                   context);
   context->prefixes = raptor_new_namespaces(context->world, 0);
   if(!context->sax2 || !context->prefixes)
      return RDFA_PARSE_FAILED;
   context->sax2->preserve_unbound_names = 1;
#else
   /* init libxml2 */
   xmlInitParser();
#endif

   /* set up the context stack */
#ifdef LIBRDFA_IN_RAPTOR
   raptor_sax2_set_start_element_handler(context->sax2,
                                         raptor_rdfa_start_element);
   raptor_sax2_set_end_element_handler(context->sax2,
                                       raptor_rdfa_end_element);
   raptor_sax2_set_characters_handler(context->sax2,
                                      raptor_rdfa_character_data);
   raptor_sax2_set_cdata_handler(context->sax2, raptor_rdfa_cdata);
   raptor_sax2_set_comment_handler(context->sax2, html_comment);
   raptor_sax2_set_namespace_handler(context->sax2,
                                     raptor_rdfa_namespace_handler);
#endif

   rdfa_init_context(context);
   if(rdfa_has_failed(context))
   {
      return RDFA_PARSE_FAILED;
   }

#ifdef LIBRDFA_IN_RAPTOR
   context->base_uri = raptor_new_uri(context->sax2->world,
                                      (const unsigned char*)context->base);
   if(!context->base_uri)
   {
      rdfa_set_failed(context);
      return RDFA_PARSE_FAILED;
   }
   raptor_sax2_parse_start(context->sax2, context->base_uri);
   if(context->sax2->failed)
   {
      rdfa_set_failed(context);
      return RDFA_PARSE_FAILED;
   }
#endif

   return rval;
}

int rdfa_parse_chunk(rdfacontext* context, char* data, size_t wblen, int done)
{
#ifdef LIBRDFA_IN_RAPTOR
#else
   xmlSAXHandler handler;
   xmlParserCtxtPtr parser;
#endif

   /* it is an error to call this before rdfa_parse_start(), and a
    * parse that an allocation failed in stays failed */
   if(context->done || rdfa_has_failed(context))
   {
      return RDFA_PARSE_FAILED;
   }

   if(!context->preread)
   {
      /* search for the <base> tag and use the href contained therein to
       * set the parsing context. */
      context->wb_preread = rdfa_init_base(context,
         &context->working_buffer, &context->wb_allocated, data, wblen);
      if(rdfa_has_failed(context))
      {
         return RDFA_PARSE_FAILED;
      }

      /* continue looking if in first 131072 bytes of data */
      if(!context->base && context->wb_preread < (1<<17))
         return RDFA_PARSE_SUCCESS;

#ifdef LIBRDFA_IN_RAPTOR
      /* term mappings are needed before SAX2 parsing */
      rdfa_setup_initial_context(context);
      if(rdfa_has_failed(context))
      {
         return RDFA_PARSE_FAILED;
      }

      if(raptor_sax2_parse_chunk(context->sax2,
                                 (const unsigned char*)context->working_buffer,
                                 context->wb_position, done) ||
         rdfa_has_failed(context))
      {
         return RDFA_PARSE_FAILED;
      }
#else
      /* create the SAX2 handler structure */
      memset(&handler, 0, sizeof(xmlSAXHandler));
      handler.initialized = XML_SAX2_MAGIC;
      handler.startElementNs = (startElementNsSAX2Func)start_element;
      handler.endElementNs = (endElementNsSAX2Func)end_element;
      handler.characters = (charactersSAXFunc)character_data;
      handler.cdataBlock = character_data;
      handler.comment = html_comment;
      handler.error = (errorSAXFunc)rdfa_report_error;

      /* create a push-based parser */
      parser = xmlCreatePushParserCtxt(
         &handler, context, (const char*)context->working_buffer,
         context->wb_position, NULL);
      if(parser == NULL)
      {
         rdfa_set_failed(context);
         return RDFA_PARSE_FAILED;
      }

      /* ensure that entity substitution is turned on by default */
      xmlSubstituteEntitiesDefault(1);

      context->parser = parser;

      rdfa_setup_initial_context(context);
      if(rdfa_has_failed(context))
      {
         return RDFA_PARSE_FAILED;
      }
#endif

      context->preread = 1;

      return RDFA_PARSE_SUCCESS;
   }

   /* otherwise just parse the block passed in */
#ifdef LIBRDFA_IN_RAPTOR
   if(raptor_sax2_parse_chunk(context->sax2,
                              (const unsigned char*)data, wblen, done) ||
      rdfa_has_failed(context))
   {
      return RDFA_PARSE_FAILED;
   }
#else
   if(xmlParseChunk(context->parser, data, wblen, done) ||
      rdfa_has_failed(context))
   {
      return RDFA_PARSE_FAILED;
   }
#endif

   return RDFA_PARSE_SUCCESS;
}

void rdfa_parse_end(rdfacontext* context)
{
   /* free context stack */
   rdfa_free_context_stack(context);

   /* Free the expat parser and the like */
#ifdef LIBRDFA_IN_RAPTOR
   if(context->base_uri)
      raptor_free_uri(context->base_uri);
   raptor_free_sax2(context->sax2);
   context->sax2=NULL;
   raptor_free_namespaces(context->prefixes);
   context->prefixes=NULL;
#else
   /* free parser */
   xmlFreeParserCtxt(context->parser);
   xmlCleanupParser();
#endif
}

char* rdfa_get_buffer(rdfacontext* context, size_t* blen)
{
   *blen = context->wb_allocated;
   return context->working_buffer;
}

int rdfa_parse_buffer(rdfacontext* context, size_t bytes)
{
   int rval;
   int done;
   done = (bytes == 0);
   rval = rdfa_parse_chunk(context, context->working_buffer, bytes, done);
   context->done = done;
   return rval;
}

int rdfa_parse(rdfacontext* context)
{
  int rval;

  rval = rdfa_parse_start(context);
  if(rval != RDFA_PARSE_SUCCESS)
  {
    context->done = 1;
    return rval;
  }

  do
  {
     size_t wblen;
     int done;

     wblen = context->buffer_filler_callback(
        context->working_buffer, context->wb_allocated,
        context->callback_data);
     done = (wblen == 0);

     rval = rdfa_parse_chunk(context, context->working_buffer, wblen, done);
     context->done=done;
  }
  while(!context->done && rval == RDFA_PARSE_SUCCESS);

  rdfa_parse_end(context);

  return rval;
}
