# The vendored libpg_query inside zusql (roadmap Stage 1).
#
# The first four tests build tests/c, the vendored code and the R-free
# layer with no R headers, and run libpg_query's own fixtures through it,
# then the layer's own C tests (roadmap Stage 2), then the sweep that fails
# each allocation in turn (#26). That rebuilds libpg_query, about a minute,
# so they skip on CRAN; CI sets NOT_CRAN=true on the R-CMD-check legs
# (Linux, macOS, Windows, the CRAN containers) and the sanitizer legs (UBSan
# with clang and gcc, ASan in the R-hub containers), where R's flags make it
# an instrumented build. They also skip without GNU make or R's C compiler,
# or without the source tree.

test_that("libpg_query's parse, scan and split fixtures pass in tests/c", {
  skip_on_cran()
  root <- skip_if_no_source()
  skip_if_no_c_toolchain()
  res <- run_c_tests(root)
  fixture_fails <- grep("\\.tsv", res$fails, value = TRUE)
  expect(length(fixture_fails) == 0L, c_tests_report(res))
  # Every case was read and checked: the runner fails on an unreadable or
  # empty fixture, and counts each case at least once.
  cases <- vapply(
    c("parse", "parse_errors", "scan", "split"),
    function(name) {
      lines <- readLines(file.path(
        root,
        "tests",
        "testthat",
        "fixtures",
        "libpg_query",
        paste0(name, ".tsv")
      ))
      sum(!startsWith(lines, "#")) - 1L
    },
    0L
  )
  expect_identical(res$status, 0L)
  expect_match(res$summary, "^ok [0-9]+$")
  expect_gte(
    suppressWarnings(as.integer(sub("^ok ", "", res$summary))),
    sum(cases)
  )
})

test_that("a parse writes nothing to stdout or stderr and leaves descriptors as they were", {
  skip_on_cran()
  root <- skip_if_no_source()
  skip_if_no_c_toolchain()
  res <- run_c_tests(root)
  side_effects <- grep("written to|descriptor", res$fails, value = TRUE)
  expect(length(side_effects) == 0L, c_tests_report(res))
  expect_identical(res$stdout, character())
  expect_identical(res$stderr, character())
  expect_identical(res$status, 0L)
})

test_that("the R-free shared layer and PostgreSQL glue pass their C tests (tests/c/test_glue.c)", {
  # The mutation build's target (roadmap Stage 2): UTF-8 against an
  # independent decoder, offsets, the limit, the result tables, and the
  # glue against scan.tsv, split.tsv, parse.tsv, parse_errors.tsv and
  # pg_query_is_utility_stmt().
  skip_on_cran()
  root <- skip_if_no_source()
  skip_if_no_c_toolchain()
  res <- run_c_tests(root)
  expect(grepl("^glue ok [0-9]+$", res$glue), c_tests_report(res))
  expect_identical(res$status, 0L)
})

test_that("an allocation that fails in libpg_query or the glue gives out of memory or the right result (#26)", {
  # tests/c/test_alloc.c fails each allocation of tools/alloc-exercise.R's
  # calls, and of the same over a SELECT of 20,000 items, in turn: that one
  # only, and every one from it on. Each call must give what it gives with
  # no failure, or ZUSQL_ENOMEM with nothing of the input that failed, and
  # the next run with no failure must be right. Before patch 6
  # (tools/patches/libpg_query/0006-alloc-failure.patch) the second
  # allocation's failure crashed the runner.
  skip_on_cran()
  root <- skip_if_no_source()
  skip_if_no_c_toolchain()
  res <- run_c_tests(root)
  expect(grepl("^alloc ok [0-9]+$", res$alloc), c_tests_report(res))
  # The sweep reached libpg_query's memory contexts, not only zusql's own
  # tables: 110 allocations on macOS and Linux when written.
  expect_gte(res$alloc_swept, 50L)
  expect_identical(res$status, 0L)
})

test_that("the shared object exports R_init_zusql and nothing else", {
  skip_on_os("windows") # nm does not list a DLL's exports; zusql-win.def does
  path <- zusql_dll_path()
  exported <- so_symbols(path, undefined = FALSE)
  skip_if(is.null(exported), "nm is not available")
  if (identical(Sys.getenv("R_COVR"), "true")) {
    # covr's --coverage links gcc's static gcov runtime into the shared
    # object, with exports of its own; those are not zusql's.
    exported <- grep(
      "^__gcov_|^mangle_path$",
      exported,
      value = TRUE,
      invert = TRUE
    )
  }
  expect_identical(sort(exported), "R_init_zusql")
})

test_that("the shared object links no exit, abort, console stream or system RNG", {
  skip_on_os("windows") # R CMD check reads these symbols on Linux and macOS
  undefined <- so_symbols(zusql_dll_path(), undefined = TRUE)
  skip_if(is.null(undefined), "nm is not available")
  # R CMD check's list (tools:::so_symbol_names_table), the glibc and macOS
  # spellings of the streams and of assert(), and the descriptor calls
  # upstream's stderr capture made.
  forbidden <- c(
    "abort",
    "assert",
    "__assert_fail",
    "__assert_rtn",
    "exit",
    "_exit",
    "_Exit",
    "printf",
    "puts",
    "putchar",
    "sprintf",
    "vsprintf",
    "vprintf",
    "__printf_chk",
    "__sprintf_chk",
    "__vsprintf_chk",
    "__vprintf_chk",
    "stdout",
    "stderr",
    "stdin",
    "__stdoutp",
    "__stderrp",
    "__stdinp",
    "rand",
    "random",
    "rand_r",
    "srand",
    "srandom",
    "srand48",
    "dup",
    "dup2",
    "pipe"
  )
  if (!zusql_is_installed()) {
    # devtools' load_all() compiles with -UNDEBUG, which turns assert()
    # back on; R CMD INSTALL keeps R's -DNDEBUG.
    forbidden <- setdiff(
      forbidden,
      c("assert", "__assert_fail", "__assert_rtn")
    )
  }
  expect_identical(intersect(undefined, forbidden), character())
})
