# The package's source tree, for tests that read what R CMD INSTALL does not
# install: src/vendor/PROVENANCE, tests/c and the vendored sources. It is the
# package root under devtools::test() and tools/ci-run-tests.R, and
# 00_pkg_src/zusql beside the tests under R CMD check. NULL when neither
# holds the tree, as when a binary package is checked.
source_root <- function() {
  candidates <- c(
    testthat::test_path("..", ".."),
    testthat::test_path("..", "..", "00_pkg_src", "zusql")
  )
  for (dir in candidates) {
    if (file.exists(file.path(dir, "src", "vendor", "PROVENANCE"))) {
      return(normalizePath(dir, winslash = "/"))
    }
  }
  NULL
}

skip_if_no_source <- function() {
  root <- source_root()
  testthat::skip_if(
    is.null(root),
    "the source tree is not beside the tests (a binary package's check)"
  )
  root
}

# The libpg_query record of src/vendor/PROVENANCE, with its multi-line
# fields split into lines (the first line of each is its description).
provenance_record <- function(root, library = "libpg_query") {
  # The leading # comment lines are dropped first: read.dcf() skips them
  # only from R 4.6, and older R calls them malformed.
  lines <- readLines(file.path(root, "src", "vendor", "PROVENANCE"), warn = FALSE)
  con <- textConnection(lines[!startsWith(lines, "#")])
  on.exit(close(con))
  prov <- read.dcf(con, keep.white = c("Parts", "Patches", "Files"))
  rec <- prov[prov[, "Library"] == library, , drop = TRUE]
  lines <- function(field) {
    out <- strsplit(rec[[field]], "\n", fixed = TRUE)[[1]]
    trimws(out[-1])
  }
  list(
    tag = rec[["Tag"]],
    dialect = rec[["Dialect"]],
    parts = lines("Parts"),
    patches = lines("Patches")
  )
}

# The shared object R loaded for zusql.
zusql_dll_path <- function() {
  getLoadedDLLs()[["zusql"]][["path"]]
}

# TRUE when zusql was loaded from an installed library (R CMD check,
# tools/ci-run-tests.R), FALSE under devtools' load_all().
zusql_is_installed <- function() {
  lib <- dirname(getNamespaceInfo("zusql", "path"))
  file.exists(file.path(lib, "zusql", "Meta", "package.rds"))
}
