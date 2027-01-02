/* Allocation failure in the calls zusql makes into libpg_query and in its
 * own R-free layer (#26), with no R. Built by tests/c/GNUmakefile with
 * every allocation of the files on those paths counted by fail_alloc.c,
 * and run by `make check` after test_glue, so the sanitizer legs run it
 * instrumented (tests/testthat/test-vendor.R, NOT_CRAN=true).
 *
 *   test_alloc                  # the sweep, in this process
 *   test_alloc --fork           # each run in a child, to count crashes
 *                               # (not on Windows)
 *   test_alloc --one only|from <n>   # one run, under a debugger
 * The last two are for diagnosis; CI runs the first.
 *
 * The workload is tools/alloc-exercise.R's calls, as src/zusql.c makes
 * them (tokens, statements, valid, split over the scanner fallback, a
 * rejected statement), and the same over a SELECT of 20,000 items. Its
 * oracle is the same workload with no failure: a baseline, itself held to
 * fixed expectations (27 tokens, three statement kinds, one warning, ...)
 * and run twice to show it is deterministic. The sweep fails allocation N
 * for every N the baseline makes, in two modes: allocation N only, and
 * every allocation from N on. Each run starts with libpg_query
 * uninitialised (zusql_pg_exit(), the R_unload_zusql path), so the first
 * call's initialisation is swept too. Each call of a run must give either
 * the baseline's result exactly or ZUSQL_ENOMEM, with no message, no row
 * of the input that failed and the baseline's rows before it (design D7);
 * then the whole workload run again with no failure must give the
 * baseline, so a failure leaves nothing behind. At least one run of each
 * mode must reach ZUSQL_ENOMEM, or the sweep tested nothing.
 *
 * Run time: the baseline makes about <n> allocations and each is swept
 * twice in each mode; see the "alloc:" line it prints. The last line is
 * "alloc ok <n>" or "alloc FAILED <k> of <n>"; exit status 0 when every
 * check passed. Development and CI only: not built by R. */
#define ZUSQL_FAIL_ALLOC_IMPL
#include "fail_alloc.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "harness.h"
#include "zusql_common.h"
#include "zusql_pg.h"

#ifndef _WIN32
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

/* ---- the workload: src/zusql.c's run_one() over fixed inputs */

enum { TOKENS, STATEMENTS, VALID, SPLIT };

#define MAX_X 3
#define BIG_ITEMS 20000

typedef struct {
  const char *name;
  int what;
  int n;
  const char *x[MAX_X];
} call_t;

static const char *sql0 =
  "SELECT a, 'caf\xc3\xa9' FROM t WHERE b = $1; INSERT INTO u VALUES ($2)";
static const char *sql1 = "CREATE GLOBAL TEMPORARY TABLE g (a int)";
static const char *bad = "SELECT 1; SELECT FROM WHERE";
static char *big, *big_bad; /* SELECT 1,1,...; the same with " FROM WHERE" */

static call_t calls[] = {
  {"tokens", TOKENS, 2, {NULL}},
  {"statements", STATEMENTS, 2, {NULL}},
  {"valid", VALID, 3, {NULL}},
  {"split", SPLIT, 2, {NULL}},
  {"statements, rejected", STATEMENTS, 1, {NULL}},
  {"tokens, big", TOKENS, 1, {NULL}},
  {"statements, big", STATEMENTS, 1, {NULL}},
  {"split, big and rejected", SPLIT, 1, {NULL}},
};
#define N_CALLS ((int) (sizeof(calls) / sizeof(calls[0])))

static int make_inputs(void) {
  size_t len = strlen("SELECT 1") + 2 * (BIG_ITEMS - 1);
  big = malloc(len + 1);
  big_bad = malloc(len + sizeof(" FROM WHERE"));
  if (big == NULL || big_bad == NULL) {
    return 0;
  }
  memcpy(big, "SELECT 1", 8);
  for (size_t i = 8; i < len; i += 2) {
    big[i] = ',';
    big[i + 1] = '1';
  }
  big[len] = '\0';
  memcpy(big_bad, big, len);
  memcpy(big_bad + len, " FROM WHERE", sizeof(" FROM WHERE"));
  const char *x[N_CALLS][MAX_X] = {
    {sql0, sql1}, {sql0, sql1}, {sql0, sql1, bad}, {sql0, bad},
    {bad}, {big}, {big}, {big_bad},
  };
  for (int k = 0; k < N_CALLS; k++) {
    memcpy(calls[k].x, x[k], sizeof(x[k]));
  }
  return 1;
}

