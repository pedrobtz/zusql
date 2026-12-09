/* zusql's shared layer: the intermediate form every dialect's glue reduces
 * its parser's output to, byte to character offsets (design D6), UTF-8
 * validation and the input limits (design sections 4 and 5).
 *
 * Free of R (design D9): tests/c, the mutation build and later the fuzz
 * harnesses compile it with no R include path. src/zusql.c turns a
 * zusql_result into R vectors. */
#ifndef ZUSQL_COMMON_H
#define ZUSQL_COMMON_H

#include <stddef.h>

/* What a glue call returns, and what zusql_result.status keeps. */
enum {
  ZUSQL_OK = 0,
  ZUSQL_ENOMEM = 1,    /* an allocation failed */
  ZUSQL_EENCODING = 2, /* the input is not valid UTF-8 */
  ZUSQL_ELIMIT = 3,    /* the input is longer than max_bytes */
  ZUSQL_EPARSE = 4     /* the dialect's scanner or grammar rejected it */
};

/* The token classes common to every dialect (design section 8.2), in the
 * order of zusql_class_name(). ZUSQL_CLASS_NONE is a token no class fits,
 * which a dialect's glue reports only for a token its scanner never
 * returns. */
enum {
  ZUSQL_CLASS_NONE = 0,
  ZUSQL_CLASS_KEYWORD,
  ZUSQL_CLASS_IDENTIFIER,
  ZUSQL_CLASS_STRING,
  ZUSQL_CLASS_NUMBER,
  ZUSQL_CLASS_OPERATOR,
  ZUSQL_CLASS_PARAMETER,
  ZUSQL_CLASS_COMMENT,
  ZUSQL_CLASS_PUNCTUATION,
  ZUSQL_N_CLASSES
};

/* "keyword", "identifier", ...; NULL for ZUSQL_CLASS_NONE and out of
 * range. */
const char *zusql_class_name(int cls);

/* One token. Offsets are into the input of index `input`: bytes as
 * [byte_start, byte_end), characters as 1-based and inclusive, so that R's
 * substr(x, start, end) is the token's text (D6). An empty span has
 * end == start - 1. Names are static strings. */
typedef struct {
  int input;
  int byte_start, byte_end;
  int start, end;
  int cls;
  const char *token;   /* the dialect's own name for it */
  const char *keyword; /* PostgreSQL's keyword category, or NULL */
} zusql_token;

/* One statement, with the same offsets. */
typedef struct {
  int input;
  int byte_start, byte_end;
  int start, end;
  const char *kind; /* the root node's kind, static; NULL when not known */
  int is_query;     /* 1 or 0; -1 when not known */
} zusql_stmt;

/* One warning the parser issued for an input, one line of its text
 * without the level ("WARNING:  "); text is malloc'd. */
typedef struct {
  int input;
  char *text;
} zusql_warning;

/* The rows of one call over a vector of inputs, and the error that stopped
 * it. A glue function appends an input's rows only when that input
 * succeeds, so a failed input leaves none behind (design D7). */
typedef struct {
  zusql_token *tokens;
  size_t n_tokens, cap_tokens;
  zusql_stmt *stmts;
  size_t n_stmts, cap_stmts;
  zusql_warning *warnings;
  size_t n_warnings, cap_warnings;

  int status;         /* ZUSQL_OK, or the error that stopped the call */
  int err_input;      /* the input it concerns */
  long err_position;  /* EPARSE: 1-based character; EENCODING: 1-based byte
                         of the first invalid one; 0 when none */
  double err_size;    /* ELIMIT: the input's size in bytes */
  char *err_message;  /* EPARSE: the parser's message, malloc'd; or NULL */
} zusql_result;

/* A new, empty result, or NULL when out of memory. */
zusql_result *zusql_result_new(void);
/* Frees r and everything it holds; NULL is allowed. */
void zusql_result_free(zusql_result *r);

/* A new zeroed row at the end of the table, or NULL when out of memory
 * (the table is left as it was). */
zusql_token *zusql_add_token(zusql_result *r);
zusql_stmt *zusql_add_stmt(zusql_result *r);
/* Copies text[0, len) as a new warning (len 0: nothing is added).
 * ZUSQL_OK, or ZUSQL_ENOMEM with the table as it was. */
int zusql_add_warning(zusql_result *r, int input, const char *text, size_t len);
/* Frees the warnings past the first n, as a failed input's rollback. */
void zusql_drop_warnings(zusql_result *r, size_t n);

/* Records the error that stops the call and returns status. message is
 * copied; when the copy fails the status becomes ZUSQL_ENOMEM. */
int zusql_fail(zusql_result *r, int status, int input, long position, const char *message);
/* Forgets the recorded error, so the call can go on (sql_valid() after a
 * rejection, sql_split() before trying the scanner). */
void zusql_clear_error(zusql_result *r);

/* The length of the longest prefix of s[0, len) that is valid UTF-8 (RFC
 * 3629: no overlong forms, no surrogates, nothing past U+10FFFF), so len
 * when all of it is. */
size_t zusql_utf8_valid_prefix(const char *s, size_t len);

/* Byte to character offsets over one input that is valid UTF-8. Moving
 * forward is incremental, so a run of increasing offsets costs one pass;
 * moving back starts again from the beginning. */
typedef struct {
  const char *s;
  size_t byte;
  long chars;
} zusql_cursor;

void zusql_cursor_init(zusql_cursor *c, const char *s);
/* The number of characters in s[0, byte). */
long zusql_cursor_chars(zusql_cursor *c, size_t byte);
/* Sets the 1-based inclusive character span of bytes [byte_start, byte_end). */
void zusql_cursor_span(zusql_cursor *c, size_t byte_start, size_t byte_end, int *start,
                       int *end);

/* Checks one input before any parser sees it: its size against max_bytes,
 * then UTF-8. ZUSQL_OK, or the error, recorded in r. */
int zusql_check_input(zusql_result *r, int input, const char *s, size_t len, double max_bytes);

#endif
