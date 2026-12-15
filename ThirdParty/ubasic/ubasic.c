/*
 * Copyright (c) 2006, Adam Dunkels
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the author nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 */
 
 /*
 * Modified to support simple string variables and functions by David Mitchell
 * November 2008.
 * Changes and additions are marked 'string additions' throughout
 */

  /*
 * Modified to support floating point variables and math functions by Jeremy Green
 * May 2026.
 * Changes and additions are marked 'math additions' throughout
 */


 
#define DEBUG 0
#define VERBOSE 0

#if DEBUG
#define DEBUG_PRINTF(...)  printf(__VA_ARGS__)
#else
#define DEBUG_PRINTF(...)
#endif


#include "ubasic.h"
#include "tokenizer.h"

#include <stdio.h> /* printf() */
#include <stdlib.h> /* exit() */
#include <string.h> /* strlen(), memcpy(), sprintf() */
#include <stdint.h>
/* math additions */
#include <math.h>
#include <time.h>
/* end of math additions */

// Probably private

typedef VARIABLE_TYPE (*peek_func)(VARIABLE_TYPE);
typedef void (*poke_func)(VARIABLE_TYPE, VARIABLE_TYPE);
static VARIABLE_TYPE expr(void);
static void line_statement(void);
static void statement(void);
static void data_statement(void);
static void def_statement(void);
static void restore_statement(void);
static void read_statement(void);
static void index_free(void);
static void reset_control_state(void);
static VARIABLE_TYPE expr(void);
void set_variable(int varum, VARIABLE_TYPE value);
VARIABLE_TYPE get_variable(int varnum);
static void gosub_push(uint32_t line_num);
static uint32_t gosub_pop(void);
static void for_push(for_state state);
static for_state for_pop(void);
static void push_statement(void);
static void pop_statement(void);
static void runtime_error(const char *code, const char *description, uint32_t line);

static char const *program_ptr;
#define MAX_STRINGLEN 40
static char string[MAX_STRINGLEN];

static uint8_t *mem_base = NULL;
static size_t mem_capacity_bytes = 0;
static int32_t *resume_offset_cell = NULL;
static int32_t *gosub_depth_cell = NULL;
static int32_t *for_depth_cell = NULL;
static int32_t *data_ptr_cell = NULL;
static int32_t *gosub_stack_mem = NULL;
static for_state *for_stack = NULL;
static int32_t *push_depth_cell = NULL;
static push_entry *push_stack_mem = NULL;
static VARIABLE_TYPE *variables_mem = NULL;

typedef struct {
  uint16_t param_var;      /* Parameter variable number (0..25) */
  uint16_t expr_start;     /* Offset in program where expression starts */
  uint16_t expr_end;       /* Offset in program where expression ends */
  uint8_t defined;         /* 1 if function is defined */
} fn_def_t;

/* DEF FN function table - max 26 functions (a-z) */
#define MAX_FN_DEFS 26
static fn_def_t fn_table[MAX_FN_DEFS];

// string additions
static ubasic_string_state_t *string_state_mem = NULL;
#define MAX_STRINGVARLEN UBASIC_STRING_VAR_MAXLEN
#define MAX_BUFFERLEN    4000
#if UBASIC_STRING_POOL_SIZE > MAX_BUFFERLEN
#error UBASIC_STRING_POOL_SIZE must not exceed MAX_BUFFERLEN (str_pool_compact scratch)
#endif
static char stringbuffer[MAX_BUFFERLEN];
static int freebufptr = 0;
#define MAX_SVARNUM UBASIC_VARIABLE_COUNT
// end of string additions

struct line_index {
  uint32_t line_number;
  char const *program_text_position;
  struct line_index *next;
};

struct line_index *line_index_head = NULL;
struct line_index *line_index_current = NULL;


static int ended;
static uint32_t current_line_number;

static VARIABLE_TYPE expr(void);
static void line_statement(void);
static void statement(void);

static void randomize_statement(void);
static void index_free(void);

peek_func peek_function = NULL;
poke_func poke_function = NULL;

/* I/O function pointer */
static void default_out_function(const char *message) {
  printf("%s", message);
}

static void default_put_function(char character) {
  putchar(character);
}

static void default_in_function(char *buffer, size_t max_len) {
  if (fgets(buffer, (int)max_len, stdin) == NULL) {
    buffer[0] = '\0';  /* EOF or error, return empty string */
  }
}

static char default_get_function(void) {
  return (char)getchar();
}

out_func out_function = default_out_function;  /* Default to printf wrapper */
put_func put_function = default_put_function;  /* Default to putchar wrapper */
in_func in_function = default_in_function;  /* Default to fgets wrapper */
get_func get_function = NULL;

/* Error handling function pointers and state */
static void default_error_function(const char *code, const char *description, uint32_t line) {
  if(line > 0) {
    fprintf(stderr, "%s %s on line %u\n", code, description, line);
  } else {
    fprintf(stderr, "%s %s\n", code, description);
  }
}

static err_func error_function = default_error_function;
static char last_error_code[3] = "";
static const char *last_error_description = "";
static uint32_t last_error_line = 0;

// string additions
static char nullstring[] = "\0"; 
static void  var_init(void);
static char* sexpr(void);
static char* scpy(const char *);
static char* sconcat(const char *, const char *);
static char* sleft(const char *, int); 
static char* sright(const char *,int);
static char* smid(const char *, int, int);
static char* sstr(VARIABLE_TYPE);
static char* schr(int);
static int sinstr(int, const char*, const char*);
static ubasic_string_state_t *str_state(void);
static char *str_pool_data(void);
static void str_pool_compact(void);
// end of string additions
/*
 * Buffer passed to ubasic_init (see UBASIC_*_OFFSET in ubasic.h):
 *   resume offset, gosub depth, for depth,
 *   gosub stack[], for stack[], push depth, push stack[],
 *   then NUL-terminated program.
 */
/*---------------------------------------------------------------------------*/
// Public functions
/*---------------------------------------------------------------------------*/
void ubasic_init(uint8_t *memory, uint32_t memory_bytes) {
  mem_base = memory;
  mem_capacity_bytes = memory_bytes;
  resume_offset_cell = (int32_t *)(memory + UBASIC_MEM_RESUME_OFFSET);
  gosub_depth_cell = (int32_t *)(memory + UBASIC_MEM_GOSUB_DEPTH_OFFSET);
  for_depth_cell = (int32_t *)(memory + UBASIC_MEM_FOR_DEPTH_OFFSET);
  data_ptr_cell = (int32_t *)(memory + UBASIC_MEM_DATA_PTR_OFFSET);
  gosub_stack_mem = (int32_t *)(memory + UBASIC_MEM_GOSUB_STACK_OFFSET);
  for_stack = (for_state *)(memory + UBASIC_MEM_FOR_STACK_OFFSET);
  push_depth_cell = (int32_t *)(memory + UBASIC_MEM_PUSH_DEPTH_OFFSET);
  push_stack_mem = (push_entry *)(memory + UBASIC_MEM_PUSH_STACK_OFFSET);
  
  /* Don't initialize program_ptr, variables_mem, or string_state_mem - allows snapshot restore */
  #if VERBOSE
    DEBUG_PRINTF("ubasic_init: Base pointers set, ready for program load or snapshot restore.\n");
  #endif
}
/*---------------------------------------------------------------------------*/
void ubasic_init_peek_poke(uint8_t *memory, uint32_t memory_bytes,peek_func peek, poke_func poke) {
  ubasic_init(memory, memory_bytes);
  peek_function = peek;
  poke_function = poke;
  #if VERBOSE
    DEBUG_PRINTF("ubasic_init_peek_poke: Initializing uBasic with peek/poke.\n");
  #endif
}
/*---------------------------------------------------------------------------*/
static void reset_control_state(void) {
  index_free();
  if (program_ptr != NULL) {
    tokenizer_reset();
  }
  if (resume_offset_cell != NULL) {
    *resume_offset_cell = 0;
  }
  if (gosub_depth_cell != NULL) {
    *gosub_depth_cell = 0;
  }
  if (for_depth_cell != NULL) {
    *for_depth_cell = 0;
  }
  if (data_ptr_cell != NULL) {
    *data_ptr_cell = 0;
  }
  if (gosub_stack_mem != NULL) {
    memset(gosub_stack_mem, 0, UBASIC_MAX_GOSUB_STACK_DEPTH * sizeof(int32_t));
  }
  if (for_stack != NULL) {
    memset(for_stack, 0, UBASIC_MAX_FOR_STACK_DEPTH * sizeof(for_state));
  }
  if (push_depth_cell != NULL) {
    *push_depth_cell = 0;
  }
  memset(fn_table, 0, sizeof(fn_table));
  last_error_code[0] = '\0';
  last_error_description = "";
  last_error_line = 0;
  current_line_number = 0;
  ended = 0;
}
/*---------------------------------------------------------------------------*/
static void runtime_error(const char *code, const char *description, uint32_t line) {
  if(code != NULL && code[0] != '\0') {
    last_error_code[0] = code[0];
    last_error_code[1] = code[1] != '\0' ? code[1] : '\0';
    last_error_code[2] = '\0';
  } else {
    last_error_code[0] = '\0';
  }
  last_error_description = description != NULL ? description : "";
  last_error_line = line;
  if(error_function != NULL) {
    error_function(last_error_code, last_error_description, line);
  }
  ended = 1;
}
/*---------------------------------------------------------------------------*/
void ubasic_reset(void) {
  reset_control_state();
  /* Also clear variables on full reset */
  if (variables_mem != NULL) {
    memset(variables_mem, 0, UBASIC_VARIABLE_COUNT * sizeof(VARIABLE_TYPE));
  }
  #if VERBOSE
    DEBUG_PRINTF("ubasic_reset: Full reset including variables.\n");
  #endif
}
/*---------------------------------------------------------------------------*/
void ubasic_load_program(const char *program) {
  size_t len;
  size_t program_end;
  size_t variables_offset;
  size_t string_state_offset;
  size_t string_state_end;

  if (mem_base == NULL) {
    DEBUG_PRINTF("ubasic_load_program: call ubasic_init first.\n");
    return;
  }
  
  /* Reset control state */
  reset_control_state();
  
  len = strlen(program);
  program_end = UBASIC_MEM_PROGRAM_OFFSET + len + 1;
  
  /* Variables placed immediately after program */
  variables_offset = program_end;
  
  /* String state placed after variables */
  string_state_offset = variables_offset + UBASIC_VARIABLES_SIZE;
  string_state_end = string_state_offset + UBASIC_STRING_STATE_SIZE;
  
  /* Check total memory needed */
  if (mem_capacity_bytes != 0) {
    size_t total_needed = string_state_end + UBASIC_HEAP_BYTES;
    if (total_needed > mem_capacity_bytes) {
      DEBUG_PRINTF("ubasic_load_program: insufficient memory.\n");
      return;
    }
  }
  
  /* Load program */
  memcpy(mem_base + UBASIC_MEM_PROGRAM_OFFSET, program, len + 1);
  program_ptr = (char const *)(mem_base + UBASIC_MEM_PROGRAM_OFFSET);
  
  /* Place and clear variables right after program */
  variables_mem = (VARIABLE_TYPE *)(mem_base + variables_offset);
  memset(variables_mem, 0, UBASIC_VARIABLE_COUNT * sizeof(VARIABLE_TYPE));
  
  /* Place string state after variables */
  string_state_mem = (ubasic_string_state_t *)(mem_base + string_state_offset);
  
  /* Reset string pool - it grows DOWN from HIGH memory toward string_state_end */
  string_state_mem->pool_base = (uint16_t)mem_capacity_bytes;  /* Start at top */
  string_state_mem->pool_min = (uint16_t)string_state_end;     /* Can't grow below string state */
  memset(string_state_mem->var_off, 0, sizeof(string_state_mem->var_off));
  
  tokenizer_init(program_ptr);
  #if VERBOSE
    DEBUG_PRINTF("ubasic_load_program: Loaded %u bytes, variables at offset %zu.\n", (unsigned)len, variables_offset);
    DEBUG_PRINTF("ubasic_load_program: String state at offset %zu.\n", string_state_offset);
    DEBUG_PRINTF("ubasic_load_program: String pool space: %zu bytes.\n", 
                 (size_t)(mem_capacity_bytes - string_state_end));
  #endif
}
/*---------------------------------------------------------------------------*/
int ubasic_finished(void){
  return ended || tokenizer_finished();
}
/*---------------------------------------------------------------------------*/
VARIABLE_TYPE ubasic_get_variable(int varnum){
  return get_variable(varnum);
}
/*---------------------------------------------------------------------------*/
void ubasic_run(void){
  if(tokenizer_finished()) {
    #if VERBOSE
      DEBUG_PRINTF("ubasic_run: Program finished.\n");
    #endif
    return;
  }
  // string additions: repack string pool in memory[], then discard expr temporaries
  str_pool_compact();
  freebufptr = 0;
  // end of string additions

  line_statement();
}
/*---------------------------------------------------------------------------*/
static void save_position(void) {
  const char *current_pos = tokenizer_pos();
  const char *start_pos = tokenizer_start();
  int32_t offset = (int32_t)(current_pos - start_pos);
  
  if (resume_offset_cell != NULL) {
    *resume_offset_cell = offset;
    #if VERBOSE
      DEBUG_PRINTF("save_position: Saved offset %d.\n", offset);
    #endif
  }
}
/*---------------------------------------------------------------------------*/
void ubasic_resume(void) {
  int32_t offset;
  const char *start_pos;
  const char *resume_pos;
  
  if (resume_offset_cell == NULL || program_ptr == NULL) {
    DEBUG_PRINTF("ubasic_resume: Not initialized.\n");
    return;
  }
  
  offset = *resume_offset_cell;
  start_pos = tokenizer_start();
  resume_pos = start_pos + offset;
  
  tokenizer_goto(resume_pos);
  ended = 0;
  
  #if VERBOSE
    DEBUG_PRINTF("ubasic_resume: Resumed from offset %d.\n", offset);
  #endif
}
/*---------------------------------------------------------------------------*/
// Private functions
/*---------------------------------------------------------------------------*/
static void accept(int token){
  if(token != tokenizer_token()) {
    DEBUG_PRINTF("accept: Token not what was expected (expected '%s', got %s).\n",
    tokenizer_token_name(token),
    tokenizer_token_name(tokenizer_token()));
    runtime_error("TS", "Token syntax mismatch", current_line_number);
    return;
  }
  DEBUG_PRINTF("accept: Expected '%s', got it.\n", tokenizer_token_name(token));
  tokenizer_next();
}
/*---------------------------------------------------------------------------*/
// string additions
/*---------------------------------------------------------------------------*/
static ubasic_string_state_t *str_state(void) {
  return string_state_mem;
}

