# lean-linq's golden SQL as fixtures under tests/testthat/fixtures/lean-linq/
# (design D31; section 10, "lean-linq corpus"). Run from the package root on
# the maintainer's machine; it needs R (>= 4.5, for tools::sha256sum()) and
# the network, and no Lean toolchain:
#
#   Rscript tools/vendor/lean-linq-fixtures.R
#
# The commit is design D31's pin. It is shared with zulinq (RFC 0084, D14),
# whose exporter is built against the same lean-linq commit, so the SQL
# zusql's corpus tests parse is the SQL zulinq emits: when one moves, both
# move together.
#
# It writes:
# - postgres.golden and sqlite.golden: lean-linq's Tests/golden files as
#   they are (name, SQL, parameters in binding order; tab-separated, 405
#   cases each);
# - postgres-wire.tsv: postgres.golden with each case's `:name`
#   placeholders rewritten to `$k`, as lean-linq's PostgreSQL driver
#   rewrites them before the SQL reaches the server (PostgreSQL has no
#   `:name`), so the corpus is what PostgreSQL receives;
# - LICENSE: lean-linq's MIT licence (inst/COPYRIGHTS names it);
# - SOURCE: the commit, its date and toolchain, and the SHA-256 of every
#   file read, the two driver files the rewrite mirrors included.
#
# The rewrite mirrors lean-linq at the pin, and zulinq applies the same one,
# so it must not diverge from either:
# - LeanLinq/Driver/Postgres.lean, lines 137-142 (toWire): the k-th entry of
#   the compiled parameters, in binding order, becomes `$k+1`;
# - LeanLinq/Driver/Wire.lean, lines 12-46 (scanParams, rewriteParams): the
#   entries are tried longest name first (a stable sort, so equal lengths
#   keep binding order); text inside ', " or ` quotes is kept, a doubled
#   delimiter staying inside; `::` is a cast and passes; at any other `:`
#   the first entry whose name starts the text there is replaced.
# rewrite_params() below follows scanParams case by case. The two files'
# SHA-256 are checked, so a new pin that changes either stops the script
# until this mirror, and zulinq's, are brought in line.

repo <- "palladin/lean-linq"
pin <- "96093f6054838b2654a2391e4ab67e89caccd0b8"
pin_date <- "2026-11-21"
mirrored <- c(
  "LeanLinq/Driver/Postgres.lean" = "099658f4aa5841a05769c3555aa38ec1eaed6ff3240dd167d44560f60991d336",
  "LeanLinq/Driver/Wire.lean" = "9deee77103d8ecc3bef194fb2094988cbd16c35dd78ec22a4a1242b7b00ce862"
)
goldens <- c("Tests/golden/postgres.golden", "Tests/golden/sqlite.golden")
out <- file.path("tests", "testthat", "fixtures", "lean-linq")
if (!dir.exists(file.path("tests", "testthat", "fixtures"))) {
  stop("run from the package root", call. = FALSE)
}

work <- tempfile("lean-linq-")
dir.create(work)
fetch <- function(path) {
  dest <- file.path(work, basename(path))
  url <- sprintf("https://raw.githubusercontent.com/%s/%s/%s", repo, pin, path)
  utils::download.file(url, dest, mode = "wb", quiet = TRUE)
  dest
}
files <- c(goldens, "LICENSE", "lean-toolchain", names(mirrored))
local <- vapply(files, fetch, "")
sums <- unname(tools::sha256sum(local))
names(sums) <- files

changed <- names(mirrored)[sums[names(mirrored)] != mirrored]
if (length(changed) > 0L) {
  stop(
    "lean-linq changed ",
    paste(changed, collapse = " and "),
    " at ",
    pin,
    ": check the rewrite below (and zulinq's) against it, then update `mirrored`.",
    call. = FALSE
  )
}

