/* The counting allocators of fail_alloc.h, over the C library's own. A
 * failed realloc leaves the block as it was, as the C library's does.
 * Development and CI only: not built by R. */
#define ZUSQL_FAIL_ALLOC_IMPL
#include "fail_alloc.h"

#include <stdlib.h>
#include <string.h>

static long fa_at = 0;   /* the allocation that fails; 0: none */
static int fa_from = 0;  /* and every one after it */
static long fa_seen = 0; /* allocations since the last arm */
static long fa_fails = 0;

void zusql_fa_arm(long n, int from) {
  fa_at = n;
  fa_from = from;
  fa_seen = 0;
  fa_fails = 0;
}

long zusql_fa_count(void) {
  return fa_seen;
}

long zusql_fa_failed(void) {
  return fa_fails;
}

static int fail_this(void) {
  long n = ++fa_seen;
  if (fa_at > 0 && (n == fa_at || (fa_from && n > fa_at))) {
    fa_fails++;
    return 1;
  }
  return 0;
}

void *zusql_fa_malloc(size_t size) {
  return fail_this() ? NULL : malloc(size);
}

void *zusql_fa_calloc(size_t n, size_t size) {
  return fail_this() ? NULL : calloc(n, size);
}

void *zusql_fa_realloc(void *p, size_t size) {
  return fail_this() ? NULL : realloc(p, size);
}

char *zusql_fa_strdup(const char *s) {
  if (fail_this()) {
    return NULL;
  }
  size_t n = strlen(s) + 1;
  char *copy = malloc(n);
  if (copy != NULL) {
    memcpy(copy, s, n);
  }
  return copy;
}
