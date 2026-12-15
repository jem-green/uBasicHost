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
 
#define DEBUG 0
#define VERBOSE 0

#if DEBUG
#define DEBUG_PRINTF(...)  printf(__VA_ARGS__)
#else
#define DEBUG_PRINTF(...)
#endif

#include "tokenizer.h"
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <stdint.h>

static char const *ptr, *nextptr, *startptr;

#define MAX_NUMLEN 32  // Max length for a double literal

struct keyword_token {
  char *keyword;
  int token;
};

static int current_token = TOKENIZER_ERROR;

static const struct keyword_token keywords[] = {

// new string-related statements and functions
  {"LEFT$",                   TOKENIZER_LEFT$},
  {"RIGHT$",                  TOKENIZER_RIGHT$},
  {"MID$",                    TOKENIZER_MID$},
  {"STR$",                    TOKENIZER_STR$},
  {"CHR$",                    TOKENIZER_CHR$},
  {"VAL",                     TOKENIZER_VAL},
  {"LEN",                     TOKENIZER_LEN},
  {"INSTR",                   TOKENIZER_INSTR},
  {"ASC",                     TOKENIZER_ASC},
// end of string additions
// math functions
  {"ABS",                     TOKENIZER_ABS},
  {"INT",                     TOKENIZER_INT},
  {"SGN",                     TOKENIZER_SGN},
  {"SQR",                     TOKENIZER_SQR},
  {"RND",                     TOKENIZER_RND},
  {"SIN",                     TOKENIZER_SIN},
  {"COS",                     TOKENIZER_COS},
  {"TAN",                     TOKENIZER_TAN},
  {"ATN",                     TOKENIZER_ATN},
  {"EXP",                     TOKENIZER_EXP},
  {"LOG",                     TOKENIZER_LOG},

  {"AND",                     TOKENIZER_AND},
  {"OR",                      TOKENIZER_OR},
  {"MOD",                     TOKENIZER_MOD},
// end of math functions
  {"DEF",                     TOKENIZER_DEF},
  {"FN",                      TOKENIZER_FN},
// data statements
  {"READ",                    TOKENIZER_READ},
  {"DATA",                    TOKENIZER_DATA},
  {"RESTORE",                 TOKENIZER_RESTORE},
 // enf of data statements
// statements
  {"DIM", TOKENIZER_DIM},
  {"INPUT", TOKENIZER_INPUT},
  {"LET", TOKENIZER_LET},
  {"PRINT", TOKENIZER_PRINT},
  {"IF", TOKENIZER_IF},
  {"THEN", TOKENIZER_THEN},
  {"FOR", TOKENIZER_FOR},
  {"TO", TOKENIZER_TO},
  {"STEP", TOKENIZER_STEP},
  {"NEXT", TOKENIZER_NEXT},
  {"ON", TOKENIZER_ON},
  {"GOTO", TOKENIZER_GOTO},
  {"GOSUB", TOKENIZER_GOSUB},
  {"RETURN", TOKENIZER_RETURN},
  {"REM", TOKENIZER_REM},
  {"PEEK", TOKENIZER_PEEK},
  {"POKE", TOKENIZER_POKE},
  {"END", TOKENIZER_END},
  {"PUSH", TOKENIZER_PUSH},
  {"POP", TOKENIZER_POP},
  {"RANDOMIZE", TOKENIZER_RANDOMIZE},
  // end of statements
  {NULL, TOKENIZER_ERROR}
};

