/*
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
 * You should have received a copy of the GNU Lesser General Public
 * License along with librdfa. If not, see <http://www.gnu.org/licenses/>.
 */
#ifdef HAVE_CONFIG_H
#  include <config.h>
#endif

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "rdfa_utils.h"
#include "rdfa.h"
#include "strtok_r.h"

#define RDFA_WHITESPACE_CHARACTERS " \a\b\t\n\v\f\r"

void rdfa_set_failed(rdfacontext* context)
{
   rdfacontext* root;

   if(context == NULL)
   {
      return;
   }

   root = context->root ? context->root : context;
   if(root->failed)
   {
      return;
   }
   root->failed = 1;

   /* The XML parser is not stopped here.  The handler that is running
    * can still be reading names and values that the XML parser owns,
    * and stopping it can free them. */
#ifdef LIBRDFA_IN_RAPTOR
   if(root->world != NULL)
   {
      root->world->memory_failures++;
   }
   if(root->callback_data != NULL)
   {
      raptor_parser_parse_abort((raptor_parser*)root->callback_data);
   }
#endif
}

int rdfa_has_failed(const rdfacontext* context)
{
   if(context == NULL)
   {
      return 0;
   }

   return (context->root ? context->root : context)->failed;
}

char* rdfa_join_string(
   rdfacontext* context, const char* prefix, const char* suffix)
{
   char* rval = NULL;
   size_t prefix_size = 0;
   size_t suffix_size = 0;

   /* a part is missing only when an earlier allocation failed */
   if(prefix != NULL && suffix != NULL)
   {
      prefix_size = strlen(prefix);
      suffix_size = strlen(suffix);
      rval = (char*)malloc(prefix_size + suffix_size + 1);
   }

   if(rval == NULL)
   {
      rdfa_set_failed(context);
      return NULL;
   }

   memcpy(rval, prefix, prefix_size);
   memcpy(rval+prefix_size, suffix, suffix_size + 1);

   return rval;
}

char* rdfa_n_append_string(
   rdfacontext* context, char* old_string, size_t* string_size,
   const char* suffix, size_t suffix_size)
{
   char* rval = NULL;
   rval = (char*)realloc(old_string, *string_size + suffix_size + 1);
   if(rval == NULL)
   {
      /* the caller replaces its pointer with the result, so leave it
       * with an empty string and not with one that it cannot reach */
      free(old_string);
      *string_size = 0;
      rdfa_set_failed(context);
      return NULL;
   }
   memcpy(rval + *string_size, suffix, suffix_size);
   *string_size = *string_size + suffix_size;
   rval[*string_size] = '\0';
   return rval;
}

char* rdfa_replace_string(
   rdfacontext* context, char* old_string, const char* new_string)
{
   /* The caller replaces its pointer even when the new value is NULL. */
   char* rval = rdfa_strdup(context, new_string);
   free(old_string);
   return rval;
}

char* rdfa_canonicalize_string(const char* str)
{
   char* rval = (char*)malloc(sizeof(char) * (strlen(str) + 2));
   char* working_string = NULL;
   char* token = NULL;
   char* wptr = NULL;
   char* offset = rval;

   working_string = rdfa_replace_string(NULL, working_string, str);
   if(rval == NULL || working_string == NULL)
   {
      free(rval);
      free(working_string);
      return NULL;
   }

   /* split on any whitespace character that we may find */
   token = strtok_r(working_string, RDFA_WHITESPACE_CHARACTERS, &wptr);
   while(token != NULL)
   {
      size_t token_length = strlen(token);
      memcpy(offset, token, token_length);
      offset += token_length;
      *offset++ = ' ';
      *offset = '\0';

      token = strtok_r(NULL, RDFA_WHITESPACE_CHARACTERS, &wptr);
   }

   if(offset != rval)
   {
      offset--;
      *offset = '\0';
   }

   free(working_string);

   return rval;
}

rdfalist* rdfa_create_list(rdfacontext* context, size_t size)
{
   rdfalist* rval = (rdfalist*)malloc(sizeof(rdfalist));

   if(rval == NULL)
   {
      rdfa_set_failed(context);
      return NULL;
   }

   /* an empty request can return NULL without having failed */
   rval->max_items = size ? size : 1;
   rval->num_items = 0;
   rval->user_data = 0;
   rval->items = (rdfalistitem**)malloc(
      sizeof(rdfalistitem*) * rval->max_items);
   if(rval->items == NULL)
   {
      free(rval);
      rdfa_set_failed(context);
      return NULL;
   }

   return rval;
}

rdfalist* rdfa_replace_list(
   rdfacontext* context, rdfalist* old_list, rdfalist* new_list)
{
   rdfalist* rval = rdfa_copy_list(context, new_list);
   rdfa_free_list(old_list);
   return rval;
}

