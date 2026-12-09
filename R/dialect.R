# The `dialect` argument (design D15): no default and no global option, so
# one dialect's SQL is never parsed with another's grammar without the
# caller saying so. The dialects are the ones compiled in, sql_dialects().

# `dialect`, checked: a single string naming a compiled dialect. A missing
# argument arrives as NULL (callers pass `if (missing(dialect)) NULL else
# dialect`). Anything else is a zusql_dialect_error whose `dialect` field is
# the value given, when it was a single string, and NA otherwise.
check_dialect <- function(dialect, call = NULL) {
  known <- sql_dialects()$dialect
  single <- is.character(dialect) && length(dialect) == 1L && !is.na(dialect)
  if (single && dialect %in% known) {
    return(dialect)
  }
  choices <- paste0("\"", known, "\"", collapse = ", ")
  problem <- if (is.null(dialect)) {
    "`dialect` is missing"
  } else if (single) {
    sprintf("`dialect` \"%s\" is not one zusql parses", dialect)
  } else {
    "`dialect` must be a single string"
  }
  zusql_abort(
    sprintf("%s: give one of %s. There is no default.", problem, choices),
    class = "zusql_dialect_error",
    dialect = if (single) dialect else NA_character_,
    call = call
  )
}

# The name of a dialect's grammar, for messages.
dialect_label <- function(dialect) {
  dialects <- sql_dialects()
  dialects$grammar[match(dialect, dialects$dialect)]
}
