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