/* As src/zusql.c's run_one(): one glue call for input i. */
static int run_one(zusql_result *r, int what, int i, const char *s, size_t len, int *valid) {
  int status;
  switch (what) {
  case TOKENS:
    return zusql_pg_tokens(r, i, s, len);
  case STATEMENTS:
    return zusql_pg_statements(r, i, s, len);
  case VALID:
    status = zusql_pg_statements(r, i, s, len);
    r->n_stmts = 0;
    if (status == ZUSQL_EPARSE) {
      zusql_clear_error(r);
      *valid = 0;
      return ZUSQL_OK;
    }
    *valid = status == ZUSQL_OK ? 1 : -1;
    return status;
  default:
    status = zusql_pg_statements(r, i, s, len);
    if (status == ZUSQL_EPARSE) {
      zusql_clear_error(r);
      status = zusql_pg_split_scanner(r, i, s, len);
    }
    return status;
  }
}

/* One call's outcome: its result (NULL when zusql_result_new() failed),
 * status and verdicts. */
typedef struct {
  zusql_result *r;
  int status;
  int valid[MAX_X];
} outcome;

/* As src/zusql.c's zusql_run(): the inputs in turn, stopping at the first
 * that fails. */
static void run_call(const call_t *c, outcome *o) {
  for (int i = 0; i < MAX_X; i++) {
    o->valid[i] = -1;
  }
  o->r = zusql_result_new();
  if (o->r == NULL) {
    o->status = ZUSQL_ENOMEM;
    return;
  }
  for (int i = 0; i < c->n; i++) {
    size_t len = strlen(c->x[i]);
    if (zusql_check_input(o->r, i, c->x[i], len, 1e9) != ZUSQL_OK ||
        run_one(o->r, c->what, i, c->x[i], len, &o->valid[i]) != ZUSQL_OK) {
      break;
    }
  }
  o->status = o->r->status;
}

/* ---- the oracle: a digest of everything a call returns */

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
  const unsigned char *b = p;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ b[i]) * 1099511628211u;
  }
  return h;
}

static uint64_t fnv_long(uint64_t h, long v) {
  return fnv(h, &v, sizeof(v));
}

static uint64_t fnv_str(uint64_t h, const char *s) {
  return s ? fnv(h, s, strlen(s) + 1) : fnv(h, "\xff", 1);
}

/* The rows, warnings and verdicts of the inputs before `below`, and with
 * below == INT_MAX the status and error too. */
static uint64_t digest(const outcome *o, int below) {
  uint64_t h = 14695981039346656037u;
  const zusql_result *r = o->r;
  if (r == NULL) {
    return h;
  }
  for (size_t i = 0; i < r->n_tokens; i++) {
    const zusql_token *t = &r->tokens[i];
    if (t->input >= below) continue;
    h = fnv_long(h, t->input);
    h = fnv_long(h, t->byte_start);
    h = fnv_long(h, t->byte_end);
    h = fnv_long(h, t->start);
    h = fnv_long(h, t->end);
    h = fnv_long(h, t->cls);
    h = fnv_str(h, t->token);
    h = fnv_str(h, t->keyword);
  }
  for (size_t i = 0; i < r->n_stmts; i++) {
    const zusql_stmt *s = &r->stmts[i];
    if (s->input >= below) continue;
    h = fnv_long(h, s->input);
    h = fnv_long(h, s->byte_start);
    h = fnv_long(h, s->byte_end);
    h = fnv_long(h, s->start);
    h = fnv_long(h, s->end);
    h = fnv_str(h, s->kind);
    h = fnv_long(h, s->is_query);
  }
  for (size_t i = 0; i < r->n_warnings; i++) {
    if (r->warnings[i].input >= below) continue;
    h = fnv_long(h, r->warnings[i].input);
    h = fnv_str(h, r->warnings[i].text);
  }
  for (int i = 0; i < MAX_X && i < below; i++) {
    h = fnv_long(h, o->valid[i]);
  }
  if (below == INT_MAX) {
    h = fnv_long(h, r->status);
    h = fnv_long(h, r->err_input);
    h = fnv_long(h, r->err_position);
    h = fnv_str(h, r->err_message);
  }
  return h;
}

/* Does any row, warning or verdict belong to input `input` or later? */
static int rows_from(const outcome *o, int input) {
  const zusql_result *r = o->r;
  for (size_t i = 0; i < r->n_tokens; i++) {
    if (r->tokens[i].input >= input) return 1;
  }
  for (size_t i = 0; i < r->n_stmts; i++) {
    if (r->stmts[i].input >= input) return 1;
  }
  for (size_t i = 0; i < r->n_warnings; i++) {
    if (r->warnings[i].input >= input) return 1;
  }
  for (int i = input; i < MAX_X; i++) {
    if (i >= 0 && o->valid[i] != -1) return 1;
  }
  return 0;
}

