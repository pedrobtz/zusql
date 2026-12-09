#' @keywords internal
"_PACKAGE"

## usethis namespace: start
#' @useDynLib zusql, .registration = TRUE
## usethis namespace: end

## mockable bindings: start
## mockable bindings: end
NULL

# Unloading the namespace unloads the shared object, so R runs
# R_unload_zusql, which frees libpg_query's memory context (src/zusql.c).
.onUnload <- function(libpath) {
  library.dynam.unload("zusql", libpath)
}