rdfalist* rdfa_copy_list(rdfacontext* context, rdfalist* list)
{
   rdfalist* rval = NULL;

   if(list != NULL)
   {
      unsigned int i;
      rval = rdfa_create_list(context, list->max_items);
      if(rval == NULL)
      {
         return NULL;
      }

      /* copy the base list variables over */
      rval->user_data = list->user_data;

      /* copy the data of every list member along with all of the flags
       * for each list member.  The copy counts only the members that it
       * has, so that it can be freed if a later one cannot be copied. */
      for(i = 0; i < list->max_items; i++)
      {
         /* a list that was being emptied when an allocation failed has
          * already given up its leading items */
         if(i < list->num_items && list->items[i] != NULL)
         {
            rdfalistitem* item = (rdfalistitem*)malloc(sizeof(rdfalistitem));
            int copied = (item != NULL);

            if(copied)
            {
               item->data = NULL;
               item->flags = list->items[i]->flags;

               /* copy specific data type */
               if(list->items[i]->flags & RDFALIST_FLAG_TEXT)
               {
                  item->data = rdfa_strdup(NULL, (char*)list->items[i]->data);
                  copied = (item->data != NULL ||
                     list->items[i]->data == NULL);
               }
               else if(list->items[i]->flags & RDFALIST_FLAG_TRIPLE)
               {
                  rdftriple* t = (rdftriple*)list->items[i]->data;
                  item->data =
                     rdfa_create_triple(t->subject, t->predicate, t->object,
                        t->object_type, t->datatype, t->language);
                  copied = (item->data != NULL);
               }
               else if(list->items[i]->flags & RDFALIST_FLAG_CONTEXT)
               {
                  /* TODO: Implement the copy for context, if it is needed. */
               }
            }

            if(!copied)
            {
               free(item);
               rdfa_free_list(rval);
               rdfa_set_failed(context);
               return NULL;
            }

            rval->items[rval->num_items] = item;
            rval->num_items++;
         }
         else
         {
            rval->items[i] = NULL;
         }
      }
   }

   return rval;
}

void rdfa_print_list(rdfalist* list)
{
   unsigned int i;

   printf("[ ");

   for(i = 0; i < list->num_items; i++)
   {
      if(i != 0)
      {
         printf(", ");
      }

      puts((const char*)list->items[i]->data);
   }

   printf(" ]\n");
}

void rdfa_print_triple_list(rdfalist* list)
{
   unsigned int i;

   if(list != NULL)
   {
      printf("[ ");

      for(i = 0; i < list->num_items; i++)
      {
         if(i != 0)
         {
            printf(", ");
         }

         rdfa_print_triple((rdftriple*)list->items[i]->data);
      }

      printf(" ]\n");
   }
   else
   {
      printf("NULL\n");
   }
}

void rdfa_free_list(rdfalist* list)
{
   if(list != NULL)
   {
      unsigned int i;
      for(i = 0; i < list->num_items; i++)
      {
         /* a list that was being emptied when an allocation failed has
          * already given up its leading items */
         if(list->items[i] == NULL)
         {
            continue;
         }

         if(list->items[i]->flags & RDFALIST_FLAG_TEXT)
         {
            free(list->items[i]->data);
         }
         else if(list->items[i]->flags & RDFALIST_FLAG_TRIPLE)
         {
            rdftriple* t = (rdftriple*)list->items[i]->data;
            rdfa_free_triple(t);
         }

         free(list->items[i]);
      }

      free(list->items);
      free(list);
   }
}

int rdfa_push_item(
   rdfacontext* context, rdfalist* stack, void* data, liflag_t flags)
{
   return rdfa_add_item(context, stack, data, flags);
}

void* rdfa_pop_item(rdfalist* stack)
{
   void* rval = NULL;

   if(stack->num_items > 0)
   {
      --stack->num_items;
      rval = stack->items[stack->num_items]->data;
      free(stack->items[stack->num_items]);
      stack->items[stack->num_items] = NULL;
   }

   return rval;
}

