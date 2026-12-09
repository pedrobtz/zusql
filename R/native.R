# The R side of src/zusql.c's token-level entry point, C_zusql_run: the
# input it takes, and the warnings and errors it reports.

# `x`, checked: a character vector, returned in UTF-8 without attributes. A
# string marked latin1 is translated; one marked "bytes" goes through as it
# is and C checks that it is UTF-8.
check_x <- function(x, call = NULL) {
  if (!is.character(x)) {
    zusql_abort("`x` must be a character vector of SQL.", call = call)
  }
  # C numbers inputs with an int. No test builds a vector this long (it
  # needs 16 GB of pointers), so this branch is never run.
  if (length(x) > .Machine$integer.max) {
    zusql_abort("`x` has more elements than zusql numbers.", call = call)
  }
  enc2utf8(as.vector(x))
}

# The codes of C_zusql_run's `what` (src/zusql.c, WHAT_*).
native_what <- c(tokens = 1L, statements = 2L, valid = 3L, split = 4L)

# Runs C_zusql_run over checked arguments. Relays the warnings the parser
# issued, as zusql_warning, then raises the error that stopped the call, if
# any; otherwise returns the native result (src/zusql.c, result_to_r()).
zusql_native <- function(x, dialect, what, limits, call = NULL) {
  res <- .Call(C_zusql_run, x, native_what[[what]], limits$max_bytes)
  relay_warnings(res$warnings, dialect, call)
  if (res$status != 0L) {
    raise_native_error(res, dialect, limits, call)
  }
  res
}

# Each warning the parser issued, already one line without its level
# (zusql_pg_add_warnings() in C), becomes a zusql_warning with the dialect
# and the input it came from. No regular expression here: R's TRE crashes
# when its own allocation fails, and this runs on every warning.
relay_warnings <- function(warnings, dialect, call) {
  for (i in seq_along(warnings$input)) {
    zusql_warn(
      warnings$text[[i]],
      dialect = dialect,
      input = warnings$input[[i]],
      call = call
    )
  }
}

raise_native_error <- function(res, dialect, limits, call) {
  err <- res$error
  input <- err$input
  switch(
    as.character(res$status),
    "1" = zusql_abort("zusql: out of memory.", call = call),
    "2" = zusql_abort(
      sprintf(
        "Input %d is not valid UTF-8: byte %.0f starts no character.",
        input,
        err$position
      ),
      class = "zusql_encoding_error",
      input = input,
      byte = err$position,
      call = call
    ),
    "3" = zusql_abort(
      sprintf(
        "Input %d has %.0f bytes, more than `max_bytes` (%.0f).",
        input,
        err$size,
        limits$max_bytes
      ),
      class = "zusql_limit_error",
      input = input,
      limit = "max_bytes",
      value = limits$max_bytes,
      size = err$size,
      call = call
    ),
    "4" = zusql_abort(
      sprintf(
        "%s rejected input %d: %s.",
        dialect_label(dialect),
        input,
        err$message
      ),
      class = "zusql_parse_error",
      dialect = dialect,
      input = input,
      position = if (err$position > 0) {
        as.integer(err$position)
      } else {
        NA_integer_
      },
      call = call
    ),
    # A status C_zusql_run does not return.
    zusql_abort(sprintf("zusql: native status %d.", res$status), call = call)
  )
}
