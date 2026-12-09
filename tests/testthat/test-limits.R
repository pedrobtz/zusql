# sql_limits(max_bytes = ) (roadmap Stage 2): every function that reads SQL
# reads an input of max_bytes bytes and refuses one of max_bytes + 1, with
# one condition class, counting bytes of UTF-8, not characters.

test_that("max_bytes reads limit - 1 and limit bytes and refuses limit + 1, in every function", {
  limit <- 40
  lim <- sql_limits(max_bytes = limit)
  for (name in names(token_level_functions())) {
    f <- token_level_functions()[[name]]
    for (n in c(limit - 1, limit)) {
      x <- sql_of_bytes(n)
      expect_identical(nchar(x, "bytes"), as.integer(n))
      expect_no_error(f(c("SELECT 1", x), "postgres", limits = lim))
    }
    x <- sql_of_bytes(limit + 1)
    cnd <- expect_error(
      f(c("SELECT 1", x), "postgres", limits = lim),
      class = "zusql_limit_error",
      info = name
    )
    expect_identical(cnd$input, 2L, info = name)
    expect_identical(cnd$limit, "max_bytes", info = name)
    expect_identical(cnd$value, limit, info = name)
    expect_identical(cnd$size, limit + 1, info = name)
  }
})

test_that("max_bytes counts bytes, not characters", {
  x <- sql_of_bytes(40)
  expect_lt(nchar(x, "chars"), 40L)
  expect_error(
    sql_valid(x, "postgres", limits = sql_limits(39)),
    class = "zusql_limit_error"
  )
  expect_true(sql_valid(x, "postgres", limits = sql_limits(40)))
})

test_that("the smallest and largest max_bytes work", {
  expect_true(sql_valid(";", "postgres", limits = sql_limits(1)))
  expect_error(
    sql_valid(";;", "postgres", limits = sql_limits(1)),
    class = "zusql_limit_error"
  )
  expect_true(sql_valid("", "postgres", limits = sql_limits(1)))
  big <- sql_limits(.Machine$integer.max)
  expect_identical(big$max_bytes, as.double(.Machine$integer.max))
  expect_true(sql_valid("SELECT 1", "postgres", limits = big))
})

test_that("the default max_bytes is 64 MiB, read at the limit and refused past it", {
  skip_on_cran()
  skip_if(identical(Sys.getenv("ZUSQL_SKIP_HEAVY"), "true"), "ZUSQL_SKIP_HEAVY")
  limit <- 64 * 2^20
  expect_identical(sql_limits()$max_bytes, limit)
  # A comment fills the input, so the scanner reads one long token.
  at <- paste0("SELECT 1 --", strrep("a", limit - 11))
  expect_identical(nchar(at, "bytes"), as.integer(limit))
  expect_true(sql_valid(at, "postgres"))
  cnd <- expect_error(
    sql_valid(paste0(at, "a"), "postgres"),
    class = "zusql_limit_error"
  )
  expect_identical(cnd$size, limit + 1)
})

test_that("max_bytes must be a single whole number from 1 to .Machine$integer.max", {
  bad <- list(
    NA,
    NA_real_,
    NaN,
    0,
    -1,
    1.5,
    Inf,
    -Inf,
    "10",
    c(10, 20),
    numeric(),
    .Machine$integer.max + 1,
    TRUE,
    matrix(10),
    list(10)
  )
  for (v in bad) {
    expect_error(
      sql_limits(max_bytes = v),
      class = "zusql_error",
      info = deparse(v)
    )
  }
  expect_identical(sql_limits(max_bytes = 10L)$max_bytes, 10)
  expect_identical(sql_limits(max_bytes = 1)$max_bytes, 1)
})

test_that("limits must come from sql_limits(), and are checked again when used", {
  expect_error(
    sql_valid("SELECT 1", "postgres", limits = list(max_bytes = 10)),
    class = "zusql_error"
  )
  expect_error(
    sql_valid("SELECT 1", "postgres", limits = 10),
    class = "zusql_error"
  )
  # An edited value is a bad argument, not an input over a limit: unchecked,
  # -1 would refuse every input and NA would let every input through.
  for (bad in list(-1, NA_real_, 0.5, "10")) {
    edited <- sql_limits()
    edited$max_bytes <- bad
    cnd <- expect_error(
      sql_valid("SELECT 1", "postgres", limits = edited),
      class = "zusql_error"
    )
    expect_false(inherits(cnd, "zusql_limit_error"))
  }
  extra <- sql_limits()
  extra$max_nodes <- 10
  expect_error(
    sql_valid("SELECT 1", "postgres", limits = extra),
    class = "zusql_error"
  )
})

test_that("sql_limits() prints whole numbers whatever the session's number options", {
  withr::local_options(OutDec = ",", scipen = -5, digits = 3)
  expect_identical(
    capture.output(print(sql_limits())),
    c("<zusql_limits>", "  max_bytes 67108864")
  )
  expect_identical(
    capture.output(print(sql_limits(.Machine$integer.max))),
    c("<zusql_limits>", "  max_bytes 2147483647")
  )
})

test_that("results do not change under a C locale and hostile number options", {
  x <- c(non_ascii(), "SELECT 1.5e3, $12 FROM t")
  expected <- list(
    sql_tokens(x, "postgres"),
    sql_statements(x, "postgres"),
    sql_split(x, "postgres")
  )
  withr::local_options(OutDec = ",", scipen = -5, digits = 3)
  withr::local_locale(c(LC_COLLATE = "C"))
  got <- list(
    sql_tokens(x, "postgres"),
    sql_statements(x, "postgres"),
    sql_split(x, "postgres")
  )
  expect_identical(got, expected)
})
