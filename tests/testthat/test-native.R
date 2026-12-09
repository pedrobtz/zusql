# The R side of C_zusql_run (R/native.R): the statuses C reports become
# conditions. Encoding, limit and parse errors are reached through the
# exported functions (test-positions.R, test-limits.R, test-tokens.R); an
# allocation failure is not, short of failing malloc, which alloc-failure.yml
# does, so its branch is checked here with the result C would return.

test_that("an allocation failure in C is a zusql_error saying so", {
  res <- list(
    status = 1L,
    error = list(input = 1L, position = 0, size = 0, message = NA_character_)
  )
  cnd <- expect_error(
    raise_native_error(res, "postgres", sql_limits(), NULL),
    class = "zusql_error"
  )
  expect_identical(class(cnd), c("zusql_error", "error", "condition"))
  expect_match(conditionMessage(cnd), "out of memory", fixed = TRUE)
})

test_that("a status C never returns is still a zusql_error", {
  res <- list(
    status = 99L,
    error = list(input = 1L, position = 0, size = 0, message = NA_character_)
  )
  expect_error(
    raise_native_error(res, "postgres", sql_limits(), NULL),
    class = "zusql_error"
  )
})

test_that("a parse error with no position has position NA", {
  res <- list(
    status = 4L,
    error = list(input = 3L, position = 0, size = 0, message = "boom")
  )
  cnd <- expect_error(
    raise_native_error(res, "postgres", sql_limits(), NULL),
    class = "zusql_parse_error"
  )
  expect_identical(cnd$position, NA_integer_)
  expect_identical(cnd$input, 3L)
})

test_that("each warning row is one zusql_warning, with its input and text as they are", {
  # The C layer splits the buffer into lines and drops the level
  # (zusql_pg_add_warnings(), tests/c/test_glue.c); the text arrives as is.
  warnings <- list(
    input = c(2L, 2L, 5L),
    text = c("first", "second: with  colons", "WARNING:  third")
  )
  seen <- list()
  withCallingHandlers(
    relay_warnings(warnings, "postgres", NULL),
    zusql_warning = function(cnd) {
      seen[[length(seen) + 1L]] <<- cnd
      invokeRestart("muffleWarning")
    }
  )
  expect_identical(vapply(seen, conditionMessage, ""), warnings$text)
  expect_identical(vapply(seen, `[[`, 0L, "input"), c(2L, 2L, 5L))
  expect_true(all(vapply(seen, inherits, NA, "zusql_warning")))
})
