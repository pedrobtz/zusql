/* zusql's PostgreSQL glue over the vendored libpg_query.
 *
 * Free of R (design D9): tests/c, and later the fuzz harnesses and the
 * mutation build, compile it with no R include path, so a file here that
 * includes R fails to build there. src/zusql.c is the only file that
 * includes R. */
#ifndef ZUSQL_PG_H
#define ZUSQL_PG_H

#include <stddef.h>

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

#endif
