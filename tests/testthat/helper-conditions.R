# Shared by test-conditions.R. Top-level objects in a test file are not
# safe under shuffling, so they live here.

# The condition classes design section 5 lists.
section_5_classes <- c(
  "zusql_parse_error",
  "zusql_dialect_error",
  "zusql_deparse_error",
  "zusql_encoding_error",
  "zusql_limit_error",
  "zusql_depth_error"
)

catch <- function(...) {
  tryCatch(zusql_abort(...), condition = function(cnd) cnd)
}
