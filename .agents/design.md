# RFC 0066: `zusql`, SQL parsing in PostgreSQL, SQLite, Spark and DuckDB

Adopted from
[RFC 0066](https://github.com/pedrobtz/packages/blob/a31be51cf537f703cb3f26df74714b3e63162110/rfcs/not-started/0066-zusql-sql-parsing-in-four-dialects.md)
on 2026-12-09. This file is the single source of truth for the design;
the RFC is now a pointer here.

- **Status:** Proposed. Merging this file adopts the design as the starting
  point for the package's own `.agents/design.md`; each decision in
  section 12 stays the maintainer's until the package repository records
  it. Revised on 2026-12-09 from a PostgreSQL-only design to four
  dialects, each parsed by its engine's own grammar. The same day the
  fourteen open questions were settled on experts' recommendations, as
  D18 to D30 (§14). D13, which runs DuckDB's grammar on a parsing engine
  private to `zusql` rather than on `zupeg` (RFC 0039), is the one most
  worth a second look.
- **Date:** 2026-11-02; revised 2026-12-09.
- **Packages:** `zusql` (not yet created; crandb returns `not_found` and
  there is no `pedrobtz/zusql` repository, both checked on 2026-11-02).
  No `Imports`, no `LinkingTo`. `Suggests: testthat (>= 3.2.0), withr,
  zujson (>= 0.1.0), RSQLite`. C and C++17. Vendors:
  - libpg_query 18.1.0 (BSD-3-Clause), carrying the PostgreSQL 18.6
    parser (PostgreSQL licence), upb v36.2 (BSD-3-Clause), `utf8_range`
    (MIT) and xxHash (BSD-2-Clause);
  - SQLite's `parse.y` and `tokenize.c` (public domain), as a parser
    generated with SQLite's Lemon;
  - the ANTLR 4.13.2 C++ runtime (BSD-3-Clause), with C++ parsers
    generated from Spark 4.3.0's `SqlBaseLexer.g4` and
    `SqlBaseParser.g4` and Delta's `DeltaSqlBase.g4` (Apache-2.0);
  - DuckDB 2.0's `inlined_grammar.gram` (MIT), verbatim, loaded at run
    time by `zusql`'s own engine (D30).

  MIT for `zusql`'s own code; every vendored licence and NOTICE goes in
  `inst/COPYRIGHTS`.
- **Source:** libpg_query at tag `18.1.0` through `gh api` (README,
  `pg_query.h`, CHANGELOG, Makefiles, CI workflow, the `src/` and
  `test/` files named below, and the recursive tree for sizes); the
  `openlineage`, `quak`, `zujson`, `zuhtml`, `zuproto`, `zuspark` and
  `zugodb` repositories; the libraries of §1.3; crandb and
  `tools::CRAN_package_db()`. The 2026-12-09 revision adds DuckDB at
  `v1.5.6`, `v2.0.0` and `v2.0.1`, Spark's and Delta's grammars, SQLite's
  `parse.y` and `tokenize.c`, and two local measurements: Meta's `axiom`
  Spark parser built against the ANTLR 4.13.2 runtime, and DuckDB 2.0.1's
  grammar loaded into cpp-peglib (§4.4). Nothing of `zusql` has been
  built.

## 1. What zusql is

`zusql` parses SQL in four dialects, PostgreSQL, SQLite, Spark SQL and
DuckDB, each with the grammar its own engine uses, and gives R the result
as data. Every dialect returns statement boundaries, validity, tokens,
parameters, a flat table of parse-tree nodes, the relations and paths a
query reads and writes, and a fingerprint that groups queries differing
only in constants. PostgreSQL adds what libpg_query alone offers:
fingerprints compatible with the pg_query bindings, SQL regenerated from a
parse, column references and PL/pgSQL bodies.

Users are R code that handles SQL it did not write: lineage emitters,
query logs, caches keyed by query shape, linters, and tools that must
know which tables or lake paths a query touches before running it. Two
siblings need it directly: `zuspark`, which sends Spark SQL to a Spark
Connect server, and `zugodb`, whose engine runs a subset of DuckDB SQL
(§3).

> **Parse SQL exactly as each engine parses it, hand back the tree as a
> table, and never guess at a statement the engine's grammar rejects.**

### 1.1 What zusql is not

- Not a database client. No catalog is consulted, so names are resolved
  syntactically only (§7).
- Not a dialect guesser. Every call names its dialect (D15). MySQL,
  T-SQL, BigQuery and Snowflake syntax are out of scope; `polyglotSQL`
  covers breadth (D1).
- Not a transpiler, a styled formatter or a planner. The deparser is
  PostgreSQL's and emits PostgreSQL SQL; output-column lineage is later
  work.
- Not one grammar approximating four. No dialect falls back to another's
  grammar, and no dialect's grammar is rewritten by hand into another
  formalism (D7).

### 1.2 Where it sits among CRAN packages

Checked on crandb and `tools::CRAN_package_db()` (25,626 packages) on
2026-11-02; `polyglotSQL` and `duckdb` re-checked on 2026-12-09.

- **`polyglotSQL`** 0.1.3 (2026-11-10) binds the `polyglot-sql` Rust
  crate, a port of SQLGlot, for 30-plus dialects. Among its 16 exports
  are `sql_parse()`, `sql_tokenize()`, `sql_source_tables()`,
  `sql_lineage()` and `sql_openlineage()`; its AST is a nested list. It
  needs Cargo, rustc >= 1.88.0 and xz. Version 0.1.2 installed in 1,800
  to 2,975 seconds on CRAN's Linux flavours, errored on
  r-release-macos-x86_64, and shipped a 5.2 MiB tarball. It has no
  fingerprint, normalisation or PL/pgSQL, and parses every dialect with
  SQLGlot's grammars, not the engines'.
- **`queryparser`** 0.3.2 (2023-01-09, pure R) translates `SELECT`
  into R expressions for `tidyquery`; **`RSqlParser`** 1.5 (2020, GPL-2)
  parses `SELECT` only. **`sqlparseR`** 0.1.0 (2019-09-20) and
  **`sqlfluffr`** 0.1.0 (2026-02-25) wrap Python's `sqlparse` and
  `sqlfluff` through `reticulate`.
- **`duckdb`** 2.0.0 (2026-10-23) has the SQL function
  `json_serialize_sql()`, documented for `SELECT` only and dropping
  syntactic sugar, in the `json` extension. duckdb-r bundles only the
  `core_functions` and `parquet` extensions, so calling it downloads
  `json`. Its CRAN install takes 1,141 to 6,855 seconds. `zusql` does not
  depend on it at install or at run time (D13).
- **`RSQLite`** prepares statements against a database; it exposes no
  parse tree. It is `zusql`'s SQLite oracle in `Suggests` (§10).
- **`dbplyr`** 2.6.0 generates SQL and parses none; `DBI`'s
  `sqlParseVariables()` finds placeholders only. `treesitter` 0.3.2 has
  no SQL grammar package. No CRAN description mentions `libpg_query`;
  `zusql`, `pgquery`, `pg_query`, `sqlparse` and `sqlparser` are
  `not_found`.

So the opening is no longer "R cannot parse SQL", true until October
2026. It is each engine's actual grammar for every statement type in the
four dialects the family uses, PostgreSQL's fingerprints, deparser and
PL/pgSQL, and a C and C++ build with no Rust, Java or Python.

### 1.3 Reference implementations in other languages

Read through `gh api` (README, licence, named source files) on
2026-11-02 and 2026-12-09, as references for API and behaviour. Only
the grammars named in the Packages line are vendored.

- **[pglast](https://github.com/lelit/pglast)** (Python,
  GPL-3.0-or-later, v8.7) wraps libpg_query: `parse_sql()`,
  `parse_plpgsql()`, `fingerprint()`, `normalize()`, `split()`,
  `prettify(preserve_comments = ...)`. Borrow the function set; read its
  documentation, never its code, which GPL-3 keeps out of MIT.
- **[pg_query](https://github.com/pganalyze/pg_query)** (Ruby,
  BSD-3-Clause), the original binding: `PgQuery.parse(sql)` with
  `.tables`, `.filter_columns`, `.fingerprint`, `.deparse`, and
  `PgQuery.summary()` computed in C. Borrow summary-in-C (D5); avoid
  bare names without read or write context.
- **[pg_query_go](https://github.com/pganalyze/pg_query_go)** (Go,
  BSD-3-Clause: `Parse`, `ParseToJSON`, `Deparse`, `ParsePlPgSqlToJSON`)
  and **[pg_query.rs](https://github.com/pganalyze/pg_query.rs)** (Rust,
  MIT: `parse()` with `tables()` and `nodes()`, `deparse`,
  `deparse_comments_for_query`, `scan_tokens`, `is_utility_stmt`).
  Borrow the JSON beside the tree, comment-keeping deparse, and the
  utility flag.
- **[libpg-query-node](https://github.com/constructive-io/libpg-query-node)**
  and **[pgsql-parser](https://github.com/constructive-io/pgsql-parser)**
  (JavaScript and TypeScript, MIT; formerly `launchql`): the parser in
  WebAssembly, and `deparse()` through `pgsql-deparser`, a TypeScript
  deparser "battle-tested against 23,000+ SQL statements". Borrow corpus
  round trips; avoid a second deparser (D2).
- **[psqlparse](https://github.com/alculquicondor/psqlparse)** (Python,
  BSD-3-Clause), "not maintained anymore" since 2022: Q3's warning.
- **[axiom](https://github.com/facebookincubator/axiom)** (C++,
  Apache-2.0), Meta's query toolkit, generates a C++ parser from Spark's
  grammar (`axiom/sql/spark/grammar/SqlBaseParser.g4`, Spark 3.4) with
  the ANTLR4 C++ runtime. It proves the route of §4.3 and gave the
  measurements there; it is not vendored.
- **[DuckDB's PEG parser](https://github.com/duckdb/duckdb/tree/v2.0.1/src/parser/peg)**
  (MIT): the grammar `zusql` runs, its tokenizer and matcher (about
  2,100 lines of C++), and `dialect_extension.cpp`, by which extensions
  add grammar (D28). The frozen pre-2.0 grammar lives on as
  [duckdb-legacy-parser](https://github.com/duckdb/duckdb-legacy-parser)
  (MIT), which `zusql` does not use (D7).
- **[cpp-peglib](https://github.com/yhirose/cpp-peglib)** (C++, MIT,
  v1.31.0, 2026-11-06), one 394 KB header. With two edits it loads
  DuckDB 2.0.1's grammar, but it matches characters, not tokens, and
  fails statements that DuckDB accepts (§4.4). Evidence for D13, not a
  dependency.
- **[SQLGlot](https://github.com/tobymao/sqlglot)** (Python, MIT), over
  30 dialects: `parse_one(sql, dialect = ...).find_all(exp.Table)`,
  `transpile()`, the `qualify` rule, `lineage()` in
  `sqlglot/lineage.py`. Borrow `find_all(type)`, the lineage shape and
  its insistence that callers name a dialect (D15); its cost is a
  grammar per dialect written by its authors, not the engines'.
- **Generic parsers.** [sqlparse](https://github.com/andialbrecht/sqlparse)
  (Python, BSD-3-Clause; "non-validating", `split()`, `format()`,
  `parse()`), [datafusion-sqlparser-rs](https://github.com/apache/datafusion-sqlparser-rs)
  (Rust, Apache-2.0; `Parser::parse_sql(&dialect, sql)` with a
  `Visitor`), [Vitess `sqlparser`](https://github.com/vitessio/vitess/tree/main/go/vt/sqlparser)
  (Go, Apache-2.0; MySQL as `sql.y`),
  [node-sql-parser](https://github.com/taozhi8833998/node-sql-parser)
  (JavaScript, Apache-2.0; `astify()`, `sqlify()`, `tableList` strings
  `{type}::{dbName}::{tableName}`) and the
  [grammars-v4](https://github.com/antlr/grammars-v4) PostgreSQL and
  SQLite grammars, which are hand-written approximations (the
  PostgreSQL README calls its grammar "ambiguous"). Borrow
  node-sql-parser's per-reference statement type, as columns rather than
  encoded strings; the rest is the approximate road D7 declines.
- **[lean-linq](https://github.com/palladin/lean-linq)** (Lean 4, MIT),
  a typed query builder that emits SQLite, PostgreSQL, MySQL and SQL
  Server SQL with parameter bindings. It generates SQL and parses none;
  its committed golden files are a corpus for §10 (D31), not code.
- **[sqllineage](https://github.com/reata/sqllineage)** (Python, MIT),
  lineage on `sqlfluff` and `sqlparse`: `LineageRunner` with
  `source_tables()`, `target_tables()` and `get_column_lineage()`,
  returning `Table` or `Path` datasets. Closest to the `openlineage`
  use: borrow paths as datasets, which `quak`, `zuspark` and Delta tables
  need.
- **[openlineage-sql](https://github.com/OpenLineage/OpenLineage/tree/main/integration/sql)**
  (Rust, Apache-2.0; 1.56.0 on `sqlparser` 0.63.0, with Python and Java
  interfaces): `parse(sql, dialect, default_schema, default_database)`
  returns `SqlMeta` with `in_tables`, `out_tables`, `column_lineage`
  and `errors` (`index`, `message`, `origin_statement`); tables are
  `DbTableMeta` (`database`, `schema`, `name`). R's `openlineage` would
  consume this, so `sql_tables()` keeps the three name parts, maps
  `context` to in and out, and can collect per-statement errors.

### 1.4 The admission test

Against [base-layer-candidates.md §2][admission]: (1) every dialect has
an oracle that knows the answer: libpg_query's own tests and PostgreSQL's
233 regression files; SQLite itself through `RSQLite`; Spark's
`sql-tests` and a live Spark Connect server through `zuspark`; DuckDB's
`test/sql` and committed DuckDB results (§10), so it passes; (2)
permissive licences and no configure step pass, at the cost of size
(§4.5) and patches (§4.6); (3) two siblings pass: `zuspark` and `zugodb`
exist and want split, kind, parameters and tables (§3), and
`openlineage`, `quak` and `zulake` are proposed users; (4) base R has no
SQL parser at all, which passes, with `polyglotSQL` covering breadth
(D1).

## 2. Scope

In v0.1.0, for all four dialects: statements, validity, splitting,
tokens and parameters (§8.2); the node table with classed errors carrying
positions (§6); relations and paths read and written (§7.1); token-based
fingerprints and normalisation (§8.1).

PostgreSQL only, in v0.1.0: column references (§7.2); libpg_query's
fingerprints in three modes (§8.1); deparsing, comments kept (§9.2);
PL/pgSQL (§9.3).

Later: deparsing edited trees through `zuproto` (v0.2.0, D21),
output-column lineage, column references in the other dialects, a C API
(D9), and PostgreSQL 19. Out of scope: `search_path` resolution without
a catalog (D22), Databricks-only syntax (D26), and grammar that DuckDB
extensions add (D28).

## 3. Position in the `zu*` family

- **`zuspark`** (RFC 0070, started) is a Spark Connect client. It wants
  `sql_split()`, statement kind, `sql_parameters()` and `sql_tables()`
  with `dialect = "spark"`, to check a script before sending it and to
  report what a query reads. Its live test server returns
  `PARSE_SYNTAX_ERROR`, which makes it a Spark oracle (§10). It calls R;
  no C API is needed (D9).
- **`zugodb`** is a DBI driver over `libzugodb`, a C++ fork of SlothDB
  that runs a subset of DuckDB SQL. Its parser
  (`src/parser/parser.cpp`, 2,097 lines of recursive descent) builds
  SlothDB's own tree, has no `EXCLUDE`, lambdas or `ON CONFLICT`, and
  refuses file paths by design, so `zusql` reuses none of it. Two of its
  tools carry over: the sqllogictest reader (`tools/slt/parser.cpp`) and
  the pin-and-fetch pattern of its conformance runner. Its runner (DuckDB
  v2.0.0's `test/sql`: 754 files, 20,355 cases, 5,963 passed, 14,084
  refused) measures engine results and is not a parse oracle. In return
  `zusql` gives `zugodb` a pre-flight check that tells "valid DuckDB that
  this engine refuses" from a syntax error, and statement kind and
  parameter counts for DBI.
- **`zujson`** (0.1.0 on CRAN, 2026-10-02) is not the JSON reader (D3):
  its C API waits "once a caller exists" (design §15), its R lists would
  need flattening again, and `ZUJSON_MAX_DEPTH` is 1000 containers (§9),
  which a tree at two or three per AST level passes within a few hundred
  nested operators. It is in `Suggests` for `tree = "list"` and tests.
- **`zuhtml`** (0.1.0 on CRAN, 2026-10-06) sets the shape: its native
  document (design §4, `src/zuh_document.h`) numbers nodes in preorder
  with a parent and a `subtree_end`. The node table (§6) is that shape
  as a data frame, for every dialect.
- **`zuproto`** (RFC 0010, started) vendors upb too, at the v36.2 its
  design measured. The copies share nothing and hide their symbols. Its
  `proto_from_json()` is the later route to deparsing edited trees (D21).
- **`zupeg`** (RFC 0039, not started) is a PEG package with R
  combinators over characters. DuckDB's grammar needs an engine over
  tokens with a grammar-text loader, built-in matchers and memoisation
  from the start, so `zusql` carries its own (§4.4, D13). Its token
  layer is written as a separate C module so that `zupeg` can take it
  later if a second user appears.
- **`openlineage`** (CRAN 0.1.0, 2026-07-30; GitHub 0.1.0.9000) has
  `SQLJobFacet(query, dialect)` to carry query text; nothing in its `R/`
  parses SQL or emits column lineage. `sql_tables()` is openlineage-sql's
  contract (§1.3), now for four dialects. Proposed; `polyglotSQL`'s
  `sql_openlineage()` competes (D1).
- **`quak`** (CRAN 0.1.1, 2026-09-28) builds DuckDB SQL over ADLS Gen2
  with `delta_scan()`, `read_parquet()`, `read_csv_auto()` and
  `read_json_auto()` in `FROM`. With `dialect = "duckdb"` these are
  table functions, and `sql_tables()` reports their `abfss://` arguments
  as paths (§7.1). Proposed.
- **`zulake`** (RFC 0081) and **`zudelta`**
  ([more-candidates.md §3][more]) could turn `WHERE` predicates into
  min/max file pruning from the node table. **`zulog`** (RFC 0038)
  callers and **`dastash`** keys can carry `sql_fingerprint()`.
  **`zutable`** (RFCs 0036, 0037) and **`zuray`** (RFC 0082) could take a
  SQL front end later. All proposed.

Family rules: `Depends: R (>= 4.1)`, `Language: en-GB`,
`Config/roxygen2/version: 8.1.0` (R2); `PKG_CFLAGS = $(C_VISIBILITY)`
and `PKG_CXXFLAGS = $(CXX_VISIBILITY)` exporting only `R_init_zusql`
(R3), vital with PostgreSQL's hundreds of global names such as `palloc`
and with four parsers in one shared object; `ZUSQL_SKIP_HEAVY`,
`ZUSQL_SLOW_TESTS` (R7); `zusql_error`, `zusql_info()` (R9); no family
`Imports` until one removes code `zusql` tests itself (R10.1).

## 4. Architecture

One shared object holds four parsers behind one R layer:

1. **Vendored and generated code**, one directory per dialect under
   `src/vendor/`, each with its pin, checksums and patches in
   `src/vendor/PROVENANCE`: `libpg_query/`, `sqlite/`, `antlr4/` with
   `spark/`, and `duckdb/` (§4.1 to §4.4).
2. **Glue**, prefix `zusql_`, one file per dialect, each reducing its
   parser's output to the same intermediate form: a preorder node array
   with byte offsets, a token array, and a statement array. No R API
   runs inside a vendored parser. libpg_query longjmps internally
   (`PG_TRY` in `pg_query_parse.c`), Lemon reports through callbacks, and
   ANTLR throws C++ exceptions, which the glue catches at its boundary.
   Each result sits in an external pointer with a finalizer while R
   vectors are allocated, so an R allocation error cannot leak it or
   unwind through C++ frames.
3. **Shared C**, `zusql_common.c`: the node and token arrays to R data
   frames, byte to character offsets (D6), parameters, token
   fingerprints and normalisation (§8), and limits (§5).
4. **R**: argument checks, vectorisation, conditions, and §7's logic.

As built from Stage 2 (2026-12-09, #4): `zusql_common.c` is free of R,
as the glue is (D9). It holds the intermediate form (token and statement
rows, the parser's warnings, the error that stopped a call), UTF-8
validation, byte to character offsets and the `max_bytes` check;
`src/zusql.c`, the only file that includes R, turns that form into
vectors. So `tests/c` and the mutation build test all of the shared C
without R, and only the `.Call` layer needs the R suite. Item 3's "to R
data frames" happens in `zusql.c`, from rows `zusql_common.c` built.

### 4.1 PostgreSQL: libpg_query

The files libpg_query's `Makefile` compiles, namely `src/*.c`,
`src/postgres/*.c`, `vendor/xxhash/xxhash.c`, `vendor/upb/upb.c`,
`utf8_range.c` and `protobuf/pg_query.upb_minitable.c`; not the C++
protobuf path. `pg_query_exit()` runs from `R_unload_zusql`.

The node table is built in C by one pass over libpg_query's JSON (D3).
That text is the vendored code's own output from the same call, so the
walker needs objects, arrays, strings, numbers and booleans, an explicit
stack instead of recursion, and §5's node limit. Depth is bounded
upstream: 18.1.0 returns "stack depth limit exceeded" instead of
crashing, with a limit of 100 kB auto-sized up to 2 MB per call.

### 4.2 SQLite: Lemon over `parse.y`

SQLite's grammar is `src/parse.y` (69 KB, 407 rules) with the tokenizer
`src/tokenize.c` (28 KB), both public domain. A development script,
run on the maintainer's machine, replaces every grammar action with a
call to one generic node builder and runs SQLite's Lemon (`tool/lemon.c`)
to produce `sqlite_parse.c`, which is committed; installing needs only a
C compiler (D16). The tokenizer is copied with its rules intact,
including the contextual keywords `WINDOW`, `OVER` and `FILTER`.

- **Errors raised in actions.** `parse.y` raises 17 errors from inside
  actions, such as "too many terms in compound SELECT". Those that SQLite
  reports before any table lookup are parse errors here too, so the
  generic builder keeps them.
- **Version.** The grammar is pinned to the SQLite release that
  RSQLite on CRAN bundles, whose version now equals SQLite's (3.54.1 on
  2026-11-28; D14). Upstream was 3.55.0 on 2026-12-09.
- **Options** (D27). The default is SQLite's default grammar, which is
  what RSQLite builds: its `Makevars` turns on RTREE, FTS3 and FTS5,
  JSON1, PERCENTILE, STAT4 and SOUNDEX, none of which touches the
  grammar. One option, `update_delete_limit`, accepts `ORDER BY` and
  `LIMIT` on `UPDATE` and `DELETE`, which Debian's and macOS's `sqlite3`
  enable. As SQLite does, the parser is generated once with that
  capability, and its action raises SQLite's own `syntax error near
  "ORDER BY"` unless the option is on. No `SQLITE_OMIT_*` option and no
  ordered-set aggregates (`WITHIN`), which would need a second parser.
- **Node kinds** are Lemon's nonterminal names (`select`, `oneselect`,
  `seltablist`); terminals are tokens.

### 4.3 Spark: ANTLR4 C++ over Spark's grammar

Spark's parser is ANTLR4: `SqlBaseLexer.g4` and `SqlBaseParser.g4` in
`sql/api/src/main/antlr4/org/apache/spark/sql/catalyst/parser/`. A
development script runs the ANTLR 4.13.2 tool (Java, on the maintainer's
machine only) with the C++ target and commits the generated parser and
lexer (D16). The ANTLR4 C++ runtime 4.13.2 is vendored with them.

The grammar is pinned to Spark 4.3.0, the latest release on 2026-12-09,
and it parses SQL written for every Spark from 3.5 on (D17). Comparing
the grammar files at 3.5.0, 3.5.7, 4.0.0, 4.1.0, 4.2.1 and 4.3.0 found
only additions:

- No statement form of 3.5 was removed. The two tokens that disappeared,
  `PERCENTILE_CONT` and `PERCENTILE_DISC`, became a general
  `WITHIN GROUP` clause on any function, which keeps the old spelling;
  `INSERT INTO ... REPLACE WHERE` became `REPLACE (WHERE | ON)`; `!` as
  `NOT` moved to its own token in the same places. `SET CATALOG`,
  `CREATE INDEX`, `ADD` and `LIST` resources, `ANALYZE ... FOR ALL
  COLUMNS`, `CREATE TABLE ... LIKE` and `FROM ... INSERT` all remain.
- All 127 keywords added since 3.5 are in the grammar's `nonReserved`
  rule, so a 3.5 query using one as a name still parses under default
  settings.
- The reverse does not hold: 4.3.0 accepts syntax that 3.5 rejects,
  such as pipe syntax (`|>`), SQL scripting blocks and `WITH SCHEMA
  EVOLUTION`. `zusql` answers "valid Spark SQL", not "valid on this
  server" (D24).

- **Predicates.** About 20 Java semantic predicates and actions in the
  grammar are ported to C++. Most read the grammar's seven parser
  settings: ANSI reserved keywords, double-quoted identifiers, legacy
  set-operation precedence, legacy exponent literals, parameter
  substitution, legacy `IDENTIFIER()`, and the single-character pipe
  operator. `AbstractParser.configureParser` in Spark's `parsers.scala`
  sets each from a SQLConf (D25). Two are user-facing and become §5's
  `spark` options, both `FALSE` by default as in Spark 3.5 to 4.3 and on
  Databricks: `enforce_reserved_keywords` (Spark reserves keywords only
  when `spark.sql.ansi.enabled` and
  `spark.sql.ansi.enforceReservedKeywords` are both on) and
  `double_quoted_identifiers` (`ansi.enabled` and
  `spark.sql.ansi.doubleQuotedIdentifiers`). ANSI mode alone changes no
  parse, so there is no `ansi` option. The four internal `legacy.*`
  settings and the pipe-operator flag are fixed at their defaults.
- **Outside the grammar.** Spark rejects some input in code around the
  grammar, which is ported too: `UpperCaseCharStream`, so the lexer sees
  only upper-case characters; the two-stage parse, SLL first and LL on
  failure; and `PostProcessor`'s invalid-identifier errors.
- **Statements that parse only to be refused.** `GRANT`, `REVOKE`,
  `CREATE ROLE` and `SHOW GRANT` match `#failNativeCommand`
  (`unsupportedHiveNativeCommands .*?`), and `SET ROLE` matches
  `#failSetRole`; Spark's `SparkSqlParser` throws on them. `zusql` maps
  these labels to a `zusql_parse_error`, so Unity Catalog grants are
  not reported as valid Spark SQL (D26).
- **Delta.** Delta's `DeltaSqlBase.g4` (444 lines,
  `spark/src/main/antlr4/io/delta/sql/parser/` in `delta-io/delta`) is
  generated the same way. As Delta's `DeltaSqlParser` does, a statement
  is tried against Delta's grammar first (`VACUUM`, `OPTIMIZE`,
  `DESCRIBE HISTORY`, `RESTORE`) and otherwise parsed by Spark's.
- **Fidelity.** The grammar is Spark's own file; what it does not catch
  are rejections Spark makes after parsing, in `AstBuilder`. Those are
  not syntax errors, and §10's oracle counts them as accepted.
- **Error handling.** ANTLR's `ConsoleErrorListener` is removed and a
  listener that records the first error's position is installed. ANTLR's
  default recovery is replaced by bail-out, so a failing statement gives
  no partial tree (D7).
- **Node kinds** are ANTLR's rule context names without the suffix
  (`querySpecification`, `tableName`, `multipartIdentifier`).
- **Measured** on 2026-12-09 with Meta's `axiom` Spark 3.4 parser, Apple
  clang `-O2`, one file at a time: parser and lexer in 13 s, runtime in
  94 s, a 2.3 MB shared object. The pinned grammar is larger (54 KB at
  Spark 3.5, 85 KB at 4.3), so the Spark parser stage measures again.

### 4.4 DuckDB: a private engine over DuckDB 2.0's grammar

DuckDB 2.0.0 (2026-10-21) removed `third_party/libpg_query`, which is
present at `v1.5.6` and absent at `v2.0.0` and `v2.0.1`. DuckDB now
parses with a PEG grammar,
`src/include/duckdb/parser/peg/inlined_grammar.gram` (79 KB, 21 KB
gzipped, 1,157 rules, MIT), matched over tokens with built-in matchers.
PostgreSQL's grammar is therefore no longer a stand-in for DuckDB, and
the two will drift further apart.

`zusql` runs that grammar on a packrat interpreter of its own, in C,
modelled on DuckDB's MIT tokenizer and matcher (D13):

- **Tokenizer**, ported from DuckDB's, giving the token stream the
  grammar matches.
- **Built-in matchers** for identifiers (with DuckDB's keyword
  categories), string literals, number literals and operators; in the
  grammar these rules are placeholders DuckDB swaps for code.
- **Macros** `List` and `Parens`, expanded when the grammar is loaded.
- **Memoisation** per rule and position from the first version. DuckDB's
  own write-up of the PEG parser shows 19 nested parentheses taking
  10.6 s without it and 0.001 s with it.
- **Quirks** reproduced, not corrected, each with a test: DuckDB's
  matcher ignores negative lookahead, for example.
- **Grammar loaded at run time** (D30), as DuckDB itself does: its
  `inlined_grammar.hpp` holds the grammar text as a byte array, which
  `ParsedGrammar::CreateDefault()` parses on first use and caches. `zusql`
  ships `inlined_grammar.gram` verbatim as a byte array (a string literal
  that long trips `-Woverlength-strings`), parses it once on first use,
  and caches the compiled rules. Checking the vendored grammar is then a
  checksum, and the loader is the piece `zupeg` could reuse.
- **Core grammar only** (D28). DuckDB 2.0's `GrammarExtension` lets
  extensions add rules per connection. Of the extensions `quak` uses,
  none does: `delta_scan()` is an ordinary table-function call in the
  core grammar, and duckdb-delta, duckdb-httpfs and duckdb-azure carry
  no grammar. duckdb-iceberg (`INSERT OVERWRITE`), duckdb-aws-glue and
  the CLI do.

The engine lives in its own files (`zusql_peg.c`, `zusql_peg.h`) with no
DuckDB names in its interface, so that it could become `zupeg`'s token
mode later (§3). Estimated at 2,000 to 3,000 lines of C over two stages.

Why not an existing engine, measured on 2026-12-09: cpp-peglib loads the
grammar after two edits (case-insensitive keyword literals and a
rewritten top rule) and accepts FROM-first queries, `EXCLUDE`,
`delta_scan('abfss://...')`, `PIVOT` and `QUALIFY`. But the literal
placeholders break it: filling `NumberLiteral` fixed `GROUP BY ALL` and
list literals but broke `a.t >= b.t` and `COPY ... TO`, and
`FROM 'file.parquet'` still failed. It matches characters, as do chpeg
(BSD-3, last pushed 2022), PackCC and LPeg.

**Node kinds** are the grammar's rule names (`SelectStatement`,
`TableRef`).

### 4.5 Size

Measured on 2026-12-09, compressed:

| Part | Compressed | Build, serial | Licence |
| --- | --- | --- | --- |
| libpg_query 18.1.0, the files compiled | 2.57 MB | 28 s | PostgreSQL, BSD |
| ANTLR4 4.13.2 C++ runtime | 0.26 MB | 94 s | BSD-3-Clause |
| Spark parser and lexer (axiom's 3.4) | 0.18 MB | 13 s | Apache-2.0 |
| SQLite parser, tokenizer (estimate) | < 0.1 MB | seconds | public domain |
| DuckDB grammar | 21 KB | – | MIT |

A tarball of about 3.3 MB, inside CRAN's "should if possible not exceed
10MB". About 2.5 minutes to build locally, estimated at 5 to 10 minutes
on CRAN's Linux machines, against `polyglotSQL`'s 30 to 50. The installed
size passes 5 MB, so `R CMD check` gives a size NOTE
(`_R_CHECK_PKG_SIZES_THRESHOLD_`), explained in `cran-comments.md`.
The NOTE is accepted (D19): CRAN's policy limits data and
documentation, not compiled code in `libs`, and `duckdb`, `arrow`,
`polyglotSQL` and `variplex` are OK on every flavour. Compiled alone,
libpg_query 18.1.0 is a 2.8 MB stripped shared object, of which its
protobuf path is about 0.53 MB; the 4.09 MB `pg_query.upb.h` is a header
and is not installed. The vendoring stage and each dialect's parser stage re-measure.

Re-measured by the vendoring stage (Stage 1, #3) on 2026-12-09, with
libpg_query 18.1.0 and its five patches (§4.6) as the only native code:

| Measure | Value |
| --- | --- |
| Source tarball (`R CMD build`) | 2.88 MB: vendored libpg_query 2.60 MB, upstream fixtures 0.37 MB, compressed |
| Build, serial, macOS x86_64 (Apple clang 17, R's `-g -O2`) | 51 s |
| Build, serial, Linux (`rocker/r-ver`, R 4.6.2, gcc, `-g -O2`) | 69 s |
| Installed, macOS | 3.6 MB (`zusql.so` 3.65 MB) |
| Installed, Linux with `-g` | 14 MB (`zusql.so` 14.3 MB): the installed-size NOTE, accepted (D19) |

The fixtures are libpg_query's own test cases (§10), shipped so that
`tests/c` runs from the tarball on every CI leg; `fingerprint.tsv` is the
largest, 1.1 MB, 0.34 MB compressed.

### 4.6 Patches

Properties that conflict with CRAN are patched in `tools/patches/` and
listed in `src/vendor/PROVENANCE`, so vendor verification checks
"upstream plus exactly these patches". If the libpg_query patches pass
about a thousand changed lines, the alternative build of D19 becomes the
plan. Raised from "a few hundred" on 2026-12-09 (#26): out-of-memory
safety is a property CRAN's checks and zusql's assurance require, and
patch 6, an upstream candidate, takes the series to about 500.

- **libpg_query, stderr redirection.** `pg_query_parse.c` and its
  siblings point the process's `STDERR_FILENO` at a pipe with `dup()` and
  `dup2()` for each parse, to capture warnings: a process-wide side
  effect inside R. The patch sends `ereport(WARNING)` text to a buffer,
  reissued as a `zusql_warning`.
- **libpg_query, process exits.** Code search finds `abort()` in
  `elog.c`, `assert.c` and `pg_query_fingerprint.c`, `exit(1)` and
  `proc_exit` in `ipc.c` and `elog.c`, and `fprintf(stderr, ...)` in
  `mcxt.c`, `psprintf.c` and `stringinfo.c` (each `src_*`-prefixed). The
  patch sends `FATAL` and `PANIC` down the `siglongjmp` that `ERROR`
  takes, and drops the writes.
- **ANTLR runtime.** It links `std::cout`, `std::cerr` and
  `std::terminate`. The patch removes the console listener and the
  writes and turns `terminate` paths into exceptions the glue catches.
  `variplex` (CRAN 0.1.1) vendors the ANTLR 4.13.1 C++ runtime with the
  same rewrite in its `tools/sync_cpp.R`, and is OK on Windows.
- **SQLite and DuckDB** need none: the Lemon output is generated by
  `zusql`'s own script, and DuckDB's grammar is text.
- **Compiler flags.** `R CMD check` treats any `-f*`, `-W*` or `-O*` in
  `PKG_CFLAGS` as non-portable, a WARNING, so libpg_query's
  `-fwrapv -fno-strict-aliasing -Wno-*` are not carried over (D18).
  Ruby's `pg_query` gem already builds on MinGW without them. The vendoring stage
  runs the upstream fixtures without them under the sanitizers.
  `Makevars.win` adds `-I` for `src/postgres/include/port/win32`, as
  upstream's `Makefile` does on Windows.

CI runs `nm -u` on the built objects and fails on `stdout`, `stderr`,
`printf`, `abort`, `exit` and the system RNG.

**As vendored (Stage 1, 2026-12-09).** Five libpg_query patches, about
220 changed lines in all, so D19's alternative build is not needed. Each
is described in its own header and listed in `src/vendor/PROVENANCE`:

1. `0001-warnings-to-buffer`. In 18.1.0 the stderr redirection above is
   compiled out (`pg_query_internal.h` defines `DEBUG`, so no `pipe()`,
   `dup()` or `dup2()` is built) and `ereport(WARNING)` text is lost. The
   patch keeps it in a per-thread buffer returned as `stderr_buffer`.
2. `0002-no-process-exit`, as above; flex's fatal errors and xxHash's
   allocation failures in the fingerprint become ERRORs too.
3. `0003-cran-warnings`, not foreseen: R CMD check reports upb's
   `#pragma GCC diagnostic ignored` and gives a WARNING for each
   significant compiler warning under gcc 15 and clang 23 with `-Wall
   -pedantic` (`-Warray-bounds`, `-Wformat`, `-Wstrict-prototypes`, ISO C
   extensions, stray `;`). No code path changes.
4. `0004-exit-reentrant`, not foreseen: upstream's `pg_query_exit()`,
   which `R_unload_zusql` calls, dereferences NULL when the thread never
   parsed, and frees the top memory context while it sits on `aset.c`'s
   freelist. On macOS a shared object with thread-local variables stays
   mapped after `dlclose()`, so a reload parsed in freed memory. A
   candidate for upstream.
5. `0005-mingw-printf-format`, the `pg_config.h` patch D18 holds back
   until a Windows check fails, and it did: MinGW's gcc checks
   `format(printf)` against msvcrt, without `%zu`, so R CMD check on
   Windows counted 37 `%z` warnings and their follow-ons as significant.
   libpg_query's MinGW block picks `gnu_printf` through
   `PG_PRINTF_ATTRIBUTE`, which PostgreSQL 18's `c.h` now redefines from
   `PG_C_PRINTF_ATTRIBUTE`; the patch sets that too, and upb's
   `UPB_PRINTF` likewise. Format checks only; the 32-bit block stays.

`src/Makevars` also passes `-DPGDLLEXPORT=` (not on Windows, where
`win32.h` defines it): PostgreSQL marks three PL/pgSQL functions
`visibility("default")` through that macro, which `$(C_VISIBILITY)` does
not override, so they would be exported beside `R_init_zusql`.

**Patch 6 (2026-12-09, #26).** `0006-alloc-failure`, about 270 changed
lines, makes an allocation that fails inside the calls zusql makes an
"out of memory" error instead of a crash; the series is now about 500
changed lines. Stage 2's alloc-failure sweep found 13 crashes in
libpg_query's wrappers: `pg_query_enter_memory_context()` initialised
libpg_query and created the call's context with no `PG_TRY` around
them, so a failure there was an error with no handler, which patch 2
traps; and the `PG_CATCH` blocks and the token and split arrays used
`malloc()` and `strdup()` unchecked. In the patch:

- `pg_query_enter_memory_context()` runs under its own `PG_TRY` and
  returns NULL when memory runs out. A first initialisation that failed
  half way is undone (`pg_query_init()` sets its flag only once it has
  worked), so the next call initialises again.
- `pg_query_make_error_from_catch()` copies the error a `PG_CATCH`
  block handles under a nested `PG_TRY`, with each allocation checked.
  Its fallback is `pg_query_make_error("out of memory")`, named as
  upstream's open pull request #410 names it, whose own fallback is a
  static error that `pg_query_free_error()` leaves alone.
- `pg_query_scan_tokens()` and `pg_query_split_with_scanner()` check
  their arrays; the split array is zeroed, so a result that an error
  stops part way is freed whole.

`zusql_pg_statements()`, the glue's one direct caller of
`pg_query_enter_memory_context()`, checks for NULL too. Upstream's
pull request #394, merged after 18.1.0, frees the parse before copying
the error in `pg_query_parse.c`; the next re-pin refreshes the patch
around it.

Decided on 2026-12-09: all twelve callers of
`pg_query_enter_memory_context()` in libpg_query check for NULL, not
only the three zusql calls. The patch changes that function's contract,
and a caller left as it was would go on with no context, a crash where
upstream at least trapped. The other unchecked allocations stay in the
wrappers zusql does not call yet: `pg_query_parse()` and its protobuf
form, `pg_query_scan()`, fingerprint, normalize, deparse, summary,
PL/pgSQL, `pg_query_split_with_parser()` and
`pg_query_is_utility_stmt()`. They are compiled and linked, but no R
call reaches them. The pull request that first calls one (Stage 3:
`pg_query_parse()` and protobuf; Stage 4: fingerprint, normalize,
deparse and PL/pgSQL; Stage 5: summary) extends patch 6 to its
allocations, adds its source to `tests/c/GNUmakefile`'s `ALLOC_SOURCES`
and its calls to `tests/c/test_alloc.c`, and adds them to
`tools/alloc-exercise.R`.

## 5. Public R API (proposed)

```r
p <- sql_parse("SELECT a FROM s.t AS x WHERE x.id = $1; SELECT 2",
               dialect = "postgres")
p$statements                   # stmt, kind, is_query, start, end, text
p$nodes                        # the node table, §6
sql_parse(x, dialect = "postgres", tree = "list")  # deep lists, zujson
sql_valid(x, dialect)          # logical per element

sql_statements(x, dialect)     # stmt, kind, is_query, start, end
sql_split(x, dialect)
sql_tokens(x, dialect)
sql_parameters(x, dialect)     # $1, ?, ?1, :name, @name, $name
sql_tables(x, dialect, functions = TRUE, ctes = FALSE, errors = "stop")
sql_fingerprint(x, dialect, mode = NULL, full_relname = FALSE)
sql_normalize(x, dialect, utility = FALSE)

sql_columns(x, dialect = "postgres")         # PostgreSQL only
sql_deparse(p, pretty = FALSE, comments = TRUE)   # PostgreSQL only
sql_plpgsql(x)                               # PostgreSQL only

sql_dialects()                 # the four: dialect, grammar, version, parser
sql_limits(max_bytes = 64 * 2^20, max_nodes = 1e7)
zusql_info()                   # every vendored part: part, version, dialect
```

`dialect` is one of `"postgres"`, `"sqlite"`, `"spark"` and `"duckdb"`,
with no default and no global option (D15). `dialect = "spark"` takes
`spark = list(enforce_reserved_keywords = FALSE,
double_quoted_identifiers = FALSE, delta = TRUE)` (D25), and
`dialect = "sqlite"` takes `sqlite = list(update_delete_limit = FALSE)`
(D27).

Analogues: `sql_parse()` is pglast's `parse_sql()` and pg_query.rs's
`parse()`; `sql_tables()` is `PgQuery.parse(sql).tables` with context,
SQLGlot's `parse_one(sql).find_all(exp.Table)`, and openlineage-sql's
`in_tables` and `out_tables`; `sql_columns()` is `find_all(exp.Column)`
and, for `WHERE`, `PgQuery`'s `filter_columns`; `sql_fingerprint()`,
`sql_normalize()`, `sql_split()` and `sql_plpgsql()` are pglast's
`fingerprint()`, `normalize()`, `split()` and `parse_plpgsql()`;
`sql_tokens()` is pg_query.rs's `scan_tokens`; `sql_deparse(pretty =
TRUE)` is pglast's `prettify()`.

`sql_parse()`, `sql_deparse()` and `sql_plpgsql()` take one string of
any number of statements; the rest are vectorised, returning one value
per element or one data frame with an `input` column. Positions are
1-based character offsets into the UTF-8 input, inclusive, so
`substr(x, start, end)` is the text (D6); invalid UTF-8 is a
`zusql_encoding_error`.

Conditions inherit from `zusql_error`: `zusql_parse_error` (with
`dialect`, `position`, `line`, `column`, statement), `_dialect_error`
(a PostgreSQL-only function called with another dialect, or an unknown
dialect), `_deparse_error`, `_encoding_error`, `_limit_error`,
`_depth_error`; warnings are `zusql_warning`.

As built in Stage 2 (2026-12-09, #4): every condition from a vectorised
function names the element of `x` it concerns in `input`.
`zusql_parse_error` has `dialect`, `input` and `position`, a 1-based
character offset (`NA` when the parser gives none); `line`, `column`
and the statement come with `sql_parse()` (roadmap Stage 3).
`zusql_encoding_error` has `input` and `byte`, the 1-based byte that
starts no UTF-8 character (RFC 3629: no overlong forms, no surrogates,
nothing past U+10FFFF); `zusql_limit_error` has `input`, `limit`,
`value` and `size`; `zusql_dialect_error` has `dialect`; a
`zusql_warning` has `dialect` and `input`. A bad argument other than
`dialect` (`x` not a character vector, `limits` not from
`sql_limits()`) is a plain `zusql_error`: no subclass above fits it. An
allocation failure inside zusql's C or libpg_query is a plain
`zusql_error`, "zusql: out of memory.". Against `dbplyr` (60
`sql_*` exports), `dplyr`, `duckdb` and `DBI` nothing collides;
`sql_parse()` and `sql_dialects()` collide with `polyglotSQL` 0.1.3, and
`sql_parse()` and `sql_split()` with `sqlparseR`. The names are kept
(D23).

## 6. The node table

### 6.1 Shape

`sql_parse()$nodes` has one row per node and per scalar field, in
preorder over all statements, with the same columns in every dialect:

| Column | Type | Meaning |
| --- | --- | --- |
| `id` | integer | preorder id, 1-based, unique across statements |
| `parent` | integer | parent's `id`; `NA` for a statement root |
| `subtree_end` | integer | last descendant's `id`, or its own |
| `stmt` | integer | statement index |
| `depth` | integer | 0 at a statement root |
| `field` | character | the parent's field holding this row, or `NA` |
| `pos` | integer | position among its siblings or in a list field |
| `kind` | character | the grammar's node or rule name, or `"value"` |
| `value` | character | scalar or token text for `"value"` rows |
| `start` | integer | first character, else `NA` |
| `end` | integer | last character, else `NA` |

`kind` keeps each grammar's own names and is not translated between
dialects (D12): libpg_query's tags (`SelectStmt`, `RangeVar`,
`A_Expr`), Lemon's nonterminals, ANTLR's rule names, DuckDB's rule
names. For PostgreSQL, scalars are text in `value` (`sval`, `ival`,
`boolval`, enums by name) and `field` names the struct field; the other
grammars have no named fields, so `field` is `NA` and terminals are
`"value"` rows holding their token text. Descendants of row `i` are ids
`id[i] + 1` to `subtree_end[i]`, so "every `ColumnRef` under this
`WHERE`" is a range test, as in `zuhtml`.

### 6.2 Why a table, and the alternatives

Nested lists make every question a recursive walk in R; a table answers
the common ones with vector operations (`kind == "RangeVar"`), prints,
joins and serialises cheaply: SQLGlot's `find_all()` as a filter.
For PostgreSQL, `tree = "json"` returns libpg_query's JSON, versioned by
its `version` field (`180006`), and `tree = "list"` parses that with
`zujson` for code ported from pglast or `PgQuery`, within `zujson`'s
depth limit. A PostgreSQL parse also keeps the input and the protobuf
bytes as plain R attributes, so a parse saved with `saveRDS()` still
deparses (D8).

## 7. Relations and columns

### 7.1 `sql_tables()`

One row per relation or path reference, in every dialect: `input`,
`stmt`, `catalog`, `schema`, `name`, `quoted`, `alias`, `path`,
`format`, `context`, `kind`.

- `context` is `"read"`, `"write"`, `"ddl"` or `"call"`. For
  PostgreSQL it comes from `pg_query_summary()`, whose `SummaryResult`
  tags tables `Select`, `DML`, `DDL` or `Call`; for `INSERT INTO users
  SELECT ... FROM other_users` its tests expect `users` in `DML`,
  `other_users` in `Select`. The summary is read with `pg_query.upb.h`'s
  accessors, not the test-only `pg_query_summary_internal()`. For the
  other dialects, a walker per grammar maps the rules that name
  relations (Spark's `tableName` under an insert, SQLite's `fullname`,
  DuckDB's `TableRef`) to the same contexts (D5).
- `path` and `format` hold file and lake locations, which are datasets
  as in sqllineage: DuckDB's `FROM 'x.parquet'` and
  `delta_scan('abfss://...')`, Spark's `` delta.`abfss://...` `` and
  `` parquet.`/path` ``, and PostgreSQL table functions with a constant
  string argument. `kind` is `"table"`, `"path"`, `"function"`, `"cte"`
  or `"error"`.
- CTE names are not relations, as libpg_query's `summary_tests.c` checks
  even when a CTE shadows a table in `INSERT`, `DELETE` and `MERGE`; the
  same rule holds for every dialect. `ctes = TRUE` adds them as
  `kind = "cte"`. Names are returned as written: unqualified names
  leave `schema` and `catalog` `NA`, and the consumer fills defaults
  (D22).
- `functions = TRUE` (the default) keeps table-function rows with
  constant string arguments in an `args` list column.
- `errors = "collect"` makes a failing statement a `kind = "error"` row
  with its message, as openlineage-sql's `errors`.

### 7.2 `sql_columns()`

PostgreSQL only in v0.1.0. One row per `ColumnRef`: `input`, `stmt`,
`qualifier`, `column`, `star`, `clause` (`select`, `where`, `join`,
`group`, `having`, `order`, `set`, `returning`, `other`) and
`relation`: the one the qualifier names in scope, or the only one in
scope when unqualified, else `NA`. With no catalog, an unqualified
column over two tables stays unresolved. Other dialects raise
`zusql_dialect_error` until a later version adds their walkers.

## 8. Fingerprints, normalisation, tokens and splitting

### 8.1 Fingerprints and normalisation

For PostgreSQL, `sql_fingerprint()` returns libpg_query's 16-character
hex string (the README gives `50fde20626009aba` for `SELECT 1`). It
ignores constants, formatting and comments, aiming at "a superset of
the Postgres `queryid` mechanism":

- `mode = "pg18"` (the PostgreSQL default): in `SELECT` and DML an alias
  replaces the relation name and schemas are ignored, as PostgreSQL
  18's `queryid`.
- `mode = "pg17"`: `PG_QUERY_FINGERPRINT_RANGEVAR_PG17_COMPAT`, as
  PostgreSQL 17 and libpg_query 17 and earlier.
- `full_relname = TRUE`: `PG_QUERY_FINGERPRINT_FULL_RELNAME`, so digit
  runs in names (`orders_2024_01`) count.

Values hold within a PostgreSQL major and libpg_query minor only (18.1.0
changed them for set-operation chains over 100 deep).

For every dialect, `mode = "tokens"` (the default outside PostgreSQL)
hashes the token stream with xxHash after dropping comments and
whitespace, folding the case of every unquoted word, keyword or not, and
replacing literals and parameters with one marker. Folding every word
means a keyword added in a re-pin (127 in Spark since 3.5) cannot change
a hash (D20). It groups queries that differ only in constants and
layout; it is not libpg_query's fingerprint and does not match
pganalyze's (D12).

`sql_normalize()` replaces constants with placeholders, keeping all else
byte for byte. For PostgreSQL it is `pg_query_normalize()`, with
`utility = TRUE` for `pg_query_normalize_utility()`; 18.1.0 fixed a heap
out-of-bounds write and read there for crafted utility statements
(GHSA-6ggm-xmc9-8ffg), which sets the version floor. libpg_query
numbers `$n` after the highest placeholder already present.

For the other dialects the same rules hold, in each dialect's own
spelling (D29): `$n` for DuckDB, `?n` for SQLite, `?` for Spark, which
has only `?` and `:name` (`$1` does not even tokenize; in SQLite it is a
named parameter). Only literals that the parse tree marks as literals
are replaced, as libpg_query does, so the numbers in `DECIMAL(10,2)`
stay. `sql_valid(sql_normalize(x, d), d)` holds over every corpus.

### 8.2 Statements, tokens, parameters and splitting

`sql_statements()` gives each statement's kind (the root node's kind),
`is_query`, and its `start` and `end`. `sql_split()` returns statement
text with `start` and `end` attributes. For PostgreSQL it uses
`pg_query_split_with_parser()` or, for input with syntax errors,
`pg_query_split_with_scanner()`; for the others it splits on the
dialect's tokenizer, so a `;` inside a string or comment never splits.

`sql_tokens()` gives `start`, `end`, `text`, `class` and `token`. `class`
is common to all dialects (`keyword`, `identifier`, `string`, `number`,
`operator`, `parameter`, `comment`, `punctuation`); `token` is the
dialect's own name. For PostgreSQL that comes from
`pg_query_scan_tokens()`, new in 18.1.0 and free of protobuf, with
`keyword` (`NO_KEYWORD` to `RESERVED_KEYWORD`) as an extra column.
Comments are tokens, whitespace is not; token numbers change between
versions, so only names reach R.

`sql_parameters()` lists placeholders in order with their spelling and
position: `$1` (PostgreSQL, DuckDB), `?` and `?1` (SQLite, DuckDB,
Spark), `:name` (SQLite, Spark), `@name` and `$name` (SQLite), each as
its tokenizer recognises it.

As built for PostgreSQL in Stage 2 (2026-12-09, #4):

- `kind` is libpg_query's name for the root node, as its JSON spells it
  (`"SelectStmt"`, `"CreateStmt"`), never translated (D12).
- `is_query` is `TRUE` for the statements PostgreSQL plans as queries
  (`SelectStmt`, which covers `VALUES` and `TABLE`, `InsertStmt`,
  `UpdateStmt`, `DeleteStmt`, `MergeStmt`) and `FALSE` for the rest,
  exactly the complement of `pg_query_is_utility_stmt()`: `EXPLAIN`,
  `CREATE TABLE AS`, `COPY (query)`, `PREPARE` and `DECLARE` are utility
  statements whatever query they hold.
- `sql_split()` returns a character vector with integer attributes
  `input`, `start` and `end`; `input` because it is vectorised. Its
  statements are those of `sql_statements()`, which starts each at its
  first token and runs the last to the end of the element when
  libpg_query gives it no length. The scanner, used only for an element
  the parser rejects, starts each statement just after the previous
  `;`, and keeps only stretches with a keyword in them, as
  `pg_query_split_with_scanner()` does. The `;` that ends a statement is
  never in its text.
- `sql_valid()` is `FALSE` for an element the grammar rejects and `NA`
  for `NA`; an encoding error, a limit or an allocation failure is still
  raised, since none of them says whether the SQL is valid.
- `sql_parameters()` is the `"parameter"` rows of `sql_tokens()`:
  PostgreSQL's scanner reports `$n` as `PARAM`, and its `?` is an
  operator and `:name` a `:` and an identifier, so neither is a
  parameter.
- PostgreSQL's WARNINGs (patch 1's buffer) are relayed as
  `zusql_warning`s, one per line, from `sql_statements()`,
  `sql_valid()` and `sql_split()`. libpg_query returns the warnings of
  an element its parser accepts only. The C glue splits the buffer
  into lines and drops each line's level (`WARNING:  `), so R runs no
  regular expression on it. A NULL buffer from a call that succeeded is
  a copy that failed: `ZUSQL_ENOMEM`, not "no warnings"
  (alloc-failure, 2026-12-09).

## 9. Dialect specifics, deparsing and PL/pgSQL

### 9.1 Per-dialect rules

- **PostgreSQL** is PostgreSQL 18.6's grammar, unextended.
- **SQLite** is the pinned release's default grammar, with
  `update_delete_limit` as the one option (D27).
- **Spark** is Spark 4.3.0's grammar (D17) with Delta's tried first,
  under the settings of §5. `CREATE STREAMING TABLE`, `CREATE
  MATERIALIZED VIEW` and `CREATE FLOW` are in Spark's grammar since
  4.1.0 and `AUTO CDC` since 4.3.0, so they parse. Databricks-only
  syntax, such as `COPY INTO` (Spark 4.3.0 has no `COPY` token), is out
  of scope (D26): a failed parse whose tokens open a known
  Databricks-only statement raises `zusql_databricks_error`, a subclass
  of `zusql_parse_error`.
- **DuckDB** is the pinned release's core grammar, without extension
  grammar (D28).

A statement a dialect's grammar rejects is a `zusql_parse_error`
naming the dialect: no fallback grammar, no partial tree (D7). The
README keeps one measured table: a set of statements (FROM-first
queries, `EXCLUDE`, `PIVOT`, `QUALIFY`, `ASOF JOIN`, `GROUP BY ALL`,
list and struct literals, `FROM 'data.parquet'`, backtick paths,
`INSERT ... ON CONFLICT`, window frames) against the four dialects, as
measured before release.

### 9.2 Deparsing

PostgreSQL only. libpg_query deparses from protobuf only
(`pg_query_deparse_protobuf()` and `_opts()`), so `sql_deparse()` takes a
parse's retained protobuf or a raw vector holding a
`pg_query.ParseResult`. `pretty = TRUE` sets `pretty_print`;
`comments = TRUE` passes the comments
`pg_query_deparse_comments_for_query()` finds. Raw vectors from
elsewhere are untrusted: 18.1.0's deparser checks pointers strictly, upb
caps nesting, and `PG_QUERY_DEPARSE_NO_STRICT_CHECKS` stays undefined.
Deparsing an edited node table needs an encoder (D21). A parse from
another dialect is a `zusql_dialect_error`.

### 9.3 PL/pgSQL

`sql_plpgsql()` calls `pg_query_parse_plpgsql()` and returns the node
table of its `plpgsql_funcs` JSON (`PLpgSQL_function`,
`PLpgSQL_stmt_return`, `PLpgSQL_expr`); embedded SQL stays text.

## 10. Testing and validation

Every dialect has an oracle that knows whether a statement parses, and
the table walkers have one that knows what a statement reads.

- **PostgreSQL:** libpg_query's own `*_tests.c` cases decide accept or
  reject and `summary_tests.c` the tables, over 233 regression files.
- **SQLite:** `RSQLite` preparing on an empty database decides accept
  or reject; tables are hand-labelled and checked by the differential;
  the corpus is SQLite's TCL tests and sqllogictest.
- **Spark:** committed `zuspark` results and Spark's golden files decide
  accept or reject, and Spark's analyzer plans the tables, over Spark's
  `sql-tests` (368 inputs).
- **DuckDB:** DuckDB's `test/sql` markers and committed DuckDB CLI
  results decide accept or reject, and committed `json_serialize_sql`
  trees the tables, over DuckDB's `test/sql` (5,243 files).

In detail:

- **PostgreSQL upstream cases.** A development-only script extracts
  inputs and expected outputs from libpg_query's `parse`, `fingerprint`
  (1.1 MB), `fingerprint_opts`, `normalize`, `normalize_utility`,
  `split`, `scan`, `summary` and `deparse` `*_tests.c` files and
  `plpgsql_samples`, as small fixtures committed with their tag.
- **PostgreSQL regression corpus.** `test/sql/postgres_regress/` (233
  files, 4.35 MiB, PostgreSQL licence), 13 PL/pgSQL and 150
  `deparse-depesz` files: every statement that parses satisfies
  `parse(deparse(parse(s))) == parse(s)` without locations, as
  `test/deparse.c` checks. Not shipped; a `ZUSQL_SLOW_TESTS` job reads
  it from the pinned tag. The node table rebuilt as lists equals
  `zujson::json_parse()` of the same JSON, within its depth limit.
- **SQLite.** Each corpus statement is prepared by `RSQLite` on an empty
  in-memory database. "syntax error", "incomplete input" and
  "unrecognized token" mean rejected; any other result, such as "no such
  table", means it parsed. `zusql` must agree on every statement. The
  test skips when `RSQLite` is absent or bundles a different SQLite
  release than the pin (D14).
- **Spark.** Spark's `sql-tests` inputs at the pinned tag, with their
  golden files: a parse error there is a rejection, and the analyzer
  plans name the relations read. Results from a live server through
  `zuspark` (`PARSE_SYNTAX_ERROR` or not) are generated on the
  maintainer's machine and committed with the server version. Spark
  3.5.x's `sql-tests` inputs, which 3.5's parser accepted, must parse
  under the 4.3.0 grammar too: the oracle for D17.
- **DuckDB.** DuckDB's `test/sql` at the pinned tag (MIT) is fetched in
  a `ZUSQL_SLOW_TESTS` job, as `zugodb`'s conformance runner fetches it,
  and read with a port of its sqllogictest reader: `statement ok` and
  `query` mean accepted, `statement error` with "Parser Error" means
  rejected. Results from the DuckDB CLI (parses or not, and
  `json_serialize_sql` trees for `SELECT`) are generated once on the
  maintainer's machine and committed with the DuckDB version. The CLI
  runs `CALL add_grammar_extension('shell')` at start
  (`tools/shell/shell.cpp`), which makes a bare `tbl` or `1 + 1` a
  statement, so the generating script runs `RESET
  active_grammar_extensions` first. The
  `duckdb` package is not used in tests either (D13).
- **Cross-dialect differential.** Portable statements (plain `SELECT`,
  `INSERT`, `UPDATE`, `DELETE`, joins, CTEs, subqueries) give the same
  `sql_tables()`, `sql_split()` and `sql_parameters()` rows in all four
  dialects where all four accept them. A difference is a finding.
- **lean-linq corpus** (D31). lean-linq's `Tests/golden/postgres.golden`
  and `sqlite.golden` at a pinned commit (405 cases each: case name, SQL,
  parameters in binding order), copied by a development script with its
  MIT licence. Generated SQL is not hand-written SQL, so it reaches
  forms the upstream corpora rarely use (quoted aliases everywhere,
  `NULLS FIRST`, nested parentheses, named and numbered placeholders).
  - Accept: every SQLite case parses with `dialect = "sqlite"`, which
    lean-linq's own suite checks against a real SQLite database; every
    PostgreSQL case parses with `dialect = "postgres"`, which its
    integration suite runs against a real PostgreSQL server.
  - The PostgreSQL goldens spell placeholders `:name`, which is not
    PostgreSQL syntax: lean-linq's driver (`LeanLinq/Driver/Postgres.lean`)
    rewrites them to `$k` in binding order, longest name first, outside
    quoted text, before they reach the server. The fixture script applies
    that same rewrite and records it, so the corpus is what PostgreSQL
    receives.
  - Parameters: `sql_parameters()` finds exactly the golden's names
    (SQLite) or `$1` to `$n` (PostgreSQL).
  - Tables: the goldens record none, so the oracle is the differential:
    each case gives the same `sql_tables()` rows in both dialects.
  - MySQL and SQL Server goldens are not used (D1); lean-linq has no
    Spark or DuckDB output.
- **Hostile input.** The upstream fuzz targets (`fuzz_parser.c`,
  `fuzz_plpgsql.c`, `fuzz_protobuf.c`) through the R API; a fuzz harness
  per dialect over `sql_parse()` with the corpora above as seeds;
  100,000-deep `%` and `UNION` chains and nested parentheses in every
  dialect (the memoisation case of §4.4); truncated and bit-flipped
  protobuf to `sql_deparse()`; invalid UTF-8; every `sql_limits()`
  field. Each is an error, none a crash under ASan, UBSan or valgrind;
  `ZUSQL_SKIP_HEAVY` skips the large cases.
- **Allocation failure** (2026-12-09, #26). `tests/c/test_alloc.c`
  fails each allocation of the calls zusql makes into libpg_query and
  its own layer in turn, alone and with every later one, on small inputs
  and a SELECT of 20,000 items. Its oracle is the same workload run with
  none failed: each call gives that result or `ZUSQL_ENOMEM`, and the
  next run with none failed gives it again. `alloc-failure.yml` fails
  each allocation of `tools/alloc-exercise.R`, R's own included, and
  requires each run that reaches zusql's "out of memory" to retry and get
  the right result.
- **Hygiene.** Only `R_init_zusql` is exported (`zubin`'s `abi` test);
  no parse changes the process's file descriptors; no C++ exception
  reaches R; the generated parsers regenerate byte for byte from their
  pins, and the DuckDB grammar matches its checksum, in a development
  job.
- **Pins.** A weekly workflow compares each pin with its upstream's
  latest release and files an issue when one moves, as the gctorture
  schedule does (D20).

## 11. Roadmap

The order of work, its stages and their exit criteria are in
[roadmap.md](roadmap.md).

## 12. Decisions

All are **(C)**: this RFC decides them and the maintainer may overturn
any of them.

- **D1 (C).** Build `zusql` despite `polyglotSQL`: breadth goes to
  `polyglotSQL`, engine exactness in the four dialects the family uses
  goes here, with no Rust. The vendoring stage re-reads `polyglotSQL`'s
  NEWS; if it gains engine-exact parsers for these dialects, stop here.
  Re-read on 2026-12-09 (Stage 1): CRAN still has 0.1.3 (2026-11-10).
  Its NEWS for 0.1.0 to 0.1.3 records `polyglot-sql` crate updates (0.6.2
  to 0.14.1), new dialects (SAP HANA, Vertica), transpile and semantic
  error classes and build changes, and no engine-exact parser for
  PostgreSQL, SQLite, Spark or DuckDB. The build goes on.
- **D2 (C).** Vendor libpg_query whole at a release tag, with the two
  §4.6 patches and no others; no hand-trimming in v0.1.0 (D19).
  Upstream's compiler flags are not carried over (D18). Amended by the
  vendoring stage on 2026-12-09: five patches, the two plus one for the
  compiler warnings R CMD check counts, one making `pg_query_exit()`
  safe for `R_unload_zusql`, and D18's `pg_config.h` patch for MinGW's
  format checks (§4.6, "As vendored"). Amended again on 2026-12-09
  (#26): six, with `0006-alloc-failure`, so that running out of memory
  is an error and not a crash (§4.6, "Patch 6").
- **D3 (C).** A minimal JSON walker in C builds PostgreSQL's node table,
  not `zujson`: the JSON is the vendored code's own output, `zujson` has
  no C API, and its list route costs a second pass and a depth cap.
- **D4 (C).** The tree is a flat preorder table with `subtree_end`, the
  `zuhtml` shape, with the same columns in every dialect; deep lists and
  raw JSON on request, PostgreSQL only.
- **D5 (C).** PostgreSQL's `sql_tables()` builds on
  `pg_query_summary()`, inheriting upstream's context and CTE tests;
  the other dialects get a walker each over their own rule names.
- **D6 (C).** Positions are 1-based character offsets into UTF-8 text,
  converted in C from each parser's byte offsets.
- **D7 (C).** Each dialect only through its engine's own grammar:
  libpg_query for PostgreSQL, SQLite's `parse.y` through Lemon, Spark's
  and Delta's `.g4` files through ANTLR4, DuckDB's
  `inlined_grammar.gram` through §4.4's engine. No approximated or
  hand-ported grammar, no fallback from one dialect to another, no
  partial trees. This replaces "PostgreSQL only".
- **D8 (C).** PostgreSQL parses retain protobuf as a raw vector, never a
  pointer.
- **D9 (C).** No C API in v0.1.0; every proposed consumer, `zuspark` and
  `zugodb` included, calls R. `zugodb` needs a pre-flight check only
  after its engine refuses a statement, so it can call
  `sql_valid(x, "duckdb")` from R then. The glue stays free of R so a
  later `LinkingTo` static archive, in `zuarrow`'s `libzuarrow.a`
  pattern, remains possible. §4.4's engine has an internal header only.
- **D10 (C).** No `Imports`; conditions use `structure(class = ...)`.
- **D11 (C).** One package with one native parser per dialect. Rejected:
  a sibling package for Spark (size, install time and licences all fit
  in one, §4.5); one ANTLR runtime for all (the grammars-v4 PostgreSQL
  and SQLite grammars are approximations and lose libpg_query's
  fingerprint, deparse, summary and PL/pgSQL); one PEG engine for all
  (PostgreSQL's and SQLite's grammars are LALR and Spark's relies on
  ANTLR's prediction and predicates, so each would be a hand port).
- **D12 (C).** The shared contract is statements, validity, splitting,
  tokens with a common class, parameters, the node table's columns,
  `sql_tables()`, token fingerprints and token normalisation. `kind`
  values stay each grammar's own. libpg_query fingerprints,
  `sql_columns()`, deparsing and PL/pgSQL are PostgreSQL only and raise
  `zusql_dialect_error` elsewhere.
- **D13 (C).** DuckDB runs on a token-level packrat engine private to
  `zusql`, not on `zupeg` and not through the `duckdb` package. `zupeg`
  first would cost its own ten or so stages and a CRAN acceptance before
  `zusql` could release, then a `zupeg` release for every DuckDB quirk
  that needs an engine change, for a single exact user: no other dialect
  can run on a PEG engine exactly. The engine stays a separate C module
  so `zupeg` can take it later.
- **D14 (C).** The SQLite grammar is pinned to RSQLite's CRAN version,
  which equals the SQLite version it bundles since 3.52.0; the two move
  together.
- **D15 (C).** `dialect` has no default and no global option. A default
  would parse one dialect's SQL with another's grammar without saying
  so.
- **D16 (C).** Generated parsers (Lemon's, ANTLR's) are generated on
  the maintainer's machine from pinned inputs and committed. Installing
  needs a C and C++17 compiler only; no Java and no Lemon build. DuckDB's
  grammar is the exception: it is text read at run time (D30).
- **D17 (C).** Pin Spark's grammar to 4.3.0, the latest release, and
  claim every Spark from 3.5 on, since the grammar only grew between
  them (§4.3). One grammar, not one per Spark version; whether a
  statement runs on an older server is Q8.
- **D18 (C).** Vendor libpg_query for Windows unchanged: no
  `pg_config.h` patch unless a Windows test fails. Its `/* 32-bit */`
  block sets `SIZEOF_VOID_P` and `SIZEOF_SIZE_T` to 4 on Win64, which
  turns off `USE_FLOAT8_BYVAL` and truncates `%zu` and `%p` in
  PostgreSQL's own `snprintf` but touches no parse; this is reported
  upstream. Upstream's `-f`, `-W` and `-O` flags are dropped, since CRAN
  warns on them. On 2026-12-09 the Windows check failed (MinGW's
  `printf` format archetype), so `0005-mingw-printf-format` patches the
  MinGW block of `pg_config.h`; the 32-bit block is left as it is
  (§4.6, "As vendored").
- **D19 (C).** Accept the installed-size NOTE and explain it in
  `cran-comments.md` as compiled code in `libs`. Never ship libpg_query's
  C++ `pg_query.pb.*` files (11.6 MB). Dropping upb saves about 0.5 MB at
  the cost of internal APIs and is done only if CRAN objects.
- **D20 (C).** Any grammar re-pin is a `zusql` minor version; a patch
  version carries `zusql` fixes and security re-pins that leave the
  grammar unchanged. Re-pins are batched at most quarterly, one pull
  request per dialect gated by its oracle. SQLite follows RSQLite's CRAN
  version, DuckDB re-pins only on releases whose grammar file changed
  (it changed in the patch release 2.0.1, from 74,830 to 78,849 bytes),
  Spark on x.y.0 releases, PostgreSQL with libpg_query. A weekly
  workflow watches the pins.
- **D21 (C).** Deparsing edited trees through `zuproto` (0.1.1 on CRAN,
  with `proto_pool_add()` and `proto_from_json()`) is v0.2.0 work, with
  `zuproto` in `Suggests` and a `pg_query.binpb` descriptor set made at
  vendoring time; the retained protobuf (D8) is its byte-level oracle.
- **D22 (C).** `sql_tables()` returns names as written and never
  resolves them through `search_path`, which needs a catalog. The
  consumer, `openlineage`, fills defaults. If defaults are added later
  they are `default_catalog` and `default_schema`, after `zusql`'s
  columns, and fill only missing parts.
- **D23 (C).** Keep `sql_parse()` and `sql_dialects()` although
  `polyglotSQL` exports both. Users who load both packages qualify the
  call.
- **D24 (C).** No table of the Spark release each construct appeared
  in. Between 3.5.0 and 4.3.0, 61 labels were added, 5 removed and 34
  changed their body, and many constructs have no label, so a label
  table is wrong both ways. `dialect = "spark"` answers "valid Spark
  4.3.0 SQL". If checking against an older server is ever needed, the
  route is a second generated parser for that release.
- **D25 (C).** Of Spark's seven parser settings, expose
  `enforce_reserved_keywords` and `double_quoted_identifiers`, both
  `FALSE`; fix the rest at their defaults; no `ansi` option (§4.3).
- **D26 (C).** Databricks-only syntax is out of scope: no published
  grammar exists, and the Databricks dialects of SQLGlot and others are
  hand-written over Spark's, which D7 excludes. Known Databricks-only
  openings raise `zusql_databricks_error`; Spark's refused-at-parse
  statements raise `zusql_parse_error`.
- **D27 (C).** SQLite's default grammar plus one option,
  `update_delete_limit`, done as SQLite does it (§4.2).
- **D28 (C).** DuckDB's core grammar only; no extension grammar.
- **D29 (C).** `sql_normalize()` writes each dialect's own placeholder,
  numbering after those present, and replaces only literals the parse
  tree marks (§8.1).
- **D30 (C).** DuckDB's grammar ships verbatim and is loaded once at run
  time, as DuckDB does, overturning compile-to-C for this dialect.
- **D31.** Added 2026-12-09 at the maintainer's request: lean-linq's
  PostgreSQL and SQLite golden files are a test corpus (§10), pinned to a
  commit and committed as fixtures with lean-linq's licence noted in
  `inst/COPYRIGHTS`. Only its goldens are used; no Lean toolchain runs in
  CI or on the maintainer's machine. The pin is commit
  `96093f6054838b2654a2391e4ab67e89caccd0b8` (2026-11-21, lean-toolchain
  v4.35.0), named 2026-12-09 (#24). It is shared with `zulinq` (RFC 0084,
  D14), whose exporter is built against the same commit, so the SQL these
  tests parse is the SQL `zulinq` emits: the two pins move together, and
  `zulinq` applies the same `:name` to `$k` rewrite, which
  `tools/vendor/lean-linq-fixtures.R` mirrors from lean-linq's
  `LeanLinq/Driver/Postgres.lean` and `Wire.lean` at the pin (it stops if
  either file changes).
- **D32.** Added 2026-12-09 (Stage 2, #4): limits are an argument, never
  an option. Every function that reads SQL takes `limits = sql_limits()`,
  and `sql_limits()` returns a classed list that is checked again when
  used, since a list can be edited. A session-wide option would change a
  call's result without the call saying so, which D15 rules out for
  `dialect`; the family passes limits the same way (`zuhtml`'s
  `html_limits()`, `zuarchive`'s `archive_limits()`, `zujose`'s
  `jose_limits()`). A limit's unit is in its name; `max_bytes` counts the
  bytes of one element of `x` in UTF-8, checked before any parser reads
  it. §5's `sql_limits()` signature stands; `max_nodes` arrives with the
  node table (Stage 3).

## 13. Acceptance criteria for v0.1.0

- Every PostgreSQL upstream case of §10 matches libpg_query at the
  pinned tag, and every corpus statement that parses round-trips.
- For SQLite, Spark and DuckDB, `zusql` agrees with the dialect's oracle
  on every corpus statement, accept or reject, or the README lists each
  disagreement with an issue.
- The cross-dialect differential passes; every behaviour in §6 to §9 and
  every `sql_limits()` field has a test.
- Every §10 hostile input is an error, none a crash under the
  sanitizers, and no C++ exception reaches R.
- `R CMD check --as-cran` is clean on all r-actions legs, Windows and
  the r-devel containers included, offline, with `zujson` and `RSQLite`
  absent; no compiled-code NOTE, and the size NOTE explained in
  `cran-comments.md`.
- One pull request per roadmap stage. A stage that needs a second pull
  request moves scope to later work, not the release.

## 14. Questions settled on 2026-12-09

Each question was answered by an expert sub-agent's researched
recommendation, accepted by the maintainer except Q6, where the names
are kept. The numbers stay so that references elsewhere resolve.

- **Q1.** Does Rtools build the tree unchanged? Very likely, with no
  `pg_config.h` patch; upstream's compiler flags are dropped (D18).
  Answered by Stage 1: it builds, but R CMD check needed a five-line
  `pg_config.h` patch for MinGW's format checks (D18).
- **Q2.** Size: accept the NOTE (D19).
- **Q3.** Following four upstreams: grammar re-pins are minor versions,
  batched at most quarterly, watched weekly (D20).
- **Q4.** Protobuf through `zuproto`: v0.2.0 (D21).
- **Q5.** `search_path` or defaults: neither in v0.1.0 (D22).
- **Q6.** The `sql_parse()` collision: keep the names (D23).
- **Q7.** A C API: not in v0.1.0 (D9).
- **Q8.** A table of the Spark release each construct appeared in: no
  (D24).
- **Q9.** Spark's parser settings: two options, the rest fixed (D25).
- **Q10.** Databricks-only syntax: out of scope, with its own error
  class (D26).
- **Q11.** SQLite compile-time options: the default grammar plus
  `update_delete_limit` (D27).
- **Q12.** DuckDB extension grammar: core only (D28).
- **Q13.** Placeholder style: each dialect's own (D29).
- **Q14.** DuckDB's grammar: loaded at run time (D30).

## 15. Sources and verification

Checked on 2 November 2026:

- [libpg_query](https://github.com/pganalyze/libpg_query) at
  [18.1.0](https://github.com/pganalyze/libpg_query/releases/tag/18.1.0)
  (`18-latest` is three commits ahead; `17-6.2.5` was released the same
  day, `18.0.0` on 2026-05-21): README,
  [`pg_query.h`](https://github.com/pganalyze/libpg_query/blob/18-latest/pg_query.h)
  (identical on the branch),
  [CHANGELOG](https://github.com/pganalyze/libpg_query/blob/18-latest/CHANGELOG.md),
  [CI](https://github.com/pganalyze/libpg_query/blob/18-latest/.github/workflows/ci.yml),
  [`test/`](https://github.com/pganalyze/libpg_query/tree/18-latest/test)
  and the [fingerprinting rules](https://github.com/pganalyze/libpg_query/wiki/Fingerprinting).
- [`polyglotSQL`](https://github.com/StrategicProjects/polyglot-sql-r)
  `NAMESPACE` and `R/parse.R`, its
  [CRAN checks](https://cran.r-project.org/web/checks/check_results_polyglotSQL.html),
  and [polyglot](https://github.com/tobilg/polyglot) (MIT).
- The §1.3 repositories, each confirmed with `gh api` and `curl`, with
  openlineage-sql's `INTERFACE.md`, `impl/Cargo.toml` and
  `openlineage_sql.pyi`, pglast's `pyproject.toml` and `__init__.py`,
  and sqllineage's `runner.py`.
- [`openlineage`](https://github.com/pedrobtz/openlineage),
  [`zujson` design](https://github.com/pedrobtz/zujson/blob/main/.agents/design-zujson.md)
  §§4, 9, 15, [`zuhtml` design](https://github.com/pedrobtz/zuhtml/blob/main/.agents/design.md)
  §4, [`zuproto` design](https://github.com/pedrobtz/zuproto/blob/main/.agents/design.md)
  and [`quak`](https://github.com/pedrobtz/quak) `R/tables.R`, `R/lake.R`.
- [CRAN Repository Policy](https://cran.r-project.org/web/packages/policies.html),
  [PostgreSQL licence](https://www.postgresql.org/about/licence/).
- crandb for every package and name in §1.2 and §3; `zuproto` and
  `dastash` are `not_found`.

Checked on 9 December 2026:

- [DuckDB](https://github.com/duckdb/duckdb) tags `v1.5.6`
  (2026-09-28), `v2.0.0` (2026-10-21) and `v2.0.1` (2026-11-20):
  `third_party/libpg_query` present at the first only;
  `src/parser/peg/` and `inlined_grammar.gram` at `v2.0.1`;
  [duckdb-legacy-parser](https://github.com/duckdb/duckdb-legacy-parser)
  (MIT); DuckDB's documentation and blog on the PEG parser; duckdb-r's
  bundled extensions and `duckdb`'s CRAN install times.
- [Spark](https://github.com/apache/spark) `SqlBaseLexer.g4` and
  `SqlBaseParser.g4` at tags `v3.5.0`, `v3.5.7`, `v4.0.0`, `v4.1.0`,
  `v4.2.1` and `v4.3.0`, compared line by line and keyword by keyword
  for §4.3;
  [Delta](https://github.com/delta-io/delta) `DeltaSqlBase.g4`;
  [ANTLR](https://github.com/antlr/antlr4) 4.13.2 (2024-08-03), the
  latest release; [axiom](https://github.com/facebookincubator/axiom)
  (Apache-2.0), built locally against the runtime.
- [SQLite](https://github.com/sqlite/sqlite) `src/parse.y`,
  `src/tokenize.c` and `tool/lemon.c`.
- [cpp-peglib](https://github.com/yhirose/cpp-peglib) v1.31.0, loading
  DuckDB 2.0.1's grammar locally; chpeg, PackCC and LPeg by README.
- [`zuspark`](https://github.com/pedrobtz/zuspark) `.agents/design.md`
  and `R/sql.R`; [`zugodb`](https://github.com/pedrobtz/zugodb)
  `.agents/design.md`, its vendored parser and libzugodb's conformance
  runner; `rfcs/plans/zugodb.md`.

Checked on 9 December 2026 for §14: libpg_query's CI on `18-latest`
and its Windows build flags; `tools:::.check_make_vars`; `variplex`'s
vendored ANTLR runtime; CRAN's check pages for `duckdb`, `arrow`,
`polyglotSQL` and `variplex`; libpg_query 18.1.0 compiled locally;
RSQLite's `src/Makevars` and bundled amalgamation; Debian's sqlite3
`debian/rules`; Spark's `parsers.scala` and SQLConf at 4.3.0; Databricks'
ANSI documentation; DuckDB's `GrammarExtension`, `inlined_grammar.hpp`,
`compiled_grammar.cpp` and `tools/shell/shell.cpp` at 2.0.1; the
extension repositories named in §4.4; openlineage-sql's `INTERFACE.md`
and OpenLineage's naming spec; `polyglotSQL` 0.1.3's and `sqlparseR`'s
exports; `zuproto` 0.1.1's exports; `zugodb`'s, `zutable`'s and
`zuray`'s designs.

Not verified for this draft: that Rtools builds the tree (D18), with no
MinGW toolchain available; that PostgreSQL 18's code is correct without
`-fwrapv`; the GCC version in Rtools for R 4.6; installed
sizes, and the Spark sizes at the pinned release rather than axiom's 3.4
(§4.5); the §4.6 patch sizes, and whether R CMD check flags every symbol
code search found; that `pg_query_summary()` fills `catalog` for
three-part names and sees table functions; the SQLite parser's size and
the count of action-raised errors that precede table lookup; the count
and nature of Spark's predicates; the DuckDB engine's size, which no
prototype has measured; that DuckDB's `test/sql` markers separate parse
errors from binder errors cleanly; the two or three containers per AST
level of §3; s390x and the `_WIN32` size macros; whether the parsers
assume UTF-8; and, in §1.3, pg_query_go's fingerprint and normalise
function names (seen only in its README's benchmarks); the DuckDB
grammar's load time; that upb's JSON decoder accepts libpg_query's JSON
(D21); Databricks' default for double-quoted identifiers; the error Spark
raises when `?` and `:name` are mixed; and extensions outside the
`duckdb` organisation that add grammar. The roadmap's `full` stages
settle most of these.

[admission]: https://github.com/pedrobtz/packages/blob/main/rfcs/candidates/base-layer-candidates.md#2-the-admission-test
[more]: https://github.com/pedrobtz/packages/blob/main/rfcs/not-started/0081-zulake-delta-lake-tables-on-azure.md
