/* Prints one of libpg_query's test arrays as fixture lines, for
 * tools/vendor/libpg_query-fixtures.sh. Compiled once per array with
 *   -DFIXTURE='"parse_tests.c"' -DARRAY=tests -DSTRIDE=2
 * so the C compiler, not a hand-written parser, reads upstream's string
 * literals. One case per line, fields separated by tabs; a backslash, tab,
 * newline, carriage return, any other control byte and a leading '#' are
 * escaped as \\, \t, \n, \r and \xHH. Development only: not built by R. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include FIXTURE

static void put(const char *s, int first) {
  const unsigned char *p = (const unsigned char *) s;
  if (first && *p == '#') {
    fputs("\\x23", stdout);
    p++;
  }
  for (; *p; p++) {
    switch (*p) {
    case '\\': fputs("\\\\", stdout); break;
    case '\t': fputs("\\t", stdout); break;
    case '\n': fputs("\\n", stdout); break;
    case '\r': fputs("\\r", stdout); break;
    default:
      if (*p < 0x20 || *p == 0x7f) {
        printf("\\x%02x", *p);
      } else {
        putchar(*p);
      }
    }
  }
}

int main(void) {
  size_t n = sizeof(ARRAY) / sizeof(ARRAY[0]);
  if (n > 0 && ARRAY[n - 1] == NULL) {
    n--; /* upstream's runners stop at a trailing NULL */
  }
  if (n % STRIDE != 0) {
    fprintf(stderr, "%zu strings, not a multiple of %d\n", n, STRIDE);
    return 1;
  }
  for (size_t i = 0; i < n; i += STRIDE) {
    for (size_t j = 0; j < STRIDE; j++) {
      if (ARRAY[i + j] == NULL) {
        fprintf(stderr, "NULL inside the array at %zu\n", i + j);
        return 1;
      }
      if (j > 0) {
        putchar('\t');
      }
      put(ARRAY[i + j], j == 0);
    }
    putchar('\n');
  }
  return 0;
}
