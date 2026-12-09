# CLAUDE.md

<!-- markdownlint-disable-next-line MD013 -->
This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Shared conventions

<!-- r-skills: shared-rules -->

The portfolio's shared rules (`workflow`, `r-package`, `ci`, `native-code`,
`correctness`, `assurance`) come from the
[r-skills](https://github.com/pedrobtz/r-skills) plugin's `rules/`, loaded at
session start because of the marker above. Never copy them here. Where this
file and a shared rule disagree, this file wins for this package. Cloud
sessions do not load the plugin and run without them.

## What this is

`zusql` parses SQL in four dialects, PostgreSQL, SQLite, Spark SQL and
DuckDB, each with its own engine's grammar, and returns the result to R as
data: statements, validity, tokens, parameters, a flat node table, the
relations and paths a query reads and writes, and fingerprints.
PostgreSQL adds libpg_query's fingerprints, deparsing, column references
and PL/pgSQL. Its callers are R code handling SQL it did not write;
`zuspark` and `zugodb` are the first. No `Imports`, no `LinkingTo`; C and
C++17 with four vendored grammars. It is not a database client, a dialect
guesser, a transpiler or a formatter, and it never approximates one
dialect's grammar with another's.

[`.agents/design.md`](.agents/design.md) is the specification, adopted
from RFC 0066, and it outranks this file. Its section 12 decisions (D1 to
D30) are cited by number throughout.

## Current state

Scaffolded 2026-12-09 with `create-pkg.sh`; no functionality yet. The
roadmap in `.agents/roadmap.md` takes it to v0.1.0.

## Versions and dependents

`v0.1.0` issue: created by `pkg-roadmap`. Sibling packages that will call
it (from R, no C API, D9): `zuspark` (Spark SQL split, kind, parameters,
tables) and `zugodb` (DuckDB pre-flight checks).

## Commands

Only the shared commands so far.

## Architecture

To be written as stages land; see design section 4. The scaffold set up
plain C through `usethis::use_c()` (`src/zusql.c`); C++17 arrives with the
ANTLR runtime for Spark.

## Invariants that are easy to break

Fixed by the design before any code exists:

- `dialect` has no default and no global option (D15). A default would
  silently parse one dialect's SQL with another's grammar.
- No fallback grammar and no partial tree (D7). A statement the dialect's
  grammar rejects is a `zusql_parse_error` naming the dialect; returning
  "something" turns a rejection into a wrong answer.
- `kind` in the node table keeps each grammar's own names and is never
  translated between dialects (D12).
- No R API is called inside a vendored parser. The glue catches
  libpg_query's longjmps and ANTLR's C++ exceptions at its boundary, and
  each native result sits in an external pointer with a finalizer while
  R vectors are allocated (design section 4). Otherwise an R allocation
  error leaks the result or unwinds through C++ frames.
- Only `R_init_zusql` is exported (`$(C_VISIBILITY)`,
  `$(CXX_VISIBILITY)`). Four parsers and PostgreSQL's global names
  (`palloc`) share one shared object.
- Positions are 1-based, inclusive character offsets into UTF-8,
  converted from byte offsets in C (D6), so `substr(x, start, end)` is the
  text.
- Generated parsers (Lemon, ANTLR) are generated on the maintainer's
  machine and committed (D16); installing needs a C and C++17 compiler
  only. DuckDB's grammar ships verbatim and loads at run time (D30).
- Any grammar re-pin is a minor version; patch versions never change a
  grammar (D20).

## Testing

`Rscript tools/ci-run-tests.R` runs the suite as CI does: installed
package, tests shuffled, the seed printed (`ZUSQL_TEST_SEED` replays an
order). Reproduce that before claiming green. Top-level objects shared by
tests go in `tests/testthat/helper-*.R`, not in a test file, which shuffling
reorders. Errors are raised only through `zusql_abort()` (`R/conditions.R`),
whose classes `tests/testthat/test-conditions.R` compares with design section
5. The oracle for each dialect is in design section 10; `ZUSQL_SLOW_TESTS`
and `ZUSQL_SKIP_HEAVY` are the planned switches.

## Continuous integration

Calls `pedrobtz/r-actions`' `r-cmd-check.yml` (with a Windows R-devel
runner row) and `assurance.yml` (`ungated-jobs: fail`) at `@v1`, and
`coverage.yml` and `cran-release.yml` pinned to a commit (the write-token
workflows, tag `v1.55.0` in a comment), plus the r-lib `pkgdown.yaml`.
`.agents/assurance.md` lists the checks later stages wire. No
package-specific workflows yet; the design plans a weekly one that watches
the four grammar pins (D20). Which stages run `full` is recorded in
`.agents/roadmap.md`.

## Vendored native code

Planned, none vendored yet (design section 4): libpg_query 18.1.0 (with
upb, `utf8_range`, xxHash), SQLite's `parse.y` and `tokenize.c` through
Lemon, the ANTLR 4.13.2 C++ runtime with Spark 4.3.0's and Delta's
grammars, and DuckDB 2.0's `inlined_grammar.gram`. Pins, checksums and
patches go in `src/vendor/PROVENANCE`, patches in `tools/patches/`,
licences in `inst/COPYRIGHTS`. Fill in the pinned versions and every
local patch as each is vendored.
