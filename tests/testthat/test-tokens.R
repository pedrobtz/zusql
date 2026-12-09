# sql_tokens() against libpg_query's own scan cases (roadmap Stage 2): the
# fixture lists each token as "<text> = <token>, <keyword kind>", cut from
# the input by libpg_query's byte offsets, so the text from zusql's
# character offsets must cut the same.

test_that("sql_tokens() gives libpg_query's scan fixtures, token for token", {
  cases <- read_pg_fixture("scan")
  expect_gt(nrow(cases), 0L)
  for (i in seq_len(nrow(cases))) {
    toks <- sql_tokens(cases$input[[i]], "postgres")
    got <- paste0(
      toks$text,
      " = ",
      toks$token,
      ", ",
      toks$keyword,
      "\n",
      collapse = ""
    )
    if (nrow(toks) == 0L) {
      got <- ""
    }
    expect_identical(got, cases$tokens[[i]], info = cases$input[[i]])
    expect_identical(
      substr(rep(cases$input[[i]], nrow(toks)), toks$start, toks$end),
      toks$text,
      info = cases$input[[i]]
    )
  }
})

test_that("all the scan fixtures in one call give the same rows, numbered by input", {
  cases <- read_pg_fixture("scan")
  one_by_one <- do.call(
    rbind,
    lapply(seq_len(nrow(cases)), function(i) {
      toks <- sql_tokens(cases$input[[i]], "postgres")
      toks$input <- rep(i, nrow(toks))
      toks
    })
  )
  together <- sql_tokens(cases$input, "postgres")
  rownames(one_by_one) <- NULL
  expect_identical(together, one_by_one)
})

test_that("a token is a keyword exactly when PostgreSQL gives it a keyword category", {
  cases <- read_pg_fixture("scan")
  toks <- sql_tokens(cases$input, "postgres")
  expect_identical(toks$class == "keyword", toks$keyword != "NO_KEYWORD")
  expect_setequal(
    unique(toks$keyword),
    c(
      "NO_KEYWORD",
      "UNRESERVED_KEYWORD",
      "COL_NAME_KEYWORD",
      "TYPE_FUNC_NAME_KEYWORD",
      "RESERVED_KEYWORD"
    )
  )
})

test_that("each other token takes the class PostgreSQL's lexical structure gives it", {
  # PostgreSQL's documentation, "Lexical Structure" (sql-syntax-lexical):
  # identifiers (quoted and U&""), constants (string, dollar-quoted, bit
  # string, hex, U&'', numeric), positional parameters, operators,
  # special characters and comments.
  sql <- paste(
    "SELECT a, \"Quoted\", U&\"d\\0061t\", 'str', $$dollar$$, E'esc',",
    "B'101', X'1F', U&'d\\0061t', 42, 4.2, 1e3, $1, a::int, b[1:2],",
    "c := 1, f(x => 1), d <= 1, d >= 1, d <> 1, d != 1, d ~~ 1, 1 + 2 - 3 * 4 / 5 % 6 ^ 7,",
    "d < 1, d > 1, d = 1, t.c; /* block */ -- line"
  )
  toks <- sql_tokens(sql, "postgres")
  class_of <- function(text) unique(toks$class[toks$text == text])
  expected <- list(
    identifier = c("a", "\"Quoted\"", "U&\"d\\0061t\""),
    string = c(
      "'str'",
      "$$dollar$$",
      "E'esc'",
      "B'101'",
      "X'1F'",
      "U&'d\\0061t'"
    ),
    number = c("42", "4.2", "1e3"),
    parameter = "$1",
    operator = c(
      "::",
      ":=",
      "=>",
      "<=",
      ">=",
      "<>",
      "!=",
      "~~",
      "+",
      "-",
      "*",
      "/",
      "%",
      "^",
      "<",
      ">",
      "="
    ),
    punctuation = c(",", "(", ")", "[", "]", ":", ".", ";"),
    comment = c("/* block */", "-- line")
  )
  for (cls in names(expected)) {
    for (text in expected[[cls]]) {
      expect_identical(class_of(text), cls, info = text)
    }
  }
  expect_true(all(toks$class %in% c(names(expected), "keyword")))
})

test_that("comments are tokens and whitespace is not", {
  x <- "  SELECT\t1 /* c */\n-- d\n"
  toks <- sql_tokens(x, "postgres")
  expect_identical(toks$text, c("SELECT", "1", "/* c */", "-- d"))
  expect_identical(
    toks$token,
    c("SELECT", "ICONST", "C_COMMENT", "SQL_COMMENT")
  )
})

test_that("tokens come out for SQL the grammar rejects", {
  toks <- sql_tokens("SELECT FROM WHERE ,", "postgres")
  expect_identical(toks$text, c("SELECT", "FROM", "WHERE", ","))
})

test_that("input the scanner cannot read is a zusql_parse_error with its position", {
  cnd <- expect_error(
    sql_tokens(c("SELECT 1", "SELECT '\u00e9 unterminated"), "postgres"),
    class = "zusql_parse_error"
  )
  expect_identical(cnd$dialect, "postgres")
  expect_identical(cnd$input, 2L)
  # The string opens at character 8: the e-acute before it is one character.
  expect_identical(cnd$position, 8L)
  expect_error(
    sql_tokens("SELECT /* open", "postgres"),
    class = "zusql_parse_error"
  )
  expect_error(
    sql_tokens("SELECT \"open", "postgres"),
    class = "zusql_parse_error"
  )
})

test_that("NA elements have no rows and empty input has none", {
  toks <- sql_tokens(c(NA, "SELECT 1", "", NA), "postgres")
  expect_identical(toks$input, c(2L, 2L))
  expect_identical(nrow(sql_tokens(NA_character_, "postgres")), 0L)
  empty <- sql_tokens(character(), "postgres")
  expect_identical(nrow(empty), 0L)
  expect_identical(
    names(empty),
    c("input", "start", "end", "text", "class", "token", "keyword")
  )
  expect_identical(
    vapply(empty, typeof, ""),
    c(
      input = "integer",
      start = "integer",
      end = "integer",
      text = "character",
      class = "character",
      token = "character",
      keyword = "character"
    )
  )
})

test_that("x that is not a character vector is refused", {
  for (bad in list(1L, NULL, factor("SELECT 1"), list("SELECT 1"), TRUE)) {
    expect_error(sql_tokens(bad, "postgres"), class = "zusql_error")
  }
})

test_that("attributes of x do not reach the result", {
  x <- c(a = "SELECT 1", b = "SELECT 2")
  expect_identical(sql_tokens(x, "postgres"), sql_tokens(unname(x), "postgres"))
  expect_identical(
    sql_tokens(I(x), "postgres"),
    sql_tokens(unname(x), "postgres")
  )
})
