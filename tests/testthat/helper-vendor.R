# tests/c built and run once per session with R's own compiler and flags:
# R's Makeconf, then the user's Makevars, then tests/c/GNUmakefile, which is
# how R CMD INSTALL reads them. So the sanitizer legs, whose flags live in
# those files, build the vendored code and the fixtures runner under the
# sanitizers too. Used by test-vendor.R.
c_tests_env <- new.env(parent = emptyenv())

skip_if_no_c_toolchain <- function() {
  make <- Sys.which("make")
  testthat::skip_if(!nzchar(make), "no make on the PATH")
  version <- suppressWarnings(system2(
    make,
    "--version",
    stdout = TRUE,
    stderr = FALSE
  ))
  testthat::skip_if(
    !any(grepl("GNU Make", version, fixed = TRUE)),
    "make on the PATH is not GNU make, which tests/c/GNUmakefile needs"
  )
  cc <- r_config("CC")
  testthat::skip_if(!nzchar(cc), "R CMD config CC names no C compiler")
  compiler <- strsplit(cc, " ", fixed = TRUE)[[1]][[1]]
  testthat::skip_if(
    !nzchar(Sys.which(compiler)),
    paste0("R's C compiler (", compiler, ") is not on the PATH")
  )
}

r_config <- function(var) {
  r <- file.path(R.home("bin"), "R")
  out <- suppressWarnings(system2(
    r,
    c("CMD", "config", var),
    stdout = TRUE,
    stderr = FALSE
  ))
  if (length(out) == 0L || !is.null(attr(out, "status"))) {
    ""
  } else {
    trimws(out[[1]])
  }
}

# Runs `make check` in tests/c once and returns the runners' output lines
# and status, with the build's own output kept for a failure message.
run_c_tests <- function(root) {
  if (!is.null(c_tests_env$result)) {
    return(c_tests_env$result)
  }
  build <- tempfile("zusql-c-tests-")
  dir.create(build)
  makeconf <- file.path(R.home("etc"), Sys.getenv("R_ARCH"), "Makeconf")
  user <- tools::makevars_user()
  # --no-print-directory: GNU make 4 turns on -w with -C, and its
  # "Leaving directory" line would follow the runner's own output.
  args <- c(
    "--no-print-directory",
    "-C",
    shQuote(file.path(root, "tests", "c")),
    "-f",
    shQuote(normalizePath(makeconf, winslash = "/")),
    if (length(user)) c("-f", shQuote(normalizePath(user, winslash = "/"))),
    "-f",
    "GNUmakefile",
    "-j2",
    paste0("BUILD=", shQuote(normalizePath(build, winslash = "/"))),
    "check"
  )
  out <- suppressWarnings(system2("make", args, stdout = TRUE, stderr = TRUE))
  status <- attr(out, "status") %||% 0L
  captured <- function(name) {
    path <- file.path(build, name)
    if (file.exists(path)) readLines(path, warn = FALSE) else character()
  }
  c_tests_env$result <- list(
    status = status,
    output = out,
    # The runner's last line, "ok N" or "FAILED k of N"; "" when it did not
    # get that far.
    summary = utils::tail(
      c("", grep("^(ok [0-9]+|FAILED [0-9]+ of [0-9]+)$", out, value = TRUE)),
      1L
    ),
    # test_glue's, "glue ok N" or "glue FAILED k of N", after test_vendor's.
    glue = utils::tail(
      c(
        "",
        grep("^glue (ok [0-9]+|FAILED [0-9]+ of [0-9]+)$", out, value = TRUE)
      ),
      1L
    ),
    # test_alloc's (#26), "alloc ok N" or "alloc FAILED k of N", last, and
    # its count of the allocations it swept.
    alloc = utils::tail(
      c(
        "",
        grep("^alloc (ok [0-9]+|FAILED [0-9]+ of [0-9]+)$", out, value = TRUE)
      ),
      1L
    ),
    alloc_swept = suppressWarnings(as.integer(sub(
      "^alloc: ([0-9]+) allocations swept.*$",
      "\\1",
      utils::tail(
        c("", grep("^alloc: [0-9]+ allocations swept", out, value = TRUE)),
        1L
      )
    ))),
    fails = grep("^FAIL ", out, value = TRUE),
    stdout = captured("captured-stdout"),
    stderr = captured("captured-stderr")
  )
  c_tests_env$result
}

# What to print when the C tests fail: the runner's FAIL lines and the tail
# of the build, and whatever reached the captured descriptors.
c_tests_report <- function(res) {
  paste(
    c(
      sprintf("make check exited with status %s", res$status),
      utils::tail(res$output, 40),
      if (length(res$stderr)) {
        c("-- captured stderr:", utils::head(res$stderr, 40))
      },
      if (length(res$stdout)) {
        c("-- captured stdout:", utils::head(res$stdout, 40))
      }
    ),
    collapse = "\n"
  )
}

`%||%` <- function(x, y) if (is.null(x)) y else x

# Undefined or exported symbol names of a shared object, without the
# leading underscore macOS adds.
so_symbols <- function(path, undefined) {
  nm <- Sys.which("nm")
  if (!nzchar(nm)) {
    return(NULL)
  }
  mac <- Sys.info()[["sysname"]] == "Darwin"
  args <- if (undefined) {
    c("-u", shQuote(path))
  } else if (mac) {
    c("-g", "-U", shQuote(path))
  } else {
    c("-D", "--defined-only", shQuote(path))
  }
  out <- suppressWarnings(system2(nm, args, stdout = TRUE, stderr = FALSE))
  if (!is.null(attr(out, "status"))) {
    return(NULL)
  }
  fields <- strsplit(trimws(out), "[[:space:]]+")
  name <- vapply(fields, function(f) f[[length(f)]], "")
  type <- vapply(
    fields,
    function(f) if (length(f) >= 2L) f[[length(f) - 1L]] else "U",
    ""
  )
  if (!undefined) {
    # Linker-made markers, not code: absolute symbols and the section ends.
    keep <- type != "A" &
      !name %in% c("_init", "_fini", "__bss_start", "_edata", "_end")
    name <- name[keep]
  }
  if (mac) sub("^_", "", name) else name
}
