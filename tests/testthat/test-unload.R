# R_unload_zusql frees libpg_query's memory context (pg_query_exit(), as
# tools/patches/libpg_query/0004-exit-reentrant.patch leaves it) when R
# unloads the shared object.

test_that("R finds R_unload_zusql although dynamic lookup is off", {
  # R calls R_unload_<pkg> through R_dlsym(), which searches the registered
  # routines and then, only if it is on, dynamic lookup. R_init_zusql turns
  # it off, so an unregistered R_unload_zusql would never run.
  info <- getNativeSymbolInfo("R_unload_zusql", PACKAGE = "zusql")
  expect_identical(info$name, "R_unload_zusql")
  expect_identical(info$dll[["name"]], "zusql")
})

test_that("zusql unloads and loads again in a fresh R", {
  skip_if(
    !zusql_is_installed(),
    "zusql is loaded from its source tree, not from an installed library"
  )
  lib <- dirname(getNamespaceInfo("zusql", "path"))
  script <- withr::local_tempfile(fileext = ".R")
  writeLines(
    c(
      sprintf("lib <- %s", deparse(lib)),
      "library(zusql, lib.loc = lib)",
      "stopifnot(nrow(zusql_info()) == 5L)",
      "unloadNamespace('zusql')",
      "stopifnot(!'zusql' %in% names(getLoadedDLLs()))",
      "library(zusql, lib.loc = lib)",
      "stopifnot(nrow(zusql_info()) == 5L)",
      "unloadNamespace('zusql')",
      "cat('unloaded twice\\n')"
    ),
    script
  )
  rscript <- file.path(R.home("bin"), "Rscript")
  out <- suppressWarnings(system2(rscript, shQuote(script), stdout = TRUE, stderr = TRUE))
  expect_null(attr(out, "status"))
  expect_identical(out[length(out)], "unloaded twice")
})
