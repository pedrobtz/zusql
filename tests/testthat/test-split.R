# sql_split() against libpg_query's own split cases (roadmap Stage 2). Each
# case gives the offsets of pg_query_split_with_parser() and of
# pg_query_split_with_scanner(); sql_split() takes the parser's, and the
# scanner's for input the parser rejects.

test_that("sql_split() gives the parser's offsets from libpg_query's split fixtures", {
  cases <- read_pg_fixture("split")
  expect_gt(nrow(cases), 0L)
  for (i in seq_len(nrow(cases))) {
    x <- cases$input[[i]]
    expect_true(sql_valid(x, "postgres"), info = x)
    expect_split(
      sql_split(x, "postgres"),
      x,
      split_spans(cases$parser[[i]]),
      info = x
    )
  }
})

test_that("input the parser rejects is split by the scanner, as the fixtures give it", {
  # Every SELECT turned into DELETE, a keyword of the same length: the
  # scanner splits on keywords, parentheses and semicolons only, so its
  # offsets stay the fixture's, while "DELETE 1" is a syntax error.
  cases <- read_pg_fixture("split")
  cases <- cases[grepl("SELECT", cases$input, fixed = TRUE), ]
  expect_gt(nrow(cases), 0L)
  for (i in seq_len(nrow(cases))) {
    x <- gsub("SELECT", "DELETE", cases$input[[i]], fixed = TRUE)
    expect_false(sql_valid(x, "postgres"), info = x)
    expect_split(
      sql_split(x, "postgres"),
      x,
      split_spans(cases$scanner[[i]]),
      info = x
    )
  }
})

test_that("a rejected input leaves none of the parser's statements behind", {
  # The parser would start the second statement at "DELETE"; the scanner
  # starts it after the ";", with the space.
  got <- sql_split("SELECT 1; DELETE 2", "postgres")
  expect_identical(as.vector(got), c("SELECT 1", " DELETE 2"))
  expect_identical(attr(got, "start"), c(1L, 10L))
})

test_that("the scanner keeps only stretches with a keyword in them", {
  # pg_query_split_with_scanner() counts a statement at a ; or the end only
  # when a keyword came before it, so "foo bar" is no statement.
  got <- sql_split("SELECT 1; foo bar", "postgres")
  expect_identical(as.vector(got), "SELECT 1")
})

test_that("a ; inside a string, a quoted name, a dollar quote or a comment does not split", {
  x <- "SELECT ';'; SELECT \";\"; SELECT $$;$$; SELECT 1 /* ; */; SELECT 2 -- ;\n; SELECT 3"
  got <- sql_split(x, "postgres")
  expect_identical(
    as.vector(got),
    c(
      "SELECT ';'",
      "SELECT \";\"",
      "SELECT $$;$$",
      "SELECT 1 /* ; */",
      "SELECT 2 -- ;\n",
      "SELECT 3"
    )
  )
  expect_identical(
    as.vector(got),
    substr(rep(x, 6L), attr(got, "start"), attr(got, "end"))
  )
})

test_that("each statement comes with the input it belongs to", {
  got <- sql_split(c("SELECT 1; SELECT 2", NA, "", "SELECT 3"), "postgres")
  expect_identical(attr(got, "input"), c(1L, 1L, 4L))
  expect_identical(as.vector(got), c("SELECT 1", "SELECT 2", "SELECT 3"))
  empty <- sql_split(character(), "postgres")
  expect_identical(as.vector(empty), character())
  expect_identical(attr(empty, "start"), integer())
})

test_that("input neither the parser nor the scanner reads is a zusql_parse_error", {
  cnd <- expect_error(
    sql_split("SELECT 1; SELECT 'open", "postgres"),
    class = "zusql_parse_error"
  )
  expect_identical(cnd$input, 1L)
  expect_identical(cnd$position, 18L)
})
