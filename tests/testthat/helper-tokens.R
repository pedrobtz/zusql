# Shared by test-positions.R, test-split.R and test-limits.R. Top-level
# objects in a test file are not safe under shuffling, so they live here.

# Two-, three- and four-byte characters, at the start and end of the input
# and in each kind of token.
non_ascii <- function() {
  c(
    "SELECT '\u00e9', \"na\u00efve\", '\u00fc\u20ac\U0001f600' AS \"\u65e5\u672c\" FROM t -- \u6ce8\u91ca \U0001f600",
    "/* \u00f6 */ SELECT $1, 'x\U0001f600y' FROM \"\u00df\" WHERE c = '\u00e4'; SELECT '\u00e9'",
    "SELECT '\U0001f600'",
    "SELECT 1 -- \U0001f600"
  )
}

# Bytes as a string marked "bytes", so no locale translates them.
bytes_string <- function(bytes) {
  s <- rawToChar(as.raw(bytes))
  Encoding(s) <- "bytes"
  s
}

# sql_split()'s result against 1-based spans of a one-element x.
expect_split <- function(got, x, spans, info = NULL) {
  expect_identical(attr(got, "start"), spans$start, info = info)
  expect_identical(attr(got, "end"), spans$end, info = info)
  expect_identical(attr(got, "input"), rep(1L, nrow(spans)), info = info)
  expect_identical(
    as.vector(got),
    substr(rep(x, nrow(spans)), spans$start, spans$end),
    info = info
  )
}

# The functions that read SQL statement by statement or token by token, by
# name, for tests that hold each of them to the same rule.
token_level_functions <- function() {
  list(
    sql_tokens = sql_tokens,
    sql_parameters = sql_parameters,
    sql_statements = sql_statements,
    sql_valid = sql_valid,
    sql_split = sql_split
  )
}

# A valid PostgreSQL statement of exactly n bytes (n >= 11) with a two-byte
# character in it, so bytes and characters differ.
sql_of_bytes <- function(n) {
  stopifnot(n >= 11)
  paste0("SELECT '\u00e9", strrep("a", n - 11), "'")
}
