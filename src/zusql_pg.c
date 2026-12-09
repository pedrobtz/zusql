/* zusql's PostgreSQL glue over the vendored libpg_query, free of R (see
 * zusql_pg.h). */
#include "zusql_pg.h"

#include "pg_query.h"
#include "xxhash/xxhash.h"
#include "zusql_pins.h"

#define ZUSQL_STR_(x) #x
#define ZUSQL_STR(x) ZUSQL_STR_(x)

/* Versions come from the compiled code where upstream's headers carry
 * them (PG_VERSION, XXH_VERSION_*), and from zusql_pins.h, written from
 * PROVENANCE, where they do not. utf8_range ships inside upb's release. */
static const zusql_part pg_parts[] = {
  {"libpg_query", ZUSQL_LIBPG_QUERY_TAG, "postgres"},
  {"PostgreSQL", PG_VERSION, "postgres"},
  {"upb", ZUSQL_UPB_VERSION, "postgres"},
  {"utf8_range", ZUSQL_UPB_VERSION, "postgres"},
  {"xxHash",
   ZUSQL_STR(XXH_VERSION_MAJOR) "." ZUSQL_STR(XXH_VERSION_MINOR) "." ZUSQL_STR(
     XXH_VERSION_RELEASE
   ),
   "postgres"},
};

const zusql_part *zusql_pg_parts(size_t *n) {
  *n = sizeof(pg_parts) / sizeof(pg_parts[0]);
  return pg_parts;
}

/* pg_query_exit() as tools/patches/libpg_query/0004-exit-reentrant.patch
 * leaves it: a no-op when nothing was parsed, and the next parse starts
 * again, which matters where the shared object stays mapped across an
 * unload and a reload (macOS keeps images with thread-local variables). */
void zusql_pg_exit(void) {
  pg_query_exit();
}
