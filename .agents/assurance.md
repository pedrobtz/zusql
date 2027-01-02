# Assurance

How this package meets the shared `assurance.md` rules. CI checks this
file (r-actions `assurance.yml`), so keep the headings and table
columns as they are.

- **Statuses:** a cell is a fact, `gap #<issue>` or `n/a: <reason>`.
- **Kinds:** `lifecycle` is not declared: a parse keeps its protobuf as a
  raw vector, never a pointer (design D8), so no object outlives its call
  and there is no Objects table.
- **Gaps:** every `gap` names the stage issue that closes it; the stage
  table in `.agents/roadmap.md` maps issues to stages.

## Kinds

`compiled` `untrusted-input` `spec` `emits`

## Required checks

`Where` names the workflow file under `.github/workflows/` that runs the
check. Add `(own)` when that workflow is the package's own rather than a
call to r-actions.

| Check         | Status | Where              |
| ------------- | ------ | ------------------ |
| sanitizers    | done   | native-checks.yaml |
| valgrind      | done   | native-checks.yaml |
| rchk          | done   | native-checks.yaml |
| gctorture     | done   | gctorture.yaml     |
| analyzers     | done   | native-checks.yaml |
| alloc-failure | done   | alloc-failure.yaml |
| mutation      | done   | mutation.yaml      |
| fuzz          | gap #5 |                    |
| fuzz-reach    | gap #5 |                    |

`analyzers` analyses zusql's own C (`src/*.c`); `src/vendor` compiles
without `-fanalyzer` (its `skip` input), since gcc ran out of memory on
libpg_query's protobuf output file and the whole of PostgreSQL's parser
would not fit the job's time.

The sanitizer legs also build and run `tests/c` (libpg_query's own parse,
scan and split fixtures, with no R in the binary) under R's instrumented
flags, through `tests/testthat/test-vendor.R` with `NOT_CRAN=true`.

