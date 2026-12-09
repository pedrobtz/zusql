# `dialect` (design D15): no default and no global option. A missing,
# unknown or non-scalar dialect is a zusql_dialect_error in every function
# that takes one, before anything else is checked.

test_that("a missing dialect is a zusql_dialect_error in every function", {
  for (name in names(token_level_functions())) {
    f <- token_level_functions()[[name]]
    cnd <- expect_error(
      f("SELECT 1"),
      class = "zusql_dialect_error",
      info = name
    )
    expect_identical(cnd$dialect, NA_character_, info = name)
  }
})

test_that("an unknown dialect is a zusql_dialect_error carrying the value given", {
  unknown <- c("duckdb", "Postgres", "postgresql", "pg", "", " postgres")
  for (name in names(token_level_functions())) {
    f <- token_level_functions()[[name]]
    for (d in unknown) {
      cnd <- expect_error(
        f("SELECT 1", d),
        class = "zusql_dialect_error",
        info = paste(name, d)
      )
      expect_identical(cnd$dialect, d)
    }
  }
})

test_that("a dialect that is not a single string is a zusql_dialect_error", {
  bad <- list(
    c("postgres", "postgres"),
    character(),
    NA_character_,
    NULL,
    1L,
    factor("postgres"),
    list("postgres"),
    TRUE
  )
  for (name in names(token_level_functions())) {
    f <- token_level_functions()[[name]]
    for (d in bad) {
      cnd <- expect_error(
        f("SELECT 1", d),
        class = "zusql_dialect_error",
        info = paste(name, deparse(d))
      )
      expect_identical(cnd$dialect, NA_character_)
    }
  }
})

test_that("the dialects accepted are sql_dialects()$dialect", {
  for (d in sql_dialects()$dialect) {
    for (f in token_level_functions()) {
      expect_no_error(f("SELECT 1", d))
    }
  }
})

test_that("no option supplies a default dialect", {
  withr::local_options(
    zusql.dialect = "postgres",
    zusql_dialect = "postgres",
    dialect = "postgres"
  )
  for (f in token_level_functions()) {
    expect_error(f("SELECT 1"), class = "zusql_dialect_error")
  }
})

test_that("the dialect is checked before x and limits", {
  expect_error(sql_tokens(1L), class = "zusql_dialect_error")
  expect_error(
    sql_tokens(1L, "duckdb", limits = 1),
    class = "zusql_dialect_error"
  )
})