static const struct keyword_token tokens[] = {
  {"TOKENIZER_ERROR",TOKENIZER_ERROR},
	{"TOKENIZER_ENDOFINPUT",TOKENIZER_ENDOFINPUT},
	{"TOKENIZER_NUMBER",TOKENIZER_NUMBER},
	{"TOKENIZER_STRING",TOKENIZER_STRING},
	{"TOKENIZER_VARIABLE",TOKENIZER_VARIABLE},
	{"TOKENIZER_STRINGVARIABLE",TOKENIZER_STRINGVARIABLE},
  {"TOKENIZER_LT",TOKENIZER_LT},
  {"TOKENIZER_GT",TOKENIZER_GT},
  {"TOKENIZER_EQ",TOKENIZER_EQ},
  {"TOKENIZER_LTE",TOKENIZER_LTE},
  {"TOKENIZER_GTE",TOKENIZER_GTE},
  {"TOKENIZER_NE",TOKENIZER_NE},
  {"TOKENIZER_LF",TOKENIZER_LF},
  {"TOKENIZER_CR",TOKENIZER_CR},

  // Statements

  {"TOKENIZER_READ",TOKENIZER_READ},
  {"TOKENIZER_DATA",TOKENIZER_DATA},
  {"TOKENIZER_RESTORE",TOKENIZER_RESTORE},
  {"TOKENIZER_DIM",TOKENIZER_DIM},
  {"TOKENIZER_INPUT",TOKENIZER_INPUT},
	{"TOKENIZER_LET",TOKENIZER_LET},
	{"TOKENIZER_PRINT",TOKENIZER_PRINT},
	{"TOKENIZER_IF",TOKENIZER_IF},
	{"TOKENIZER_THEN",TOKENIZER_THEN},
	{"TOKENIZER_FOR",TOKENIZER_FOR},
	{"TOKENIZER_TO",TOKENIZER_TO},
  {"TOKENIZER_STEP",TOKENIZER_STEP},
	{"TOKENIZER_NEXT",TOKENIZER_NEXT},
  {"TOKENIZER_ON",TOKENIZER_ON},
	{"TOKENIZER_GOTO",TOKENIZER_GOTO},
	{"TOKENIZER_GOSUB",TOKENIZER_GOSUB},
	{"TOKENIZER_RETURN",TOKENIZER_RETURN},
	{"TOKENIZER_REM",TOKENIZER_REM},
	{"TOKENIZER_PEEK",TOKENIZER_PEEK},
	{"TOKENIZER_POKE",TOKENIZER_POKE},
	{"TOKENIZER_END",TOKENIZER_END},
	{"TOKENIZER_PUSH",TOKENIZER_PUSH},
	{"TOKENIZER_POP",TOKENIZER_POP},
  {"TOKENIZER_RANDOMIZE",TOKENIZER_RANDOMIZE},
  {"TOKENIZER_DEF",TOKENIZER_DEF},

  // Operators and punctuation

	{"TOKENIZER_COMMA",TOKENIZER_COMMA},
	{"TOKENIZER_SEMICOLON",TOKENIZER_SEMICOLON},
	{"TOKENIZER_PLUS",TOKENIZER_PLUS},
	{"TOKENIZER_MINUS",TOKENIZER_MINUS},
	{"TOKENIZER_AND",TOKENIZER_AND},
	{"TOKENIZER_OR",TOKENIZER_OR},
	{"TOKENIZER_ASTR",TOKENIZER_ASTR},
	{"TOKENIZER_SLASH",TOKENIZER_SLASH},
	{"TOKENIZER_MOD",TOKENIZER_MOD},
	{"TOKENIZER_HASH",TOKENIZER_HASH},
	{"TOKENIZER_LEFTPAREN",TOKENIZER_LEFTPAREN},
	{"TOKENIZER_RIGHTPAREN",TOKENIZER_RIGHTPAREN},
  {"TOKENIZER_STRINGVARIABLE",TOKENIZER_STRINGVARIABLE},
  {"TOKENIZER_PRINT$", TOKENIZER_PRINT$},
  {"TOKENIZER_LEFT$",TOKENIZER_LEFT$},
  {"TOKENIZER_RIGHT$",TOKENIZER_RIGHT$},
  {"TOKENIZER_MID$",TOKENIZER_MID$},
  {"TOKENIZER_STR$",TOKENIZER_STR$},
  {"TOKENIZER_CHR$",TOKENIZER_CHR$},
  {"TOKENIZER_VAL",TOKENIZER_VAL},
  {"TOKENIZER_LEN",TOKENIZER_LEN},
  {"TOKENIZER_INSTR",TOKENIZER_INSTR},
  {"TOKENIZER_ASC",TOKENIZER_ASC},
  {"TOKENIZER_FN",TOKENIZER_FN},
  {"TOKENIZER_INT",TOKENIZER_INT},
  {"TOKENIZER_SGN",TOKENIZER_SGN},
  {"TOKENIZER_SQR",TOKENIZER_SQR},
  {"TOKENIZER_RND",TOKENIZER_RND},
  {"TOKENIZER_SIN",TOKENIZER_SIN},
  {"TOKENIZER_COS",TOKENIZER_COS},
  {"TOKENIZER_TAN",TOKENIZER_TAN},
  {"TOKENIZER_ATN",TOKENIZER_ATN},
  {"TOKENIZER_EXP",TOKENIZER_EXP},
  {"TOKENIZER_LOG",TOKENIZER_LOG},
  {"TOKENIZER_POWER",TOKENIZER_POWER},
  {NULL, TOKENIZER_ERROR}
};

