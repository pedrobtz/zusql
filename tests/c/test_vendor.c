/* libpg_query's own fixtures and zusql's glue, run against the vendored
 * code with no R anywhere (design D9, roadmap Stage 1). Built by
 * tests/c/GNUmakefile; run by tests/testthat/test-vendor.R.
 *
 *   test_vendor <fixtures dir> <scratch dir>
 *
 * The checks:
 * - parse.tsv: pg_query_parse() gives upstream's JSON, and
 *   parse_errors.tsv its error message;
 * - scan.tsv: pg_query_scan_tokens() gives upstream's token dump;
 * - split.tsv: the scanner and the parser splits give upstream's offsets;
 * - patch 1: a WARNING reaches stderr_buffer, and does not stay for the
 *   next parse;
 * - process side effects: while every parse runs, file descriptors 1 and 2
 *   point at files in <scratch dir>, which must stay empty, and the open
 *   descriptors and what 0, 1 and 2 point at must not change;
 * - glue: zusql_pg_parts() against the parse output's version number, and
 *   zusql_pg_exit() before any parse, after parses, and before a parse
 *   that must work again.
 * Exit status 0 when every check passed. The last line is "ok <n>" or
 * "FAILED <k> of <n>". Development and CI only: not built by R. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

#include "pg_query.h"
#include "zusql_pg.h"

/* pg_query.c's per-thread flag; zusql_pg_exit() must clear it (patch 4). */
extern __thread sig_atomic_t pg_query_initialized;

/* ---- results, kept in memory while descriptors 1 and 2 are redirected */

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

/* ---- the upstream fixtures, compared as upstream's test runners do */

static void run_parse(const char *dir) {
  table t;
  if (read_table(dir, "parse", 2, &t)) {
    for (int i = 0; i < t.n_rows; i++) {
      PgQueryParseResult r = pg_query_parse(cell(&t, i, 0));
      const char *got = r.error ? r.error->message : r.parse_tree;
      check(r.error == NULL && strcmp(r.parse_tree, cell(&t, i, 1)) == 0, "parse.tsv",
            cell(&t, i, 0), cell(&t, i, 1), got);
      pg_query_free_parse_result(r);
    }
    free_table(&t);
  }
  if (read_table(dir, "parse_errors", 2, &t)) {
    for (int i = 0; i < t.n_rows; i++) {
      PgQueryParseResult r = pg_query_parse(cell(&t, i, 0));
      const char *got = r.error ? r.error->message : r.parse_tree;
      check(r.error != NULL && strcmp(r.error->message, cell(&t, i, 1)) == 0,
            "parse_errors.tsv", cell(&t, i, 0), cell(&t, i, 1), got);
      pg_query_free_parse_result(r);
    }
    free_table(&t);
  }
}

static void run_scan(const char *dir) {
  table t;
  if (!read_table(dir, "scan", 2, &t)) {
    return;
  }
  for (int i = 0; i < t.n_rows; i++) {
    const char *in = cell(&t, i, 0);
    PgQueryScanTokensResult r = pg_query_scan_tokens(in);
    char buf[8192] = "";
    size_t used = 0;
    if (r.error == NULL) {
      for (size_t k = 0; k < r.n_tokens; k++) {
        PgQueryScanToken tok = r.tokens[k];
        const char *kind = pg_query_token_name(tok.token);
        int n = snprintf(buf + used, sizeof(buf) - used, "%.*s = %s, %s\n",
                         (int) (tok.end - tok.start), in + tok.start, kind ? kind : "(null)",
                         pg_query_keyword_kind_name(tok.keyword_kind));
        if (n < 0 || (size_t) n >= sizeof(buf) - used) {
          break;
        }
        used += (size_t) n;
      }
    }
    check(r.error == NULL && strcmp(buf, cell(&t, i, 1)) == 0, "scan.tsv", in, cell(&t, i, 1),
          r.error ? r.error->message : buf);
    pg_query_free_scan_tokens_result(r);
  }
  free_table(&t);
}

static void split_offsets(PgQuerySplitResult r, char *buf, size_t size) {
  size_t used = 0;
  buf[0] = '\0';
  for (int k = 0; k < r.n_stmts; k++) {
    int n = snprintf(buf + used, size - used, "%sloc=%d,len=%d", k ? ";" : "",
                     r.stmts[k]->stmt_location, r.stmts[k]->stmt_len);
    if (n < 0 || (size_t) n >= size - used) {
      return;
    }
    used += (size_t) n;
  }
}

