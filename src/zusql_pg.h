/* zusql's PostgreSQL glue over the vendored libpg_query.
 *
 * Free of R (design D9): tests/c, and later the fuzz harnesses and the
 * mutation build, compile it with no R include path, so a file here that
 * includes R fails to build there. src/zusql.c is the only file that
 * includes R. */
#ifndef ZUSQL_PG_H
#define ZUSQL_PG_H

#include <stddef.h>

#include "zusql_common.h"

/* A vendored part, the version its compiled code carries, and the dialect
 * it serves. Every string is static. */
typedef struct zusql_part {
  const char *part;
  const char *version;
  const char *dialect;
} zusql_part;

/* The vendored parts behind dialect "postgres", in the order of their
 * Parts field in src/vendor/PROVENANCE. Sets *n to their number. */
const zusql_part *zusql_pg_parts(size_t *n);

/* Frees libpg_query's memory context for the calling thread, if a parse
 * created one, and leaves libpg_query ready to create it again. Safe to
 * call when nothing was parsed. R_unload_zusql calls it on R's main
 * thread, the only one that parses. */
void zusql_pg_exit(void);

/* Each function below reads s, a NUL-terminated input of len bytes that
 * zusql_check_input() accepted, as input number `input`; appends its rows
 * to r, with 1-based character offsets (design D6); and returns ZUSQL_OK,
 * or the error, recorded in r, with no rows of that input left behind
 * (design D7). PostgreSQL's errors become ZUSQL_EPARSE, with its message
 * and 1-based character position, except "out of memory", which becomes
 * ZUSQL_ENOMEM. Every longjmp libpg_query makes stays inside it. */

/* sql_tokens(): the tokens pg_query_scan_tokens() returns, comments
 * included, each with its token name, keyword category and class. */
int zusql_pg_tokens(zusql_result *r, int input, const char *s, size_t len);

/* sql_statements(), sql_valid() and sql_split(): the statements
 * PostgreSQL's raw parser finds, as pg_query_split_with_parser() reports
 * them, with the root node's kind (libpg_query's JSON name, such as
 * "SelectStmt") and whether it is a query (SELECT, INSERT, UPDATE, DELETE
 * or MERGE; pg_query_is_utility_stmt()'s rule). The WARNINGs the parser
 * issued are added to r's warnings (zusql_pg_add_warnings()) when it
 * accepts the input; libpg_query returns none with an error. */
int zusql_pg_statements(zusql_result *r, int input, const char *s, size_t len);

/* sql_split() of input the parser rejects: the statements
 * pg_query_split_with_scanner() finds, with kind NULL and is_query -1. */
int zusql_pg_split_scanner(zusql_result *r, int input, const char *s, size_t len);

/* Adds each line of a stderr_buffer from libpg_query (patch 1: one
 * "LEVEL:  text" line per report) to r's warnings as its own warning,
 * without the level; empty lines add nothing. A NULL buffer is
 * ZUSQL_ENOMEM: libpg_query copies the buffer whenever a call succeeds, so
 * NULL is a copy that failed. On failure, none of the lines stay. */
int zusql_pg_add_warnings(zusql_result *r, int input, const char *buffer);

/* Records libpg_query's error (its message and cursorpos) in r and returns
 * the status: ZUSQL_ENOMEM for "out of memory" or no message at all,
 * ZUSQL_EPARSE otherwise, with a cursorpos below 1 as no position. */
int zusql_pg_error(zusql_result *r, int input, const char *message, int cursorpos);

/* The class of a PostgreSQL scanner token (design section 8.2), from its
 * token number and keyword category; ZUSQL_CLASS_NONE for a token the
 * scanner never returns. */
int zusql_pg_token_class(int token, int keyword_kind);

#endif
