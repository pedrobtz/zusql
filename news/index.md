# Changelog

## zusql (development version)

- The package says what it is: title, description, authors and the
  `Suggests` the design lists.

- [`zusql_info()`](https://pedrobtz.github.io/zusql/reference/zusql_info.md)
  lists the vendored parts and their versions, and
  [`sql_dialects()`](https://pedrobtz.github.io/zusql/reference/sql_dialects.md)
  lists the dialects with the grammar each parses: PostgreSQL so far,
  through libpg_query 18.1.0 (PostgreSQL 18.6), bundled with five local
  patches recorded in `src/vendor/PROVENANCE`.

- [`sql_tokens()`](https://pedrobtz.github.io/zusql/reference/sql_tokens.md)
  lists the tokens of SQL, comments included, with 1-based character
  positions, a class common to every dialect and the dialect’s own token
  name; for PostgreSQL also the keyword category.

- [`sql_statements()`](https://pedrobtz.github.io/zusql/reference/sql_statements.md)
  lists the statements of SQL with their kind and whether each is a
  query,
  [`sql_valid()`](https://pedrobtz.github.io/zusql/reference/sql_statements.md)
  says whether the dialect’s grammar accepts each element, and
  [`sql_split()`](https://pedrobtz.github.io/zusql/reference/sql_statements.md)
  returns each statement’s text; for PostgreSQL
  [`sql_split()`](https://pedrobtz.github.io/zusql/reference/sql_statements.md)
  falls back to the scanner when the parser rejects the input.

- [`sql_parameters()`](https://pedrobtz.github.io/zusql/reference/sql_parameters.md)
  lists the placeholders the dialect’s scanner reports (`$1`, `$2`, …
  for PostgreSQL).

- [`sql_limits()`](https://pedrobtz.github.io/zusql/reference/sql_limits.md)
  makes the limits every function takes as `limits`, so far `max_bytes`,
  the most bytes an element of `x` may have (64 MiB by default).

- Every function that reads SQL needs `dialect`: there is no default and
  no option. A missing or unknown dialect is a `zusql_dialect_error`,
  invalid UTF-8 a `zusql_encoding_error`, input over a limit a
  `zusql_limit_error`, SQL the grammar rejects a `zusql_parse_error`,
  and a WARNING PostgreSQL’s parser issues a `zusql_warning`.
