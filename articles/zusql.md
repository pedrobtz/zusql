# Get started with zusql

``` r

library(zusql)
```

R code often handles SQL it did not write: query logs, lineage, caches,
pre-flight checks. zusql parses that SQL exactly as PostgreSQL, SQLite,
Spark or DuckDB would, and returns the result as data frames. Every
section below uses this one query:

``` r

sql <- "INSERT INTO report
SELECT region, sum(amount) FROM s.orders
WHERE day = '2026-12-01' GROUP BY region"
```

## Parse a query

`sql_parse()` returns the statements and the parse tree. The tree is a
table with one row per node, in preorder, so the descendants of a node
are the rows from its `id` to its `subtree_end`: finding every column
under the `WHERE` clause is a range test, not a recursive walk.

``` r

p <- sql_parse(sql, dialect = "postgres")
p$statements
nodes <- p$nodes
where <- nodes[which(nodes$field == "whereClause"), ]
nodes[nodes$id > where$id & nodes$id <= where$subtree_end & nodes$kind == "ColumnRef", ]
```

## Every call names its dialect

There is no default dialect, so one dialect’s SQL is never quietly
parsed with another’s grammar. Each dialect uses its engine’s own
grammar, with no fallback: a statement it rejects is a
`zusql_parse_error` that carries the dialect and position.

``` r

sql_valid(sql, "duckdb")
sql_tokens(sql, "spark")
broken <- sub("GROUP BY", "GROUP", sql)
sql_valid(broken, "sqlite")
tryCatch(sql_parse(broken, "postgres"), zusql_parse_error = function(e) e$position)
```

## What a query reads and writes

`sql_tables()` lists each relation with its context: `report` is
written, `s.orders` is read. Names come back as written, because filling
in a default schema needs a catalog that zusql does not have.

``` r

sql_tables(sql, "postgres")
sql_tables(sql, "spark")
```

## Queries grouped by shape

A fingerprint ignores constants, layout and comments, so two queries
that differ only in their date have the same fingerprint. PostgreSQL
uses libpg_query’s fingerprint; the other dialects hash the token
stream.

``` r

later <- sub("2026-12-01", "2026-12-02", sql)
sql_fingerprint(c(sql, later), "postgres")
sql_fingerprint(c(sql, later), "duckdb")
sql_normalize(sql, "postgres")
```

## Where next

The [reference](https://pedrobtz.github.io/zusql/reference/index.html)
lists every function, including the PostgreSQL-only ones:
`sql_columns()`, `sql_deparse()` and `sql_plpgsql()`.
