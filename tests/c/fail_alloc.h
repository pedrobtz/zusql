/* Allocation failure on demand for tests/c/test_alloc.c (#26).
 *
 * GNUmakefile compiles each source that allocates on the paths zusql calls
 * a second time with this header forced in first (-include), so that its
 * malloc, calloc, realloc and strdup become the counting versions in
 * fail_alloc.c. Object-like macros, so a struct member named realloc
 * (PostgreSQL's MemoryContextMethods) is renamed alike in every file that
 * uses it, and a C library header read after this one declares the
 * renamed function, or (MinGW) undefines the macro around its own
 * declarations. Only stddef.h is read here: pg_query.c defines
 * _GNU_SOURCE before its first header, so this one must not read the C
 * library's headers first.
 *
 * fail_alloc.c and the runner define ZUSQL_FAIL_ALLOC_IMPL first, to get
 * the controls without the macros. Development and CI only: not built by
 * R. */
#ifndef ZUSQL_FAIL_ALLOC_H
#define ZUSQL_FAIL_ALLOC_H

#include <stddef.h>

void *zusql_fa_malloc(size_t size);
void *zusql_fa_calloc(size_t n, size_t size);
void *zusql_fa_realloc(void *p, size_t size);
char *zusql_fa_strdup(const char *s);

/* Counts every allocation made through the functions above. With
 * zusql_fa_arm(n, from), allocation n (1-based, counted from the call)
 * fails, and with from != 0 every one after it fails too;
 * zusql_fa_arm(0, 0) fails none. zusql_fa_count() is the number made since
 * the last arm, zusql_fa_failed() the number that failed. */
void zusql_fa_arm(long n, int from);
long zusql_fa_count(void);
long zusql_fa_failed(void);

#ifndef ZUSQL_FAIL_ALLOC_IMPL
#define malloc zusql_fa_malloc
#define calloc zusql_fa_calloc
#define realloc zusql_fa_realloc
#define strdup zusql_fa_strdup
#endif

#endif
