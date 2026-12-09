#' Statements in SQL, and whether SQL is valid
#'
#' `sql_statements()` parses each element of `x` with the dialect's grammar
#' and returns one row per statement. `sql_valid()` answers, per element,
#' whether the grammar accepts it. `sql_split()` returns the text of each
#' statement.
#'
#' For PostgreSQL the grammar is PostgreSQL's own, through libpg_query.
#' `sql_split()` takes the statements the parser finds, as libpg_query's
#' `pg_query_split_with_parser()` does; when the parser rejects an element,
#' it splits that element with the scanner instead, as
#' `pg_query_split_with_scanner()` does, so a `;` inside a string, a quoted
#' name or a comment never splits. The two can place a statement's start
#' differently: the parser's statement starts at its first token, the
#' scanner's just after the previous `;`, whitespace and comments included;
#' and the scanner keeps only stretches with a keyword in them, so the
#' `foo` of `"SELECT 1; foo"` is no statement. A statement's text never
#' includes the `;` that ends it.
#'
#' A WARNING PostgreSQL's parser issues, such as "GLOBAL is deprecated in
#' temporary table creation", is signalled as a `zusql_warning` with fields
#' `dialect` and `input`. libpg_query keeps the warnings of an element the
#' parser accepts only: one it rejects signals none.
#'
#' @inheritParams sql_tokens
#'
#' @return
#' `sql_statements()`: a data frame with one row per statement and the
#' columns
#'   * `input`: the element of `x` it comes from;
#'   * `stmt`: its number within that element;
#'   * `kind`: the kind of the parse tree's root, in the grammar's own
#'     names (for PostgreSQL, libpg_query's: `"SelectStmt"`,
#'     `"InsertStmt"`, `"CreateStmt"`, ...);
#'   * `is_query`: `TRUE` for the statements PostgreSQL plans as queries
#'     (`SELECT`, `VALUES`, `INSERT`, `UPDATE`, `DELETE`, `MERGE`),
#'     `FALSE` for utility statements, as libpg_query's
#'     `pg_query_is_utility_stmt()` tells them apart;
#'   * `start`, `end`: its first and last character, 1-based and
#'     inclusive, so `substr(x[input], start, end)` is its text.
#'
#' `sql_valid()`: a logical vector as long as `x`, `NA` where `x` is `NA`.
#'
#' `sql_split()`: a character vector with one statement per element, in
#' order, with integer attributes `input`, `start` and `end` as above.
#'
#' @section Conditions:
#' Errors inherit from `zusql_error`. A missing or unknown `dialect` is a
#' `zusql_dialect_error`; an element that is not valid UTF-8 is a
#' `zusql_encoding_error`; one longer than `limits$max_bytes` is a
#' `zusql_limit_error`. An element the grammar rejects is a
#' `zusql_parse_error` (fields `dialect`, `input`, `position`) from
#' `sql_statements()`, and `FALSE` from `sql_valid()`; `sql_split()`
#' raises it only when the scanner cannot read the element either. No rows
#' of a rejected element are returned.
#'
#' @seealso [sql_tokens()] for the tokens of each statement.
#' @export
#' @examples
#' sql <- "SELECT 1; INSERT INTO t VALUES (';'); CREATE TABLE u (a int)"
#' sql_statements(sql, "postgres")
#' sql_split(sql, "postgres")
#' sql_valid(c(sql, "SELECT FROM WHERE", NA), "postgres")
sql_statements <- function(x, dialect, limits = sql_limits()) {
  call <- sys.call()
  dialect <- check_dialect(if (missing(dialect)) NULL else dialect, call)
  x <- check_x(x, call)
  limits <- check_limits(limits, call)
  stmts <- zusql_native(x, dialect, "statements", limits, call)$statements
  data.frame(
    input = stmts$input,
    stmt = sequence(rle(stmts$input)$lengths),
    kind = stmts$kind,
    is_query = stmts$is_query,
    start = stmts$start,
    end = stmts$end,
    stringsAsFactors = FALSE
  )
}

#' @rdname sql_statements
#' @export
sql_valid <- function(x, dialect, limits = sql_limits()) {
  call <- sys.call()
  dialect <- check_dialect(if (missing(dialect)) NULL else dialect, call)
  x <- check_x(x, call)
  limits <- check_limits(limits, call)
  zusql_native(x, dialect, "valid", limits, call)$valid
}

#' @rdname sql_statements
#' @export
sql_split <- function(x, dialect, limits = sql_limits()) {
  call <- sys.call()
  dialect <- check_dialect(if (missing(dialect)) NULL else dialect, call)
  x <- check_x(x, call)
  limits <- check_limits(limits, call)
  stmts <- zusql_native(x, dialect, "split", limits, call)$statements
  structure(
    stmts$text,
    input = stmts$input,
    start = stmts$start,
    end = stmts$end
  )
}
