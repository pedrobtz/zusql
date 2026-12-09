# Placeholders in SQL

`sql_parameters()` lists the placeholders in each element of `x`, in
order, as the dialect's scanner recognises them: a placeholder inside a
string, a quoted identifier or a comment is not one. For PostgreSQL that
is `$1`, `$2`, ... (PostgreSQL has no `?` or `:name`).

## Usage

``` r
sql_parameters(x, dialect, limits = sql_limits())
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

A data frame with one row per placeholder and the columns `input`,
`start`, `end` and `text`, as in
[`sql_tokens()`](https://pedrobtz.github.io/zusql/reference/sql_tokens.md).
A placeholder used twice has two rows.

## Conditions

Errors inherit from `zusql_error`. A missing or unknown `dialect` is a
`zusql_dialect_error`; an element that is not valid UTF-8 is a
`zusql_encoding_error` (fields `input`, and `byte`, the first byte that
starts no character); one longer than `limits$max_bytes` is a
`zusql_limit_error`; one the scanner cannot read (an unterminated string
or comment) is a `zusql_parse_error` with fields `dialect`, `input` and
`position`, the 1-based character where it failed.

## See also

[`sql_tokens()`](https://pedrobtz.github.io/zusql/reference/sql_tokens.md),
whose `"parameter"` rows these are.

## Examples

``` r
sql_parameters("SELECT * FROM t WHERE a = $1 AND b = '$2' AND c = $2", "postgres")
#>   input start end text
#> 1     1    27  28   $1
#> 2     1    51  52   $2
```