static char *str_pool_data(void) {
  /* String pool is in the dynamic region, accessed via absolute offsets */
  return (char *)mem_base;
}

static void str_pool_compact(void) {
  ubasic_string_state_t *h;
  uint16_t old_off[UBASIC_VARIABLE_COUNT];
  uint16_t old_base;
  uint16_t string_state_offset;
  uint16_t newpos;
  int i;
  size_t total_size;

  if (mem_base == NULL) {
    return;
  }
  h = str_state();
  if (h == NULL) {
    return;
  }
  
  /* Calculate string state offset */
  string_state_offset = (uint16_t)(mem_capacity_bytes - UBASIC_VARIABLES_SIZE - UBASIC_STRING_STATE_SIZE);
  
  /* Save old offsets and copy all active strings to scratch buffer */
  memcpy(old_off, h->var_off, sizeof(old_off));
  old_base = h->pool_base;
  
  /* Copy active string data to scratch buffer */
  if (old_base < string_state_offset) {
    size_t used = string_state_offset - old_base;
    if (used > MAX_BUFFERLEN) {
      ended = 1;
      return;
    }
    memcpy(stringbuffer, mem_base + old_base, used);
  }
  
  /* Repack strings from TOP down (just below string_state) */
  newpos = string_state_offset;
  
  for (i = 0; i < UBASIC_VARIABLE_COUNT; i++) {
    uint16_t o = old_off[i];
    const char *src;
    size_t len;

    if (o == 0) {
      h->var_off[i] = 0;
      continue;
    }
    
    /* Validate old offset */
    if (o < old_base || o >= string_state_offset) {
      h->var_off[i] = 0;
      continue;
    }
    
    /* Get string from scratch buffer */
    src = stringbuffer + (o - old_base);
    len = strlen(src);
    if (len > (size_t)MAX_STRINGVARLEN) {
      len = (size_t)MAX_STRINGVARLEN;
    }
    
    /* Check if we have space (growing down from newpos) */
    if (newpos < h->pool_min + len + 1) {
      DEBUG_PRINTF("str_pool_compact: Out of memory during compaction.\n");
      ended = 1;
      return;
    }
    
    /* Allocate downward */
    newpos -= (uint16_t)(len + 1);
    memcpy(mem_base + newpos, src, len);
    mem_base[newpos + len] = '\0';
    h->var_off[i] = newpos;
  }
  
  h->pool_base = newpos;
  
  #if VERBOSE
    DEBUG_PRINTF("str_pool_compact: Compacted strings, new base=%u, freed %u bytes.\n",
                 (unsigned)newpos, (unsigned)(newpos - old_base));
  #endif
}

