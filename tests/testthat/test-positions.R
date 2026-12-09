# Positions are 1-based inclusive character offsets into UTF-8 (design D6),
# converted in C from the parser's byte offsets, while the text C returns is
# cut by those byte offsets. R's substr() counts characters itself, so
# substr(x, start, end) equal to the text checks the conversion against an
# independent count.

test_that("substr(x, start, end) is each token's text on non-ASCII input", {
  x <- non_ascii()
  toks <- sql_tokens(x, "postgres")
  expect_gt(nrow(toks), 20L)
  expect_identical(substr(x[toks$input], toks$start, toks$end), toks$text)
  expect_true(any(nchar(toks$text, "bytes") > nchar(toks$text, "chars")))
  # The last token ends at the last character.
  last <- tapply(toks$end, toks$input, max)
  expect_identical(as.vector(last), nchar(x, "chars"))
})

test_that("substr(x, start, end) is each statement's text on non-ASCII input", {
  x <- non_ascii()
  got <- sql_split(x, "postgres")
  expect_identical(
    substr(x[attr(got, "input")], attr(got, "start"), attr(got, "end")),
    as.vector(got)
  )
  stmts <- sql_statements(x, "postgres")
  expect_identical(stmts$start, attr(got, "start"))
  expect_identical(stmts$end, attr(got, "end"))
  # The scanner's split converts the same way.
  rejected <- paste(x, "; DELETE '\u00e9'")
  got <- sql_split(rejected, "postgres")
  expect_identical(
    substr(rejected[attr(got, "input")], attr(got, "start"), attr(got, "end")),
    as.vector(got)
  )
})

test_that("substr(x, start, end) is each placeholder on non-ASCII input", {
  x <- "SELECT '\u00e9\U0001f600', $1, \"\u00fc\" || $2 -- $3 \U0001f600\n, $10"
  params <- sql_parameters(x, "postgres")
  expect_identical(params$text, c("$1", "$2", "$10"))
  expect_identical(substr(rep(x, 3L), params$start, params$end), params$text)
})

test_that("a parse error's position counts characters", {
  # "t" is the 17th character and the 18th byte.
  cnd <- expect_error(
    sql_statements("SELECT '\u00e9' FORM t", "postgres"),
    class = "zusql_parse_error"
  )
  expect_identical(cnd$position, 17L)
})

test_that("a string marked latin1 is read as the same characters", {
  utf8 <- "SELECT 'caf\u00e9' AS \"na\u00efve\""
  latin1 <- iconv(utf8, "UTF-8", "latin1")
  Encoding(latin1) <- "latin1"
  expect_identical(sql_tokens(latin1, "postgres"), sql_tokens(utf8, "postgres"))
})

test_that("invalid UTF-8 is a zusql_encoding_error naming the input and byte", {
  bad <- bytes_string(c(charToRaw("SELECT '"), as.raw(0xC3), charToRaw("'")))
  for (f in list(
    sql_tokens,
    sql_parameters,
    sql_statements,
    sql_valid,
    sql_split
  )) {
    cnd <- expect_error(
      f(c("SELECT 1", bad), "postgres"),
      class = "zusql_encoding_error"
    )
    expect_identical(cnd$input, 2L)
    expect_identical(cnd$byte, 9)
  }
})

test_that("UTF-8 is refused exactly where R's validUTF8() refuses it", {
  # RFC 3629's boundaries, then a seeded sample of short byte strings.
  boundaries <- list(
    0x7F,
    0x80,
    0xBF,
    0xC0,
    0xC1,
    c(0xC2, 0x80),
    c(0xDF, 0xBF),
    c(0xC2, 0x7F),
    c(0xC2, 0xC0),
    c(0xE0, 0x9F, 0x80),
    c(0xE0, 0xA0, 0x80),
    c(0xED, 0x9F, 0xBF),
    c(0xED, 0xA0, 0x80),
    c(0xEF, 0xBF, 0xBF),
    c(0xE1, 0x80),
    c(0xF0, 0x8F, 0xBF, 0xBF),
    c(0xF0, 0x90, 0x80, 0x80),
    c(0xF4, 0x8F, 0xBF, 0xBF),
    c(0xF4, 0x90, 0x80, 0x80),
    c(0xF5, 0x80, 0x80, 0x80),
    c(0xF1, 0x80, 0x80),
    c(0xF1, 0x80, 0x80, 0x7F),
    0xFE,
    0xFF
  )
  withr::local_seed(20261209)
  sample <- replicate(
    300,
    sample(c(0x20:0x7E, 0x80:0xFF), sample(1:6, 1), replace = TRUE),
    simplify = FALSE
  )
  for (bytes in c(boundaries, sample)) {
    s <- bytes_string(c(charToRaw("SELECT '"), as.raw(bytes), charToRaw("'")))
    valid <- validUTF8(s)
    cnd <- tryCatch(
      sql_valid(s, "postgres"),
      zusql_encoding_error = function(cnd) cnd
    )
    info <- paste(sprintf("%02X", bytes), collapse = " ")
    expect_identical(inherits(cnd, "zusql_encoding_error"), !valid, info = info)
    if (!valid) {
      # The first bad byte: one past the longest prefix R calls valid.
      raw <- charToRaw(s)
      prefix <- max(Filter(
        function(k) validUTF8(rawToChar(raw[seq_len(k)])),
        0:length(raw)
      ))
      expect_identical(cnd$byte, prefix + 1, info = info)
    }
  }
})
