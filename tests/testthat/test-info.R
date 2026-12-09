# zusql_info() reports versions from the compiled code (upstream's headers
# and src/zusql_pins.h); PROVENANCE's Parts were read from the upstream tree
# by tools/vendor/libpg_query.sh. The two must agree.

test_that("zusql_info() reports the parts and versions in PROVENANCE", {
  root <- skip_if_no_source()
  rec <- provenance_record(root)
  fields <- strsplit(rec$parts, " ", fixed = TRUE)
  expected <- data.frame(
    part = vapply(fields, `[`, "", 1L),
    version = vapply(fields, `[`, "", 2L),
    dialect = rec$dialect,
    stringsAsFactors = FALSE
  )
  expect_identical(zusql_info(), expected)
})

test_that("zusql_info() names libpg_query at the pinned tag", {
  root <- skip_if_no_source()
  info <- zusql_info()
  expect_identical(
    info$version[info$part == "libpg_query"],
    provenance_record(root)$tag
  )
})

test_that("sql_dialects() lists PostgreSQL at the grammar libpg_query carries", {
  info <- zusql_info()
  expect_identical(
    sql_dialects(),
    data.frame(
      dialect = "postgres",
      grammar = "PostgreSQL",
      version = info$version[info$part == "PostgreSQL"],
      parser = paste("libpg_query", info$version[info$part == "libpg_query"]),
      stringsAsFactors = FALSE
    )
  )
})

test_that("sql_dialects()'s PostgreSQL version is the one in PROVENANCE", {
  root <- skip_if_no_source()
  parts <- provenance_record(root)$parts
  postgres <- strsplit(grep("^PostgreSQL ", parts, value = TRUE), " ")[[1]]
  expect_identical(sql_dialects()$version, postgres[[2]])
})
