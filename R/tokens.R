#' Tokens of SQL, as the dialect's scanner reads them
#'
#' `sql_tokens()` runs the dialect's own scanner over each element of `x`
#' and returns one row per token. Comments are tokens; whitespace is not.
#' The scanner does not check grammar, so `sql_tokens()` answers for SQL
#' the parser would reject, as long as every token is well formed.
#'
#' For PostgreSQL the scanner is PostgreSQL's own, through libpg_query's
#' `pg_query_scan_tokens()`, and `token` is the name PostgreSQL's grammar
#' gives the token (`SELECT`, `IDENT`, `SCONST`, `ASCII_44` for a comma).
#' Token numbers change between PostgreSQL versions, so only names are
#' returned.
#'
#' @param x A character vector of SQL; each element holds any number of
#'   statements. `NA` elements have no rows. Strings are read as UTF-8 (a
#'   string marked `latin1` is translated first).
#' @param dialect The SQL dialect, one of `sql_dialects()$dialect`. There is
#'   no default: a default would parse one dialect's SQL with another's
#'   grammar without saying so.
#' @param limits Limits on each input, from [sql_limits()].
#'
#' @return A data frame with one row per token, in order, and the columns
#'   * `input`: the element of `x` it comes from;
#'   * `start`, `end`: its first and last character in that element,
#'     1-based and inclusive, so `substr(x[input], start, end)` is `text`;
#'   * `text`: the token as written;
#'   * `class`: one of `"keyword"`, `"identifier"`, `"string"`, `"number"`,
#'     `"operator"`, `"parameter"`, `"comment"` and `"punctuation"`, the
#'     same in every dialect;
#'   * `token`: the dialect's own name for the token;
#'   * `keyword` (PostgreSQL only): PostgreSQL's category for a keyword,
#'     from `"UNRESERVED_KEYWORD"` to `"RESERVED_KEYWORD"`, and
#'     `"NO_KEYWORD"` for every other token.
#'
#' @section Conditions:
#' Errors inherit from `zusql_error`. A missing or unknown `dialect` is a
#' `zusql_dialect_error`; an element that is not valid UTF-8 is a
#' `zusql_encoding_error` (fields `input`, and `byte`, the first byte that
#' starts no character); one longer than `limits$max_bytes` is a
#' `zusql_limit_error`; one the scanner cannot read (an unterminated
#' string or comment) is a `zusql_parse_error` with fields `dialect`,
#' `input` and `position`, the 1-based character where it failed.
#'
#' @seealso [sql_parameters()] for the placeholders alone, [sql_split()]
#'   and [sql_statements()] for statements.
#' @export
#' @examples
#' sql_tokens("SELECT a, 'b' FROM t -- note", "postgres")
sql_tokens <- function(x, dialect, limits = sql_limits()) {
  call <- sys.call()
  dialect <- check_dialect(if (missing(dialect)) NULL else dialect, call)
  x <- check_x(x, call)
  limits <- check_limits(limits, call)
  tokens <- zusql_native(x, dialect, "tokens", limits, call)$tokens
  out <- data.frame(
    input = tokens$input,
    start = tokens$start,
    end = tokens$end,
    text = tokens$text,
    class = tokens$class,
    token = tokens$token,
    stringsAsFactors = FALSE
  )
  if (dialect == "postgres") {
    out$keyword <- tokens$keyword
  }
  out
}

#' Placeholders in SQL
#'
#' `sql_parameters()` lists the placeholders in each element of `x`, in
#' order, as the dialect's scanner recognises them: a placeholder inside a
#' string, a quoted identifier or a comment is not one. For PostgreSQL that
#' is `$1`, `$2`, ... (PostgreSQL has no `?` or `:name`).
#'
#' @inheritParams sql_tokens
#' @return A data frame with one row per placeholder and the columns
#'   `input`, `start`, `end` and `text`, as in [sql_tokens()]. A
#'   placeholder used twice has two rows.
#' @inheritSection sql_tokens Conditions
#' @seealso [sql_tokens()], whose `"parameter"` rows these are.
#' @export
#' @examples
#' sql_parameters("SELECT * FROM t WHERE a = $1 AND b = '$2' AND c = $2", "postgres")
sql_parameters <- function(x, dialect, limits = sql_limits()) {
  call <- sys.call()
  dialect <- check_dialect(if (missing(dialect)) NULL else dialect, call)
  x <- check_x(x, call)
  limits <- check_limits(limits, call)
  tokens <- zusql_native(x, dialect, "tokens", limits, call)$tokens
  keep <- which(tokens$class == "parameter")
  data.frame(
    input = tokens$input[keep],
    start = tokens$start[keep],
    end = tokens$end[keep],
    text = tokens$text[keep],
    stringsAsFactors = FALSE
  )
}
