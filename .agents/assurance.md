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
| alloc-failure | gap #4 |                    |
| mutation      | gap #4 |                    |
| fuzz          | gap #5 |                    |
| fuzz-reach    | gap #5 |                    |

`analyzers` analyses zusql's own C (`src/*.c`); `src/vendor` compiles
without `-fanalyzer` (its `skip` input), since gcc ran out of memory on
libpg_query's protobuf output file and the whole of PostgreSQL's parser
would not fit the job's time.

The sanitizer legs also build and run `tests/c` (libpg_query's own parse,
scan and split fixtures, with no R in the binary) under R's instrumented
flags, through `tests/testthat/test-vendor.R` with `NOT_CRAN=true`.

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
| `max_bytes` | input bytes     | gap #4       |
| `max_nodes` | parse-tree nodes | gap #5       |
