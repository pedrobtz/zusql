/* The R interface: the only file in src/ that includes R (design D9). The
 * parsers and their glue (zusql_pg.c) are free of R. */
#define R_NO_REMAP
#include <R.h>
#include <Rinternals.h>
#include <R_ext/Rdynload.h>
#include <R_ext/Visibility.h>

#include <string.h>

#include "zusql_common.h"
#include "zusql_pg.h"

/* zusql_info()'s columns: the vendored parts, their versions and the
 * dialect each serves. */
static SEXP zusql_parts(void) {
  size_t n;
  const zusql_part *parts = zusql_pg_parts(&n);
  const char *names[] = {"part", "version", "dialect"};
  SEXP out = PROTECT(Rf_allocVector(VECSXP, 3));
  SEXP nms = PROTECT(Rf_allocVector(STRSXP, 3));
  for (int j = 0; j < 3; j++) {
    SET_STRING_ELT(nms, j, Rf_mkChar(names[j]));
    SET_VECTOR_ELT(out, j, Rf_allocVector(STRSXP, (R_xlen_t) n));
  }
  Rf_setAttrib(out, R_NamesSymbol, nms);
  for (size_t i = 0; i < n; i++) {
    R_xlen_t k = (R_xlen_t) i;
    SET_STRING_ELT(VECTOR_ELT(out, 0), k, Rf_mkCharCE(parts[i].part, CE_UTF8));
    SET_STRING_ELT(VECTOR_ELT(out, 1), k, Rf_mkCharCE(parts[i].version, CE_UTF8));
    SET_STRING_ELT(VECTOR_ELT(out, 2), k, Rf_mkCharCE(parts[i].dialect, CE_UTF8));
  }
  UNPROTECT(2);
  return out;
}

/* ---- the token-level functions: sql_tokens(), sql_statements(),
 * sql_valid() and sql_split() (R/tokens.R, R/statements.R) */

enum { WHAT_TOKENS = 1, WHAT_STATEMENTS = 2, WHAT_VALID = 3, WHAT_SPLIT = 4 };

/* The native result lives in an external pointer from before the first
 * glue call until its rows are R vectors, so an R error or interrupt in
 * between (an allocation, R_CheckUserInterrupt()) leaves it to this
 * finalizer rather than leaking it (design section 4). */
static void result_finalizer(SEXP xp) {
  zusql_result *r = (zusql_result *) R_ExternalPtrAddr(xp);
  if (r != NULL) {
    zusql_result_free(r);
    R_ClearExternalPtr(xp);
  }
}

static SEXP utf8_or_na(const char *s) {
  return s == NULL ? NA_STRING : Rf_mkCharCE(s, CE_UTF8);
}

/* The text of bytes [from, to) of input `input`. */
static SEXP input_slice(SEXP x, int input, int from, int to) {
  return Rf_mkCharLenCE(CHAR(STRING_ELT(x, input)) + from, to - from, CE_UTF8);
}

static SEXP named_list(int n, const char **names) {
  SEXP out = PROTECT(Rf_allocVector(VECSXP, n));
  SEXP nms = PROTECT(Rf_allocVector(STRSXP, n));
  for (int j = 0; j < n; j++) {
    SET_STRING_ELT(nms, j, Rf_mkChar(names[j]));
  }
  Rf_setAttrib(out, R_NamesSymbol, nms);
  UNPROTECT(2);
  return out;
}

/* input, start, end, text, class, token, keyword */
static SEXP tokens_to_r(const zusql_result *r, SEXP x) {
  const char *names[] = {"input", "start", "end", "text", "class", "token", "keyword"};
  R_xlen_t n = (R_xlen_t) r->n_tokens;
  SEXP out = PROTECT(named_list(7, names));
  SEXPTYPE types[] = {INTSXP, INTSXP, INTSXP, STRSXP, STRSXP, STRSXP, STRSXP};
  for (int j = 0; j < 7; j++) {
    SET_VECTOR_ELT(out, j, Rf_allocVector(types[j], n));
  }
  int *input = INTEGER(VECTOR_ELT(out, 0));
  int *start = INTEGER(VECTOR_ELT(out, 1));
  int *end = INTEGER(VECTOR_ELT(out, 2));
  for (R_xlen_t i = 0; i < n; i++) {
    const zusql_token *t = &r->tokens[i];
    input[i] = t->input + 1;
    start[i] = t->start;
    end[i] = t->end;
    SET_STRING_ELT(VECTOR_ELT(out, 3), i, input_slice(x, t->input, t->byte_start, t->byte_end));
    SET_STRING_ELT(VECTOR_ELT(out, 4), i, utf8_or_na(zusql_class_name(t->cls)));
    SET_STRING_ELT(VECTOR_ELT(out, 5), i, utf8_or_na(t->token));
    SET_STRING_ELT(VECTOR_ELT(out, 6), i, utf8_or_na(t->keyword));
  }
  UNPROTECT(1);
  return out;
}

