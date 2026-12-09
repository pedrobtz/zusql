# List the SQL dialects zusql parses

Every function that parses SQL takes a `dialect`, one of the values of
`sql_dialects()$dialect`. Each dialect is parsed with the grammar its
engine uses itself, at the version shown.

## Usage

``` r
sql_dialects()
```

## Value

A data frame with one row per dialect and the columns `dialect` (the
value to pass as `dialect`), `grammar` (the engine whose grammar parses
it), `version` (that grammar's release) and `parser` (the vendored code
that runs it, with its version).

## See also

[`zusql_info()`](https://pedrobtz.github.io/zusql/reference/zusql_info.md)
for every vendored part.

## Examples

``` r
sql_dialects()
#>    dialect    grammar version             parser
#> 1 postgres PostgreSQL    18.6 libpg_query 18.1.0
```