/*---------------------------------------------------------------------------*/
static int singlechar(void){
  if(*ptr == '\n') {
    return TOKENIZER_LF;
  } else if(*ptr == ',') {
    return TOKENIZER_COMMA;
  } else if(*ptr == ';') {
    return TOKENIZER_SEMICOLON;
  } else if(*ptr == '+') {
    return TOKENIZER_PLUS;
  } else if(*ptr == '-') {
    return TOKENIZER_MINUS;
  } else if(*ptr == '&') {
    return TOKENIZER_AND;
  } else if(*ptr == '|') {
    return TOKENIZER_OR;
  } else if(*ptr == '*') {
    return TOKENIZER_ASTR;
  } else if(*ptr == '/') {
    return TOKENIZER_SLASH;
  } else if(*ptr == '%') {
    return TOKENIZER_MOD;
  } else if(*ptr == '(') {
    return TOKENIZER_LEFTPAREN;
  } else if(*ptr == '#') {
    return TOKENIZER_HASH;
  } else if(*ptr == ')') {
    return TOKENIZER_RIGHTPAREN;
  } else if(*ptr == '<') {
    return TOKENIZER_LT;
  } else if(*ptr == '>') {
    return TOKENIZER_GT;
  } else if(*ptr == '=') {
    return TOKENIZER_EQ;
  } else if(*ptr == '^') {
    return TOKENIZER_POWER;
  }
  return 0;
}
/*---------------------------------------------------------------------------*/
static int get_next_token(void) {
  struct keyword_token const *kt;
  int i;
  #if VERBOSE
    DEBUG_PRINTF("get_next_token: %p.\n", ptr-startptr);
  #endif
  
  // eat all whitespace
  while(*ptr == ' ' || *ptr == '\t' || *ptr == '\r')
    ptr++;

  if(*ptr == 0) {
    return TOKENIZER_ENDOFINPUT;
  }

  if(isdigit(*ptr) || (*ptr == '.' && isdigit(*(ptr+1)))) {
    /* Use strtod to consume the full number including optional E/e exponent */
    char *endp;
    strtod(ptr, &endp);
    if(endp > ptr) {
      nextptr = endp;
      return TOKENIZER_NUMBER;
    }
    DEBUG_PRINTF("get_next_token: error parsing number.\n");
    return TOKENIZER_ERROR;
  } else if(singlechar()) {
    nextptr = ptr + 1;
    return singlechar();
  } else if(*ptr == '"') {
    nextptr = ptr;
    do {
      ++nextptr;
    } while(*nextptr != '"');
    ++nextptr;
    return TOKENIZER_STRING;
  } else {
    for(kt = keywords; kt->keyword != NULL; ++kt) {
      if(strncmp(ptr, kt->keyword, strlen(kt->keyword)) == 0) {
        nextptr = ptr + strlen(kt->keyword);
        return kt->token;
      }
    }
  }

  if(*ptr >= 'a' && *ptr <= 'z') {

    /* Bare identifiers are single-letter variables (optionally $ or digit suffix).
       Reject multi-letter lowercase identifiers like "fna" as syntax errors. */
    if(*(ptr + 1) >= 'a' && *(ptr + 1) <= 'z') {
      return TOKENIZER_ERROR;
    }

// string addition
    if (*(ptr+1) == '$') {
       nextptr = ptr + 2;
	   return TOKENIZER_STRINGVARIABLE;
	}
// end of string addition

    nextptr = ptr + 1;
    return TOKENIZER_VARIABLE;
  }

  return TOKENIZER_ERROR;
}

