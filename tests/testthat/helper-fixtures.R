# Readers for the committed fixtures: libpg_query's own test cases
# (tools/vendor/libpg_query-fixtures.sh) and lean-linq's golden files
# (tools/vendor/lean-linq-fixtures.R). Both are installed with the tests,
# so these need no source tree.

# One libpg_query .tsv: `#` lines, a line of column names, then one case
# per line, tab-separated, with \\, \t, \n, \r and \xHH escapes (the format
# tests/c/test_vendor.c reads). A data frame of character columns.
read_pg_fixture <- function(name) {
  path <- testthat::test_path("fixtures", "libpg_query", paste0(name, ".tsv"))
  lines <- readLines(path, encoding = "UTF-8", warn = FALSE)
  lines <- lines[nzchar(lines) & !startsWith(lines, "#")]
  columns <- strsplit(lines[[1]], "\t", fixed = TRUE)[[1]]
  rows <- lapply(lines[-1], function(line) {
    fields <- strsplit(line, "\t", fixed = TRUE)[[1]]
    # strsplit() drops trailing empty fields; the format has none missing.
    length(fields) <- length(columns)
    fields[is.na(fields)] <- ""
    fixture_unescape(fields)
  })
  out <- as.data.frame(
    do.call(rbind, rows),
    stringsAsFactors = FALSE
  )
  names(out) <- columns
  out
}

fixture_unescape <- function(s) {
  m <- gregexpr("\\\\(x[0-9A-Fa-f]{2}|[ntr\\\\])", s, perl = TRUE)
  regmatches(s, m) <- lapply(regmatches(s, m), function(esc) {
    vapply(
      esc,
      function(e) {
        switch(
          substr(e, 2, 2),
          n = "\n",
          t = "\t",
          r = "\r",
          "\\" = "\\",
          x = rawToChar(as.raw(strtoi(substr(e, 3, 4), 16L)))
        )
      },
      "",
      USE.NAMES = FALSE
    )
  })
  s
}

# libpg_query's split offsets, "loc=0,len=8;loc=9,len=9", as 1-based
# inclusive character spans of an ASCII input.
split_spans <- function(offsets) {
  if (!nzchar(offsets)) {
    return(data.frame(start = integer(), end = integer()))
  }
  parts <- strsplit(
    strsplit(offsets, ";", fixed = TRUE)[[1]],
    ",",
    fixed = TRUE
  )
  loc <- as.integer(sub("^loc=", "", vapply(parts, `[`, "", 1L)))
  len <- as.integer(sub("^len=", "", vapply(parts, `[`, "", 2L)))
  data.frame(start = loc + 1L, end = loc + len)
}

# A lean-linq golden file as written to tests/testthat/fixtures/lean-linq/:
# name, sql and params, tab-separated, no header (lean-linq's own format),
# or, for postgres-wire.tsv, the same columns after `#` lines and a header.
read_lean_linq <- function(file) {
  path <- testthat::test_path("fixtures", "lean-linq", file)
  lines <- readLines(path, encoding = "UTF-8", warn = FALSE)
  lines <- lines[!startsWith(lines, "#")]
  if (identical(lines[[1]], "name\tsql\tparams")) {
    lines <- lines[-1]
  }
  fields <- lapply(strsplit(lines, "\t", fixed = TRUE), function(f) {
    length(f) <- 3L
    f[is.na(f)] <- ""
    f
  })
  data.frame(
    name = vapply(fields, `[`, "", 1L),
    sql = vapply(fields, `[`, "", 2L),
    params = vapply(fields, `[`, "", 3L),
    stringsAsFactors = FALSE
  )
}

# The parameter names of a golden's params column, in binding order:
# ":p0=int 18; :p1=string \"x\"" gives c(":p0", ":p1").
lean_linq_names <- function(params) {
  if (!nzchar(params)) {
    return(character())
  }
  m <- regmatches(params, gregexpr("(^|; ):[A-Za-z_][A-Za-z0-9_]*=", params))[[
    1
  ]]
  sub("=$", "", sub("^; ", "", m))
}

# Each statement of an expected parse tree: kind, 0-based byte location and
# length, both 0 when libpg_query's JSON leaves them out.
expected_statements <- function(json) {
  tree <- zujson::json_parse(json)
  data.frame(
    kind = vapply(tree$stmts, function(s) names(s$stmt), ""),
    location = vapply(tree$stmts, function(s) s$stmt_location %||% 0L, 0L),
    length = vapply(tree$stmts, function(s) s$stmt_len %||% 0L, 0L),
    stringsAsFactors = FALSE
  )
}
