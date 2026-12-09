#' Limits on the input zusql reads
#'
#' Every function that reads SQL checks each input against these limits
#' before a parser sees it, so untrusted text cannot make zusql allocate
#' much more than it should. Limits are per call, not a global option:
#' pass the result as the `limits` argument. An input over a limit raises a
#' `zusql_limit_error`, with fields `input` (which element of `x`), `limit`
#' (the limit's name), `value` (the limit) and `size` (the input's size).
#'
#' @param max_bytes Longest input, in bytes of UTF-8. A whole number from 1
#'   to `.Machine$integer.max`, the longest string R holds. An input of
#'   exactly `max_bytes` bytes is read.
#'
#' @return An object of class `zusql_limits`: a named list of the limits,
#'   as doubles.
#' @seealso [sql_tokens()], [sql_statements()] and the other functions that
#'   take `limits`.
#' @export
#' @examples
#' sql_limits()
#'
#' # Refuse anything longer than 1 KiB:
#' lim <- sql_limits(max_bytes = 1024)
#' try(sql_tokens(strrep("SELECT 1; ", 200), "postgres", limits = lim))
sql_limits <- function(max_bytes = 64 * 2^20) {
  structure(
    list(max_bytes = check_limit(max_bytes, "max_bytes", .Machine$integer.max)),
    class = "zusql_limits"
  )
}

#' @export
print.zusql_limits <- function(x, ...) {
  cat("<zusql_limits>\n")
  # Whole numbers in plain digits, whatever `digits`, `scipen` and `OutDec`
  # say.
  values <- vapply(x, function(v) sprintf("%.0f", v), "")
  cat(paste0("  ", format(names(values)), " ", values), sep = "\n")
  invisible(x)
}

# One limit: a single whole number from 1 to `upper`, returned as a double,
# the type C reads, so a value past .Machine$integer.max would arrive
# unchanged rather than as NA. A plain zusql_error: a bad limit is a bad
# argument, not an input over a limit.
check_limit <- function(value, name, upper, call = sys.call(-1L)) {
  ok <- (is.double(value) || is.integer(value)) &&
    is.null(dim(value)) &&
    length(value) == 1L &&
    !is.na(value) &&
    is.finite(value) &&
    value >= 1 &&
    value <= upper &&
    value == trunc(value)
  if (!ok) {
    zusql_abort(
      sprintf(
        "`%s` must be a single whole number from 1 to %.0f.",
        name,
        upper
      ),
      call = call
    )
  }
  as.double(value)
}

# `limits`, checked again: a zusql_limits object is a list anyone can edit.
check_limits <- function(limits, call = NULL) {
  if (
    !inherits(limits, "zusql_limits") ||
      !is.list(limits) ||
      !identical(names(limits), "max_bytes")
  ) {
    zusql_abort("`limits` must be made by sql_limits().", call = call)
  }
  do.call(sql_limits, unclass(limits))
}