# Wire.lean's scanParams over the characters of `sql`, with `entries` a
# character vector of replacements named by placeholder (":p0" = "$1").
rewrite_params <- function(sql, entries) {
  ord <- order(-nchar(names(entries)), seq_along(entries))
  entries <- entries[ord]
  chars <- strsplit(sql, "", fixed = TRUE)[[1]]
  n <- length(chars)
  acc <- character()
  quote <- NA_character_
  i <- 1L
  while (i <= n) {
    c <- chars[[i]]
    nxt <- if (i < n) chars[[i + 1L]] else NA_character_
    if (!is.na(quote)) {
      if (c == quote) {
        if (!is.na(nxt) && nxt == quote) {
          acc <- c(acc, c, nxt) # a doubled delimiter stays inside
          i <- i + 2L
        } else {
          acc <- c(acc, c)
          quote <- NA_character_
          i <- i + 1L
        }
      } else {
        acc <- c(acc, c)
        i <- i + 1L
      }
    } else if (c %in% c("'", "\"", "`")) {
      acc <- c(acc, c)
      quote <- c
      i <- i + 1L
    } else if (c == ":") {
      if (!is.na(nxt) && nxt == ":") {
        acc <- c(acc, ":", ":") # a PostgreSQL cast, not a parameter
        i <- i + 2L
      } else {
        tail <- paste(chars[i:n], collapse = "")
        hit <- which(startsWith(tail, names(entries)))
        if (length(hit) > 0L) {
          acc <- c(acc, entries[[hit[[1L]]]])
          i <- i + nchar(names(entries)[[hit[[1L]]]])
        } else {
          acc <- c(acc, c)
          i <- i + 1L
        }
      }
    } else {
      acc <- c(acc, c)
      i <- i + 1L
    }
  }
  paste(acc, collapse = "")
}

# The parameter names of a params column, in binding order. Every entry
# must be `:name=` and a value of the forms the goldens use, so that a
# value holding "; :x=" cannot pass for an entry.
param_names <- function(params) {
  if (!nzchar(params)) {
    return(character())
  }
  parts <- strsplit(params, "; ", fixed = TRUE)[[1]]
  form <- paste0(
    "^:[A-Za-z_][A-Za-z0-9_]*=(null|(int|long) -?[0-9]+|bool (true|false)",
    "|(double|decimal) -?[0-9.]+|(string|dateTime|guid) \"[^\"]*\")$"
  )
  if (!all(grepl(form, parts))) {
    stop("unexpected parameter entry in: ", params, call. = FALSE)
  }
  sub("=.*$", "", parts)
}

read_golden <- function(path) {
  lines <- readLines(path, encoding = "UTF-8", warn = FALSE)
  fields <- strsplit(lines, "\t", fixed = TRUE)
  fields <- lapply(fields, function(f) {
    length(f) <- 3L
    f[is.na(f)] <- ""
    f
  })
  if (any(lengths(strsplit(lines, "\t", fixed = TRUE)) > 3L)) {
    stop(path, ": a line with more than three fields", call. = FALSE)
  }
  list(lines = lines, fields = fields)
}

pg <- read_golden(local[["Tests/golden/postgres.golden"]])
wire <- vapply(
  pg$fields,
  function(f) {
    names <- param_names(f[[3]])
    entries <- stats::setNames(paste0("$", seq_along(names)), names)
    paste(f[[1]], rewrite_params(f[[2]], entries), f[[3]], sep = "\t")
  },
  ""
)

unlink(out, recursive = TRUE)
dir.create(out, recursive = TRUE)
file.copy(
  local[["Tests/golden/postgres.golden"]],
  file.path(out, "postgres.golden")
)
file.copy(
  local[["Tests/golden/sqlite.golden"]],
  file.path(out, "sqlite.golden")
)
file.copy(local[["LICENSE"]], file.path(out, "LICENSE"))
con <- file(file.path(out, "postgres-wire.tsv"), "wb")
writeLines(
  c(
    sprintf(
      "# lean-linq %s, Tests/golden/postgres.golden with `:name` rewritten to `$k`",
      pin
    ),
    "# as LeanLinq/Driver/Postgres.lean's toWire does (tools/vendor/lean-linq-fixtures.R).",
    "# Written by tools/vendor/lean-linq-fixtures.R: do not edit.",
    "name\tsql\tparams",
    wire
  ),
  con,
  useBytes = TRUE
)
close(con)
toolchain <- trimws(readLines(local[["lean-toolchain"]], warn = FALSE)[[1]])
writeLines(
  c(
    sprintf(
      "lean-linq commit %s (%s, lean-toolchain %s), from https://github.com/%s/tree/%s",
      pin,
      pin_date,
      toolchain,
      repo,
      pin
    ),
    "Written by tools/vendor/lean-linq-fixtures.R; licence: lean-linq's (MIT,",
    "LICENSE beside this file). Pinned by design D31 and shared with zulinq",
    "(RFC 0084, D14): the two move together.",
    "",
    sprintf("%s  %s", sums, names(sums))
  ),
  file.path(out, "SOURCE")
)
for (f in c("postgres.golden", "sqlite.golden", "postgres-wire.tsv")) {
  n <- length(readLines(file.path(out, f), warn = FALSE))
  if (f == "postgres-wire.tsv") {
    n <- n - 4L
  }
  cat(sprintf("%s: %d cases\n", file.path(out, f), n))
}
