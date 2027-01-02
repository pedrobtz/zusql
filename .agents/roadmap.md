# zusql: roadmap

Status: draft 2026-12-09. Implements [design.md](design.md); the order of
work comes from the design's former §11, renumbered with a Package
identity stage first and the closing stages last.
Target: v0.1.0, the first CRAN release.
Tracking: [v0.1.0 (#1)](https://github.com/pedrobtz/zusql/issues/1), with one
sub-issue per stage.

PostgreSQL goes first because upstream supplies its oracles; SQLite, Spark
and DuckDB follow, each as a parser stage (`full`, new native code) and a
relations stage (`quick`). Every stage is one pull request. A stage that
needs a second one moves scope under [After 0.1.0](#after-010), not the
release.

## Stages

| Stage | Title | CI | Issue | Pull request | Done |
| --- | --- | --- | --- | --- | --- |
| 0 | [Package identity](#stage-0--package-identity) | quick | [#2](https://github.com/pedrobtz/zusql/issues/2) | [#21](https://github.com/pedrobtz/zusql/pull/21) | 2026-12-09 |
| 1 | [Vendoring libpg_query and Windows](#stage-1--vendoring-libpg_query-and-windows) | full | [#3](https://github.com/pedrobtz/zusql/issues/3) | [#23](https://github.com/pedrobtz/zusql/pull/23) | 2026-12-09 |
| 2 | [Shared layer and PostgreSQL tokens](#stage-2--shared-layer-and-postgresql-tokens) | quick | [#4](https://github.com/pedrobtz/zusql/issues/4) | [#25](https://github.com/pedrobtz/zusql/pull/25) | 2026-12-09 |
| 3 | [PostgreSQL parse and node table](#stage-3--postgresql-parse-and-node-table) | full | [#5](https://github.com/pedrobtz/zusql/issues/5) | | |
| 4 | [PostgreSQL fingerprints, deparse and PL/pgSQL](#stage-4--postgresql-fingerprints-deparse-and-plpgsql) | full | [#6](https://github.com/pedrobtz/zusql/issues/6) | | |
| 5 | [PostgreSQL relations and columns](#stage-5--postgresql-relations-and-columns) | quick | [#7](https://github.com/pedrobtz/zusql/issues/7) | | |
| 6 | [SQLite parser](#stage-6--sqlite-parser) | full | [#8](https://github.com/pedrobtz/zusql/issues/8) | | |
| 7 | [SQLite relations](#stage-7--sqlite-relations) | quick | [#9](https://github.com/pedrobtz/zusql/issues/9) | | |
| 8 | [Spark parser](#stage-8--spark-parser) | full | [#10](https://github.com/pedrobtz/zusql/issues/10) | | |
| 9 | [Delta grammar and Spark relations](#stage-9--delta-grammar-and-spark-relations) | quick | [#11](https://github.com/pedrobtz/zusql/issues/11) | | |
| 10 | [DuckDB engine](#stage-10--duckdb-engine) | full | [#12](https://github.com/pedrobtz/zusql/issues/12) | | |
| 11 | [DuckDB relations and quirks](#stage-11--duckdb-relations-and-quirks) | quick | [#13](https://github.com/pedrobtz/zusql/issues/13) | | |
| 12 | [Cross-dialect differential](#stage-12--cross-dialect-differential) | quick | [#14](https://github.com/pedrobtz/zusql/issues/14) | | |
| 13 | [Assurance](#stage-13--assurance) | quick | [#15](https://github.com/pedrobtz/zusql/issues/15) | | |
| 14 | [Full CI](#stage-14--full-ci) | full | [#16](https://github.com/pedrobtz/zusql/issues/16) | | |
| 15 | [v0.1.0 readiness](#stage-15--v010-readiness) | full | [#17](https://github.com/pedrobtz/zusql/issues/17) | | |
| 16 | [Review](#stage-16--review) | full | [#18](https://github.com/pedrobtz/zusql/issues/18) | | |

## Stage 0 — Package identity

**Issue.** [#2](https://github.com/pedrobtz/zusql/issues/2), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `quick`. No compiled code beyond the scaffold stub.

**Goal.** The package says what it is, CI runs the portfolio's callers
under the quick profile in under five minutes, and `.agents/assurance.md`
declares what the package must check.

**Work.**

- `DESCRIPTION`: real Title and Description, `Authors@R` with `cre`,
  `aut` and `cph`, and one `cph` entry per vendored copyright holder to
  come, as [§3](design.md#3-position-in-the-zu-family)'s family rules
  set: `Depends: R (>= 4.1)`, `Language: en-GB`, `Suggests` as the
  design's Packages line (`testthat (>= 3.2.0)`, `withr`, `zujson`,
  `RSQLite`), no `Imports` (D10). `inst/COPYRIGHTS` started.
- `R-CMD-check.yaml` with the Windows R-devel runner row and the label
  `if:` of the shared `ci.md` rules; `coverage.yaml` and
  `cran-release.yaml` pinned to a commit SHA with the tag in a comment;
  a weekly schedule slot of its own.
- `.agents/assurance.md` from `templates/assurance.md` with the kinds
  `compiled`, `untrusted-input`, `spec` and `emits` (no `lifecycle`:
  parses keep protobuf as a raw vector, never a pointer, D8), every check
  row `gap #<issue>` with the stage that closes it, and no Objects table.
  `assurance.yml` called with `ungated-jobs: fail`.
- The test runner CI uses: `tools/ci-run-tests.R`, shuffled, printing its
  seed, with coverage on.
- `zusql_error` and the condition constructor (`structure(class = ...)`,
  D10), so every later stage raises through one function.

**Tests.**

- Condition classes: `zusql_error` inherits from `error` and carries its
  fields, compared against the class vector [§5](design.md#5-public-r-api-proposed)
  lists, in `tests/testthat/test-conditions.R`.

**Exit criteria.**

- `R CMD check` passes on the quick r-actions profile, every check
  finished in under five minutes.
- `assurance.yml` green: the file parses and every gap names an open
  issue.
- `test-conditions.R` exists, compares against §5's classes, and was
  seen to fail before the constructor existed.

**Tuning, 2026-12-09.** The first quick run took 6 min 9 s on `clang23`,
5 min 11 s of it installing the Suggests from source on R-devel. The
`R-CMD-check` caller now sets `pre-install: Rscript tools/ci-binaries.R`,
which installs the Suggests as R-universe binaries, as the r-actions README
describes. `quick-containers` is unchanged.

**Design.** [§3](design.md#3-position-in-the-zu-family) (family rules),
[§5](design.md#5-public-r-api-proposed) (conditions).

## Stage 1 — Vendoring libpg_query and Windows

**Issue.** [#3](https://github.com/pedrobtz/zusql/issues/3), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full — first vendored library and first compiled code; CRAN's
containers, the sanitizers and Windows are where its warnings and exported
symbols show`.

**Goal.** libpg_query 18.1.0 builds inside `zusql` on every r-actions leg
with no compiled-code NOTE, and its own fixtures pass through a C test
binary that builds without R.

**Work.**

- The vendoring script, `src/vendor/libpg_query/`, `src/vendor/PROVENANCE`
  with pin and checksums, the two patches in `tools/patches/`
  ([§4.6](design.md#46-patches)), `Makevars` and `Makevars.win` with
  `$(C_VISIBILITY)` and no upstream `-f`/`-W`/`-O` flags (D18).
- `vendor.yml` and `vendor-upstream.yml` callers; the weekly pin watch
  (D20) starts with this pin.
- A development script that extracts libpg_query's `*_tests.c` cases and
  `plpgsql_samples` into committed fixtures, with the tag they came from.
- `tests/c/`: a C test binary over the vendored code and `zusql_`'s glue,
  built without R headers, running the extracted fixtures. It is what
  `mutation.yml` and the fuzz harnesses build on later.
- `zusql_info()` and `sql_dialects()` (PostgreSQL only so far).
- `R_unload_zusql` calling `pg_query_exit()`.
- Re-read `polyglotSQL`'s NEWS (D1) and record the result in the design.
- Sizes measured and recorded in [§4.5](design.md#45-size).

**Tests.**

- Upstream parse, scan and split fixtures: libpg_query's own expected
  outputs, in `tests/c/` and run by `tests/testthat/test-vendor.R`.
- Exported symbols: only `R_init_zusql` (`nm`), in `test-vendor.R`.
- Process side effects: no write to `stdout` or `stderr`, no `abort` or
  `exit` linked (`nm -u`), and file descriptors unchanged across a parse,
  in `test-vendor.R`.
- `zusql_info()`: the pins in `PROVENANCE`, in `test-info.R`.

**Exit criteria.**

- A full-profile r-actions run green on the pull request, Windows
  included; no compiled-code NOTE or flag WARNING on any leg.
- The upstream fixtures pass under ASan and UBSan without `-fwrapv` and
  `-fno-strict-aliasing`.
- `vendor.yml` green; `PROVENANCE` lists upstream plus exactly the two
  patches.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Deviation, 2026-12-09.** `PROVENANCE` lists five patches, not two
(about 220 changed lines, under §4.6's few hundred): the two planned, plus
`0003-cran-warnings` (R CMD check's significant warnings and upb's
diagnostic pragmas under gcc 15 and clang 23), `0004-exit-reentrant`
(`pg_query_exit()`, which `R_unload_zusql` calls, crashed with nothing
parsed and left freed memory for the next parse after a reload) and
`0005-mingw-printf-format` (D18's `pg_config.h` patch: the Windows check
failed on MinGW's `printf` format checks). The
exit criterion reads "upstream plus exactly the listed patches";
`tools/vendor/verify` checks that. Recorded in design §4.6 ("As
vendored"), D2 and D18.

**Design.** [§4.1](design.md#41-postgresql-libpg_query),
[§4.5](design.md#45-size), [§4.6](design.md#46-patches), D1, D2, D18, D19.

## Stage 2 — Shared layer and PostgreSQL tokens

**Issue.** [#4](https://github.com/pedrobtz/zusql/issues/4), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `quick`. Stage 3 is `full` and builds directly on this glue.

**Goal.** The `dialect` argument and the conditions work, and the
token-level functions answer for PostgreSQL.

**Work.**

- `dialect` checking and `zusql_dialect_error` (D15): no default, no
  option.
- `zusql_common.c`: byte to 1-based character offsets (D6), token arrays
  to data frames, invalid UTF-8 as `zusql_encoding_error`.
- `sql_tokens()`, `sql_split()`, `sql_valid()`, `sql_statements()`,
  `sql_parameters()`, `sql_limits(max_bytes = )`.
- The lean-linq corpus (D31): a development script that copies
  `postgres.golden` and `sqlite.golden` at a pinned commit into
  `tests/testthat/fixtures/lean-linq/`, applying lean-linq's own `:name`
  to `$k` rewrite to the PostgreSQL cases, and records the commit.
- `alloc-failure.yml` and `mutation.yml` (on a schedule, building
  `tests/c/`) wired.

**Tests.**

- `sql_tokens()`: libpg_query's `scan` fixtures, in `test-tokens.R`.
- `sql_split()`: libpg_query's `split` fixtures, including scanner-only
  splitting of invalid input, in `test-split.R`.
- Positions: `substr(x, start, end)` equals the token text on non-ASCII
  input, in `test-positions.R`.
- Invalid UTF-8: `zusql_encoding_error`, in `test-positions.R`.
- `max_bytes`: input at `limit - 1`, `limit` and `limit + 1` bytes, in
  `test-limits.R`.
- `dialect`: missing, unknown and vector values each raise
  `zusql_dialect_error`, in `test-dialect.R`.
- lean-linq PostgreSQL cases: each is valid, and `sql_parameters()`
  finds `$1` to `$n` for its n bindings, in `test-lean-linq.R`.
- `sql_parameters()`: the `$n` placeholders PostgreSQL's scanner reports,
  in `test-parameters.R`.

**Exit criteria.**

- `R CMD check` passes on the quick profile.
- Every Tests line exists, uses its oracle, and was seen to fail.
- `alloc-failure.yml` and `mutation.yml` run once by dispatch; their
  rows in `.agents/assurance.md` filled.
- The `max_bytes` row added to the Limits table.

**Deviations, 2026-12-09.**

- `zusql_warning` from the stderr patch, listed under Stage 3, came here:
  `sql_statements()`, `sql_valid()` and `sql_split()` already run the
  parser that issues PostgreSQL's WARNINGs, and dropping them would have
  been silent. Stage 3 keeps `line` and `column` on `zusql_parse_error`
  and `zusql_depth_error`.
- Stage 3's CI line calls its results "the first native results held in
  external pointers"; this stage's `.Call` already holds its result rows
  (`zusql_result`) in an external pointer with a finalizer while it
  builds R vectors. The tier stays `quick`, since Stage 3 is `full` and
  builds on it, and a step-100 gctorture run was dispatched on this
  stage's branch.
- Every function takes `limits = sql_limits()` (design D32): §5 named
  `sql_limits()` but not how a call receives it.
- Not in the Tests list, added: `tests/c/test_glue.c` (run by
  `test-vendor.R`), the C tests of `zusql_common.c` and `zusql_pg.c` that
  `mutation.yml` mutates against; `test-statements.R` (kinds against
  `parse` fixtures' JSON, `is_query`, `sql_valid()`, warnings).
- Recorded in design §4 ("As built from Stage 2"), §5 and §8.2 ("As
  built"), D31 (#24, folded into this stage) and D32.
- alloc-failure's first dispatch found 13 crashes inside libpg_query's
  wrappers. They come from unchecked `malloc`, and from errors raised
  outside a `PG_TRY` in `pg_query_init()` and
  `pg_query_enter_memory_context()`. The fix is a vendored patch, which
  the design does not settle, so it is left open as
  [#26](https://github.com/pedrobtz/zusql/issues/26). The stage's exit
  criterion asks for the run, and it was made; its result is not clean.
  zusql's own two faults from that run are fixed here: the R relay's
  regular expression, and a lost warning buffer.

**Design.** [§5](design.md#5-public-r-api-proposed),
[§8.2](design.md#82-statements-tokens-parameters-and-splitting), D6, D15.

## Stage 3 — PostgreSQL parse and node table

**Issue.** [#5](https://github.com/pedrobtz/zusql/issues/5), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full — the C JSON walker is zusql's own memory-safety surface,
and the first native results held in external pointers while R vectors
are allocated`.

**Goal.** `sql_parse(x, "postgres")` returns statements and the node
table for the whole regression corpus, and fails cleanly on hostile
input.

**Work.**

- The C JSON walker over libpg_query's output (D3), with an explicit
  stack and the `max_nodes` limit; external pointer and finalizer
  ownership of the native result.
- `sql_parse()` with `tree = "table"`, `"json"` and `"list"`; protobuf
  and input kept as attributes (D8).
- `zusql_parse_error` with `dialect`, `position`, `line`, `column`;
  `zusql_depth_error`; `zusql_warning` from the stderr patch (relayed
  since Stage 2, see its deviations; `sql_parse()` relays it the same
  way).
- `fuzz.yml` with a parser harness over the glue (seeded from the
  fixtures and corpus) and upstream's `fuzz_parser.c`, with a
  `reach-floor`.
- The `ZUSQL_SLOW_TESTS` job reading the regression corpus from the
  pinned tag.
- Patch 6 (`0006-alloc-failure`) extended to the allocations of
  `pg_query_parse()` and its protobuf form, their sources (upb's too) in
  `tests/c/GNUmakefile`'s `ALLOC_SOURCES`, and the new calls in
  `tests/c/test_alloc.c` and `tools/alloc-exercise.R` (§4.6, added
  2026-12-09 by #26).

**Tests.**

- Accept or reject: libpg_query's `parse` fixtures, in `test-parse-postgres.R`.
- Node table: rebuilt as lists, it equals `zujson::json_parse()` of the
  same JSON, within `zujson`'s depth limit, in `test-nodes.R`.
- Tree invariants: preorder ids, `parent` and `subtree_end` consistent
  over the corpus, in `test-nodes.R`.
- Parse errors: positions, line and column against the fixtures'
  expected error positions, in `test-parse-postgres.R`.
- Depth: 100,000-deep `%` and `UNION` chains and nested parentheses give
  `zusql_depth_error`, in `test-hostile.R` (`ZUSQL_SKIP_HEAVY`).
- `max_nodes`: inputs producing `limit - 1`, `limit` and `limit + 1` rows,
  in `test-limits.R`.
- Mid-input failure: a valid statement before an invalid one leaves no
  partial result (D7), in `test-parse-postgres.R`.

**Exit criteria.**

- A full-profile run green on the pull request and a dispatched step-100
  gctorture run green on its last commit.
- The corpus parses in the `ZUSQL_SLOW_TESTS` job.
- `fuzz.yml` green with its `reach-floor`; the Boundaries rows for the
  PostgreSQL parser and node table, and the `max_nodes` Limits row,
  filled.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§4.1](design.md#41-postgresql-libpg_query),
[§4.6](design.md#46-patches), [§6](design.md#6-the-node-table), D3, D4,
D7, D8.

## Stage 4 — PostgreSQL fingerprints, deparse and PL/pgSQL

**Issue.** [#6](https://github.com/pedrobtz/zusql/issues/6), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full — sql_deparse() decodes protobuf bytes it did not produce,
a decoder of untrusted input`. (The design's former §11 had this stage
`quick`.)

**Goal.** Fingerprints, normalisation, deparsing and PL/pgSQL match
libpg_query at the pinned tag.

**Work.**

- `sql_fingerprint()` with `mode = "pg18"`, `"pg17"`, `full_relname`.
- `sql_normalize()` with `utility`.
- `sql_deparse()` with `pretty` and `comments`, from a parse or a raw
  vector.
- `sql_plpgsql()`.
- Fuzz harnesses for `fuzz_protobuf.c` and `fuzz_plpgsql.c`.
- Patch 6 and `tests/c/test_alloc.c` extended to the fingerprint,
  normalize, deparse and PL/pgSQL wrappers (§4.6, added 2026-12-09 by
  #26).

**Tests.**

- Fingerprints: libpg_query's `fingerprint` and `fingerprint_opts`
  fixtures, in `test-fingerprint.R`.
- Normalisation: the `normalize` and `normalize_utility` fixtures, and
  `sql_valid(sql_normalize(x))` over the corpus, in `test-normalize.R`.
- Deparse: `parse(deparse(parse(s))) == parse(s)` without locations over
  the corpus (upstream's `test/deparse.c` rule), and the `deparse`
  fixtures, in `test-deparse.R`.
- Untrusted protobuf: truncated and bit-flipped bytes give
  `zusql_deparse_error`, in `test-hostile.R`.
- A non-PostgreSQL parse to `sql_deparse()`: `zusql_dialect_error`, in
  `test-dialect.R`.
- PL/pgSQL: `plpgsql_samples` expected JSON, in `test-plpgsql.R`.
- `saveRDS()` round trip of a parse still deparses (D8), in
  `test-deparse.R`.

**Exit criteria.**

- A full-profile run green on the pull request.
- The corpus round-trips in the `ZUSQL_SLOW_TESTS` job.
- Boundaries rows for deparse (round trip), normalisation (`emits`) and
  protobuf decoding filled.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§8.1](design.md#81-fingerprints-and-normalisation),
[§9.2](design.md#92-deparsing), [§9.3](design.md#93-plpgsql), D8, D21.

## Stage 5 — PostgreSQL relations and columns

**Issue.** [#7](https://github.com/pedrobtz/zusql/issues/7), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `quick`. R logic over the summary and node table built earlier.

**Goal.** `sql_tables()` and `sql_columns()` report what a PostgreSQL
query reads and writes, and the token fingerprint exists for every later
dialect.

**Work.**

- `sql_tables()` on `pg_query_summary()` (D5), with `functions`, `ctes`,
  `errors = "collect"`, paths from table functions.
- `sql_columns()`.
- `sql_fingerprint(mode = "tokens")` and the shared token normalisation.
- Patch 6 and `tests/c/test_alloc.c` extended to `pg_query_summary()`
  (§4.6, added 2026-12-09 by #26).

**Tests.**

- Relations and contexts: libpg_query's `summary_tests.c` cases, CTE
  shadowing included, in `test-tables.R`.
- Column scoping: a hand-labelled corpus of subqueries, joins, `USING`
  and `LATERAL`, in `test-columns.R`.
- `quak` table functions (`delta_scan`, `read_parquet`) report their
  paths, in `test-tables.R`.
- Token fingerprints: queries differing only in constants, layout and
  case match; differing in structure do not, in `test-fingerprint.R`.

**Exit criteria.**

- `R CMD check` passes on the quick profile.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§7](design.md#7-relations-and-columns),
[§8.1](design.md#81-fingerprints-and-normalisation), D5, D20, D22.

## Stage 6 — SQLite parser

**Issue.** [#8](https://github.com/pedrobtz/zusql/issues/8), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full — new native code: the Lemon-generated parser and SQLite's
tokenizer, a parser of untrusted input`.

**Goal.** Every shared function answers for `dialect = "sqlite"`, and
`RSQLite` agrees on accept or reject.

**Work.**

- The Lemon development script and the committed `sqlite_parse.c` (D16),
  the copied tokenizer, the generic node builder, `update_delete_limit`
  (D27), `src/vendor/sqlite/` in `PROVENANCE`.
- The SQLite glue to the shared intermediate form; tokens, split,
  parameters, node table, normalisation.
- A SQLite fuzz harness.

**Tests.**

- Accept or reject: `RSQLite` preparing each corpus statement on an empty
  database (SQLite's TCL tests and sqllogictest), skipped when `RSQLite`
  is absent or bundles another release (D14), in `test-parse-sqlite.R`.
- `update_delete_limit`: off raises SQLite's own error, on parses, in
  `test-parse-sqlite.R`.
- Parameters `?`, `?1`, `:name`, `@name`, `$name`, in `test-parameters.R`.
- lean-linq SQLite cases (D31): each parses, and `sql_parameters()` finds
  exactly the golden's names, in `test-lean-linq.R`.
- Normalisation writes `?n` and stays valid, in `test-normalize.R`.
- Regeneration: `sqlite_parse.c` regenerates byte for byte from its pin,
  in a development job.

**Exit criteria.**

- A full-profile run green on the pull request.
- Boundaries row for the SQLite parser filled; the fuzz harness has a
  `reach-floor`.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§4.2](design.md#42-sqlite-lemon-over-parsey),
[§9.1](design.md#91-per-dialect-rules), D14, D16, D27.

## Stage 7 — SQLite relations

**Issue.** [#9](https://github.com/pedrobtz/zusql/issues/9), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `quick`. An R-side walker over the node table.

**Goal.** `sql_tables(x, "sqlite")` reports relations with their contexts.

**Work.**

- The `sql_tables()` walker over Lemon's nonterminals (`fullname`).

**Tests.**

- Relations and contexts: a hand-labelled SQLite corpus, in
  `test-tables.R`.
- CTE names are not relations, in `test-tables.R`.

**Exit criteria.**

- `R CMD check` passes on the quick profile.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§7.1](design.md#71-sql_tables), D5.

## Stage 8 — Spark parser

**Issue.** [#10](https://github.com/pedrobtz/zusql/issues/10), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full — the ANTLR C++ runtime is vendored and patched, and C++
exceptions must never reach R`.

**Goal.** `dialect = "spark"` parses Spark 4.3.0 SQL with Spark's own
grammar and agrees with Spark's oracles.

**Work.**

- The ANTLR 4.13.2 runtime with its patches, the generated Spark parser
  and lexer (D16), the ported predicates and `spark` settings (D25),
  `UpperCaseCharStream`, SLL-then-LL, bail-out error handling,
  `#failNativeCommand` mapping and `zusql_databricks_error` (D26).
- `Makevars` with `$(CXX_VISIBILITY)`, C++17.
- A Spark fuzz harness.

**Tests.**

- Accept or reject: Spark 4.3.0's `sql-tests` with their golden files,
  and committed `zuspark` results with the server version, in
  `test-parse-spark.R`.
- Backward claim (D17): every input 3.5.x's `sql-tests` parsed still
  parses, in `test-parse-spark.R`.
- Settings: `enforce_reserved_keywords` and `double_quoted_identifiers`
  each change the cases Spark's own tests give, in `test-parse-spark.R`.
- Databricks openings (`COPY INTO`) raise `zusql_databricks_error`; `GRANT`
  raises `zusql_parse_error`, in `test-parse-spark.R`.
- No C++ exception reaches R: hostile input under the harness, in
  `test-hostile.R`.
- Regeneration from the pinned `.g4` files, in a development job.

**Exit criteria.**

- A full-profile run green on the pull request.
- Sizes re-measured in [§4.5](design.md#45-size).
- Boundaries row for the Spark parser filled; the harness has a
  `reach-floor`.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§4.3](design.md#43-spark-antlr4-c-over-sparks-grammar),
[§9.1](design.md#91-per-dialect-rules), D16, D17, D24, D25, D26.

## Stage 9 — Delta grammar and Spark relations

**Issue.** [#11](https://github.com/pedrobtz/zusql/issues/11), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `quick`. Generated by the same route as Stage 8, which proved it
under the full set.

**Goal.** Delta commands parse, and `sql_tables(x, "spark")` reports
tables and backtick paths.

**Work.**

- Delta's `DeltaSqlBase.g4` generated and tried first.
- The `sql_tables()` walker over Spark's rule names, with
  `` delta.`abfss://...` `` and `` parquet.`/path` `` as paths.

**Tests.**

- Delta: `VACUUM`, `OPTIMIZE`, `DESCRIBE HISTORY`, `RESTORE` from Delta's
  own tests parse, in `test-parse-spark.R`.
- Relations read: Spark's analyzer plans in the `sql-tests` golden files,
  in `test-tables.R`.

**Exit criteria.**

- `R CMD check` passes on the quick profile.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§4.3](design.md#43-spark-antlr4-c-over-sparks-grammar),
[§7.1](design.md#71-sql_tables).

## Stage 10 — DuckDB engine

**Issue.** [#12](https://github.com/pedrobtz/zusql/issues/12), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full — a new parsing engine in C (tokenizer, packrat
interpreter, grammar loader), a parser of untrusted input`.

**Goal.** `dialect = "duckdb"` runs DuckDB 2.0's grammar on `zusql`'s own
engine and agrees with DuckDB's markers.

**Work.**

- `zusql_peg.c` and `zusql_peg.h`: the tokenizer, built-in matchers,
  `List` and `Parens` macros, memoisation, the run-time grammar loader
  with its cache (D13, D30); the grammar vendored verbatim with its
  checksum.
- The DuckDB glue to the shared form.
- A DuckDB fuzz harness, and the engine in `tests/c/`.

**Tests.**

- Accept or reject: DuckDB's `test/sql` markers (`statement ok`, `query`,
  `statement error` with "Parser Error") and committed DuckDB CLI results,
  in `test-parse-duckdb.R` (`ZUSQL_SLOW_TESTS` for the full corpus).
- Memoisation: nested parentheses scale linearly, in `test-hostile.R`.
- Grammar checksum matches `PROVENANCE`, in `test-vendor.R`.
- The one-time grammar load cost, measured and recorded in the design.

**Exit criteria.**

- A full-profile run green on the pull request.
- Boundaries row for the DuckDB parser filled; the harness has a
  `reach-floor`.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§4.4](design.md#44-duckdb-a-private-engine-over-duckdb-20s-grammar),
D13, D28, D30.

## Stage 11 — DuckDB relations and quirks

**Issue.** [#13](https://github.com/pedrobtz/zusql/issues/13), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `quick`. A walker and tests over the engine Stage 10 checked.

**Goal.** `sql_tables(x, "duckdb")` reports tables and paths, and each
reproduced DuckDB quirk has a test.

**Work.**

- The `sql_tables()` walker over `TableRef`, with `FROM 'x.parquet'` and
  `delta_scan('abfss://...')` as paths.
- The quirk tests (negative lookahead ignored, and the others found in
  Stage 10).

**Tests.**

- Relations: committed `json_serialize_sql` trees, in `test-tables.R`.
- `quak` forms report their paths, in `test-tables.R`.
- Each quirk: DuckDB's own result for the input, in `test-parse-duckdb.R`.

**Exit criteria.**

- `R CMD check` passes on the quick profile.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§7.1](design.md#71-sql_tables),
[§4.4](design.md#44-duckdb-a-private-engine-over-duckdb-20s-grammar).

## Stage 12 — Cross-dialect differential

**Issue.** [#14](https://github.com/pedrobtz/zusql/issues/14), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `quick`. Tests and documentation over finished parsers.

**Goal.** The four dialects agree where they should, and the README and
Get started show measured behaviour.

**Work.**

- The cross-dialect differential.
- §9.1's statement table measured against the four dialects for the
  README.
- The Get started vignette evaluated (`eval = TRUE`), its output checked.

**Tests.**

- Portable statements give the same `sql_tables()`, `sql_split()` and
  `sql_parameters()` rows in all four dialects where all accept them, in
  `test-differential.R`.
- lean-linq cases (D31): each case's PostgreSQL and SQLite forms give the
  same `sql_tables()` rows, in `test-differential.R`.

**Exit criteria.**

- `R CMD check` passes on the quick profile, vignette evaluated.
- Every Tests line exists, uses its oracle, and was seen to fail.

**Design.** [§9.1](design.md#91-per-dialect-rules),
[§10](design.md#10-testing-and-validation).

## Stage 13 — Assurance

**Issue.** [#15](https://github.com/pedrobtz/zusql/issues/15), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `quick`. It reads checks already wired.

**Goal.** `.agents/assurance.md` is complete for `compiled`,
`untrusted-input`, `spec` and `emits`.

**Work.**

- Every required check wired: `alloc-failure`, `mutation` on a schedule,
  `fuzz` with a `reach-floor` per harness.
- Every row of `.agents/assurance.md` filled.
- Mutation survivors and the fuzz-reach and native-coverage gap lists
  read; those missing oracles filed as issues.

**Exit criteria.**

- `assurance.yml` green.
- Every remaining `gap #<issue>` closed or moved under
  [After 0.1.0](#after-010) with a reason.

**Design.** [§10](design.md#10-testing-and-validation).

## Stage 14 — Full CI

**Issue.** [#16](https://github.com/pedrobtz/zusql/issues/16), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full`. Always.

**Goal.** The default branch's code passes the whole r-actions set.

**Work.**

- Run the full profile (`full-ci`) and fix everything it finds:
  valgrind, ASan, every platform leg, `nosuggests` (without `zujson` and
  `RSQLite`), `nold`, cran-special.
- Dispatch gctorture at step 100 on the branch and fix what it finds,
  with any open `gctorture` issue.

**Exit criteria.**

- A full-profile run green on the pull request, a dispatched one green on
  the merge commit, and a dispatched step-100 gctorture run green on the
  pull request's last commit.

**Design.** [§13](design.md#13-acceptance-criteria-for-v010).

## Stage 15 — v0.1.0 readiness

**Issue.** [#17](https://github.com/pedrobtz/zusql/issues/17), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full`. Always.

**Goal.** The package is versioned and documented for submission.

**Work.**

- `Version: 0.1.0` and the matching `NEWS.md` heading.
- `cran-comments.md` listing the r-actions legs as test environments and
  explaining the installed-size NOTE as compiled code in `libs` (D19).
- `inst/COPYRIGHTS` complete for every vendored part.
- `urlchecker::url_check()` and `spelling::spell_check_package()` clean.

**Exit criteria.**

- A full-profile r-actions run green on the merge commit.

**Design.** [§13](design.md#13-acceptance-criteria-for-v010), D19.

## Stage 16 — Review

**Issue.** [#18](https://github.com/pedrobtz/zusql/issues/18), sub-issue of
[v0.1.0](https://github.com/pedrobtz/zusql/issues/1).

**CI.** `full`. Always.

**Goal.** The release candidate has passed a critical review and a CRAN
review.

**Work.**

1. `pkg-critical-review`: blocking and required findings become
   sub-issues of this stage's issue, fixed together in one pull request
   that closes each of them.
2. `pkg-cran-review`, after those fixes; every FAIL and WARN resolved.

**Exit criteria.**

- Every blocking and required review issue closed.
- The `pkg-cran-review` table clean.
- `NEWS.md` reflects any user-visible fix.
- A full-profile run green on the default branch, whose head becomes the
  release commit.

**Design.** [§13](design.md#13-acceptance-criteria-for-v010).

## After 0.1.0

- [§2](design.md#2-scope): deparsing edited trees through `zuproto`
  (v0.2.0, D21).
- [§2](design.md#2-scope): output-column lineage, and `sql_columns()` in
  the other dialects; each needs its own walker and oracle.
- [§2](design.md#2-scope): a C API (D9); no consumer needs one yet.
- [§2](design.md#2-scope): PostgreSQL 19, with libpg_query's next major
  (D20).

## Blocking open questions

None. The design's fourteen questions were settled on 2026-12-09
([§14](design.md#14-questions-settled-on-2026-12-09)), and
[§10](design.md#10-testing-and-validation) names the oracle for every
dialect.
