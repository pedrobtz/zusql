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

#include "harness.h"
#include "pg_query.h"
#include "zusql_pg.h"

/* pg_query.c's per-thread flag; zusql_pg_exit() must clear it (patch 4). */
extern __thread sig_atomic_t pg_query_initialized;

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