static outcome base[N_CALLS];
static long base_allocs;

/* At most this many failures are described; the rest are counted. */
#define SHOWN 20
static int n_shown = 0;

static void fail_run(const char *mode, long n, const char *call, const char *what) {
  n_failed++;
  if (n_shown++ < SHOWN) {
    logf_("FAIL alloc %s %ld, %s: %s\n", mode, n, call, what);
  }
}

/* Runs the workload once and holds each call to the baseline: equal, or
 * (enomem_ok) out of memory with nothing of the failed input. Returns the
 * number of calls that ran out of memory. */
static int run_workload(const char *mode, long n, int enomem_ok) {
  int enomem = 0;
  for (int k = 0; k < N_CALLS; k++) {
    outcome o;
    run_call(&calls[k], &o);
    n_checks++;
    if (o.status == ZUSQL_ENOMEM && enomem_ok) {
      enomem++;
      const zusql_result *r = o.r;
      if (r != NULL) {
        if (r->err_message != NULL || r->err_input < 0 || r->err_input >= calls[k].n) {
          fail_run(mode, n, calls[k].name, "out of memory, with a message or no input");
        } else if (rows_from(&o, r->err_input)) {
          fail_run(mode, n, calls[k].name, "out of memory, with rows of the input that failed");
        } else if (digest(&o, r->err_input) != digest(&base[k], r->err_input)) {
          fail_run(mode, n, calls[k].name, "out of memory, with rows before it that differ");
        }
      }
    } else if (o.status != base[k].status || digest(&o, INT_MAX) != digest(&base[k], INT_MAX)) {
      char what[128];
      snprintf(what, sizeof(what), "%s: status %d, the baseline's %d",
               enomem_ok ? "a result that differs" : "after the failure, a result that differs",
               o.status, base[k].status);
      fail_run(mode, n, calls[k].name, what);
    }
    zusql_result_free(o.r);
  }
  return enomem;
}

/* ---- the baseline, held to what the inputs are known to give */

static int count_kind(const zusql_result *r, const char *kind) {
  int n = 0;
  for (size_t i = 0; i < r->n_stmts; i++) {
    n += r->stmts[i].kind != NULL && strcmp(r->stmts[i].kind, kind) == 0;
  }
  return n;
}

static int make_baseline(void) {
  zusql_pg_exit();
  zusql_fa_arm(0, 0);
  for (int k = 0; k < N_CALLS; k++) {
    run_call(&calls[k], &base[k]);
    if (base[k].r == NULL) {
      check(0, "the baseline's results", calls[k].name, "a result", "none");
      return 0;
    }
  }
  base_allocs = zusql_fa_count();
  const zusql_result *r;
  r = base[0].r;
  check_int(ZUSQL_OK, base[0].status, "baseline tokens: status", sql0);
  check_int(27, (long) r->n_tokens, "baseline tokens: 27 tokens", sql0);
  r = base[1].r;
  check(base[1].status == ZUSQL_OK && r->n_stmts == 3 && count_kind(r, "SelectStmt") == 1 &&
          count_kind(r, "InsertStmt") == 1 && count_kind(r, "CreateStmt") == 1 &&
          r->stmts[0].is_query == 1 && r->stmts[1].is_query == 1 && r->stmts[2].is_query == 0,
        "baseline statements: SELECT, INSERT, CREATE", sql0, "", "");
  check_int(1, (long) r->n_warnings, "baseline statements: GLOBAL's one warning", sql1);
  check(base[2].status == ZUSQL_OK && base[2].valid[0] == 1 && base[2].valid[1] == 1 &&
          base[2].valid[2] == 0,
        "baseline valid: TRUE, TRUE, FALSE", bad, "", "");
  r = base[3].r;
  check(base[3].status == ZUSQL_OK && r->n_stmts == 4 && r->stmts[2].kind == NULL &&
          r->stmts[3].kind == NULL,
        "baseline split: 2 statements by the parser, 2 by the scanner", bad, "", "");
  r = base[4].r;
  check(base[4].status == ZUSQL_EPARSE && r->err_message != NULL && r->err_position > 0,
        "baseline rejected: a parse error with a message and a position", bad, "", "");
  check_int(2 * BIG_ITEMS, (long) base[5].r->n_tokens, "baseline big: tokens", "big");
  check(base[6].status == ZUSQL_OK && base[6].r->n_stmts == 1 &&
          count_kind(base[6].r, "SelectStmt") == 1,
        "baseline big: one SelectStmt", "big", "", "");
  check(base[7].status == ZUSQL_OK && base[7].r->n_stmts == 1 && base[7].r->stmts[0].kind == NULL,
        "baseline big, rejected: one statement by the scanner", "big FROM WHERE", "", "");

  /* The same again from the same state: the allocations, and so the
   * positions the sweep fails, are deterministic. */
  zusql_pg_exit();
  zusql_fa_arm(0, 0);
  int before = n_failed;
  run_workload("baseline", 0, 0);
  check_int(base_allocs, zusql_fa_count(), "the baseline's allocations, run again", "");
  return n_failed == before;
}

