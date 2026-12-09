# Statements in SQL, and whether SQL is valid

`sql_statements()` parses each element of `x` with the dialect's grammar
and returns one row per statement. `sql_valid()` answers, per element,
whether the grammar accepts it. `sql_split()` returns the text of each
statement.

## Usage

``` r
sql_statements(x, dialect, limits = sql_limits())

sql_valid(x, dialect, limits = sql_limits())

sql_split(x, dialect, limits = sql_limits())
```

## Arguments

- x:

  A character vector of SQL; each element holds any number of
  statements. `NA` elements have no rows. Strings are read as UTF-8 (a
  string marked `latin1` is translated first).

- dialect:

  The SQL dialect, one of `sql_dialects()$dialect`. There is no default:
  a default would parse one dialect's SQL with another's grammar without
  saying so.

- limits:

  Limits on each input, from
  [`sql_limits()`](https://pedrobtz.github.io/zusql/reference/sql_limits.md).

## Value

`sql_statements()`: a data frame with one row per statement and the
columns

- `input`: the element of `x` it comes from;

- `stmt`: its number within that element;

- `kind`: the kind of the parse tree's root, in the grammar's own names
  (for PostgreSQL, libpg_query's: `"SelectStmt"`, `"InsertStmt"`,
  `"CreateStmt"`, ...);

- `is_query`: `TRUE` for the statements PostgreSQL plans as queries
  (`SELECT`, `VALUES`, `INSERT`, `UPDATE`, `DELETE`, `MERGE`), `FALSE`
  for utility statements, as libpg_query's `pg_query_is_utility_stmt()`
  tells them apart;

- `start`, `end`: its first and last character, 1-based and inclusive,
  so `substr(x[input], start, end)` is its text.

`sql_valid()`: a logical vector as long as `x`, `NA` where `x` is `NA`.

`sql_split()`: a character vector with one statement per element, in
order, with integer attributes `input`, `start` and `end` as above.

## Details

For PostgreSQL the grammar is PostgreSQL's own, through libpg_query.
`sql_split()` takes the statements the parser finds, as libpg_query's
`pg_query_split_with_parser()` does; when the parser rejects an element,
it splits that element with the scanner instead, as
`pg_query_split_with_scanner()` does, so a `;` inside a string, a quoted
name or a comment never splits. The two can place a statement's start
differently: the parser's statement starts at its first token, the
scanner's just after the previous `;`, whitespace and comments included;
and the scanner keeps only stretches with a keyword in them, so the
`foo` of `"SELECT 1; foo"` is no statement. A statement's text never
includes the `;` that ends it.

A WARNING PostgreSQL's parser issues, such as "GLOBAL is deprecated in
temporary table creation", is signalled as a `zusql_warning` with fields
`dialect` and `input`. libpg_query keeps the warnings of an element the
parser accepts only: one it rejects signals none.

## Conditions

Errors inherit from `zusql_error`. A missing or unknown `dialect` is a
`zusql_dialect_error`; an element that is not valid UTF-8 is a
`zusql_encoding_error`; one longer than `limits$max_bytes` is a
`zusql_limit_error`. An element the grammar rejects is a
`zusql_parse_error` (fields `dialect`, `input`, `position`) from
`sql_statements()`, and `FALSE` from `sql_valid()`; `sql_split()` raises
it only when the scanner cannot read the element either. No rows of a
rejected element are returned.

## See also

[`sql_tokens()`](https://pedrobtz.github.io/zusql/reference/sql_tokens.md)
for the tokens of each statement.

## Examples

``` r
sql <- "SELECT 1; INSERT INTO t VALUES (';'); CREATE TABLE u (a int)"
sql_statements(sql, "postgres")
#>   input stmt       kind is_query start end
#> 1     1    1 SelectStmt     TRUE     1   8
#> 2     1    2 InsertStmt     TRUE    11  36
#> 3     1    3 CreateStmt    FALSE    39  60
sql_split(sql, "postgres")
#> [1] "SELECT 1"                   "INSERT INTO t VALUES (';')"
#> [3] "CREATE TABLE u (a int)"    
#> attr(,"input")
#> [1] 1 1 1
#> attr(,"start")
#> [1]  1 11 39
#> attr(,"end")
#> [1]  8 36 60
sql_valid(c(sql, "SELECT FROM WHERE", NA), "postgres")
#> [1]  TRUE FALSE    NA
```