static void var_init() {
   int i;
   ubasic_string_state_t *h;
   size_t string_state_offset;

   freebufptr = 0;
   for (i=0; i<UBASIC_VARIABLE_COUNT; i++) 
      set_variable(i, 0);
   if (mem_base != NULL && mem_capacity_bytes > 0) {
     h = str_state();
     if (h != NULL) {
       string_state_offset = mem_capacity_bytes - UBASIC_VARIABLES_SIZE - UBASIC_STRING_STATE_SIZE;
       h->pool_base = (uint16_t)string_state_offset;
       h->pool_min = UBASIC_MEM_PROGRAM_OFFSET + 1;
       memset(h->var_off, 0, sizeof(h->var_off));
     }
   }
}
/*---------------------------------------------------------------------------*/
static int string_space_check(int l) {
   // returns true if not enough room for new string
   int i;
   i = ((MAX_BUFFERLEN - freebufptr) <= (l + 2)); // +2 to play it safe
   if (i) {
      ended = 1;
   }
   return i;
}
/*---------------------------------------------------------------------------*/
static char* scpy(const char *s1) { // return a copy of s1
   int bp = freebufptr;
   int l;
   l = strlen(s1);
   if (string_space_check(l)) 
      return nullstring;
   strcpy(stringbuffer+bp, s1);
   freebufptr = bp + l + 1;
   return stringbuffer+bp;
}
/*---------------------------------------------------------------------------*/
static char* sconcat(const char *s1, const char*s2) { // return the concatenation of s1 and s2
   int bp = freebufptr;   
   int rp = bp;
   int l1, l2;
   l1 = strlen(s1);
   l2 = strlen(s2);
   if (string_space_check(l1+l2))
      return nullstring;
   strcpy((stringbuffer+bp), s1);
   bp += l1;
   if (l1 == MAX_STRINGVARLEN) {
      freebufptr = bp + 1;
	  return (stringbuffer + rp); 
   }
   l2 = strlen(s2);
   strcpy((stringbuffer+bp), s2);
   if (l1 + l2 > MAX_STRINGVARLEN) {
      l2 = MAX_STRINGVARLEN - l1;
	  // truncate
	  *(stringbuffer + bp + l2) = '\0';
   }   
   freebufptr = bp + l2 + 1;
   return (stringbuffer+rp);   
}
/*---------------------------------------------------------------------------*/
static char* sleft(const char *s1, int l) { // return the left l chars of s1
   int bp = freebufptr;
   int rp = bp;
   int i;
   if (l<1) 
     return scpy(nullstring);
   if (string_space_check(l))
      return nullstring;
   if (strlen(s1) <=l) {
      return scpy(s1);
   } else {
      for (i=0; i<l; i++) {
	     *(stringbuffer +bp) = *s1;
		 bp++;
		 s1++;
	  }
	  *(stringbuffer + bp) = '\0';
	  freebufptr = bp+1;
	
   }
   return stringbuffer + rp;
}
/*---------------------------------------------------------------------------*/
static char* sright(const char *s1, int l) { // return the right l chars of s1
   int bp = freebufptr;
   int rp = bp;
   int i, j;
   j = strlen(s1);
   if (l<1) 
     return scpy(nullstring);
   if (string_space_check(l))
      return nullstring;
   if (j <= l) {
      return scpy(s1);
   } else {
      for (i=0; i<l; i++) {
	     *(stringbuffer + bp) = *(s1 + j-l);
		 bp++;
		 s1++;
	  }
	  *(stringbuffer + bp) = '\0';
	  freebufptr = bp+1;
	
   }
   return stringbuffer + rp;
}
/*---------------------------------------------------------------------------*/
static char* smid(const char *s1, int l1, int l2) { // return the l2 chars of s1 starting at offset l1
   int bp = freebufptr;
   int rp = bp;
   int i, j;
   j = strlen(s1);
   if (l2<1 || l1>j) 
      return scpy(nullstring);
   if (string_space_check(l2))
      return nullstring;
   if (l2 > j-l1)
     l2 = j-l1;
   for (i=l1; i<l1+l2; i++) {
      *(stringbuffer + bp) = *(s1 + l1 -1);
      bp++;
      s1++;
   }
   *(stringbuffer + bp) = '\0';
   freebufptr = bp+1;
   return stringbuffer + rp;
}
/*---------------------------------------------------------------------------*/
static char* sstr(VARIABLE_TYPE j) { // return the value j as a string
   int bp = freebufptr;
   int rp = bp;
   if (string_space_check(32))
      return nullstring;
   sprintf((stringbuffer+bp),"%g",j);
   freebufptr = bp + strlen(stringbuffer+bp) + 1;
   return stringbuffer + rp;
}
/*---------------------------------------------------------------------------*/
static char* schr(int j) { // return the character whose ASCII code is j
   int bp = freebufptr;
   int rp = bp;
   
   if (string_space_check(1))
      return nullstring;
   sprintf((stringbuffer+bp),"%c",j);
   
   freebufptr = bp + 2;
   return stringbuffer + rp;
}
/*---------------------------------------------------------------------------*/
static int sinstr(int j, const char *s, const char *s1) { // return the position of s1 in s (or 0) 
   char *p;
   p = strstr(s+j, s1);
   if (p == NULL)
      return 0;
   return (p - s + 1);
}
/*---------------------------------------------------------------------------*/
static char* sfactor() { // string form of factor
   char *r, *s;
   int i, j;
   switch(tokenizer_token()) {
       case TOKENIZER_LEFTPAREN:
	      accept(TOKENIZER_LEFTPAREN);
		  r = sexpr();
		  accept(TOKENIZER_RIGHTPAREN);
		  break;
	   case TOKENIZER_STRING:
	      tokenizer_string(string, sizeof(string));
		  r= scpy(string);
  	      accept(TOKENIZER_STRING);
	      break;
 	case TOKENIZER_LEFT$:
	      accept(TOKENIZER_LEFT$);
		  accept(TOKENIZER_LEFTPAREN);
          s = sexpr();
		  accept(TOKENIZER_COMMA);
		  i = expr();
		  r = sleft(s,i);
		  accept(TOKENIZER_RIGHTPAREN);
          break;
	case TOKENIZER_RIGHT$:
	      accept(TOKENIZER_RIGHT$);
		  accept(TOKENIZER_LEFTPAREN);
		  s = sexpr();
		  accept(TOKENIZER_COMMA);
		  i = expr();
		  r = sright(s,i);
		  accept(TOKENIZER_RIGHTPAREN);
          break;
	case TOKENIZER_MID$:
	      accept(TOKENIZER_MID$);
		  accept(TOKENIZER_LEFTPAREN);
		  s = sexpr();
		  accept(TOKENIZER_COMMA);
		  i = expr();
		  if (tokenizer_token() == TOKENIZER_COMMA) {
		     accept(TOKENIZER_COMMA);
			 j = expr();
		  } else {
		     j = 999; // ensure we get all of it
		  }
		  r = smid(s,i,j);
		  accept(TOKENIZER_RIGHTPAREN);
          break;
    case TOKENIZER_STR$:
	      accept(TOKENIZER_STR$);
	      j = expr();
		  r = sstr(j);
	      break;
	case TOKENIZER_CHR$:
	     accept(TOKENIZER_CHR$);
		 j = expr();
		 if (j<0 || j>255)
		    j = 0;
		 r = schr(j);
		 break;
	default:
	      {
	        int var = tokenizer_variable_num();
	        uint16_t idx1 = 0, idx2 = 0, idx3 = 0;
	        accept(TOKENIZER_STRINGVARIABLE);
	        
	        /* Check for array indexing */
	        if (tokenizer_token() == TOKENIZER_LEFTPAREN) {
	          accept(TOKENIZER_LEFTPAREN);
	          idx1 = (uint16_t)expr();
	          
	          if (tokenizer_token() == TOKENIZER_COMMA) {
	            accept(TOKENIZER_COMMA);
	            idx2 = (uint16_t)expr();
	            
	            if (tokenizer_token() == TOKENIZER_COMMA) {
	              accept(TOKENIZER_COMMA);
	              idx3 = (uint16_t)expr();
	            }
	          }
	          
	          accept(TOKENIZER_RIGHTPAREN);
	          r = get_stringarray_element(var, idx1, idx2, idx3);
	        } else {
	          r = get_stringvariable(var);
	        }
	      }
	      break;
	}
   return r;
}
/*---------------------------------------------------------------------------*/
static char* sexpr(void) { // string form of expr
   char *s1, *s2;
   int op;
   s1 = sfactor();
   op = tokenizer_token();
   DEBUG_PRINTF("sexpr s1= '%s' op= %d\n", s1, op);  
   while(op == TOKENIZER_PLUS) {
      tokenizer_next();
	  s2 = sfactor();
	  s1 = sconcat(s1,s2);
	  op = tokenizer_token();
   }
   DEBUG_PRINTF("sexpr returning s1= '%s'\n", s1);  

   return s1;
}
/*---------------------------------------------------------------------------*/
static int slogexpr() { // string logical expression
   char *s1, *s2;
   int op;
   int r = 0;
   s1 = sexpr();
   op = tokenizer_token();
   tokenizer_next();
   switch(op) {
      case TOKENIZER_EQ:
	     s2 = sexpr();
	     r = (strcmp(s1,s2) == 0);
		 break;
   }
   return r;
}
/*---------------------------------------------------------------------------*/
// end of string additions
/*---------------------------------------------------------------------------*/
static VARIABLE_TYPE varfactor(void) {
  VARIABLE_TYPE r;
  DEBUG_PRINTF("varfactor: obtaining %g from variable %d.\n", get_variable(tokenizer_variable_num()), tokenizer_variable_num());
  uint16_t idx1 = 0, idx2 = 0, idx3 = 0;
  r = get_variable(tokenizer_variable_num());
  accept(TOKENIZER_VARIABLE);
  
  /* Check for array indexing */
  if (tokenizer_token() == TOKENIZER_LEFTPAREN) {
    accept(TOKENIZER_LEFTPAREN);
    idx1 = (uint16_t)expr();
    
    if (tokenizer_token() == TOKENIZER_COMMA) {
      accept(TOKENIZER_COMMA);
      idx2 = (uint16_t)expr();
      
      if (tokenizer_token() == TOKENIZER_COMMA) {
        accept(TOKENIZER_COMMA);
        idx3 = (uint16_t)expr();
      }
    }
    
    accept(TOKENIZER_RIGHTPAREN);
    r = get_array_element(var, idx1, idx2, idx3);
  } else {
    r = get_variable(var);
  }
  
  return r;
}
/*---------------------------------------------------------------------------*/
static VARIABLE_TYPE factor(void) {
  VARIABLE_TYPE r;
 // string function additions
  int j;
  char *s, *s1;
  
  DEBUG_PRINTF("factor: token '%s'.\n", tokenizer_token_name(tokenizer_token()));
  switch(tokenizer_token()) {
     case TOKENIZER_LEN:
      accept(TOKENIZER_LEN);
      r = strlen(sexpr());
      break;  
    case TOKENIZER_VAL:
     accept(TOKENIZER_VAL);
     r = atoi(sexpr());
	 break;
   case TOKENIZER_ASC:
    accept(TOKENIZER_ASC);
	s = sexpr();
	r = *s; 
	break;
   case TOKENIZER_INSTR:
    accept(TOKENIZER_INSTR);
	accept(TOKENIZER_LEFTPAREN);
	j = 1;
	if (tokenizer_token() == TOKENIZER_NUMBER) {
	  j = tokenizer_num();
	  accept(TOKENIZER_NUMBER);
	  accept(TOKENIZER_COMMA);
	} 
	if (j <1)
	   return 0;
	s = sexpr();
	accept(TOKENIZER_COMMA);
	s1 = sexpr();
	accept(TOKENIZER_RIGHTPAREN);
	r = sinstr(j, s, s1);
	break;	
 // end of string additions
 // math functions
  case TOKENIZER_ABS:
    accept(TOKENIZER_ABS);
    accept(TOKENIZER_LEFTPAREN);
    r = expr();
    accept(TOKENIZER_RIGHTPAREN);
    r = (r < 0) ? -r : r;
    break;
  case TOKENIZER_INT:
    accept(TOKENIZER_INT);
    accept(TOKENIZER_LEFTPAREN);
    r = floor(expr());
    accept(TOKENIZER_RIGHTPAREN);
    break;
  case TOKENIZER_SGN:
    accept(TOKENIZER_SGN);
    accept(TOKENIZER_LEFTPAREN);
    r = expr();
    accept(TOKENIZER_RIGHTPAREN);
    r = (r > 0) ? 1 : ((r < 0) ? -1 : 0);
    break;
  case TOKENIZER_SQR:
    accept(TOKENIZER_SQR);
    accept(TOKENIZER_LEFTPAREN);
    r = expr();
    accept(TOKENIZER_RIGHTPAREN);
    if(r < 0) {
      runtime_error("DM", "SQR domain error", current_line_number);
      return 0;
    }
    r = sqrt(r);
    break;
  case TOKENIZER_RND:
    accept(TOKENIZER_RND);
    accept(TOKENIZER_LEFTPAREN);
    r = (rand() / (double)RAND_MAX) * expr();
    accept(TOKENIZER_RIGHTPAREN);
    break;
  case TOKENIZER_SIN:
    accept(TOKENIZER_SIN);
    accept(TOKENIZER_LEFTPAREN);
    r = sin(expr());
    accept(TOKENIZER_RIGHTPAREN);
    break;
  case TOKENIZER_COS:
    accept(TOKENIZER_COS);
    accept(TOKENIZER_LEFTPAREN);
    r = cos(expr());
    accept(TOKENIZER_RIGHTPAREN);
    break;
  case TOKENIZER_TAN:
    accept(TOKENIZER_TAN);
    accept(TOKENIZER_LEFTPAREN);
    r = tan(expr());
    accept(TOKENIZER_RIGHTPAREN);
    break;
  case TOKENIZER_ATN:
    accept(TOKENIZER_ATN);
    accept(TOKENIZER_LEFTPAREN);
    r = atan(expr());
    accept(TOKENIZER_RIGHTPAREN);
    break;
  case TOKENIZER_EXP:
    accept(TOKENIZER_EXP);
    accept(TOKENIZER_LEFTPAREN);
    r = exp(expr());
    accept(TOKENIZER_RIGHTPAREN);
    if(!isfinite(r)) {
      runtime_error("OF", "EXP overflow", current_line_number);
      return 0;
    }
    break;
  case TOKENIZER_LOG:
    accept(TOKENIZER_LOG);
    accept(TOKENIZER_LEFTPAREN);
    r = expr();
    accept(TOKENIZER_RIGHTPAREN);
    if(r <= 0) {
      runtime_error("DM", "LOG domain error", current_line_number);
      return 0;
    }
    r = log(r);
    break;
  case TOKENIZER_FN:
    {
      int func_index;
      VARIABLE_TYPE arg_value;
      VARIABLE_TYPE saved_param_value;
      int var_num;
      const char *saved_pos;
      const char *fn_expr_start;

      accept(TOKENIZER_FN);

      if (tokenizer_token() != TOKENIZER_VARIABLE) {
        runtime_error("TS", "Expected function name after FN", current_line_number);
        return 0;
      }

      var_num = tokenizer_variable_num();
      if (var_num < 0 || var_num >= MAX_FN_DEFS) {
        runtime_error("TS", "Invalid FN function name", current_line_number);
        return 0;
      }
      func_index = var_num;
      accept(TOKENIZER_VARIABLE);

      if (!fn_table[func_index].defined) {
        runtime_error("TS", "FN function not defined", current_line_number);
        return 0;
      }

      accept(TOKENIZER_LEFTPAREN);
      
      /* Evaluate argument */
      arg_value = expr();
      accept(TOKENIZER_RIGHTPAREN);
      
      /* Save current parameter variable value */
      saved_param_value = get_variable(fn_table[func_index].param_var);
      
      /* Set parameter to argument value */
      set_variable(fn_table[func_index].param_var, arg_value);

      #if DEBUG
        DEBUG_PRINTF("factor: Set param var %d to %d (was %d)\n",
                     fn_table[func_index].param_var, arg_value, saved_param_value);
      #endif
      
      /* Save current tokenizer position */
      saved_pos = tokenizer_pos();
      
      /* Jump to function expression */
      fn_expr_start = program_ptr + fn_table[func_index].expr_start;
      tokenizer_goto(fn_expr_start);
      
      /* Evaluate function expression */
      r = expr();
      
      /* Restore parameter variable */
      set_variable(fn_table[func_index].param_var, saved_param_value);
      
      /* Restore tokenizer position */
      tokenizer_goto(saved_pos);
      
      #if DEBUG
        DEBUG_PRINTF("factor: FN%c(%d) = %d\n", func_letter, arg_value, r);
      #endif
    }
    break;
  /* end of math additions */

  case TOKENIZER_NUMBER:
    r = tokenizer_num();
    DEBUG_PRINTF("factor: number %g.\n", r);
    accept(TOKENIZER_NUMBER);
    break;
  case TOKENIZER_LEFTPAREN:
    accept(TOKENIZER_LEFTPAREN);
    r = expr();
    accept(TOKENIZER_RIGHTPAREN);
    break;
  default:
    r = varfactor();
    break;
  }
  /* math additions */
  /* Handle exponentiation (right-associative) */
  if (tokenizer_token() == TOKENIZER_POWER) {
    VARIABLE_TYPE rhs;
    accept(TOKENIZER_POWER);
    rhs = factor();
    r = pow(r, rhs);
    if(!isfinite(r)) {
      runtime_error("DM", "POWER domain/overflow", current_line_number);
      return 0;
    }
  }
  /* end of math additions */
  DEBUG_PRINTF("term: %g.\n", r);
  return r;
}
/*---------------------------------------------------------------------------*/
static VARIABLE_TYPE term(void) {
  VARIABLE_TYPE f1, f2;
  int op;
  if (tokenizer_stringlookahead()) {
    f1 = slogexpr();
  } else {
   f1 = factor();
   op = tokenizer_token();
   DEBUG_PRINTF("term: token '%s'.\n", tokenizer_token_name(op));
   while(op == TOKENIZER_ASTR ||
     op == TOKENIZER_SLASH ||
     op == TOKENIZER_MOD) {
     tokenizer_next();
     f2 = factor();
     DEBUG_PRINTF("term: %g %s %g\n", f1, tokenizer_token_name(op), f2);
     switch(op) {
       case TOKENIZER_ASTR:
        f1 = f1 * f2;
        break;
       case TOKENIZER_SLASH:
      if(f2 == 0) {
        runtime_error("/0", "Division by zero", current_line_number);
        return 0;
      }
        f1 = f1 / f2;
        break;
       case TOKENIZER_MOD:
        if(f2 == 0) {
          runtime_error("/0", "Modulo by zero", current_line_number);
          return 0;
        }
        f1 = fmod(f1, f2);
        break;
     }
     op = tokenizer_token();
   }	 
  }
  DEBUG_PRINTF("term: factor=%g.\n", f1);
  return f1;
}
/*---------------------------------------------------------------------------*/
static VARIABLE_TYPE expr(void){
  VARIABLE_TYPE t1, t2;
  int op;
  int unary_minus = 0;
  
  /* Handle unary + or - */
  if (tokenizer_token() == TOKENIZER_PLUS) {
    accept(TOKENIZER_PLUS);
  } else if (tokenizer_token() == TOKENIZER_MINUS) {
    accept(TOKENIZER_MINUS);
    unary_minus = 1;
  }

  t1 = term();
  
  /* Apply unary minus if present */
  if (unary_minus) {
    t1 = -t1;
  }
  
  op = tokenizer_token();
  DEBUG_PRINTF("expr: token %s.\n", tokenizer_token_name(op));
  while(op == TOKENIZER_PLUS ||
       op == TOKENIZER_MINUS) {
    tokenizer_next();
    t2 = term();
    DEBUG_PRINTF("expr: %g %s %g.\n", t1, tokenizer_token_name(op), t2);
    switch(op) {
    case TOKENIZER_PLUS:
      t1 = t1 + t2;
      break;
    case TOKENIZER_MINUS:
      t1 = t1 - t2;
      break;
    }
    op = tokenizer_token();
  }
  DEBUG_PRINTF("expr: term=%g.\n", t1);
  return t1;
}
/*---------------------------------------------------------------------------*/
static int relation(void){
  VARIABLE_TYPE r1, r2;
  int op;

  r1 = expr();
  op = tokenizer_token();
  DEBUG_PRINTF("relation: token %s.\n", tokenizer_token_name(op));
  if(op == TOKENIZER_LT ||
     op == TOKENIZER_GT ||
     op == TOKENIZER_EQ) {
    tokenizer_next();

    // Handle combined operators like <=, >=, <>

    if (op == TOKENIZER_LT && tokenizer_token() == TOKENIZER_GT) {
      op = TOKENIZER_NE;
      tokenizer_next();
    } else if (op == TOKENIZER_LT && tokenizer_token() == TOKENIZER_EQ) {
      op = TOKENIZER_LTE;
      tokenizer_next();
    } else if (op == TOKENIZER_GT && tokenizer_token() == TOKENIZER_EQ) {
      op = TOKENIZER_GTE;
      tokenizer_next();
    }

    r2 = expr();
    DEBUG_PRINTF("relation: %g %s %g.\n", r1, tokenizer_token_name(op), r2);
    switch(op) {
    case TOKENIZER_LT:
      r1 = r1 < r2;
      break;
    case TOKENIZER_LTE:
      r1 = r1 <= r2;
      break;
    case TOKENIZER_GT:
      r1 = r1 > r2;
      break;
    case TOKENIZER_GTE:
      r1 = r1 >= r2;
      break;
    case TOKENIZER_EQ:
      r1 = r1 == r2;
      break;
    case TOKENIZER_NE:
      r1 = r1 != r2;
      break;
    }
  }
  op = tokenizer_token();
  while(op == TOKENIZER_AND ||
        op == TOKENIZER_OR) {
    tokenizer_next();
    r2 = relation();
    DEBUG_PRINTF("relation: %g %s %g.\n", r1, tokenizer_token_name(op), r2);
    switch(op) {
    case TOKENIZER_AND:
      r1 = r1 && r2;
      break;
    case TOKENIZER_OR:
      r1 = r1 || r2;
      break;
    }
    op = tokenizer_token();
  }
  DEBUG_PRINTF("relation: expr=%g.\n", r1);
  return r1;
}
/*---------------------------------------------------------------------------*/
static void index_free(void) {
  if(line_index_head != NULL) {
    line_index_current = line_index_head;
    do {
      DEBUG_PRINTF("index_free: Freeing index for line %u.\n", line_index_current->line_number);
      line_index_head = line_index_current;
      line_index_current = line_index_current->next;
      free(line_index_head);
    } while (line_index_current != NULL);
    line_index_head = NULL;
  }
}
/*---------------------------------------------------------------------------*/
static char const* index_find(uint32_t linenum) {
  struct line_index *lidx;
  lidx = line_index_head;

  #if DEBUG
  int step = 0;
  #endif

  while(lidx != NULL && lidx->line_number != linenum) {
    lidx = lidx->next;

    #if DEBUG
    	#if VERBOSE
      		if(lidx != NULL) {
        		DEBUG_PRINTF("index_find: Step %3d. Found index for line %u: %td.\n",
        		step,
        		lidx->line_number,
        		lidx->program_text_position - tokenizer_start());
      		}
      		step++;
    	#endif
    #endif
  }
  if(lidx != NULL && lidx->line_number == linenum) {
    #if DEBUG
    	#if VERBOSE
      		DEBUG_PRINTF("index_find: Returning index for line %u.\n", linenum);
    	#endif
    #endif
    return lidx->program_text_position;
  }
  DEBUG_PRINTF("index_find: Returning NULL.\n", linenum);
  return NULL;
}
/*---------------------------------------------------------------------------*/
static void index_add(uint32_t linenum, char const* sourcepos) {
  if(line_index_head != NULL && index_find(linenum)) {
    return;
  }

  struct line_index *new_lidx;

  new_lidx = malloc(sizeof(struct line_index));
  new_lidx->line_number = linenum;
  new_lidx->program_text_position = sourcepos;
  new_lidx->next = NULL;

  if(line_index_head != NULL) {
    line_index_current->next = new_lidx;
    line_index_current = line_index_current->next;
  } else {
    line_index_current = new_lidx;
    line_index_head = line_index_current;
  }
  #if DEBUG
  	#if VERBOSE
		DEBUG_PRINTF("index_add: Adding index for line %u: %td.\n", linenum,
			sourcepos - tokenizer_start());
		#endif
	#endif
}
/*---------------------------------------------------------------------------*/
static void jump_linenum_slow(uint32_t linenum) {
  DEBUG_PRINTF("jump_linenum_slow: Looking for line %u.\n", linenum);
  tokenizer_init(program_ptr);
  while(tokenizer_linenum() != linenum) {
    do {
      tokenizer_skip();
    } while(tokenizer_token() != TOKENIZER_NUMBER &&
            tokenizer_token() != TOKENIZER_ENDOFINPUT);
	#if DEBUG
      #if VERBOSE
        DEBUG_PRINTF("jump_linenum_slow: Found line %u.\n", tokenizer_linenum());
	  #endif
	#endif
    if(tokenizer_token() == TOKENIZER_ENDOFINPUT) {
      DEBUG_PRINTF("jump_linenum_slow: Line %u not found!\n", linenum);
      runtime_error("UL", "Undefined line target", current_line_number);
      return;
    }
  }
  DEBUG_PRINTF("jump_linenum_slow: Successfully jumped to line %u.\n", linenum);
}
/*---------------------------------------------------------------------------*/
static void jump_linenum(uint32_t linenum) {
  char const* pos = index_find(linenum);
  if(pos != NULL) {
    DEBUG_PRINTF("jump_linenum: Going to line %u.\n", linenum);
    tokenizer_goto(pos);
  } else {
    /* We'll try to find a yet-unindexed line to jump to. */
    DEBUG_PRINTF("jump_linenum: Calling jump_linenum_slow for line %u.\n", linenum);
    jump_linenum_slow(linenum);
  }
}
/*---------------------------------------------------------------------------*/
static void goto_statement(void) {
  accept(TOKENIZER_GOTO);
  DEBUG_PRINTF("goto_statement: goto.\n");
  jump_linenum(tokenizer_linenum());
}
/*---------------------------------------------------------------------------*/
static void on_statement(void) {
  int index;
  int line_numbers[20];
  int count = 0;
  int is_gosub;
  
  accept(TOKENIZER_ON);
  
  /* Evaluate expression to get index (1-based) */
  index = expr();
  
  /* Determine if GOTO or GOSUB */
  if (tokenizer_token() == TOKENIZER_GOTO) {
    accept(TOKENIZER_GOTO);
    is_gosub = 0;
  } else if (tokenizer_token() == TOKENIZER_GOSUB) {
    accept(TOKENIZER_GOSUB);
    is_gosub = 1;
  } else {
    DEBUG_PRINTF("on_statement: Expected GOTO or GOSUB.\n");
    runtime_error("TS", "Unsupported statement", current_line_number);
    ended = 1;
    return;
  }
  
  /* Parse comma-separated list of line numbers */
  // This is hardcoded to a maximum of 20 line numbers for simplicity.
  // In a more robust implementation, this could continue until a \n

  while (count < 20 && tokenizer_token() == TOKENIZER_NUMBER) {
    line_numbers[count] = tokenizer_linenum();
    count++;
    accept(TOKENIZER_NUMBER);
    
    if (tokenizer_token() == TOKENIZER_COMMA) {
      accept(TOKENIZER_COMMA);
    } else {
      break;
    }
  }
  
  // Unless all the entries are consumed we are left mid statement,
  //  so we need to consume the rest of the line

  accept(TOKENIZER_LF);
  
  /* Execute if index is in valid range (1-based) */
  if (index >= 1 && index <= count) {
    uint32_t target_line = line_numbers[index - 1];
    
    if (is_gosub) {
      /* GOSUB: push return address and jump */
      if (*gosub_depth_cell < UBASIC_MAX_GOSUB_STACK_DEPTH) {
        gosub_push(tokenizer_linenum());
        jump_linenum(target_line);
      } else {
        DEBUG_PRINTF("on_statement: gosub stack exhausted.\n");
        runtime_error("GS", "GOSUB stack overflow", current_line_number);
      }
    } else {
      /* GOTO: just jump */
      jump_linenum(target_line);
    }
  }
  /* If index out of range, continue to next statement (do nothing) */
  
  DEBUG_PRINTF("on_statement: index=%d, count=%d, is_gosub=%d\n", index, count, is_gosub);
}
static void print_statement(void) {
  // string additions - buffer for complete line
  static char buf[128];
  int buf_remain;
  buf[0]=0;
  buf_remain = sizeof(buf) - 1;
  // end of string additions
  accept(TOKENIZER_PRINT);
  DEBUG_PRINTF("print_statement: Loop.\n");
  do {
    if(tokenizer_token() == TOKENIZER_STRING) {
      tokenizer_string(string, sizeof(string));
      int used = snprintf(buf+strlen(buf), buf_remain, "%s", string);
      buf_remain -= used;
      tokenizer_next();
    } else if(tokenizer_token() == TOKENIZER_COMMA) {
      int used = snprintf(buf+strlen(buf), buf_remain, "%s", " ");
      buf_remain -= used;
      tokenizer_next();
    } else if(tokenizer_token() == TOKENIZER_SEMICOLON) {
      tokenizer_next();
    } else if(tokenizer_token() == TOKENIZER_VARIABLE ||
      tokenizer_token() == TOKENIZER_NUMBER) {
      int used = snprintf(buf+strlen(buf), buf_remain, "%g", expr());
      buf_remain -= used;
	} else if (tokenizer_token() == TOKENIZER_CR){
		tokenizer_next();
    } else {
	  // string additions
      if (tokenizer_stringlookahead()) {
          int used = snprintf(buf+strlen(buf), buf_remain, "%s", sexpr());
          buf_remain -= used;
      } else {
         int used = snprintf(buf+strlen(buf), buf_remain, "%g", expr());
         buf_remain -= used;
	  }
    if (ended) {
      return;
    }
	  // end of string additions
	  continue;
    }
  if (ended) {
    return;
  }
  } while(tokenizer_token() != TOKENIZER_LF &&
	  tokenizer_token() != TOKENIZER_ENDOFINPUT);
  out_function(buf);
  out_function("\n");
  DEBUG_PRINTF("print_statement: End of print.\n");
  tokenizer_next();
}
/*---------------------------------------------------------------------------*/
static void input_statement(void) {
  static char input_buf[256];
  char *input_ptr;
  char *token_start;
  int var;
  int is_string;
  int has_prompt = 0;
  
  accept(TOKENIZER_INPUT);
  
  /* Check for optional prompt string */
  if (tokenizer_token() == TOKENIZER_STRING) {
    tokenizer_string(string, sizeof(string));
    out_function(string);
    has_prompt = 1;
    accept(TOKENIZER_STRING);
    
    /* Prompt can be followed by semicolon or comma */
    if (tokenizer_token() == TOKENIZER_SEMICOLON) {
      accept(TOKENIZER_SEMICOLON);
    } else if (tokenizer_token() == TOKENIZER_COMMA) {
      accept(TOKENIZER_COMMA);
    }
    
    /* Always add ? prompt after custom prompt */
    out_function("? ");
  } else {
    /* Show default prompt if no custom prompt */
    out_function("? ");
  }
  
  /* Read input line */
  in_function(input_buf, sizeof(input_buf));
  input_ptr = input_buf;
  
  DEBUG_PRINTF("input_statement: Read input '%s'\n", input_buf);
  
  /* Parse variables and assign values */
  do {
    /* Determine variable type */
    if (tokenizer_token() == TOKENIZER_VARIABLE) {
      var = tokenizer_variable_num();
      is_string = 0;
      accept(TOKENIZER_VARIABLE);
    } else if (tokenizer_token() == TOKENIZER_STRINGVARIABLE) {
      var = tokenizer_variable_num();
      is_string = 1;
      accept(TOKENIZER_STRINGVARIABLE);
    } else {
      DEBUG_PRINTF("input_statement: Expected variable.\n");
      ended = 1;
      return;
    }
    
    /* Skip leading whitespace in input */
    while (*input_ptr == ' ' || *input_ptr == '\t') {
      input_ptr++;
    }
    
    /* Parse value from input */
    if (is_string) {
      /* String variable - read until comma or end */
      token_start = input_ptr;
      while (*input_ptr != ',' && *input_ptr != '\0') {
        input_ptr++;
      }
      
      /* Copy string value */
      if (input_ptr > token_start) {
        size_t len = input_ptr - token_start;
        if (len > MAX_STRINGVARLEN) {
          len = MAX_STRINGVARLEN;
        }
        memcpy(string, token_start, len);
        string[len] = '\0';
        
        /* Trim trailing whitespace */
        while (len > 0 && (string[len-1] == ' ' || string[len-1] == '\t' || string[len-1] == '\r' || string[len-1] == '\n')) {
          len--;
          string[len] = '\0';
        }
        
        set_stringvariable(var, string);
      } else {
        set_stringvariable(var, "");
      }
    } else {
      /* Numeric variable */
      VARIABLE_TYPE value;
      value = strtod(input_ptr, &input_ptr);
      set_variable(var, value);
    }
    
    /* Skip comma in input if present */
    if (*input_ptr == ',') {
      input_ptr++;
    }
    
    /* Check for more variables */
    if (tokenizer_token() == TOKENIZER_COMMA) {
      accept(TOKENIZER_COMMA);
    } else {
      break;
    }
  } while (tokenizer_token() != TOKENIZER_LF && 
           tokenizer_token() != TOKENIZER_ENDOFINPUT);
  
  accept(TOKENIZER_LF);
  DEBUG_PRINTF("input_statement: Input complete.\n");
}
/*---------------------------------------------------------------------------*/
static void data_statement(void){
  /* DATA statement - skip during normal execution */
  accept(TOKENIZER_DATA);
  DEBUG_PRINTF("data_statement: Skipping DATA.\n");
  tokenizer_skip();
}
/*---------------------------------------------------------------------------*/
static void restore_statement(void){
  /* RESTORE statement - reset DATA pointer to start of program */
  accept(TOKENIZER_RESTORE);
  accept(TOKENIZER_LF);
  
  *data_ptr_cell = 0;  /* Reset to program start */
  DEBUG_PRINTF("restore_statement: DATA pointer reset to start.\n");
}
/*---------------------------------------------------------------------------*/
static void def_statement(void) {
  /* DEF FN statement - define a user function
   * Syntax: DEF FN letter(variable) = expression
   */
  int func_index;
  int param_var;
  const char *expr_start_ptr;
  const char *expr_end_ptr;
  uint16_t expr_start_offset;
  uint16_t expr_end_offset;

  accept(TOKENIZER_DEF);
  accept(TOKENIZER_FN);
  
  /* Get function letter (A-Z) - tokenizer sees it as a variable */
  #if DEBUG
    DEBUG_PRINTF("def_statement: Next token is '%s'\n", tokenizer_token_name(tokenizer_token()));
  #endif
  
  if (tokenizer_token() != TOKENIZER_VARIABLE) {
    runtime_error("TS", "Expected function name in DEF FN", current_line_number);
    return;
  }
  
  /* Function names remain single-letter (a-z only). */
  func_index = tokenizer_variable_num();
  if (func_index < 0 || func_index >= MAX_FN_DEFS) {
    runtime_error("TS", "Invalid DEF FN function name", current_line_number);
    return;
  }
  accept(TOKENIZER_VARIABLE);

  accept(TOKENIZER_LEFTPAREN);
  if (tokenizer_token() != TOKENIZER_VARIABLE) {
    runtime_error("TS", "Expected DEF FN parameter", current_line_number);
    return;
  }
  param_var = tokenizer_variable_num();
  if (param_var < 0 || param_var >= UBASIC_VARIABLE_COUNT) {
    runtime_error("TS", "Invalid DEF FN parameter", current_line_number);
    return;
  }
  accept(TOKENIZER_VARIABLE);
  accept(TOKENIZER_RIGHTPAREN);
  accept(TOKENIZER_EQ);

  expr_start_ptr = tokenizer_pos();
  while (tokenizer_token() != TOKENIZER_LF &&
         tokenizer_token() != TOKENIZER_CR &&
         tokenizer_token() != TOKENIZER_ENDOFINPUT) {
    tokenizer_next();
  }
  expr_end_ptr = tokenizer_pos();

  expr_start_offset = (uint16_t)(expr_start_ptr - program_ptr);
  expr_end_offset = (uint16_t)(expr_end_ptr - program_ptr);

  fn_table[func_index].param_var = (uint16_t)param_var;
  fn_table[func_index].expr_start = expr_start_offset;
  fn_table[func_index].expr_end = expr_end_offset;
  fn_table[func_index].defined = 1;

  accept(TOKENIZER_LF);
}
/*---------------------------------------------------------------------------*/
static void read_statement(void){
  /* READ statement - read values from DATA statements
   * Based on C# working implementation:
   * 1. Save current tokenizer position
   * 2. Initialize tokenizer at data_ptr offset
   * 3. Search forward for next DATA statement
   * 4. Read the next value from DATA
   * 5. Update data_ptr offset
   * 6. Restore tokenizer position
   */
  const char *saved_pos;
  const char *data_pos;
  int var;
  uint16_t idx1 = 0, idx2 = 0, idx3 = 0;
  int is_array = 0;
  int is_string = 0;
  VARIABLE_TYPE value;
  char str_value[MAX_STRINGLEN];
  int found_data;
  
  DEBUG_PRINTF("read_statement: Starting READ statement.\n");
  accept(TOKENIZER_READ);
  
  /* Loop through variables to read */
  do {
    is_array = 0;
    is_string = 0;
    found_data = 0;
    
    /* Determine variable type */
    if (tokenizer_token() == TOKENIZER_STRINGVARIABLE) {
      is_string = 1;
      var = tokenizer_variable_num();
      accept(TOKENIZER_STRINGVARIABLE);
      
      /* Check for string array indexing */
      if (tokenizer_token() == TOKENIZER_LEFTPAREN) {
        is_array = 1;
        accept(TOKENIZER_LEFTPAREN);
        idx1 = (uint16_t)expr();
        if (tokenizer_token() == TOKENIZER_COMMA) {
          accept(TOKENIZER_COMMA);
          idx2 = (uint16_t)expr();
          if (tokenizer_token() == TOKENIZER_COMMA) {
            accept(TOKENIZER_COMMA);
            idx3 = (uint16_t)expr();
          }
        }
        accept(TOKENIZER_RIGHTPAREN);
      }
    } else if (tokenizer_token() == TOKENIZER_VARIABLE) {
      var = tokenizer_variable_num();
      accept(TOKENIZER_VARIABLE);
      
      /* Check for array indexing */
      if (tokenizer_token() == TOKENIZER_LEFTPAREN) {
        is_array = 1;
        accept(TOKENIZER_LEFTPAREN);
        idx1 = (uint16_t)expr();
        if (tokenizer_token() == TOKENIZER_COMMA) {
          accept(TOKENIZER_COMMA);
          idx2 = (uint16_t)expr();
          if (tokenizer_token() == TOKENIZER_COMMA) {
            accept(TOKENIZER_COMMA);
            idx3 = (uint16_t)expr();
          }
        }
        accept(TOKENIZER_RIGHTPAREN);
      }
    } else {
      DEBUG_PRINTF("read_statement: Expected variable\n");
      exit(1);
    }
    
    /* Save current tokenizer position */
    saved_pos = tokenizer_pos();
    
    /* Calculate data_pos from offset and start searching */
    data_pos = tokenizer_start() + *data_ptr_cell;
    tokenizer_goto(data_pos);
    DEBUG_PRINTF("read_statement: Starting search from offset %d\n", *data_ptr_cell);
    
    /* Check if we're continuing from a previous DATA line (data_ptr_cell > 0 and we're at a value) */
    if (*data_ptr_cell > 0 && (tokenizer_token() == TOKENIZER_NUMBER || tokenizer_token() == TOKENIZER_STRING)) {
      /* We're positioned at the next value in the same DATA line, no need to search */
      found_data = 1;
      DEBUG_PRINTF("read_statement: Continuing from previous DATA line\n");
    } else {
      /* Search for next DATA statement */
      DEBUG_PRINTF("read_statement: Searching for DATA statement\n");
      while (tokenizer_token() != TOKENIZER_ENDOFINPUT && !found_data) {
        /* Check current line first, then advance to next line if needed. */
        if (tokenizer_token() == TOKENIZER_NUMBER) {
          tokenizer_next();
          DEBUG_PRINTF("#");
        }
        
        if (tokenizer_token() == TOKENIZER_DATA) {
          accept(TOKENIZER_DATA);
          found_data = 1;
          break;
        }

        if (tokenizer_token() == TOKENIZER_LF) {
          tokenizer_next();
        } else {
          tokenizer_skip();
          DEBUG_PRINTF(".");
        }
      }
    }
    
    if (!found_data) {
      DEBUG_PRINTF("read_statement: Out of DATA\n");
      tokenizer_goto(saved_pos);
      exit(1);
    }
    
    DEBUG_PRINTF("read_statement: After finding DATA, token=%d, at '%.20s'\n", 
                 tokenizer_token(), tokenizer_pos());
    
    /* Read value from DATA statement */
    if (is_string) {
      /* Read string value */
      if (tokenizer_token() == TOKENIZER_STRING) {
        tokenizer_string(str_value, sizeof(str_value));
        DEBUG_PRINTF("read_statement: Read string value '%s'\n", str_value);
        accept(TOKENIZER_STRING);
      } else if (tokenizer_token() == TOKENIZER_NUMBER) {
        /* Allow numbers in string variables */
        snprintf(str_value, sizeof(str_value), "%g", tokenizer_num());
        accept(TOKENIZER_NUMBER);
      } else {
        DEBUG_PRINTF("read_statement: Expected string or number in DATA\n");
        tokenizer_goto(saved_pos);
        exit(1);
      }
      
      /* Assign to string variable or array */
      DEBUG_PRINTF("read_statement: Setting string var %d to '%s'\n", var, str_value);
      //if (is_array) {
      //  set_stringarray_element(var, idx1, idx2, idx3, str_value);
      //} else {
        set_stringvariable(var, str_value);
      //}
    } else {
      /* Read numeric value */
      if (tokenizer_token() == TOKENIZER_NUMBER) {
        DEBUG_PRINTF("read_statement: About to read number at '%.10s'\n", tokenizer_pos());
        value = tokenizer_num();
        accept(TOKENIZER_NUMBER);
        DEBUG_PRINTF("read_statement: Read numeric value %d\n", (int)value);
      } else if (tokenizer_token() == TOKENIZER_STRING) {
        /* Try to parse string as number */
        tokenizer_string(str_value, sizeof(str_value));
        value = strtod(str_value, NULL);
        accept(TOKENIZER_STRING);
      } else {
        DEBUG_PRINTF("read_statement: Expected number in DATA\n");
        tokenizer_goto(saved_pos);
        exit(1);
      }
      
      /* Assign to numeric variable */
      //if (is_array) {
      //  set_array_element(var, idx1, idx2, idx3, value);
      //} else {
        set_variable(var, value);
      //}
    }
    
    /* Update data_ptr_cell offset to current position (after the value we just read) */
    /* Skip comma if present */
    if (tokenizer_token() == TOKENIZER_COMMA) {
      accept(TOKENIZER_COMMA);
    }
    *data_ptr_cell = (int32_t)(tokenizer_pos() - tokenizer_start());
    DEBUG_PRINTF("read_statement: Updated data_ptr_cell to %d, char='%c'\n", 
                 *data_ptr_cell, 
                 *data_ptr_cell < 100 ? *(tokenizer_start() + *data_ptr_cell) : '?');
    
    /* Restore tokenizer to READ statement */
    tokenizer_goto(saved_pos);
    
    /* Check for more variables in READ */
    if (tokenizer_token() == TOKENIZER_COMMA) {
      accept(TOKENIZER_COMMA);
    } else {
      /* No more variables - advance to end of statement */
      while (tokenizer_token() != TOKENIZER_LF &&
             tokenizer_token() != TOKENIZER_CR &&
             tokenizer_token() != TOKENIZER_ENDOFINPUT) {
        tokenizer_next();
      }
      break;
    }
  } while (1);
  
  /* Accept line ending (LF or CR) */
  if (tokenizer_token() == TOKENIZER_LF) {
    accept(TOKENIZER_LF);
  } else if (tokenizer_token() == TOKENIZER_CR) {
    accept(TOKENIZER_CR);
    /* Some files may have LF after CR */
    if (tokenizer_token() == TOKENIZER_LF) {
      accept(TOKENIZER_LF);
    }
  }
  DEBUG_PRINTF("read_statement: READ complete.\n");
}
/*---------------------------------------------------------------------------*/
static void if_statement(void){
  int r;

  accept(TOKENIZER_IF);

  r = relation();
  #if VERBOSE
  	DEBUG_PRINTF("if_statement: relation %d.\n", r);
  #endif
  accept(TOKENIZER_THEN);
  if(r) {
    statement();
  } else {
    do {
      tokenizer_next();
      if(tokenizer_token() == TOKENIZER_ERROR) {
        runtime_error("TS", "Unsupported statement", current_line_number);
        return;
      }
    } while(tokenizer_token() != TOKENIZER_LF &&
        tokenizer_token() != TOKENIZER_ENDOFINPUT);
    if(tokenizer_token() == TOKENIZER_LF) {
      tokenizer_next();
    }
  }
}
/*---------------------------------------------------------------------------*/
static void let_statement(void){
// string additions here
  int var;
  if (tokenizer_token() == TOKENIZER_VARIABLE) {
     var = tokenizer_variable_num();
     accept(TOKENIZER_VARIABLE);
     accept(TOKENIZER_EQ);
     set_variable(var, expr());
	 #if VERBOSE
    DEBUG_PRINTF("let_statement: assign %d to %d.\n", get_variable(var), var);
     #endif
	 accept(TOKENIZER_LF);
  } else if (tokenizer_token() == TOKENIZER_STRINGVARIABLE) {
     var = tokenizer_variable_num();
	 accept(TOKENIZER_STRINGVARIABLE);
     accept(TOKENIZER_EQ);
	 set_stringvariable(var, sexpr());
	 DEBUG_PRINTF("let_statement: string assign '%s' to %d\n", get_stringvariable(var), var);
	 accept(TOKENIZER_LF);

  }
  // end of string additions
}
/*---------------------------------------------------------------------------*/
static void gosub_statement(void) {
  uint32_t target_line;
  uint32_t return_line;
  accept(TOKENIZER_GOSUB);
  target_line = tokenizer_linenum();
  accept(TOKENIZER_NUMBER);
  accept(TOKENIZER_LF);
  
  /* After LF, tokenizer is positioned at the next line number */
  return_line = tokenizer_linenum();
  
  if(*gosub_depth_cell < UBASIC_MAX_GOSUB_STACK_DEPTH) {
    /* Push the return line into the gosub stack */
    gosub_push(return_line);
    jump_linenum(target_line);
  } else {
    runtime_error("GS", "GOSUB stack overflow", current_line_number);
  }
}
/*---------------------------------------------------------------------------*/
static void return_statement(void){
  accept(TOKENIZER_RETURN);
  if(*gosub_depth_cell > 0) {
    uint32_t retline = gosub_pop();
    jump_linenum(retline);
  } else {
    runtime_error("RS", "RETURN without GOSUB", current_line_number);
  }
}
/*---------------------------------------------------------------------------*/
static void rem_statement(void) {
  accept(TOKENIZER_REM);
  DEBUG_PRINTF("rem_statement: Skipping comment.\n");
  tokenizer_skip();
  if (tokenizer_token() == TOKENIZER_LF) {
    accept(TOKENIZER_LF);
  }
}
/*---------------------------------------------------------------------------*/
static void next_statement(void){
  int var;
  uint32_t line;

  line = current_line_number;
  accept(TOKENIZER_NEXT);
  var = tokenizer_variable_num();
  DEBUG_PRINTF("next_statement: next for variable %d.\n", var);
  accept(TOKENIZER_VARIABLE);
  if(*for_depth_cell > 0) {
    if(var == (int)for_stack[*for_depth_cell - 1].for_variable_index) {
      DEBUG_PRINTF("next_statement: matching next for variable %d.\n", var);
      for_state top = for_stack[*for_depth_cell - 1];
      VARIABLE_TYPE new_value = get_variable(var) + top.step;
      set_variable(var, new_value);
    
	    /* Check loop condition based on step direction */
	    int continue_loop;
	    if (top.step >= 0) {
	      continue_loop = (new_value <= top.to);
	    } else {
	      continue_loop = (new_value >= top.to);
	    }
      if(continue_loop) {
        jump_linenum(top.line_after_for);
      } else {
        for_pop();
        accept(TOKENIZER_LF);
      }
    } else {
      if (*for_depth_cell > 0) {
        DEBUG_PRINTF("next_statement: ERROR - non-matching next (expected %d, found %d).\n",
            (int)for_stack[*for_depth_cell - 1].for_variable_index, var);
        runtime_error("MN", "Non-matching NEXT", line);
      }
    }
  } else {
    DEBUG_PRINTF("next_statement: ERROR - next without matching for.\n");
    runtime_error("NF", "NEXT without FOR", line);
  }

}
/*---------------------------------------------------------------------------*/
static void for_statement(void) {
  int for_variable;
  VARIABLE_TYPE to, step;

  accept(TOKENIZER_FOR);
  for_variable = tokenizer_variable_num();
  accept(TOKENIZER_VARIABLE);
  accept(TOKENIZER_EQ);
  set_variable(for_variable, expr());
  accept(TOKENIZER_TO);
  to = expr();
  
  /* Optional STEP parameter, defaults to 1 */
  if (tokenizer_token() == TOKENIZER_STEP) {
    accept(TOKENIZER_STEP);
    step = expr();
  } else {
    step = 1;
  }
  
  accept(TOKENIZER_LF);

  for_state st;
  if(tokenizer_token() == TOKENIZER_NUMBER) {
    st.line_after_for = tokenizer_linenum();
  } else {
    DEBUG_PRINTF("for_statement: ERROR - Expected NUMBER token after LF, got %s\n",
                 tokenizer_token_name(tokenizer_token()));
    st.line_after_for = 0;
  }
  st.for_variable_index = (int32_t)for_variable;
  st.to = (VARIABLE_TYPE)to;
  st.step = (VARIABLE_TYPE)step;
  for_push(st);
  #if VERBOSE
    DEBUG_PRINTF("for_statement: new for, var %d to %d step %d.\n", (int)st.for_variable_index, (int)st.to, (int)st.step);
  #endif
  
}
/*---------------------------------------------------------------------------*/
static void peek_statement(void){
  VARIABLE_TYPE peek_addr;
  int var;

  accept(TOKENIZER_PEEK);
  peek_addr = expr();
  accept(TOKENIZER_COMMA);
  var = tokenizer_variable_num();
  accept(TOKENIZER_VARIABLE);
  accept(TOKENIZER_LF);

  set_variable(var, peek_function(peek_addr));
}
/*---------------------------------------------------------------------------*/
static void poke_statement(void)
{
  VARIABLE_TYPE poke_addr;
  VARIABLE_TYPE value;

  accept(TOKENIZER_POKE);
  poke_addr = expr();
  accept(TOKENIZER_COMMA);
  value = expr();
  accept(TOKENIZER_LF);

  poke_function(poke_addr, value);
}
/*---------------------------------------------------------------------------*/
static void end_statement(void)
{
  accept(TOKENIZER_END);
  DEBUG_PRINTF("end_statement: Ending program.\n");
  ended = 1;
}
/*---------------------------------------------------------------------------*/
static void randomize_statement(void)
{
  accept(TOKENIZER_RANDOMIZE);
  DEBUG_PRINTF("randomize_statement: Initializing random seed.\n");
  srand((unsigned int)time(NULL));
  accept(TOKENIZER_LF);
}
/*---------------------------------------------------------------------------*/
static void dim_statement(void) {
  int var;
  uint16_t var_id;
  var_desc_t *v;
  uint16_t dim1, dim2 = 1, dim3 = 1;
  uint16_t total_elements;
  uint16_t data_bytes;
  uint16_t desc_offset, data_offset;
  array_desc_t *arr_desc;
  string_array_desc_t *strarr_desc;
  VARIABLE_TYPE *arr_data;
  uint16_t *strarr_data;
  uint16_t i;
  int is_string = 0;
  
  accept(TOKENIZER_DIM);
  
  /* Check if string or numeric variable */
  if (tokenizer_token() == TOKENIZER_STRINGVARIABLE) {
    is_string = 1;
    var = tokenizer_variable_num();
    if (!varnum_is_valid(var)) {
      DEBUG_PRINTF("dim_statement: Invalid string variable index.\n");
      ended = 1;
      return;
    }
    var_id = (uint16_t)var;
    accept(TOKENIZER_STRINGVARIABLE);
  } else if (tokenizer_token() == TOKENIZER_VARIABLE) {
    var = tokenizer_variable_num();
    if (!varnum_is_valid(var)) {
      DEBUG_PRINTF("dim_statement: Invalid variable index.\n");
      ended = 1;
      return;
    }
    var_id = (uint16_t)var;
    accept(TOKENIZER_VARIABLE);
  } else {
    DEBUG_PRINTF("dim_statement: Expected variable name.\n");
    ended = 1;
    return;
  }
  
  accept(TOKENIZER_LEFTPAREN);
  
  /* Parse dimensions */
  dim1 = (uint16_t)expr();
  
  if (tokenizer_token() == TOKENIZER_COMMA) {
    accept(TOKENIZER_COMMA);
    dim2 = (uint16_t)expr();
    
    if (tokenizer_token() == TOKENIZER_COMMA) {
      accept(TOKENIZER_COMMA);
      dim3 = (uint16_t)expr();
    }
  }
  
  accept(TOKENIZER_RIGHTPAREN);
  accept(TOKENIZER_LF);
  
  /* Validate dimensions */
  if (dim1 == 0 || dim2 == 0 || dim3 == 0) {
    DEBUG_PRINTF("dim_statement: Invalid dimension (zero).\n");
    ended = 1;
    return;
  }
  
  /* Calculate total size - allocate N+1 elements so both 0..N and 1..N are valid */
  total_elements = (dim1 + 1) * (dim2 + (dim2 > 1 ? 1 : 0)) * (dim3 + (dim3 > 1 ? 1 : 0));
  
  if (is_string) {
    /* String array - stores offsets (uint16_t) */
    data_bytes = total_elements * sizeof(uint16_t);
    
    #if VERBOSE
      DEBUG_PRINTF("dim_statement: DIM id=%u$(%u", (unsigned)var_id, (unsigned)dim1);
      if (dim2 > 1) DEBUG_PRINTF(",%u", (unsigned)dim2);
      if (dim3 > 1) DEBUG_PRINTF(",%u", (unsigned)dim3);
      DEBUG_PRINTF(") = %u elements, %u bytes\n", 
                   (unsigned)total_elements, (unsigned)data_bytes);
    #endif
    
    /* Create string array variable */
    v = find_or_create_variable(var_id, VARTYPE_STRING_ARRAY);
    if (v == NULL) {
      DEBUG_PRINTF("dim_statement: Failed to create string array variable.\n");
      ended = 1;
      return;
    }
    if (v->strarr_offset != 0) {
      DEBUG_PRINTF("dim_statement: String array already dimensioned.\n");
      ended = 1;
      return;
    }
    
    /* Allocate string array descriptor */
    desc_offset = heap_alloc(sizeof(string_array_desc_t));
    if (desc_offset == 0) {
      DEBUG_PRINTF("dim_statement: Out of memory for string array descriptor.\n");
      ended = 1;
      return;
    }
    v->strarr_offset = desc_offset;
    
    /* Allocate array data (offsets) */
    data_offset = heap_alloc(data_bytes);
    if (data_offset == 0) {
      DEBUG_PRINTF("dim_statement: Out of memory for string array data.\n");
      ended = 1;
      return;
    }
    
    /* Initialize string array descriptor */
    strarr_desc = (string_array_desc_t *)(mem_base + desc_offset);
    strarr_desc->data_offset = data_offset;
    strarr_desc->dimensions = (dim2 > 1) ? ((dim3 > 1) ? 3 : 2) : 1;
    strarr_desc->dim_size[0] = dim1;
    strarr_desc->dim_size[1] = dim2;
    strarr_desc->dim_size[2] = dim3;
    
    /* Initialize array data to zero (null string offsets) */
    strarr_data = (uint16_t *)(mem_base + data_offset);
    for (i = 0; i < total_elements; i++) {
      strarr_data[i] = 0;
    }
    
    #if VERBOSE
      DEBUG_PRINTF("dim_statement: String array descriptor at %u, data at %u\n",
                   (unsigned)desc_offset, (unsigned)data_offset);
    #endif
  } else {
    /* Numeric array - stores values */
    data_bytes = total_elements * sizeof(VARIABLE_TYPE);
    
    #if VERBOSE
      DEBUG_PRINTF("dim_statement: DIM id=%u(%u", (unsigned)var_id, (unsigned)dim1);
      if (dim2 > 1) DEBUG_PRINTF(",%u", (unsigned)dim2);
      if (dim3 > 1) DEBUG_PRINTF(",%u", (unsigned)dim3);
      DEBUG_PRINTF(") = %u elements, %u bytes\n", 
                   (unsigned)total_elements, (unsigned)data_bytes);
    #endif
    
    /* Create array variable */
    v = find_or_create_variable(var_id, VARTYPE_ARRAY);
    if (v == NULL) {
      DEBUG_PRINTF("dim_statement: Failed to create variable.\n");
      ended = 1;
      return;
    }
    if (v->arr_offset != 0) {
      DEBUG_PRINTF("dim_statement: Array already dimensioned.\n");
      ended = 1;
      return;
    }
    
    /* Allocate array descriptor */
    desc_offset = heap_alloc(sizeof(array_desc_t));
    if (desc_offset == 0) {
      DEBUG_PRINTF("dim_statement: Out of memory for array descriptor.\n");
      ended = 1;
      return;
    }
    v->arr_offset = desc_offset;
    
    /* Allocate array data */
    data_offset = heap_alloc(data_bytes);
    if (data_offset == 0) {
      DEBUG_PRINTF("dim_statement: Out of memory for array data.\n");
      ended = 1;
      return;
    }
    
    /* Initialize array descriptor */
    arr_desc = (array_desc_t *)(mem_base + desc_offset);
    arr_desc->data_offset = data_offset;
    arr_desc->dimensions = (dim2 > 1) ? ((dim3 > 1) ? 3 : 2) : 1;
    arr_desc->dim_size[0] = dim1;
    arr_desc->dim_size[1] = dim2;
    arr_desc->dim_size[2] = dim3;
    
    /* Initialize array data to zero */
    arr_data = (VARIABLE_TYPE *)(mem_base + data_offset);
    for (i = 0; i < total_elements; i++) {
      arr_data[i] = 0;
    }
    
    #if VERBOSE
      DEBUG_PRINTF("dim_statement: Array descriptor at %u, data at %u\n",
                   (unsigned)desc_offset, (unsigned)data_offset);
    #endif
  }
}
/*---------------------------------------------------------------------------*/
static void statement(void){
  int token;

  token = tokenizer_token();

  switch(token) {
  case TOKENIZER_PRINT:
    print_statement();
    break;
  case TOKENIZER_INPUT:
    input_statement();
    break;
  case TOKENIZER_DIM:
    dim_statement();
    break;
  case TOKENIZER_IF:
    if_statement();
    break;
  case TOKENIZER_GOTO:
    goto_statement();
    break;
  case TOKENIZER_GOSUB:
    gosub_statement();
    break;
  case TOKENIZER_RETURN:
    return_statement();
    break;
  case TOKENIZER_FOR:
    for_statement();
    break;
  case TOKENIZER_PEEK:
    peek_statement();
    break;
  case TOKENIZER_POKE:
    poke_statement();
    break;
  case TOKENIZER_NEXT:
    next_statement();
    break;
  case TOKENIZER_RANDOMIZE:
    randomize_statement();
    break;
  case TOKENIZER_PUSH:
    push_statement();
    break;
  case TOKENIZER_POP:
    pop_statement();
    break;
  case TOKENIZER_ON:
    on_statement();
    break;

  case TOKENIZER_DATA:
    data_statement();
    break;
  case TOKENIZER_DEF:
    def_statement();
    break;
  case TOKENIZER_RESTORE:
    restore_statement();
    break;
  case TOKENIZER_READ:
    read_statement();
    break;
  case TOKENIZER_END:
    end_statement();
    break;
  case TOKENIZER_LET:
    accept(TOKENIZER_LET);
    /* Fall through. */
  case TOKENIZER_VARIABLE:
  // string addition
  case TOKENIZER_STRINGVARIABLE:
  // end of string addition
    let_statement();
    break;
  case TOKENIZER_REM:
    rem_statement();
    break;
  default:
    DEBUG_PRINTF("statement: not implemented %d.\n", token);
    runtime_error("TS", "Unsupported statement", current_line_number);
    return;
  }
}
/*---------------------------------------------------------------------------*/
static void line_statement(void){
  /* Save position before executing line for resume capability */
  save_position();
  current_line_number = tokenizer_linenum();
  
  #if VERBOSE
    DEBUG_PRINTF("----------- Line number %u ---------\n", current_line_number);
  #endif
  index_add(current_line_number, tokenizer_pos());
  accept(TOKENIZER_NUMBER);
  statement();
}
/*---------------------------------------------------------------------------*/
static void set_variable(int varnum, VARIABLE_TYPE value){
  if(variables_mem != NULL && varnum >= 0 && varnum < UBASIC_VARIABLE_COUNT) {
    variables_mem[varnum] = value;
  }
}
/*---------------------------------------------------------------------------*/
static VARIABLE_TYPE get_variable(int varnum){
  if(variables_mem != NULL && varnum >= 0 && varnum < UBASIC_VARIABLE_COUNT) {
    return variables_mem[varnum];
  }
  return 0;
}
/*---------------------------------------------------------------------------*/
// string additions
/*---------------------------------------------------------------------------*/
void set_stringvariable(int svarnum, char *svalue) {
  ubasic_string_state_t *h;
  size_t len;
  uint16_t need;
  uint16_t new_base;

  if (svalue == NULL || mem_base == NULL) {
    return;
  }
  if (svarnum < 0 || svarnum >= MAX_SVARNUM) {
    return;
  }
  h = str_state();
  if (h == NULL) {
    return;
  }
  
  len = strlen(svalue);
  if (len > (size_t)MAX_STRINGVARLEN) {
    len = (size_t)MAX_STRINGVARLEN;
  }
  if (len == 0) {
    h->var_off[svarnum] = 0;
    return;
  }
  
  need = (uint16_t)(len + 1);
  
  /* Check if we have space (growing downward from pool_base toward pool_min) */
  if (h->pool_base < h->pool_min + need) {
    DEBUG_PRINTF("set_stringvariable: Out of string memory (need %u bytes, have %u).\n",
                 (unsigned)need, (unsigned)(h->pool_base - h->pool_min));
    ended = 1;
    return;
  }
  
  /* Allocate downward */
  new_base = h->pool_base - need;
  memcpy(mem_base + new_base, svalue, len);
  mem_base[new_base + len] = '\0';
  h->var_off[svarnum] = new_base;  /* Store absolute offset */
  h->pool_base = new_base;
  
  #if VERBOSE
    DEBUG_PRINTF("set_stringvariable: Assigned '%s' to var %d at offset %u.\n", 
                 svalue, svarnum, (unsigned)new_base);
  #endif
}
/*---------------------------------------------------------------------------*/
char *get_stringvariable(int varnum) {
  ubasic_string_state_t *h;
  uint16_t o;
  size_t string_state_offset;

  if (varnum < 0 || varnum >= MAX_SVARNUM || mem_base == NULL) {
    return scpy(nullstring);
  }
  h = str_state();
  if (h == NULL) {
    return scpy(nullstring);
  }
  
  o = h->var_off[varnum];
  if (o == 0) {
    /* Return empty string at pool_base (position 0 of pool_data) */
    return (char *)mem_base;  /* Points to empty string at offset 0 */
  }
  
  /* Validate offset is within pool bounds */
  string_state_offset = mem_capacity_bytes - UBASIC_VARIABLES_SIZE - UBASIC_STRING_STATE_SIZE;
  if (o < h->pool_min || o >= string_state_offset) {
    DEBUG_PRINTF("get_stringvariable: Invalid offset %u for var %d.\n", (unsigned)o, varnum);
    return scpy(nullstring);
  }
  
  return (char *)(mem_base + o);
}