int rdfa_add_item(
   rdfacontext* context, rdfalist* list, void* data, liflag_t flags)
{
   rdfalistitem* item;

   if(!list)
      return 1;

   item = (rdfalistitem*)malloc(sizeof(rdfalistitem));
   if(item == NULL)
   {
      rdfa_set_failed(context);
      return 1;
   }

   item->data = NULL;

   if((flags & RDFALIST_FLAG_CONTEXT) || (flags & RDFALIST_FLAG_TRIPLE))
   {
      item->data = data;
   }
   else
   {
      item->data = rdfa_strdup(context, (const char*)data);
      if(item->data == NULL && data != NULL)
      {
         free(item);
         return 1;
      }
   }

   item->flags = flags;

   if(list->num_items == list->max_items)
   {
      size_t max_items = 1 + (list->max_items * 2);
      rdfalistitem** items = (rdfalistitem**)realloc(
         list->items, sizeof(rdfalistitem*) * max_items);
      if(items == NULL)
      {
         /* the list keeps the items that it has, and the caller keeps
          * data that was not copied */
         if(item->data != data)
         {
            free(item->data);
         }
         free(item);
         rdfa_set_failed(context);
         return 1;
      }
      list->items = items;
      list->max_items = max_items;
   }

   list->items[list->num_items] = item;
   ++list->num_items;

   return 0;
}

void** rdfa_create_mapping(rdfacontext* context, size_t elements)
{
   size_t mapping_size = sizeof(void*) * MAX_URI_MAPPINGS * 2;
   void** mapping = (void**)malloc(mapping_size);

   /* only initialize the mapping if it is not null. */
   if(mapping != NULL)
   {
      memset(mapping, 0, mapping_size);
   }
   else
   {
      rdfa_set_failed(context);
   }

   return mapping;
}

static void* rdfa_update_mapping_list(const void* old_val, const void* new_val)
{
   return rdfa_replace_list(NULL, (rdfalist*)old_val, (rdfalist*)new_val);
}

/**
 * Builds the key that a list has in a mapping from its subject and its
 * predicate.
 *
 * @return the newly allocated key, or NULL if the allocation failed.
 */
static char* rdfa_create_list_mapping_key(
   rdfacontext* context, const char* subject, const char* key)
{
   size_t str_size = strlen(subject);
   char* realkey = rdfa_strdup(context, subject);

   if(realkey != NULL)
   {
      realkey = rdfa_n_append_string(context, realkey, &str_size, " ", 1);
   }
   if(realkey != NULL)
   {
      realkey = rdfa_n_append_string(
         context, realkey, &str_size, key, strlen(key));
   }

   return realkey;
}

void rdfa_create_list_mapping(
   rdfacontext* context, void** mapping,
   const char* subject, const char* key)
{
   char* realkey = NULL;
   rdfalist* value = NULL;
   char* list_bnode;
   rdftriple* triple;

   /* a part is missing only when an earlier allocation failed */
   if(mapping == NULL || subject == NULL || key == NULL)
   {
      return;
   }

   /* Attempt to find the list mapping */
   value = (rdfalist*)rdfa_get_list_mapping(context, mapping, subject, key);

   /* a lookup that failed has not shown that the list is missing */
   if(value == NULL && !rdfa_has_failed(context))
   {
      /* create the mapping */
      value = rdfa_create_list(context, MAX_LIST_ITEMS);
      if(value == NULL)
      {
         return;
      }
      value->user_data = context->depth;

      /* build the real key to use when updating the mapping */
      realkey = rdfa_create_list_mapping_key(context, subject, key);
      if(realkey != NULL)
      {
         rdfa_update_mapping(context, mapping, realkey, value,
            rdfa_update_mapping_list);
      }
      free(realkey);
      rdfa_free_list(value);
      if(rdfa_has_failed(context))
      {
         return;
      }

      /* add the first item in the list as the bnode for the list */
      list_bnode = rdfa_create_bnode(context);
      if(list_bnode != NULL)
      {
         triple = rdfa_create_triple(
            list_bnode, list_bnode, list_bnode, RDF_TYPE_IRI, NULL, NULL);
         rdfa_append_to_list_mapping(
            context, mapping, subject, key, (void*)triple);
         free(list_bnode);
      }
   }
}

void rdfa_append_to_list_mapping(
   rdfacontext* context, void** mapping, const char* subject,
   const char* key, void* value)
{
   rdfalist* list;

   /* the triple could not be allocated */
   if(value == NULL)
   {
      rdfa_set_failed(context);
      return;
   }

   list = (rdfalist*)rdfa_get_list_mapping(context, mapping, subject, key);
   if(rdfa_add_item(context, list, value, RDFALIST_FLAG_TRIPLE))
   {
      rdfa_free_triple((rdftriple*)value);
   }
}

