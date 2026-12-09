# Limits on the input zusql reads

Every function that reads SQL checks each input against these limits
before a parser sees it, so untrusted text cannot make zusql allocate
much more than it should. Limits are per call, not a global option: pass
the result as the `limits` argument. An input over a limit raises a
`zusql_limit_error`, with fields `input` (which element of `x`), `limit`
(the limit's name), `value` (the limit) and `size` (the input's size).

## Usage

``` r
sql_limits(max_bytes = 64 * 2^20)
```

## Arguments

- max_bytes:

  Longest input, in bytes of UTF-8. A whole number from 1 to
  `.Machine$integer.max`, the longest string R holds. An input of
  exactly `max_bytes` bytes is read.

## Value

An object of class `zusql_limits`: a named list of the limits, as
doubles.

## See also

[`sql_tokens()`](https://pedrobtz.github.io/zusql/reference/sql_tokens.md),
[`sql_statements()`](https://pedrobtz.github.io/zusql/reference/sql_statements.md)
and the other functions that take `limits`.

## Examples

``` r
sql_limits()
#> <zusql_limits>
#>   max_bytes 67108864

# Refuse anything longer than 1 KiB:
lim <- sql_limits(max_bytes = 1024)
try(sql_tokens(strrep("SELECT 1; ", 200), "postgres", limits = lim))
#> Error in sql_tokens(strrep("SELECT 1; ", 200), "postgres", limits = lim) : 
#>   Input 1 has 2000 bytes, more than `max_bytes` (1024).
```
