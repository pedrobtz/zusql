# Every later stage raises through zusql_abort(), so these are the classes
# callers catch. The class list is in helper-conditions.R.

test_that("every class of section 5 inherits zusql_error, error and condition", {
  for (cls in section_5_classes) {
    cnd <- catch("boom", class = cls)
    expect_identical(
      class(cnd),
      c(cls, "zusql_error", "error", "condition"),
      info = cls
    )
  }
})

test_that("a bare zusql_error has the base class vector", {
  expect_identical(
    class(catch("boom")),
    c("zusql_error", "error", "condition")
  )
})

test_that("the condition carries its message and fields", {
  cnd <- catch(
    "syntax error at or near \"FORM\"",
    class = "zusql_parse_error",
    dialect = "postgres",
    position = 10L,
    line = 1L,
    column = 10L,
    statement = 1L
  )
  expect_identical(conditionMessage(cnd), "syntax error at or near \"FORM\"")
  expect_identical(cnd$dialect, "postgres")
  expect_identical(cnd$position, 10L)
  expect_identical(cnd$line, 1L)
  expect_identical(cnd$column, 10L)
  expect_identical(cnd$statement, 1L)
})

test_that("the call defaults to none and can be supplied", {
  expect_null(catch("boom")$call)
  cnd <- catch("boom", call = quote(sql_parse(x)))
  expect_identical(conditionCall(cnd), quote(sql_parse(x)))
})

test_that("it is signalled as an error and caught by class", {
  expect_error(
    zusql_abort("boom", class = "zusql_limit_error"),
    class = "zusql_limit_error"
  )
  expect_error(
    zusql_abort("boom", class = "zusql_limit_error"),
    class = "zusql_error"
  )
  expect_error(
    zusql_abort("boom", class = "zusql_limit_error"),
    "boom",
    fixed = TRUE
  )
  caught <- tryCatch(
    zusql_abort("boom", class = "zusql_depth_error"),
    zusql_limit_error = function(cnd) "wrong class",
    zusql_depth_error = function(cnd) "right class"
  )
  expect_identical(caught, "right class")
})

test_that("bad arguments are refused", {
  expect_error(zusql_abort(1L), "`message`", fixed = TRUE)
  expect_error(zusql_abort(c("a", "b")), "`message`", fixed = TRUE)
  expect_error(zusql_abort(NA_character_), "`message`", fixed = TRUE)
  expect_error(zusql_abort("boom", class = 1L), "`class`", fixed = TRUE)
  expect_error(
    zusql_abort("boom", class = NA_character_),
    "`class`",
    fixed = TRUE
  )
})

test_that("warnings are zusql_warning, as section 5 says", {
  cnd <- tryCatch(
    zusql_warn("careful", dialect = "postgres", input = 2L),
    warning = function(cnd) cnd
  )
  expect_identical(class(cnd), c("zusql_warning", "warning", "condition"))
  expect_identical(conditionMessage(cnd), "careful")
  expect_identical(cnd$dialect, "postgres")
  expect_identical(cnd$input, 2L)
  expect_null(conditionCall(cnd))
  expect_warning(zusql_warn("careful"), class = "zusql_warning")
})
