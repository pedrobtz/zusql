# The R suite exactly as CI runs it, from a file: a multi-line `Rscript -e`
# dies on Windows before executing anything.
#
# The tests run in the package's namespace, as under R CMD check, so those of
# internal functions (zusql_abort()) find them. Shuffled: each file's tests
# run in a random order, so one that leans on another's leftovers fails here.
# The seed is printed; ZUSQL_TEST_SEED replays an order.
#
# Coverage: coverage.yml (r-actions) runs covr over the same tests; this
# script takes no coverage input from that workflow (see the stage 0 notes).
library(testthat)
library(zusql)
seed <- suppressWarnings(as.integer(Sys.getenv("ZUSQL_TEST_SEED")))
if (is.na(seed)) {
  seed <- as.integer(Sys.time()) %% 100000L
}
cat("test order seed:", seed, "(ZUSQL_TEST_SEED to replay)\n")
set.seed(seed)

test_dir(
  "tests/testthat",
  package = "zusql",
  load_package = "installed",
  reporter = "summary",
  stop_on_failure = TRUE,
  shuffle = TRUE
)
