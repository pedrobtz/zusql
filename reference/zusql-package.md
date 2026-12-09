# zusql: Parse SQL in Four Dialects as Data

Parses SQL with the grammar each engine uses itself, for 'PostgreSQL',
'SQLite', 'Spark SQL' and 'DuckDB', and returns the result to R as data:
statements, validity, tokens, parameters, a flat table of parse-tree
nodes, the relations and paths a query reads and writes, and
fingerprints that group queries differing only in constants. Every call
names its dialect, and a statement that the dialect's grammar rejects is
reported as an error rather than approximated with another grammar.

## See also

Useful links:

- <https://github.com/pedrobtz/zusql>

- <https://pedrobtz.github.io/zusql/>

- Report bugs at <https://github.com/pedrobtz/zusql/issues>

## Author

**Maintainer**: Pedro Baltazar <pedrobtz@gmail.com> \[copyright holder\]

Authors:

- Pedro Baltazar <pedrobtz@gmail.com> \[copyright holder\]