/* ---- the sweep */

static const char *mode_name(int from) {
  return from ? "from" : "only";
}

/* One run: libpg_query uninitialised, allocation n failed (or every one
 * from n on), then the workload again with none failed. Returns 1 when a
 * call ran out of memory. */
static int sweep_one(int from, long n) {
  zusql_pg_exit();
  zusql_fa_arm(n, from);
  int enomem = run_workload(mode_name(from), n, 1);
  zusql_fa_arm(0, 0);
  run_workload(mode_name(from), n, 0);
  return enomem > 0;
}

static void sweep(int from, long *enomem_runs) {
  *enomem_runs = 0;
  for (long n = 1; n <= base_allocs; n++) {
    *enomem_runs += sweep_one(from, n);
  }
}

#ifndef _WIN32
/* --fork: each run in a child, which prints its own failures; a child that
 * dies is counted here. */
static int sweep_forked(int from, long *enomem_runs, long *crashes) {
  *enomem_runs = 0;
  *crashes = 0;
  int wrong = 0;
  for (long n = 1; n <= base_allocs; n++) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid < 0) {
      return -1;
    }
    if (pid == 0) {
      int before = n_failed;
      log_len = 0;
      int enomem = sweep_one(from, n);
      if (log_len > 0) {
        fwrite(log_buf, 1, log_len, stdout);
      }
      fflush(stdout);
      _exit(n_failed > before ? 1 : enomem ? 2 : 0);
    }
    int ws;
    if (waitpid(pid, &ws, 0) != pid) {
      return -1;
    }
    if (WIFSIGNALED(ws)) {
      printf("FAIL alloc %s %ld: signal %d\n", mode_name(from), n, WTERMSIG(ws));
      (*crashes)++;
    } else if (WEXITSTATUS(ws) == 1) {
      wrong++;
    } else if (WEXITSTATUS(ws) == 2) {
      (*enomem_runs)++;
    }
  }
  return wrong;
}
#endif

int main(int argc, char **argv) {
  int forked = argc > 1 && strcmp(argv[1], "--fork") == 0;
  int one = argc > 3 && strcmp(argv[1], "--one") == 0;
  if (!make_inputs()) {
    printf("alloc FAILED 1 of 1\n");
    return 1;
  }
  int ok = make_baseline();
  long enomem_runs[2] = {0, 0};
  if (ok && one) {
    int from = strcmp(argv[2], "from") == 0;
    enomem_runs[from] = sweep_one(from, atol(argv[3]));
  } else if (ok && !forked) {
    for (int from = 0; from <= 1; from++) {
      sweep(from, &enomem_runs[from]);
      check(enomem_runs[from] > 0, "the sweep reached ZUSQL_ENOMEM", mode_name(from), "> 0", "0");
    }
  }
#ifndef _WIN32
  if (ok && forked) {
    for (int from = 0; from <= 1; from++) {
      long crashes;
      int wrong = sweep_forked(from, &enomem_runs[from], &crashes);
      printf("alloc %s: %ld crashed, %d wrong, %ld out of memory, of %ld runs\n",
             mode_name(from), crashes, wrong, enomem_runs[from], base_allocs);
      n_checks += (int) base_allocs;
      n_failed += (int) crashes + (wrong > 0 ? wrong : 0) + (wrong < 0);
    }
  }
#endif
  for (int k = 0; k < N_CALLS; k++) {
    zusql_result_free(base[k].r);
  }
  zusql_pg_exit(); /* frees libpg_query's context, for the leak checkers */
  free(big);
  free(big_bad);

  printf("alloc: %ld allocations swept in each mode; out of memory in %ld (only) and %ld (from)\n",
         base_allocs, enomem_runs[0], enomem_runs[1]);
  if (log_len > 0) {
    fwrite(log_buf, 1, log_len, stdout);
  }
  if (n_shown > SHOWN) {
    printf("... and %d more\n", n_shown - SHOWN);
  }
  free(log_buf);
  if (n_failed > 0) {
    printf("alloc FAILED %d of %d\n", n_failed, n_checks);
    return 1;
  }
  printf("alloc ok %d\n", n_checks);
  return 0;
}
