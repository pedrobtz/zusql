# sql_statements() and sql_valid() for PostgreSQL. libpg_query's parse
# fixtures say which inputs parse, and their expected JSON gives each
# statement's root kind and offsets (stmt_location, stmt_len); its error
# fixtures are inputs the grammar rejects.

test_that("each statement's kind and offsets are those of libpg_query's parse fixtures", {
  skip_if_not_installed("zujson")
  cases <- read_pg_fixture("parse")
  expect_gt(nrow(cases), 0L)
  for (i in seq_len(nrow(cases))) {
    x <- cases$input[[i]]
    want <- expected_statements(cases$parse_tree[[i]])
    got <- sql_statements(x, "postgres")
    expect_identical(got$kind, want$kind, info = x)
    expect_identical(got$stmt, seq_len(nrow(want)), info = x)
    # A length of 0 runs to the end of the input; the fixtures are ASCII.
    end <- ifelse(
      want$length == 0L,
      nchar(x, "bytes"),
      want$location + want$length
    )
    expect_identical(got$start, want$location + 1L, info = x)
    expect_identical(got$end, as.integer(end), info = x)
  }
})

test_that("is_query is TRUE for the statements PostgreSQL plans as queries", {
  # PostgreSQL's optimizable statements; every other statement is a utility
  # command, EXPLAIN and CREATE TABLE AS of a query included.
  queries <- c(
    "SELECT 1",
    "VALUES (1)",
    "TABLE t",
    "WITH a AS (SELECT 1) SELECT * FROM a",
    "INSERT INTO t VALUES (1)",
    "UPDATE t SET a = 1",
    "DELETE FROM t",
    "MERGE INTO t USING u ON t.a = u.a WHEN MATCHED THEN DELETE",
    "WITH a AS (SELECT 1) INSERT INTO t SELECT * FROM a"
  )
  utility <- c(
    "EXPLAIN SELECT 1",
    "CREATE TABLE t AS SELECT 1",
    "COPY (SELECT 1) TO STDOUT",
    "PREPARE p AS SELECT 1",
    "EXECUTE p",
    "DECLARE c CURSOR FOR SELECT 1",
    "CREATE TABLE t (a int)",
    "SET search_path = a",
    "SHOW search_path",
    "BEGIN",
    "CREATE VIEW v AS SELECT 1",
    "DO $$ BEGIN END $$",
    "CALL p()",
    "VACUUM"
  )
  got <- sql_statements(c(queries, utility), "postgres")
  expect_identical(got$input, seq_along(c(queries, utility)))
  expect_identical(
    got$is_query,
    rep(c(TRUE, FALSE), c(length(queries), length(utility)))
  )
})

test_that("sql_valid() is TRUE for the parse fixtures and FALSE for the error fixtures", {
  ok <- read_pg_fixture("parse")$input
  bad <- read_pg_fixture("parse_errors")$input
  expect_identical(sql_valid(ok, "postgres"), rep(TRUE, length(ok)))
  expect_identical(sql_valid(bad, "postgres"), rep(FALSE, length(bad)))
  # The same inputs, interleaved in one call.
  both <- c(rbind(ok[seq_along(bad)], bad))
  expect_identical(
    sql_valid(both, "postgres"),
    rep(c(TRUE, FALSE), length(bad))
  )
})

test_that("sql_valid() returns one value per element, NA for NA", {
  expect_identical(
    sql_valid(c("SELECT 1", NA, "SELECT FROM WHERE", "", ";;"), "postgres"),
    c(TRUE, NA, FALSE, TRUE, TRUE)
  )
  expect_identical(sql_valid(character(), "postgres"), logical())
})

test_that("an input the grammar rejects is a zusql_parse_error from sql_statements()", {
  cnd <- expect_error(
    sql_statements(c("SELECT 1", "SELECT 1; SELECT FROM WHERE"), "postgres"),
    class = "zusql_parse_error"
  )
  expect_identical(cnd$dialect, "postgres")
  expect_identical(cnd$input, 2L)
  expect_identical(cnd$position, 23L) # WHERE, the 23rd character
})

test_that("statements are numbered within each input", {
  got <- sql_statements(
    c("SELECT 1; SELECT 2", NA, ";", "SELECT 3"),
    "postgres"
  )
  expect_identical(got$input, c(1L, 1L, 4L))
  expect_identical(got$stmt, c(1L, 2L, 1L))
  empty <- sql_statements(character(), "postgres")
  expect_identical(
    names(empty),
    c("input", "stmt", "kind", "is_query", "start", "end")
  )
  expect_identical(
    vapply(empty, typeof, ""),
    c(
      input = "integer",
      stmt = "integer",
      kind = "character",
      is_query = "logical",
      start = "integer",
      end = "integer"
    )
  )
})

test_that("a WARNING PostgreSQL's parser issues is a zusql_warning, and the result still comes back", {
  # gram.y's text for GLOBAL TEMPORARY, as tests/c/test_vendor.c checks it
  # in stderr_buffer.
  x <- c("SELECT 1", "CREATE GLOBAL TEMPORARY TABLE t (a int)")
  calls <- list(
    sql_valid = function() sql_valid(x, "postgres"),
    sql_statements = function() sql_statements(x, "postgres"),
    sql_split = function() sql_split(x, "postgres")
  )
  for (name in names(calls)) {
    seen <- list()
    result <- withCallingHandlers(
      calls[[name]](),
      zusql_warning = function(cnd) {
        seen[[length(seen) + 1L]] <<- cnd
        invokeRestart("muffleWarning")
      }
    )
    expect_length(seen, 1L)
    expect_identical(
      conditionMessage(seen[[1]]),
      "GLOBAL is deprecated in temporary table creation"
    )
    expect_identical(seen[[1]]$dialect, "postgres")
    expect_identical(seen[[1]]$input, 2L)
    expect_s3_class(seen[[1]], "zusql_warning")
    if (name == "sql_valid") expect_identical(result, c(TRUE, TRUE))
  }
})

test_that("each WARNING of an input is its own zusql_warning", {
  x <- "CREATE GLOBAL TEMPORARY TABLE t (a int); CREATE GLOBAL TEMP TABLE u (a int)"
  seen <- character()
  withCallingHandlers(
    sql_statements(x, "postgres"),
    zusql_warning = function(cnd) {
      seen <<- c(seen, conditionMessage(cnd))
      invokeRestart("muffleWarning")
    }
  )
  expect_identical(
    seen,
    rep("GLOBAL is deprecated in temporary table creation", 2L)
  )
})

test_that("an element the parser rejects signals no warning, as libpg_query returns none", {
  x <- "CREATE GLOBAL TEMPORARY TABLE t (a int); SELECT FROM WHERE"
  expect_no_warning(expect_false(sql_valid(x, "postgres")))
  expect_no_warning(split <- sql_split(x, "postgres"))
  expect_identical(attr(split, "input"), c(1L, 1L))
})