/* input, start, end, text, kind, is_query */
static SEXP stmts_to_r(const zusql_result *r, SEXP x) {
  const char *names[] = {"input", "start", "end", "text", "kind", "is_query"};
  R_xlen_t n = (R_xlen_t) r->n_stmts;
  SEXP out = PROTECT(named_list(6, names));
  SEXPTYPE types[] = {INTSXP, INTSXP, INTSXP, STRSXP, STRSXP, LGLSXP};
  for (int j = 0; j < 6; j++) {
    SET_VECTOR_ELT(out, j, Rf_allocVector(types[j], n));
  }
  int *input = INTEGER(VECTOR_ELT(out, 0));
  int *start = INTEGER(VECTOR_ELT(out, 1));
  int *end = INTEGER(VECTOR_ELT(out, 2));
  int *is_query = LOGICAL(VECTOR_ELT(out, 5));
  for (R_xlen_t i = 0; i < n; i++) {
    const zusql_stmt *s = &r->stmts[i];
    input[i] = s->input + 1;
    start[i] = s->start;
    end[i] = s->end;
    is_query[i] = s->is_query < 0 ? NA_LOGICAL : s->is_query;
    SET_STRING_ELT(VECTOR_ELT(out, 3), i, input_slice(x, s->input, s->byte_start, s->byte_end));
    SET_STRING_ELT(VECTOR_ELT(out, 4), i, utf8_or_na(s->kind));
  }
  UNPROTECT(1);
  return out;
}

/* input, text */
static SEXP warnings_to_r(const zusql_result *r) {
  const char *names[] = {"input", "text"};
  R_xlen_t n = (R_xlen_t) r->n_warnings;
  SEXP out = PROTECT(named_list(2, names));
  SET_VECTOR_ELT(out, 0, Rf_allocVector(INTSXP, n));
  SET_VECTOR_ELT(out, 1, Rf_allocVector(STRSXP, n));
  int *input = INTEGER(VECTOR_ELT(out, 0));
  for (R_xlen_t i = 0; i < n; i++) {
    input[i] = r->warnings[i].input + 1;
    SET_STRING_ELT(VECTOR_ELT(out, 1), i, utf8_or_na(r->warnings[i].text));
  }
  UNPROTECT(1);
  return out;
}

/* status, error (input, position, size, message), rows, valid, warnings */
static SEXP result_to_r(const zusql_result *r, SEXP x, int what, SEXP valid) {
  const char *names[] = {"status", "error", "tokens", "statements", "valid", "warnings"};
  const char *error_names[] = {"input", "position", "size", "message"};
  SEXP out = PROTECT(named_list(6, names));
  SET_VECTOR_ELT(out, 0, Rf_ScalarInteger(r->status));
  if (r->status != ZUSQL_OK) {
    SEXP err = PROTECT(named_list(4, error_names));
    SET_VECTOR_ELT(err, 0, Rf_ScalarInteger(r->err_input + 1));
    SET_VECTOR_ELT(err, 1, Rf_ScalarReal((double) r->err_position));
    SET_VECTOR_ELT(err, 2, Rf_ScalarReal(r->err_size));
    SEXP message = PROTECT(utf8_or_na(r->err_message));
    SET_VECTOR_ELT(err, 3, Rf_ScalarString(message));
    SET_VECTOR_ELT(out, 1, err);
    UNPROTECT(2);
  } else if (what == WHAT_TOKENS) {
    SET_VECTOR_ELT(out, 2, tokens_to_r(r, x));
  } else if (what == WHAT_STATEMENTS || what == WHAT_SPLIT) {
    SET_VECTOR_ELT(out, 3, stmts_to_r(r, x));
  } else {
    SET_VECTOR_ELT(out, 4, valid);
  }
  SET_VECTOR_ELT(out, 5, warnings_to_r(r));
  UNPROTECT(1);
  return out;
}