void** rdfa_copy_mapping(
   rdfacontext* context, void** mapping,
   copy_mapping_value_fp copy_mapping_value)
{
   void** rval;
   void** mptr = mapping;
   void** rptr;

   /* there is no mapping only when an earlier allocation failed */
   if(mapping == NULL)
   {
      rdfa_set_failed(context);
      return NULL;
   }

   rval = (void**)calloc(MAX_URI_MAPPINGS * 2, sizeof(void*));
   if(rval == NULL)
   {
      rdfa_set_failed(context);
      return NULL;
   }
   rptr = rval;

   /* copy each element of the old mapping to the new mapping.  The copy
    * ends at the first element that cannot be copied, which leaves a
    * mapping that can be freed. */
   while(*mptr != NULL)
   {
      /* copy the key */
      *rptr = rdfa_strdup(context, (const char*)*mptr);
      if(*rptr == NULL)
      {
         break;
      }
      rptr++;
      mptr++;

      /* copy the value */
      *rptr = copy_mapping_value(*rptr, *mptr);
      if(*rptr == NULL && *mptr != NULL)
      {
         rdfa_set_failed(context);
         break;
      }
      rptr++;
      mptr++;
   }

   return rval;
}

void rdfa_update_mapping(rdfacontext* context, void** mapping,
   const char* key, const void* value,
   update_mapping_value_fp update_mapping_value)
{
   int found = 0;
   void** mptr = mapping;
   void** vptr = NULL;

   /* a part is missing only when an earlier allocation failed */
   if(mapping == NULL || key == NULL)
   {
      rdfa_set_failed(context);
      return;
   }

   /* search the current mapping to see if the key exists in the mapping */
   while(!found && (*mptr != NULL))
   {
      if(strcmp((char*)*mptr, key) == 0)
      {
         mptr++;
         *mptr = update_mapping_value(*mptr, value);
         vptr = mptr;
         found = 1;
      }
      else
      {
         mptr++;
      }
      mptr++;
   }

   /* if we made it through the entire URI mapping and the key was not
    * found, create a new key-value pair. */
   if(!found)
   {
      char* new_key = rdfa_strdup(context, key);
      if(new_key == NULL)
      {
         return;
      }
      *mptr = new_key;
      mptr++;
      *mptr = update_mapping_value(*mptr, value);
      vptr = mptr;
   }

   /* the functions that update a value do not have the context */
   if(*vptr == NULL && value != NULL)
   {
      rdfa_set_failed(context);
   }
}

const void* rdfa_get_mapping(void** mapping, const char* key)
{
   const void* rval = NULL;
   char** mptr = (char**)mapping;

   /* a part is missing only when an earlier allocation failed */
   if(mapping == NULL || key == NULL)
   {
      return NULL;
   }

   /* search the current mapping to see if the key exists in the mapping. */
   while(*mptr != NULL)
   {
      if(strcmp(*mptr, key) == 0)
      {
         mptr++;
         rval = *mptr;
      }
      else
      {
         mptr++;
      }
      mptr++;
   }

   return rval;
}

const void* rdfa_get_list_mapping(
   rdfacontext* context, void** mapping, const char* subject,
   const char* key)
{
   void* rval;
   char* realkey = NULL;

   /* a part is missing only when an earlier allocation failed */
   if(mapping == NULL || subject == NULL || key == NULL)
   {
      return NULL;
   }

   /* generate the real list mapping key and retrieve it from the mapping */
   realkey = rdfa_create_list_mapping_key(context, subject, key);
   if(realkey == NULL)
   {
      return NULL;
   }
   rval = (void*)rdfa_get_mapping(mapping, realkey);
   free(realkey);

   return (const void*)rval;
}

void rdfa_next_mapping(void** mapping, char** key, void** value)
{
   *key = NULL;
   *value = NULL;

   if(*mapping != NULL)
   {
      *key = *(char**)mapping++;
      *value = *mapping++;
   }
}

void rdfa_print_mapping(void** mapping, print_mapping_value_fp print_value)
{
   void** mptr = mapping;
   printf("{\n");
   while(*mptr != NULL)
   {
      char* key;
      void* value;
      key = (char*)*mptr++;
      value = *mptr++;

      printf("   %s : ", key);
      print_value(value);

      if(*mptr != NULL)
      {
         printf(",\n");
      }
      else
      {
         printf("\n");
      }
   }
   printf("}\n");
}

void rdfa_print_string(const char* str)
{
   printf("%s", str);
}

void rdfa_free_mapping(void** mapping, free_mapping_value_fp free_value)
{
   void** mptr = mapping;

   if(mapping != NULL)
   {
      /* free all of the memory in the mapping */
      while(*mptr != NULL)
      {
         free(*mptr);
         mptr++;
         free_value(*mptr);
         mptr++;
      }

      free(mapping);
   }
}

char*
rdfa_strdup(rdfacontext* context, const char* s)
{
  size_t len;
  char *buf;
  
  if(!s)
    return NULL;
  
  len = strlen(s) + 1;
  buf = (char*)malloc(len);
  if(buf)
    memcpy(buf, s, len);
  else
    rdfa_set_failed(context);
  return buf;
}
