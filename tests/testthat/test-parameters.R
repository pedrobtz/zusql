# sql_parameters() for PostgreSQL: the $n placeholders PostgreSQL's scanner
# reports (roadmap Stage 2), which are its PARAM tokens.

test_that("sql_parameters() lists the PARAM tokens of libpg_query's scan fixtures", {
  cases <- read_pg_fixture("scan")
  found <- 0L
  for (i in seq_len(nrow(cases))) {
    lines <- strsplit(cases$tokens[[i]], "\n", fixed = TRUE)[[1]]
    params <- sub(
      " = PARAM, NO_KEYWORD$",
      "",
      grep(" = PARAM, NO_KEYWORD$", lines, value = TRUE)
    )
    got <- sql_parameters(cases$input[[i]], "postgres")
    expect_identical(got$text, params, info = cases$input[[i]])
    found <- found + length(params)
  }
  expect_gt(found, 0L)
})

test_that("a $n inside a string, a quoted name, a dollar quote or a comment is no placeholder", {
  x <- "SELECT '$1', \"$2\", $$ $3 $$, $tag$ $4 $tag$ /* $5 */, $6 -- $7"
  got <- sql_parameters(x, "postgres")
  expect_identical(got$text, "$6")
  expect_identical(substr(x, got$start, got$end), "$6")
})

test_that("each use of a placeholder is a row, in order, with several digits", {
  x <- "SELECT $2 + $1 + $2 + $10 + $123"
  got <- sql_parameters(x, "postgres")
  expect_identical(got$text, c("$2", "$1", "$2", "$10", "$123"))
  expect_identical(got$start, c(8L, 13L, 18L, 23L, 29L))
  expect_identical(got$end, c(9L, 14L, 19L, 25L, 32L))
})

test_that("? and :name are not PostgreSQL placeholders", {
  # PostgreSQL scans ? as an operator and :name as ":" then a name.
  expect_identical(nrow(sql_parameters("SELECT a ? b, :name", "postgres")), 0L)
})

test_that("rows carry the input they come from", {
  got <- sql_parameters(
    c("SELECT $1", NA, "SELECT 1", "SELECT $1, $2"),
    "postgres"
  )
  expect_identical(got$input, c(1L, 4L, 4L))
  expect_identical(got$text, c("$1", "$1", "$2"))
  empty <- sql_parameters(character(), "postgres")
  expect_identical(names(empty), c("input", "start", "end", "text"))
  expect_identical(nrow(empty), 0L)
  expect_identical(rownames(got), as.character(1:3))
})
