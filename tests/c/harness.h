/* What tests/c's runners share: a check counter with a failure log kept in
 * memory (test_vendor.c redirects descriptors 1 and 2 while it runs), and
 * a reader for the fixtures' .tsv format (tools/vendor/
 * libpg_query-fixtures.sh). Static functions: each runner is one file.
 * Development and CI only: not built by R. */
#ifndef ZUSQL_TESTS_HARNESS_H
#define ZUSQL_TESTS_HARNESS_H

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- results, kept in memory */

static char *log_buf = NULL;
static size_t log_len = 0, log_cap = 0;
static int n_checks = 0, n_failed = 0;

static void logf_(const char *fmt, ...) {
  va_list ap;
  for (;;) {
    size_t room = log_cap - log_len;
    va_start(ap, fmt);
    int n = vsnprintf(log_buf ? log_buf + log_len : NULL, room, fmt, ap);
    va_end(ap);
    if (n < 0) {
      return;
    }
    if ((size_t) n < room) {
      log_len += (size_t) n;
      return;
    }
    size_t cap = (log_cap + (size_t) n + 1) * 2;
    char *p = realloc(log_buf, cap);
    if (p == NULL) {
      return;
    }
    log_buf = p;
    log_cap = cap;
  }
}

static void check(int ok, const char *what, const char *input, const char *expected,
                  const char *actual) {
  n_checks++;
  if (ok) {
    return;
  }
  n_failed++;
  logf_("FAIL %s\n  input:    %s\n  expected: %s\n  actual:   %s\n", what,
        input ? input : "", expected ? expected : "", actual ? actual : "(none)");
}

/* check() of two integers, printed when they differ. */
static inline void check_int(long want, long got, const char *what, const char *input) {
  char w[32], g[32];
  snprintf(w, sizeof(w), "%ld", want);
  snprintf(g, sizeof(g), "%ld", got);
  check(want == got, what, input, w, g);
}

/* check() of two strings, either of which may be NULL. */
static inline void check_str(const char *want, const char *got, const char *what, const char *input) {
  int same = (want == NULL || got == NULL) ? want == got : strcmp(want, got) == 0;
  check(same, what, input, want ? want : "(null)", got ? got : "(null)");
}

/* ---- fixtures: tools/vendor/libpg_query-fixtures.sh's .tsv format */

typedef struct {
  char **field; /* n_rows * n_cols strings, unescaped */
  int n_rows, n_cols;
} table;

static char *read_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) {
    return NULL;
  }
  size_t cap = 1 << 16, len = 0;
  char *buf = malloc(cap);
  size_t got;
  while (buf != NULL && (got = fread(buf + len, 1, cap - len - 1, f)) > 0) {
    len += got;
    if (cap - len - 1 == 0) {
      char *p = realloc(buf, cap * 2);
      if (p == NULL) {
        free(buf);
        buf = NULL;
        break;
      }
      buf = p;
      cap *= 2;
    }
  }
  fclose(f);
  if (buf != NULL) {
    buf[len] = '\0';
  }
  return buf;
}

static int hexval(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

/* Unescapes s[0, len) into a new string. */
static char *unescape(const char *s, size_t len) {
  char *out = malloc(len + 1), *o = out;
  if (out == NULL) {
    return NULL;
  }
  for (size_t i = 0; i < len; i++) {
    if (s[i] != '\\' || i + 1 >= len) {
      *o++ = s[i];
      continue;
    }
    char c = s[++i];
    if (c == 'n') *o++ = '\n';
    else if (c == 't') *o++ = '\t';
    else if (c == 'r') *o++ = '\r';
    else if (c == '\\') *o++ = '\\';
    else if (c == 'x' && i + 2 < len && hexval(s[i + 1]) >= 0 && hexval(s[i + 2]) >= 0) {
      *o++ = (char) (hexval(s[i + 1]) * 16 + hexval(s[i + 2]));
      i += 2;
    } else {
      *o++ = '\\';
      *o++ = c;
    }
  }
  *o = '\0';
  return out;
}

/* Reads <dir>/<name>.tsv, which must have n_cols columns. */
static int read_table(const char *dir, const char *name, int n_cols, table *t) {
  char path[4096];
  snprintf(path, sizeof(path), "%s/%s.tsv", dir, name);
  char *text = read_file(path);
  t->field = NULL;
  t->n_rows = 0;
  t->n_cols = n_cols;
  if (text == NULL) {
    logf_("FAIL cannot read %s\n", path);
    n_checks++;
    n_failed++;
    return 0;
  }
  int header_seen = 0, cap = 0;
  for (char *line = text; *line;) {
    char *end = strchr(line, '\n');
    size_t len = end ? (size_t) (end - line) : strlen(line);
    if (len > 0 && line[len - 1] == '\r') {
      len--; /* a checkout that turned \n into \r\n */
    }
    if (len > 0 && line[0] != '#') {
      if (!header_seen) {
        header_seen = 1;
      } else {
        if (t->n_rows == cap) {
          cap = cap ? cap * 2 : 64;
          t->field = realloc(t->field, sizeof(char *) * (size_t) cap * (size_t) n_cols);
        }
        const char *f = line;
        for (int j = 0; j < n_cols; j++) {
          const char *tab = memchr(f, '\t', len - (size_t) (f - line));
          size_t flen = (j < n_cols - 1 && tab) ? (size_t) (tab - f) : len - (size_t) (f - line);
          t->field[t->n_rows * n_cols + j] = unescape(f, flen);
          f = (j < n_cols - 1 && tab) ? tab + 1 : line + len;
        }
        t->n_rows++;
      }
    }
    line = end ? end + 1 : line + strlen(line);
  }
  free(text);
  if (t->n_rows == 0) {
    logf_("FAIL %s has no cases\n", path);
    n_checks++;
    n_failed++;
    return 0;
  }
  return 1;
}

static const char *cell(const table *t, int i, int j) {
  return t->field[i * t->n_cols + j];
}

static void free_table(table *t) {
  for (int i = 0; i < t->n_rows * t->n_cols; i++) {
    free(t->field[i]);
  }
  free(t->field);
}

#endif
