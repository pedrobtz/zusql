# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working
with code in this repository.

## Shared conventions

The portfolio’s shared rules (`workflow`, `r-package`, `ci`,
`native-code`, `correctness`, `assurance`) come from the
[r-skills](https://github.com/pedrobtz/r-skills) plugin’s `rules/`,
loaded at session start because of the marker above. Never copy them
here. Where this file and a shared rule disagree, this file wins for
this package. Cloud sessions do not load the plugin and run without
them.

## What this is

`zusql` parses SQL in four dialects, PostgreSQL, SQLite, Spark SQL and
DuckDB, each with its own engine’s grammar, and returns the result to R
as data: statements, validity, tokens, parameters, a flat node table,
the relations and paths a query reads and writes, and fingerprints.
PostgreSQL adds libpg_query’s fingerprints, deparsing, column references
and PL/pgSQL. Its callers are R code handling SQL it did not write;
`zuspark` and `zugodb` are the first. No `Imports`, no `LinkingTo`; C
and C++17 with four vendored grammars. It is not a database client, a
dialect guesser, a transpiler or a formatter, and it never approximates
one dialect’s grammar with another’s.

[`.agents/design.md`](https://pedrobtz.github.io/zusql/.agents/design.md)
is the specification, adopted from RFC 0066, and it outranks this file.
Its section 12 decisions (D1 to D30) are cited by number throughout.

## Current state

Scaffolded 2026-12-09 with `create-pkg.sh`. Stage 1 (#3) vendored
libpg_query 18.1.0 and exported
[`zusql_info()`](https://pedrobtz.github.io/zusql/reference/zusql_info.md)
and
[`sql_dialects()`](https://pedrobtz.github.io/zusql/reference/sql_dialects.md)
(PostgreSQL only); nothing parses SQL from R yet. The roadmap in
`.agents/roadmap.md` takes it to v0.1.0.

## Versions and dependents

`v0.1.0` issue: created by `pkg-roadmap`. Sibling packages that will
call it (from R, no C API, D9): `zuspark` (Spark SQL split, kind,
parameters, tables) and `zugodb` (DuckDB pre-flight checks).

## Commands

Besides the shared commands, from the package root:

``` sh
Rscript tools/ci-run-tests.R                 # the suite as CI runs it (installed)
tools/vendor/verify                          # src/vendor = pins + exactly the listed patches
tools/vendor/libpg_query.sh vendor 18.1.0    # (re-)vendor libpg_query at a tag
tools/vendor/libpg_query-fixtures.sh         # re-extract upstream's test cases
make -C tests/c check                        # libpg_query's fixtures, no R involved
make -C tests/c check CC=clang CFLAGS='-O1 -g -fsanitize=address,undefined'
```

`tests/testthat/test-vendor.R` builds `tests/c` itself with R’s compiler
and flags
(`make -C tests/c -f <R Makeconf> [-f ~/.R/Makevars] -f GNUmakefile BUILD=<tmp> check`);
it skips on CRAN, so run the suite with `NOT_CRAN=true` (devtools sets
it) to include it. That build recompiles libpg_query, about a minute.

## Architecture

See design section 4; filled in as stages land. C so far; C++17 arrives
with the ANTLR runtime for Spark.

- `src/zusql.c`: registration and the `.Call` entry points. The only
  file that includes R. `R_init_zusql` is the one exported symbol
  (attribute `visible`, `$(C_VISIBILITY)` for the rest;
  `src/zusql-win.def` on Windows). `R_unload_zusql` is static and
  registered as a `.C` routine, because R finds it through `R_dlsym()`
  and dynamic lookup is off; it calls `pg_query_exit()`.
- `src/zusql_pg.c`, `src/zusql_pg.h`: the PostgreSQL glue, free of R
  (D9), so `tests/c` links it without R. `zusql_pg_parts()` gives
  [`zusql_info()`](https://pedrobtz.github.io/zusql/reference/zusql_info.md)’s
  rows from the compiled headers and `src/zusql_pins.h`.
- `src/zusql_pins.h`: tag, commit and upb version, written by
  `tools/vendor/libpg_query.sh`.
- `src/Makevars`: the vendored object list between markers (written by
  the vendoring script), libpg_query’s include paths, `-DPGDLLEXPORT=`
  (unix: PostgreSQL marks three PL/pgSQL functions
  `visibility("default")` through it). `Makevars.win` includes it, adds
  `port/win32` and repeats `OBJECTS`: on Windows R looks for an
  `OBJECTS =` line in `Makevars.win` only, and without one passes
  `OBJECTS=` on make’s command line, which drops libpg_query from the
  link.
- `R/info.R`:
  [`zusql_info()`](https://pedrobtz.github.io/zusql/reference/zusql_info.md)
  and
  [`sql_dialects()`](https://pedrobtz.github.io/zusql/reference/sql_dialects.md).
- `tests/c/`: `test_vendor.c`, the fixtures runner over the vendored
  code and the glue, built without R headers; the base for the later
  mutation and fuzz harnesses.

## Invariants that are easy to break

Fixed by the design before any code exists:

- `dialect` has no default and no global option (D15). A default would
  silently parse one dialect’s SQL with another’s grammar.
- No fallback grammar and no partial tree (D7). A statement the
  dialect’s grammar rejects is a `zusql_parse_error` naming the dialect;
  returning “something” turns a rejection into a wrong answer.
- `kind` in the node table keeps each grammar’s own names and is never
  translated between dialects (D12).
- No R API is called inside a vendored parser. The glue catches
  libpg_query’s longjmps and ANTLR’s C++ exceptions at its boundary, and
  each native result sits in an external pointer with a finalizer while
  R vectors are allocated (design section 4). Otherwise an R allocation
  error leaks the result or unwinds through C++ frames.
- Only `R_init_zusql` is exported (`$(C_VISIBILITY)`,
  `$(CXX_VISIBILITY)`). Four parsers and PostgreSQL’s global names
  (`palloc`) share one shared object.
- Positions are 1-based, inclusive character offsets into UTF-8,
  converted from byte offsets in C (D6), so `substr(x, start, end)` is
  the text.
- Generated parsers (Lemon, ANTLR) are generated on the maintainer’s
  machine and committed (D16); installing needs a C and C++17 compiler
  only. DuckDB’s grammar ships verbatim and loads at run time (D30).
- Any grammar re-pin is a minor version; patch versions never change a
  grammar (D20).

## Testing

`Rscript tools/ci-run-tests.R` runs the suite as CI does: installed
package, tests shuffled, the seed printed (`ZUSQL_TEST_SEED` replays an
order). Reproduce that before claiming green. Top-level objects shared
by tests go in `tests/testthat/helper-*.R`, not in a test file, which
shuffling reorders. Errors are raised only through `zusql_abort()`
(`R/conditions.R`), whose classes `tests/testthat/test-conditions.R`
compares with design section 5. The oracle for each dialect is in design
section 10; `ZUSQL_SLOW_TESTS` and `ZUSQL_SKIP_HEAVY` are the planned
switches.

## Continuous integration

Calls `pedrobtz/r-actions`’ `r-cmd-check.yml` (with a Windows R-devel
runner row, `NOT_CRAN=true` so `tests/c` runs on every leg) and
`assurance.yml` (`ungated-jobs: fail`) at `@v1`, and `coverage.yml` and
`cran-release.yml` pinned to a commit (the write-token workflows, tag
`v1.55.0` in a comment), plus the r-lib `pkgdown.yaml`. From Stage 1,
also at `@v1`:

- `native-checks.yaml`: `sanitizers.yml` (with `NOT_CRAN=true`, so
  `tests/c` runs instrumented), `valgrind.yml`, `lto.yml`, `rchk.yml`,
  `analyzers.yml` (with `skip: src/vendor`: libpg_query is too large for
  `-fanalyzer`), `cran-special.yml`; weekly, Sunday 03:41 UTC.
- `gctorture.yaml`: `gctorture.yml`, daily 03:17 UTC.
- `vendor.yaml`: `vendor.yml` with `verify: tools/vendor/verify` and
  `must-update: src/vendor/PROVENANCE` (the PROVENANCE layout, not the
  `README` manifest); pull requests and weekly.
- `vendor-upstream.yaml`: `vendor-upstream.yml`, the weekly pin watch
  (D20), comparing libpg_query’s releases with PROVENANCE’s `Tag`.

Every PR-startable job carries the `ci.md` label guard. No
package-specific workflows. `.agents/assurance.md` lists the checks
still to wire (alloc-failure, mutation, fuzz). Which stages run `full`
is recorded in `.agents/roadmap.md`.

## Vendored native code

Pins, checksums and patches are in `src/vendor/PROVENANCE`, patches in
`tools/patches/<lib>/`, licences in `inst/COPYRIGHTS` (with a `cph`
entry each in `DESCRIPTION`). `tools/vendor/verify` re-derives each
tree.

- **libpg_query 18.1.0** (commit `c1546e7`), BSD-3-Clause, in
  `src/vendor/libpg_query/`, vendored whole (D2) with PostgreSQL 18.6
  (PostgreSQL licence), upb 36.2 (BSD-3-Clause), `utf8_range` 36.2 (MIT)
  and xxHash 0.8.0 (BSD-2-Clause). Never the C++ `pg_query.pb.*` (D19).
  Five patches, about 220 changed lines:
  1.  `0001-warnings-to-buffer`: `ereport(WARNING)` text to a per-thread
      buffer returned as `stderr_buffer` (upstream compiles its stderr
      pipe out and loses the text).
  2.  `0002-no-process-exit`: FATAL and PANIC take ERROR’s `siglongjmp`;
      no `exit`, `abort`, `stdout` or `stderr` linked.
  3.  `0003-cran-warnings`: no diagnostic pragmas and no warning R CMD
      check counts as significant (gcc 15, clang 23, `-Wall -pedantic`).
  4.  `0004-exit-reentrant`: `pg_query_exit()` safe with nothing parsed
      and re-entrant after (the unload/reload path); an upstream
      candidate.
  5.  `0005-mingw-printf-format`: `gnu_printf` format checks under MinGW
      gcc (PostgreSQL 18’s `PG_C_PRINTF_ATTRIBUTE`, upb’s `UPB_PRINTF`);
      the `pg_config.h` patch D18 allows once a Windows check fails.

  Upstream’s `-f`/`-W`/`-O` flags are not used (D18); `pg_config.h`’s
  32-bit block is left as it is on Win64 (D18).

Planned (design section 4): SQLite’s `parse.y` and `tokenize.c` through
Lemon, the ANTLR 4.13.2 C++ runtime with Spark 4.3.0’s and Delta’s
grammars, and DuckDB 2.0’s `inlined_grammar.gram`. Record each pin and
patch here as it is vendored.
