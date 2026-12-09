#' Report the vendored parsers and their versions
#'
#' `zusql_info()` lists every vendored part compiled into the package, with
#' the version its compiled code carries. Use it in bug reports. The same
#' pins, with checksums and the local patches, are recorded in the source
#' package's `src/vendor/PROVENANCE`.
#'
#' @return A data frame with one row per vendored part and the columns
#'   `part`, `version` and `dialect`, the value of `dialect` the part
#'   serves.
#' @seealso [sql_dialects()] for the dialects and the grammar each parses.
#' @export
#' @examples
#' zusql_info()
zusql_info <- function() {
  parts <- .Call(C_zusql_parts)
  data.frame(
    part = parts$part,
    version = parts$version,
    dialect = parts$dialect,
    stringsAsFactors = FALSE
  )
}

#' List the SQL dialects zusql parses
#'
#' Every function that parses SQL takes a `dialect`, one of the values of
#' `sql_dialects()$dialect`. Each dialect is parsed with the grammar its
#' engine uses itself, at the version shown.
#'
#' @return A data frame with one row per dialect and the columns `dialect`
#'   (the value to pass as `dialect`), `grammar` (the engine whose grammar
#'   parses it), `version` (that grammar's release) and `parser` (the
#'   vendored code that runs it, with its version).
#' @seealso [zusql_info()] for every vendored part.
#' @export
#' @examples
#' sql_dialects()
sql_dialects <- function() {
  info <- zusql_info()
  version_of <- function(part) info$version[match(part, info$part)]
  data.frame(
    dialect = "postgres",
    grammar = "PostgreSQL",
    version = version_of("PostgreSQL"),
    parser = paste("libpg_query", version_of("libpg_query")),
    stringsAsFactors = FALSE
  )
}
