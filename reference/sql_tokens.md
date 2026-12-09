# Tokens of SQL, as the dialect's scanner reads them

`sql_tokens()` runs the dialect's own scanner over each element of `x`
and returns one row per token. Comments are tokens; whitespace is not.
The scanner does not check grammar, so `sql_tokens()` answers for SQL
the parser would reject, as long as every token is well formed.

## Usage

``` r
sql_tokens(x, dialect, limits = sql_limits())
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

A data frame with one row per token, in order, and the columns

- `input`: the element of `x` it comes from;

- `start`, `end`: its first and last character in that element, 1-based
  and inclusive, so `substr(x[input], start, end)` is `text`;

- `text`: the token as written;

- `class`: one of `"keyword"`, `"identifier"`, `"string"`, `"number"`,
  `"operator"`, `"parameter"`, `"comment"` and `"punctuation"`, the same
  in every dialect;

- `token`: the dialect's own name for the token;

- `keyword` (PostgreSQL only): PostgreSQL's category for a keyword, from
  `"UNRESERVED_KEYWORD"` to `"RESERVED_KEYWORD"`, and `"NO_KEYWORD"` for
  every other token.

## Details

For PostgreSQL the scanner is PostgreSQL's own, through libpg_query's
`pg_query_scan_tokens()`, and `token` is the name PostgreSQL's grammar
gives the token (`SELECT`, `IDENT`, `SCONST`, `ASCII_44` for a comma).
Token numbers change between PostgreSQL versions, so only names are
returned.

## Conditions

Errors inherit from `zusql_error`. A missing or unknown `dialect` is a
`zusql_dialect_error`; an element that is not valid UTF-8 is a
`zusql_encoding_error` (fields `input`, and `byte`, the first byte that
starts no character); one longer than `limits$max_bytes` is a
`zusql_limit_error`; one the scanner cannot read (an unterminated string
or comment) is a `zusql_parse_error` with fields `dialect`, `input` and
`position`, the 1-based character where it failed.

## See also

[`sql_parameters()`](https://pedrobtz.github.io/zusql/reference/sql_parameters.md)
for the placeholders alone,
[`sql_split()`](https://pedrobtz.github.io/zusql/reference/sql_statements.md)
and
[`sql_statements()`](https://pedrobtz.github.io/zusql/reference/sql_statements.md)
for statements.

## Examples

``` r
sql_tokens("SELECT a, 'b' FROM t -- note", "postgres")
#>   input start end    text       class       token          keyword
#> 1     1     1   6  SELECT     keyword      SELECT RESERVED_KEYWORD
#> 2     1     8   8       a  identifier       IDENT       NO_KEYWORD
#> 3     1     9   9       , punctuation    ASCII_44       NO_KEYWORD
#> 4     1    11  13     'b'      string      SCONST       NO_KEYWORD
#> 5     1    15  18    FROM     keyword        FROM RESERVED_KEYWORD
#> 6     1    20  20       t  identifier       IDENT       NO_KEYWORD
#> 7     1    22  28 -- note     comment SQL_COMMENT       NO_KEYWORD
```
