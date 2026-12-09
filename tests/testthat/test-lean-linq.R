# lean-linq's PostgreSQL golden SQL (design D31, roadmap Stage 2), as its
# driver sends it to PostgreSQL: tools/vendor/lean-linq-fixtures.R rewrote
# each `:name` to `$k` in binding order. lean-linq's integration suite runs
# these against a real PostgreSQL server, so each is valid PostgreSQL, and
# its k-th binding is $k. The SQLite cases wait for the SQLite parser
# (roadmap Stage 6).

test_that("the corpus is lean-linq's 405 cases at the commit SOURCE records", {
  pg <- read_lean_linq("postgres.golden")
  sqlite <- read_lean_linq("sqlite.golden")
  wire <- read_lean_linq("postgres-wire.tsv")
  expect_identical(nrow(pg), 405L)
  expect_identical(sqlite$name, pg$name)
  expect_identical(wire$name, pg$name)
  expect_identical(wire$params, pg$params)
  source <- readLines(testthat::test_path("fixtures", "lean-linq", "SOURCE"))
  expect_match(
    source[[1]],
    "^lean-linq commit 96093f6054838b2654a2391e4ab67e89caccd0b8 "
  )
})

test_that("the copied files are the ones SOURCE lists", {
  skip_if_not(
    exists("sha256sum", envir = asNamespace("tools")),
    "tools::sha256sum() needs R 4.5"
  )
  dir <- testthat::test_path("fixtures", "lean-linq")
  lines <- readLines(file.path(dir, "SOURCE"))
  lines <- grep("^[0-9a-f]{64}  ", lines, value = TRUE)
  sums <- stats::setNames(
    substr(lines, 1L, 64L),
    basename(substr(lines, 67L, 1000L))
  )
  for (f in c("postgres.golden", "sqlite.golden", "LICENSE")) {
    expect_identical(
      unname(tools::sha256sum(file.path(dir, f))),
      sums[[f]],
      info = f
    )
  }
})

test_that("the fixture script pins the commit SOURCE records", {
  root <- skip_if_no_source()
  script <- readLines(file.path(
    root,
    "tools",
    "vendor",
    "lean-linq-fixtures.R"
  ))
  pin <- sub(
    "^pin <- \"([0-9a-f]+)\"$",
    "\\1",
    grep("^pin <- ", script, value = TRUE)
  )
  source <- readLines(testthat::test_path("fixtures", "lean-linq", "SOURCE"))
  expect_identical(pin, "96093f6054838b2654a2391e4ab67e89caccd0b8")
  expect_match(source[[1]], paste0(" ", pin, " "), fixed = TRUE)
})

test_that("every lean-linq PostgreSQL case is valid PostgreSQL", {
  wire <- read_lean_linq("postgres-wire.tsv")
  valid <- sql_valid(wire$sql, "postgres")
  expect_identical(wire$name[!valid], character())
  expect_identical(
    sql_statements(wire$sql, "postgres")$input,
    seq_len(nrow(wire))
  )
})

test_that("sql_parameters() finds $1 to $n for a case's n bindings", {
  wire <- read_lean_linq("postgres-wire.tsv")
  params <- sql_parameters(wire$sql, "postgres")
  with_params <- 0L
  for (i in seq_len(nrow(wire))) {
    n <- length(lean_linq_names(wire$params[[i]]))
    found <- params$text[params$input == i]
    numbers <- sort(unique(as.integer(sub("^\\$", "", found))))
    expect_identical(numbers, seq_len(n), info = wire$name[[i]])
    with_params <- with_params + (n > 0L)
  }
  expect_gt(with_params, 100L)
})

test_that("putting each binding's name back where sql_parameters() found $k gives lean-linq's SQL", {
  # A round trip through the rewrite and sql_parameters()'s positions.
  pg <- read_lean_linq("postgres.golden")
  wire <- read_lean_linq("postgres-wire.tsv")
  params <- sql_parameters(wire$sql, "postgres")
  for (i in seq_len(nrow(wire))) {
    names <- lean_linq_names(wire$params[[i]])
    here <- params[params$input == i, ]
    sql <- wire$sql[[i]]
    for (j in rev(seq_len(nrow(here)))) {
      k <- as.integer(sub("^\\$", "", here$text[[j]]))
      sql <- paste0(
        substr(sql, 1L, here$start[[j]] - 1L),
        names[[k]],
        substr(sql, here$end[[j]] + 1L, nchar(sql))
      )
    }
    expect_identical(sql, pg$sql[[i]], info = pg$name[[i]])
  }
})