`alloc-failure` fails each allocation of `tools/alloc-exercise.R` in
turn: every Stage 2 function over PostgreSQL, so libpg_query's scanner,
raw parser and scanner split and zusql's own row tables. A call that
ends in zusql's "zusql: out of memory." is retried once and must give
the right result; `target-pattern` counts those runs ("ZUSQL_ENOMEM,
retried"). Its first dispatch (2026-12-09) found two faults in zusql,
both fixed in Stage 2: the warning relay's regular expression (R's TRE
crashes when its own allocation fails), and a lost `stderr_buffer` read
as "no warnings". It also found 13 crashes inside libpg_query's
wrappers, with unchecked `malloc` and an error raised with no handler
(#26). Patch 6 (`0006-alloc-failure`, design section 4.6) fixes them.

`tests/c/test_alloc.c` carries the same check into every leg that runs
`tests/c`, the sanitizer legs included. It fails each allocation of the
calls zusql makes in libpg_query and in its own layer, alone and with
every later one, against a run with none failed. Before patch 6 its
sweep, run with each failure in a child process (`--fork`), crashed on
15 of 110 single failures and 57 of 110 runs failing everything from
one allocation on; after it, none. It takes about 5 seconds at `-O2`
and 16 under ASan. Only the wrappers zusql calls are swept; the stage
that first calls another extends patch 6 and the sweep (design section
4.6).

`mutation` mutates `src/zusql_common.c` and `src/zusql_pg.c`, zusql's C
that needs no R, against `tests/c/test_glue.c`. `src/zusql.c`, the
`.Call` layer, is checked by the R suite only. No test there reaches the
rollbacks in `zusql_pg.c` that only a failed allocation reaches
(`alloc-failure` and `tests/c/test_alloc.c` run them, outside the
mutation build). These are the token rows, the scanner split's rows, and
the lines of one warning buffer.

The first dispatch (2026-12-09, on `7b5ce51`) killed 99 of 107 mutants.
All 8 survivors were read:

- Six are equivalent:
  - `cls <= NONE` to `<`, since `class_names[0]` is NULL;
  - the two overflow comparisons in `grow()`, where `new_cap == *cap`
    cannot happen and `new_cap == SIZE_MAX / size` fails in `realloc`;
  - `i < len` to `<=` in the UTF-8 validator, which only reads the NUL
    every R string ends with;
  - `byte < c->byte` to `<=` in the cursor, which recounts the same
    characters;
  - `cursorpos > 0` to `>=`, which gives 0 either way.
- Two are visible to a sanitizer only:
  - `cls >= N_CLASSES` to `>`, an out-of-bounds read of
    `class_names[N]`, which `test_glue.c` asks for and which happens to
    read NULL;
  - `i++` to `i--` in `zusql_result_free()`, which leaks every warning
    but the first.

  The sanitizer legs run `tests/c` under ASan.

The pull request's run on `4b7e364`, after the warning lines moved into
C, killed 123 of 134 mutants. The same eight survived, and three new
ones were read:

- `n + 1` to `n - 1` in `copy_bytes()`, a two-byte heap overflow that
  only ASan sees;
- `i < len` to `<=` in `pg_level_prefix()`, which is equivalent because
  `line[len]` is the line's `\n` or the buffer's NUL;
- `<= 'Z'` to `< 'Z'` in the same function, killed since by the `AZ:`
  line in `test_glue.c`.

## Boundaries

One row per boundary the package crosses. An oracle knows the answer:

- a conformance suite or test vectors;
- a reference implementation;
- a round trip;
- equivalent inputs compared;
- the bytes the other side received.

"No crash" is not an oracle. Each row names the oracle design section 10
gives it; `Carried by` is `gap #<issue>` until the stage named there adds
the test.

<!-- markdownlint-disable MD013 -->
| Boundary                         | Oracle                                                                   | Carried by |
| -------------------------------- | ------------------------------------------------------------------------ | ---------- |
| UTF-8 input and character offsets | R's `validUTF8()` over boundary and seeded inputs; an independent decoder over every sequence of up to three bytes | `test-positions.R`, `tests/c/test_glue.c` |
| PostgreSQL scanner (tokens, parameters) | libpg_query's `scan` cases; PostgreSQL's lexical documentation for classes | `test-tokens.R`, `test-parameters.R`, `tests/c/test_glue.c` |
| PostgreSQL statements and split  | libpg_query's `split`, `parse` and `parse_errors` cases; `pg_query_is_utility_stmt()` | `test-split.R`, `test-statements.R`, `tests/c/test_glue.c` |
| lean-linq corpus (PostgreSQL)    | lean-linq's goldens, run against a real server; round trip of the `:name` rewrite | `test-lean-linq.R` |
| PostgreSQL parser and node table | libpg_query's own `*_tests.c` cases and `summary_tests.c`                | gap #5     |
| protobuf decoding (deparse)      | libpg_query's `deparse` cases, and `parse(deparse(parse(s))) == parse(s)` | gap #6     |
| normalisation output (`emits`)   | libpg_query's `normalize` and `fingerprint` cases                        | gap #6     |
| SQLite parser                    | `RSQLite` preparing the same statement on an empty database              | gap #8     |
| Spark parser                     | Spark's `sql-tests` golden files and committed `zuspark` results         | gap #10    |
| DuckDB parser                    | DuckDB's `test/sql` markers and committed DuckDB CLI results             | gap #12    |
<!-- markdownlint-enable MD013 -->

## Limits

One row per limit the package enforces. "Straddled by" is the test of
`limit - 1`, `limit` and `limit + 1` on every path that reaches it.

| Limit       | Unit            | Straddled by |
| ----------- | --------------- | ------------ |
| `max_bytes` | input bytes     | `test-limits.R`, every function; `tests/c/test_glue.c` |
| `max_nodes` | parse-tree nodes | gap #5       |