/* One glue call for input i under `what`; ZUSQL_OK to go on. */
static int run_one(zusql_result *r, int what, int i, const char *s, size_t len, int *valid) {
  int status;
  switch (what) {
  case WHAT_TOKENS:
    return zusql_pg_tokens(r, i, s, len);
  case WHAT_STATEMENTS:
    return zusql_pg_statements(r, i, s, len);
  case WHAT_VALID:
    status = zusql_pg_statements(r, i, s, len);
    r->n_stmts = 0; /* only the verdict is kept */
    if (status == ZUSQL_EPARSE) {
      zusql_clear_error(r);
      *valid = FALSE;
      return ZUSQL_OK;
    }
    *valid = status == ZUSQL_OK ? TRUE : NA_LOGICAL;
    return status;
  default: /* WHAT_SPLIT: the parser, or the scanner when it rejects */
    status = zusql_pg_statements(r, i, s, len);
    if (status == ZUSQL_EPARSE) {
      zusql_clear_error(r);
      status = zusql_pg_split_scanner(r, i, s, len);
    }
    return status;
  }
}

/* .Call(C_zusql_run, x, what, max_bytes): x a character vector in UTF-8
 * (check_x(), R/native.R), what one of WHAT_*, max_bytes a double the R
 * layer checked. Inputs that are NA have no rows (and NA in `valid`). Stops at
 * the first input that fails, which the returned `status` and `error`
 * describe; the R layer raises the condition. Only dialect "postgres" is
 * compiled so far. */
static SEXP zusql_run(SEXP x, SEXP what_, SEXP max_bytes_) {
  int what = Rf_asInteger(what_);
  double max_bytes = Rf_asReal(max_bytes_);
  R_xlen_t n = XLENGTH(x);
  SEXP xp = PROTECT(R_MakeExternalPtr(NULL, R_NilValue, R_NilValue));
  R_RegisterCFinalizerEx(xp, result_finalizer, TRUE);
  SEXP valid = PROTECT(Rf_allocVector(LGLSXP, what == WHAT_VALID ? n : 0));
  for (R_xlen_t i = 0; i < XLENGTH(valid); i++) {
    LOGICAL(valid)[i] = NA_LOGICAL;
  }
  zusql_result *r = zusql_result_new();
  if (r == NULL) {
    zusql_result empty;
    memset(&empty, 0, sizeof(empty));
    empty.status = ZUSQL_ENOMEM;
    SEXP out = result_to_r(&empty, x, what, valid);
    UNPROTECT(2);
    return out;
  }
  R_SetExternalPtrAddr(xp, r);
  for (R_xlen_t i = 0; i < n; i++) {
    if (i % 1024 == 1023) {
      R_CheckUserInterrupt();
    }
    SEXP el = STRING_ELT(x, i);
    if (el == NA_STRING) {
      continue;
    }
    const char *s = CHAR(el);
    size_t len = (size_t) LENGTH(el);
    int dummy = NA_LOGICAL;
    int *verdict = what == WHAT_VALID ? &LOGICAL(valid)[i] : &dummy;
    if (zusql_check_input(r, (int) i, s, len, max_bytes) != ZUSQL_OK ||
        run_one(r, what, (int) i, s, len, verdict) != ZUSQL_OK) {
      break;
    }
  }
  SEXP out = PROTECT(result_to_r(r, x, what, valid));
  R_ClearExternalPtr(xp);
  zusql_result_free(r);
  UNPROTECT(3);
  return out;
}

/* Frees libpg_query's memory context when R unloads the shared object
 * (library.dynam.unload() from .onUnload(), dyn.unload(), ...). R looks
 * for R_unload_zusql first among the registered routines and then by
 * dynamic lookup, which R_init_zusql turns off; so it is registered, as a
 * .C routine, and stays out of the exports. .C ignores a return value and
 * the argument is unused, so a stray call from R only frees the context,
 * which the next parse makes again. */
static void R_unload_zusql(DllInfo *dll) {
  (void) dll;
  zusql_pg_exit();
}

static const R_CMethodDef c_methods[] = {
  {"R_unload_zusql", (DL_FUNC) &R_unload_zusql, 1, NULL},
  {NULL, NULL, 0, NULL}
};

static const R_CallMethodDef call_methods[] = {
  {"C_zusql_parts", (DL_FUNC) &zusql_parts, 0},
  {"C_zusql_run", (DL_FUNC) &zusql_run, 3},
  {NULL, NULL, 0}
};

/* The one exported symbol (design section 3, R3): Makevars hides the rest
 * with $(C_VISIBILITY), and zusql-win.def lists only this on Windows. */
void attribute_visible R_init_zusql(DllInfo *dll) {
  R_registerRoutines(dll, c_methods, call_methods, NULL, NULL);
  R_useDynamicSymbols(dll, FALSE);
}
