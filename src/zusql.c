#define R_NO_REMAP
#include <R.h>
#include <Rinternals.h>
#include <R_ext/Rdynload.h>

/* No native routines yet. Registering an empty table and turning dynamic
 * symbol search off is what R CMD check asks of a package with compiled
 * code; later stages add the routines here. */
void R_init_zusql(DllInfo *dll) {
  R_registerRoutines(dll, NULL, NULL, NULL, NULL);
  R_useDynamicSymbols(dll, FALSE);
}
