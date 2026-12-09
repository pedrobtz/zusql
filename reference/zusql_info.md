# Report the vendored parsers and their versions

`zusql_info()` lists every vendored part compiled into the package, with
the version its compiled code carries. Use it in bug reports. The same
pins, with checksums and the local patches, are recorded in the source
package's `src/vendor/PROVENANCE`.

## Usage

``` r
zusql_info()
```

## Value

A data frame with one row per vendored part and the columns `part`,
`version` and `dialect`, the value of `dialect` the part serves.

## See also

[`sql_dialects()`](https://pedrobtz.github.io/zusql/reference/sql_dialects.md)
for the dialects and the grammar each parses.

## Examples

``` r
zusql_info()
#>          part version  dialect
#> 1 libpg_query  18.1.0 postgres
#> 2  PostgreSQL    18.6 postgres
#> 3         upb    36.2 postgres
#> 4  utf8_range    36.2 postgres
#> 5      xxHash   0.8.0 postgres
```
