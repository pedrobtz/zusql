# The workload of .github/workflows/alloc-failure.yaml, which runs it once
# per allocation with that allocation failed: each function of roadmap
# Stage 2 over PostgreSQL, so each libpg_query entry point zusql calls (the
# scanner, the raw parser, the scanner split) and each of zusql's own
# tables, with non-ASCII input, a WARNING and each error zusql raises.
#
#   R_ENABLE_JIT=0 Rscript tools/alloc-exercise.R             # the workload
#   R_ENABLE_JIT=0 Rscript tools/alloc-exercise.R --baseline  # its floor
#
# It needs zusql installed. With --baseline it stops after the setup, just
# before the first zusql call, so the sweep's range is zusql's own work. An
# injected failure must end the run with an error (R's "cannot allocate",
# or zusql's "zusql: out of memory."); a result that comes back wrong stops
# it with "wrong result", which the sweep reports as a failure that did
# not say why. The JIT is off so the byte compiler's own allocations do not
# take positions in the sweep.

baseline <- "--baseline" %in% commandArgs(trailingOnly = TRUE)
suppressMessages(library(zusql))

sql <- c(
  "SELECT a, 'caf\u00e9' FROM t WHERE b = $1; INSERT INTO u VALUES ($2)",
  "CREATE GLOBAL TEMPORARY TABLE g (a int)"
)
bad <- "SELECT 1; SELECT FROM WHERE"
check <- function(ok) if (!isTRUE(ok)) stop("wrong result", call. = FALSE)
warned <- 0L
quietly <- function(expr) {
  withCallingHandlers(expr, zusql_warning = function(w) {
    warned <<- warned + 1L
    invokeRestart("muffleWarning")
  })
}
raised <- function(expr, class) {
  tryCatch(
    {
      expr
      FALSE
    },
    error = function(e) {
      if (!inherits(e, class)) {
        stop(e)
      }
      TRUE
    }
  )
}
invalid <- rawToChar(as.raw(c(0x53, 0x45, 0x4c, 0xff)))
Encoding(invalid) <- "bytes"

if (baseline) {
  quit(save = "no")
}

tokens <- sql_tokens(sql, "postgres")
check(nrow(tokens) == 27L)
check(identical(
  substr(sql[tokens$input], tokens$start, tokens$end),
  tokens$text
))
check(identical(tokens$text[4L], "'caf\u00e9'"))

stmts <- quietly(sql_statements(sql, "postgres"))
check(identical(stmts$kind, c("SelectStmt", "InsertStmt", "CreateStmt")))
check(identical(stmts$is_query, c(TRUE, TRUE, FALSE)))
check(warned == 1L)

check(identical(
  quietly(sql_valid(c(sql, bad, NA), "postgres")),
  c(TRUE, TRUE, FALSE, NA)
))

split <- sql_split(c(sql[[1]], bad), "postgres")
check(identical(
  as.vector(split),
  c(
    "SELECT a, 'caf\u00e9' FROM t WHERE b = $1",
    "INSERT INTO u VALUES ($2)",
    "SELECT 1",
    " SELECT FROM WHERE"
  )
))

params <- sql_parameters(sql, "postgres")
check(identical(params$text, c("$1", "$2")))

check(raised(sql_statements(bad, "postgres"), "zusql_parse_error"))
check(raised(sql_tokens(invalid, "postgres"), "zusql_encoding_error"))
check(raised(
  sql_tokens(sql, "postgres", limits = sql_limits(20)),
  "zusql_limit_error"
))