static void run_split(const char *dir) {
  table t;
  if (!read_table(dir, "split", 3, &t)) {
    return;
  }
  for (int i = 0; i < t.n_rows; i++) {
    char buf[4096];
    PgQuerySplitResult r = pg_query_split_with_scanner(cell(&t, i, 0));
    split_offsets(r, buf, sizeof(buf));
    check(r.error == NULL && strcmp(buf, cell(&t, i, 1)) == 0, "split.tsv (scanner)",
          cell(&t, i, 0), cell(&t, i, 1), r.error ? r.error->message : buf);
    pg_query_free_split_result(r);
    r = pg_query_split_with_parser(cell(&t, i, 0));
    split_offsets(r, buf, sizeof(buf));
    check(r.error == NULL && strcmp(buf, cell(&t, i, 2)) == 0, "split.tsv (parser)",
          cell(&t, i, 0), cell(&t, i, 2), r.error ? r.error->message : buf);
    pg_query_free_split_result(r);
  }
  free_table(&t);
}

/* ---- zusql's patches and glue */

/* Patch 1: the WARNING text is returned, and reset for the next call. */
static void run_warnings(void) {
  const char *in = "CREATE GLOBAL TEMPORARY TABLE t (a int)";
  const char *want = "WARNING:  GLOBAL is deprecated in temporary table creation\n";
  PgQueryParseResult r = pg_query_parse(in);
  check(r.error == NULL && r.stderr_buffer && strcmp(r.stderr_buffer, want) == 0,
        "a WARNING reaches stderr_buffer", in, want, r.stderr_buffer);
  pg_query_free_parse_result(r);
  r = pg_query_parse("SELECT 1");
  check(r.error == NULL && r.stderr_buffer && r.stderr_buffer[0] == '\0',
        "the next parse starts with an empty stderr_buffer", "SELECT 1", "", r.stderr_buffer);
  pg_query_free_parse_result(r);
}

static void run_glue_parts(void) {
  size_t n = 0;
  const zusql_part *parts = zusql_pg_parts(&n);
  const char *names[] = {"libpg_query", "PostgreSQL", "upb", "utf8_range", "xxHash"};
  int ok = n == 5;
  for (size_t i = 0; ok && i < n; i++) {
    ok = strcmp(parts[i].part, names[i]) == 0 && parts[i].version[0] != '\0' &&
         strcmp(parts[i].dialect, "postgres") == 0;
  }
  check(ok, "zusql_pg_parts(): the five parts, in PROVENANCE's order", "", "", "");
  if (!ok) {
    return;
  }
  /* PostgreSQL "18.6" is the 180006 every parse tree carries. */
  int major = 0, minor = 0;
  char want[64], got[64] = "";
  sscanf(parts[1].version, "%d.%d", &major, &minor);
  snprintf(want, sizeof(want), "{\"version\":%d,", major * 10000 + minor);
  PgQueryParseResult r = pg_query_parse("SELECT 1");
  if (r.parse_tree) {
    snprintf(got, sizeof(got), "%.*s", (int) strlen(want), r.parse_tree);
  }
  check(strcmp(want, got) == 0, "zusql_pg_parts()'s PostgreSQL version is the parser's",
        "SELECT 1", want, got);
  pg_query_free_parse_result(r);
}

/* Twice from main(): each frees the context and the next parse makes it
 * again (patch 4). */
static void run_glue_exit(void) {
  zusql_pg_exit();
  check(pg_query_initialized == 0, "zusql_pg_exit() leaves libpg_query uninitialised", "",
        "0", pg_query_initialized ? "1" : "0");
  PgQueryParseResult r = pg_query_parse("SELECT 1");
  check(r.error == NULL && r.parse_tree != NULL, "a parse after zusql_pg_exit() works",
        "SELECT 1", "a parse tree", r.error ? r.error->message : r.parse_tree);
  pg_query_free_parse_result(r);
}

/* ---- descriptors */

/* Windows' C runtime treats fstat() on a descriptor that is not open as an
 * invalid parameter, which can end the process, so there only 1 and 2,
 * which main() has just pointed at files, are compared. */
