# Conditions
#
# Every error the package raises goes through zusql_abort(), so each one has
# the class vector `c(<subclass>, "zusql_error", "error", "condition")` and
# carries its fields as list elements (design D10: no rlang, no cli).

#' Signal a zusql error
#'
#' Builds a condition of class `c(<class>, "zusql_error", "error",
#' "condition")` and signals it with [stop()].
#'
#' @param message A single string, the condition message.
#' @param class Subclasses, most specific first, for example
#'   `"zusql_parse_error"`. `"zusql_error"` is always added.
#' @param ... Named fields stored on the condition (`dialect`, `position`,
#'   `line`, `column`, `statement`, ...).
#' @param call The call to report, or `NULL` for none.
#' @return Does not return.
#' @noRd
zusql_abort <- function(message, class = character(), ..., call = NULL) {
  if (!is.character(message) || length(message) != 1L || is.na(message)) {
    stop("`message` must be a single string.", call. = FALSE)
  }
  if (!is.character(class) || anyNA(class)) {
    stop("`class` must be a character vector without NA.", call. = FALSE)
  }
  cnd <- structure(
    class = c(class, "zusql_error", "error", "condition"),
    c(list(message = message, call = call), list(...))
  )
  stop(cnd)
}

#' Signal a zusql warning
#'
#' Builds a condition of class `c(<class>, "zusql_warning", "warning",
#' "condition")` and signals it with [warning()].
#'
#' @inheritParams zusql_abort
#' @return `NULL`, invisibly, when the warning is not turned into an error.
#' @noRd
zusql_warn <- function(message, class = character(), ..., call = NULL) {
  cnd <- structure(
    class = c(class, "zusql_warning", "warning", "condition"),
    c(list(message = message, call = call), list(...))
  )
  warning(cnd)
}