/*---------------------------------------------------------------------------*/
// end of string additions
/*---------------------------------------------------------------------------*/
static uint32_t gosub_pop(void) {
  int32_t ptr = *gosub_depth_cell;
  if (ptr == 0) {
    DEBUG_PRINTF("gosub_pop: underflow (ptr=0)\n");
    runtime_error("RS", "RETURN without GOSUB", current_line_number);
    return 0;
  }
  ptr--;
  *gosub_depth_cell = ptr;
  return gosub_stack_mem[ptr];
}
/*---------------------------------------------------------------------------*/
static void gosub_push(uint32_t line_num) {
  int32_t ptr = *gosub_depth_cell;
  if (ptr >= UBASIC_MAX_GOSUB_STACK_DEPTH) {
    DEBUG_PRINTF("gosub_push: overflow (ptr=%d)\n", (int)ptr);
    runtime_error("GS", "GOSUB stack overflow", current_line_number);
    return;
  }
  gosub_stack_mem[ptr] = line_num;
  *gosub_depth_cell = ptr + 1;
}
/*---------------------------------------------------------------------------*/
static void for_push(for_state state) {
  int32_t depth = *for_depth_cell;
  if (depth < UBASIC_MAX_FOR_STACK_DEPTH) {
    for_stack[depth++] = state;
    *for_depth_cell = depth;
  } else {
    DEBUG_PRINTF("for_push: for stack depth exceeded.\n");
    runtime_error("FS", "FOR stack overflow", current_line_number);
  }
}
/*---------------------------------------------------------------------------*/
static for_state for_pop(void) {
  for_state error_state = {-1, '\0', 0};
  int32_t depth = *for_depth_cell;
  if (depth > 0) {
    for_state value = for_stack[--depth];
    *for_depth_cell = depth;
    return value;
  } else {
    DEBUG_PRINTF("for_pop: for stack underflow.\n");
    runtime_error("FS", "FOR stack underflow", current_line_number);
    return error_state;
  }
}
/*---------------------------------------------------------------------------*/
static void push_statement(void) {
  int32_t depth;
  push_entry entry;
  accept(TOKENIZER_PUSH);
  if (tokenizer_stringlookahead()) {
    entry.type = 1;
    entry.ival = 0;
    strncpy(entry.sval, sexpr(), UBASIC_PUSH_STRING_LEN);
    entry.sval[UBASIC_PUSH_STRING_LEN] = '\0';
  } else {
    entry.type = 0;
    entry.ival = expr();
    entry.sval[0] = '\0';
  }
  if(ended) return;
  depth = *push_depth_cell;
  if(depth < UBASIC_MAX_PUSH_STACK_DEPTH) {
    push_stack_mem[depth++] = entry;
    *push_depth_cell = depth;
  } else {
    runtime_error("PS", "PUSH stack overflow", current_line_number);
    return;
  }
  accept(TOKENIZER_LF);
}
/*---------------------------------------------------------------------------*/
static void pop_statement(void) {
  int32_t depth;
  int varnum;
  int is_string;
  accept(TOKENIZER_POP);
  varnum = tokenizer_variable_num();
  if (tokenizer_token() == TOKENIZER_STRINGVARIABLE) {
    is_string = 1;
    accept(TOKENIZER_STRINGVARIABLE);
  } else {
    is_string = 0;
    accept(TOKENIZER_VARIABLE);
  }
  if(ended) return;
  depth = *push_depth_cell;
  if(depth > 0) {
    push_entry entry = push_stack_mem[--depth];
    *push_depth_cell = depth;
    if (is_string) {
      if (entry.type != 1) {
        runtime_error("PT", "POP type mismatch", current_line_number);
        return;
      }
      set_stringvariable(varnum, entry.sval);
    } else {
      if (entry.type != 0) {
        runtime_error("PT", "POP type mismatch", current_line_number);
        return;
      }
      set_variable(varnum, entry.ival);
    }
  } else {
    runtime_error("PS", "POP stack underflow", current_line_number);
    return;
  }
  accept(TOKENIZER_LF);
}
/*---------------------------------------------------------------------------*/
void ubasic_set_out_function(out_func func) {
  out_function = func;
}
/*---------------------------------------------------------------------------*/
void ubasic_set_error_function(err_func func) {
  error_function = func != NULL ? func : default_error_function;
}
/*---------------------------------------------------------------------------*/
const char *ubasic_last_error_code(void) {
  return last_error_code;
}
/*---------------------------------------------------------------------------*/
const char *ubasic_last_error_description(void) {
  return last_error_description;
}
/*---------------------------------------------------------------------------*/
uint32_t ubasic_last_error_line(void) {
  return last_error_line;
}
/*---------------------------------------------------------------------------*/