#ifdef _WIN32
#define FD_FIRST 1
#define FD_SCAN 3
#else
#define FD_FIRST 0
#define FD_SCAN 256
#endif

typedef struct {
  unsigned char open[FD_SCAN];
  struct stat st[3];
  int flags[3];
} fd_state;

static void fd_snapshot(fd_state *s) {
  memset(s, 0, sizeof(*s));
  for (int fd = FD_FIRST; fd < FD_SCAN; fd++) {
    struct stat st;
    s->open[fd] = fstat(fd, &st) == 0;
    if (fd < 3 && s->open[fd]) {
      s->st[fd] = st;
    }
  }
#ifndef _WIN32
  for (int fd = 0; fd < 3; fd++) {
    s->flags[fd] = fcntl(fd, F_GETFL);
  }
#endif
}

static void fd_compare(const fd_state *a, const fd_state *b) {
  char what[128];
  for (int fd = FD_FIRST; fd < FD_SCAN; fd++) {
    if (a->open[fd] != b->open[fd]) {
      snprintf(what, sizeof(what), "descriptor %d %s by the parses", fd,
               b->open[fd] ? "opened" : "closed");
      check(0, what, "", "", "");
    }
  }
  for (int fd = FD_FIRST; fd < 3; fd++) {
    snprintf(what, sizeof(what), "descriptor %d unchanged by the parses", fd);
    check(a->st[fd].st_dev == b->st[fd].st_dev && a->st[fd].st_ino == b->st[fd].st_ino &&
            a->st[fd].st_mode == b->st[fd].st_mode && a->flags[fd] == b->flags[fd],
          what, "", "", "");
  }
}

static long file_size(int fd) {
  struct stat st;
  return fstat(fd, &st) == 0 ? (long) st.st_size : -1;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fputs("usage: test_vendor <fixtures dir> <scratch dir>\n", stderr);
    return 2;
  }
  const char *fixtures = argv[1];
  char out_path[4096], err_path[4096];
  snprintf(out_path, sizeof(out_path), "%s/captured-stdout", argv[2]);
  snprintf(err_path, sizeof(err_path), "%s/captured-stderr", argv[2]);

  /* Descriptors 1 and 2 point at empty files while libpg_query runs. */
  fflush(stdout);
  fflush(stderr);
  int saved_out = dup(1), saved_err = dup(2);
  int cap_out = open(out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  int cap_err = open(err_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (saved_out < 0 || saved_err < 0 || cap_out < 0 || cap_err < 0 || dup2(cap_out, 1) < 0 ||
      dup2(cap_err, 2) < 0) {
    fprintf(stderr, "cannot redirect descriptors 1 and 2: %s\n", strerror(errno));
    return 2;
  }

  fd_state before, after;
  fd_snapshot(&before);

  zusql_pg_exit(); /* before any parse: nothing to free, must not crash */
  check(pg_query_initialized == 0, "zusql_pg_exit() before any parse", "", "0",
        pg_query_initialized ? "1" : "0");
  run_parse(fixtures);
  run_scan(fixtures);
  run_split(fixtures);
  run_warnings();
  run_glue_parts();
  run_glue_exit();
  run_glue_exit();
  run_parse(fixtures); /* the fixtures again, on a context made after an exit */

  fd_snapshot(&after);
  fd_compare(&before, &after);
  zusql_pg_exit(); /* frees everything, for the leak checkers */

  long out_bytes = file_size(1), err_bytes = file_size(2);
  dup2(saved_out, 1);
  dup2(saved_err, 2);
  close(saved_out);
  close(saved_err);
  close(cap_out);
  close(cap_err);
  char bytes[64];
  snprintf(bytes, sizeof(bytes), "%ld bytes", out_bytes);
  check(out_bytes == 0, "nothing written to stdout", "", "0 bytes", bytes);
  snprintf(bytes, sizeof(bytes), "%ld bytes", err_bytes);
  check(err_bytes == 0, "nothing written to stderr", "", "0 bytes", bytes);

  if (log_len > 0) {
    fwrite(log_buf, 1, log_len, stdout);
  }
  free(log_buf);
  if (n_failed > 0) {
    printf("FAILED %d of %d\n", n_failed, n_checks);
    return 1;
  }
  printf("ok %d\n", n_checks);
  return 0;
}
