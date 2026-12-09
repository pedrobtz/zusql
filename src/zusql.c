/* The R interface: the only file in src/ that includes R (design D9). The
 * parsers and their glue (zusql_pg.c) are free of R. */
#define R_NO_REMAP
#include <R.h>
#include <Rinternals.h>
#include <R_ext/Rdynload.h>
#include <R_ext/Visibility.h>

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
  {NULL, NULL, 0}
};

/* The one exported symbol (design section 3, R3): Makevars hides the rest
 * with $(C_VISIBILITY), and zusql-win.def lists only this on Windows. */
void attribute_visible R_init_zusql(DllInfo *dll) {
  R_registerRoutines(dll, c_methods, call_methods, NULL, NULL);
  R_useDynamicSymbols(dll, FALSE);
}