/*---------------------------------------------------------------------------*/
int tokenizer_stringlookahead(void) { 
  // return 1 (true) if next 'defining' token is string not integer
  char const *saveptr = ptr;
  char const *savenextptr = nextptr;
  int token = current_token;
  int si = -1;
  
  while (si == -1) {
     if (token == TOKENIZER_LF || token == TOKENIZER_ENDOFINPUT)
	    si = 0;
	 else if (token == TOKENIZER_NUMBER || token == TOKENIZER_VARIABLE)
	    si = 0; // number or numeric var
	 else if (token == TOKENIZER_PLUS)
	    si = si;
	 else if (token == TOKENIZER_STRING)
	    si = 1;
   else if (token == TOKENIZER_STRINGVARIABLE ||
            token == TOKENIZER_PRINT$ ||
            token == TOKENIZER_LEFT$ ||
            token == TOKENIZER_RIGHT$ ||
            token == TOKENIZER_MID$ ||
            token == TOKENIZER_STR$ ||
            token == TOKENIZER_CHR$)
	    si = 1;
   else
      si = 0; // numeric function or any non-string token
     token = get_next_token();   
  }
  ptr = saveptr;
  nextptr = savenextptr;
  return si; 
}
/*---------------------------------------------------------------------------*/
void tokenizer_goto(const char *program) {
  ptr = program;
  current_token = get_next_token();
}
/*---------------------------------------------------------------------------*/
void tokenizer_init(const char *program) {
  ptr = program;
  startptr = program;
  current_token = get_next_token();
}
/*---------------------------------------------------------------------------*/
void tokenizer_reset() {
  ptr = startptr;
  current_token = get_next_token();
}

/*---------------------------------------------------------------------------*/
int tokenizer_token(void) {
  return current_token;
}
/*---------------------------------------------------------------------------*/
void tokenizer_next(void){

  if(tokenizer_finished()) {
    return;
  }

  #if VERBOSE
    DEBUG_PRINTF("tokenizer_next: %p.\n", nextptr - startptr);
  #endif
  ptr = nextptr;

  while(*ptr == ' ') {
    ++ptr;
  }
  current_token = get_next_token();
  #if VERBOSE
    DEBUG_PRINTF("tokenizer_next: %p %s.\n", ptr-startptr, tokenizer_token_name(current_token));
  #endif
}
/*---------------------------------------------------------------------------*/
void tokenizer_skip(void) {
  while(!(*nextptr == '\n' || tokenizer_finished())) {
        ++nextptr;
  }
  if (*nextptr == '\n') {
    nextptr++;
  }
  ptr = nextptr;
  current_token = get_next_token();
}
/*---------------------------------------------------------------------------*/
VARIABLE_TYPE tokenizer_num(void)
{
  return strtod(ptr, NULL);
}
/*---------------------------------------------------------------------------*/
uint32_t tokenizer_linenum(void)
{
  return (uint32_t)strtoul(ptr, NULL, 10);
}
/*---------------------------------------------------------------------------*/
void tokenizer_string(char *dest, int len){
  char *string_end;
  int string_len;

  if(tokenizer_token() != TOKENIZER_STRING) {
    return;
  }
  string_end = strchr(ptr + 1, '"');
  if(string_end == NULL) {
    return;
  }
  string_len = string_end - ptr - 1;
  if(len < string_len + 1) {
    string_len = len - 1;
  }
  memcpy(dest, ptr + 1, string_len);
  dest[string_len] = 0;
}
/*---------------------------------------------------------------------------*/
void tokenizer_error_print(void) {
  DEBUG_PRINTF("tokenizer_error_print: %p.\n", ptr-startptr);
}

/*---------------------------------------------------------------------------*/
int tokenizer_finished(void) {
  return *ptr == 0 || current_token == TOKENIZER_ENDOFINPUT;
}

/*---------------------------------------------------------------------------*/
int tokenizer_variable_num(void) {
  if(*ptr >= 'a' && *ptr <= 'z') {
    return *ptr - 'a';
  }
  return -1;
}
/*---------------------------------------------------------------------------*/
char const *tokenizer_pos(void){
    return ptr;
}

/*---------------------------------------------------------------------------*/
char const *tokenizer_start(void) {
	return startptr;
}

/*---------------------------------------------------------------------------*/
char *tokenizer_token_name(int token) {
    for (int i = 0; tokens[i].keyword != NULL; i++) {
        if (tokens[i].token == token) {
            return tokens[i].keyword;  // return string
        }
    }
    return NULL; // not found
}