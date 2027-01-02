/* zusql's PostgreSQL glue over the vendored libpg_query, free of R (see
 * zusql_pg.h). Besides libpg_query's public API it uses
 * pg_query_raw_parse(), the internal call that pg_query_split_with_parser()
 * and pg_query_is_utility_stmt() make, to read each statement's root node
 * without serialising the tree. */
#include "zusql_pg.h"

#include <stdlib.h>
#include <string.h>

#include "pg_query.h"
/* Not on the include path: upstream reaches it from beside its own sources. */
#include "vendor/libpg_query/src/pg_query_internal.h"

#include "nodes/parsenodes.h"
#include "nodes/pg_list.h"

#include "xxhash/xxhash.h"
#include "zusql_pins.h"

#define ZUSQL_STR_(x) #x
#define ZUSQL_STR(x) ZUSQL_STR_(x)

/* Versions come from the compiled code where upstream's headers carry
 * them (PG_VERSION, XXH_VERSION_*), and from zusql_pins.h, written from
 * PROVENANCE, where they do not. utf8_range ships inside upb's release. */
static const zusql_part pg_parts[] = {
  {"libpg_query", ZUSQL_LIBPG_QUERY_TAG, "postgres"},
  {"PostgreSQL", PG_VERSION, "postgres"},
  {"upb", ZUSQL_UPB_VERSION, "postgres"},
  {"utf8_range", ZUSQL_UPB_VERSION, "postgres"},
  {"xxHash",
   ZUSQL_STR(XXH_VERSION_MAJOR) "." ZUSQL_STR(XXH_VERSION_MINOR) "." ZUSQL_STR(
     XXH_VERSION_RELEASE
   ),
   "postgres"},
};

const zusql_part *zusql_pg_parts(size_t *n) {
  *n = sizeof(pg_parts) / sizeof(pg_parts[0]);
  return pg_parts;
}

/* pg_query_exit() as tools/patches/libpg_query/0004-exit-reentrant.patch
 * leaves it: a no-op when nothing was parsed, and the next parse starts
 * again, which matters where the shared object stays mapped across an
 * unload and a reload (macOS keeps images with thread-local variables). */
void zusql_pg_exit(void) {
  pg_query_exit();
}

/* ---- errors */

/* libpg_query's error as zusql's: "out of memory", from palloc (mcxt.c) or
 * from patch 6 when an error could not be copied, or no message at all, is
 * ZUSQL_ENOMEM; everything else the scanner or the grammar raised is
 * ZUSQL_EPARSE. cursorpos is already
 * a 1-based character position: libpg_query runs PostgreSQL with UTF-8 as
 * its database encoding, and the scanner counts characters
 * (scanner_errposition()). */
int zusql_pg_error(zusql_result *r, int input, const char *message, int cursorpos) {
  if (message == NULL || strcmp(message, "out of memory") == 0) {
    return zusql_fail(r, ZUSQL_ENOMEM, input, 0, NULL);
  }
  return zusql_fail(r, ZUSQL_EPARSE, input, cursorpos > 0 ? cursorpos : 0, message);
}

static int pg_error(zusql_result *r, int input, const PgQueryError *e) {
  return zusql_pg_error(r, input, e->message, e->cursorpos);
}

/* ---- tokens */

int zusql_pg_token_class(int token, int keyword_kind) {
  if (keyword_kind != PG_QUERY_NO_KEYWORD) {
    return ZUSQL_CLASS_KEYWORD;
  }
  switch (token) {
  case PG_QUERY_TOKEN_IDENT:
  case PG_QUERY_TOKEN_UIDENT:
    return ZUSQL_CLASS_IDENTIFIER;
  case PG_QUERY_TOKEN_SCONST:
  case PG_QUERY_TOKEN_USCONST:
  case PG_QUERY_TOKEN_BCONST:
  case PG_QUERY_TOKEN_XCONST:
    return ZUSQL_CLASS_STRING;
  case PG_QUERY_TOKEN_ICONST:
  case PG_QUERY_TOKEN_FCONST:
    return ZUSQL_CLASS_NUMBER;
  case PG_QUERY_TOKEN_PARAM:
    return ZUSQL_CLASS_PARAMETER;
  case PG_QUERY_TOKEN_SQL_COMMENT:
  case PG_QUERY_TOKEN_C_COMMENT:
    return ZUSQL_CLASS_COMMENT;
  /* Multi-character operators, and the single characters scan.l returns
   * as themselves that are operators. */
  case PG_QUERY_TOKEN_Op:
  case PG_QUERY_TOKEN_TYPECAST:
  case PG_QUERY_TOKEN_DOT_DOT:
  case PG_QUERY_TOKEN_COLON_EQUALS:
  case PG_QUERY_TOKEN_EQUALS_GREATER:
  case PG_QUERY_TOKEN_LESS_EQUALS:
  case PG_QUERY_TOKEN_GREATER_EQUALS:
  case PG_QUERY_TOKEN_NOT_EQUALS:
  case PG_QUERY_TOKEN_ASCII_37: /* % */
  case PG_QUERY_TOKEN_ASCII_42: /* * */
  case PG_QUERY_TOKEN_ASCII_43: /* + */
  case PG_QUERY_TOKEN_ASCII_45: /* - */
  case PG_QUERY_TOKEN_ASCII_47: /* / */
  case PG_QUERY_TOKEN_ASCII_60: /* < */
  case PG_QUERY_TOKEN_ASCII_61: /* = */
  case PG_QUERY_TOKEN_ASCII_62: /* > */
  case PG_QUERY_TOKEN_ASCII_63: /* ? */
  case PG_QUERY_TOKEN_ASCII_94: /* ^ */
    return ZUSQL_CLASS_OPERATOR;
  case PG_QUERY_TOKEN_ASCII_36: /* $ */
  case PG_QUERY_TOKEN_ASCII_40: /* ( */
  case PG_QUERY_TOKEN_ASCII_41: /* ) */
  case PG_QUERY_TOKEN_ASCII_44: /* , */
  case PG_QUERY_TOKEN_ASCII_46: /* . */
  case PG_QUERY_TOKEN_ASCII_58: /* : */
  case PG_QUERY_TOKEN_ASCII_59: /* ; */
  case PG_QUERY_TOKEN_ASCII_91: /* [ */
  case PG_QUERY_TOKEN_ASCII_92: /* \ */
  case PG_QUERY_TOKEN_ASCII_93: /* ] */
    return ZUSQL_CLASS_PUNCTUATION;
  default:
    /* Grammar-only tokens (the *_LA lookaheads, MODE_*, UMINUS), which
     * the scanner never returns. */
    return ZUSQL_CLASS_NONE;
  }
}

int zusql_pg_tokens(zusql_result *r, int input, const char *s, size_t len) {
  (void) len;
  PgQueryScanTokensResult res = pg_query_scan_tokens(s);
  int status = ZUSQL_OK;
  if (res.error != NULL) {
    status = pg_error(r, input, res.error);
  } else {
    size_t n0 = r->n_tokens;
    zusql_cursor c;
    zusql_cursor_init(&c, s);
    for (int k = 0; k < res.n_tokens; k++) {
      const PgQueryScanToken *tok = &res.tokens[k];
      zusql_token *t = zusql_add_token(r);
      if (t == NULL) {
        r->n_tokens = n0;
        status = zusql_fail(r, ZUSQL_ENOMEM, input, 0, NULL);
        break;
      }
      t->input = input;
      t->byte_start = tok->start;
      t->byte_end = tok->end;
      zusql_cursor_span(&c, (size_t) tok->start, (size_t) tok->end, &t->start, &t->end);
      t->cls = zusql_pg_token_class(tok->token, tok->keyword_kind);
      t->token = pg_query_token_name(tok->token);
      t->keyword = pg_query_keyword_kind_name(tok->keyword_kind);
    }
  }
  pg_query_free_scan_tokens_result(res);
  return status;
}

/* ---- statement kinds */

/* The name libpg_query's JSON gives a node of this tag ("SelectStmt"), from
 * the same generated list its JSON writer switches over, so a statement's
 * kind here is its root's kind in the parse tree. */
static const char *pg_node_name(NodeTag tag) {
  switch (tag) {
#define OUT_NODE(typename, typename_c, typename_underscore, typename_underscore_upcase,           \
                 typename_cast, fldname)                                                          \
  return #typename;
#include "pg_query_outfuncs_conds.c"
#undef OUT_NODE
  default:
    return NULL;
  }
}

/* The statements PostgreSQL plans as queries; pg_query_is_utility_stmt()
 * calls the rest utility statements. */
static int pg_is_query(const Node *stmt) {
  switch (nodeTag(stmt)) {
  case T_SelectStmt:
  case T_InsertStmt:
  case T_UpdateStmt:
  case T_DeleteStmt:
  case T_MergeStmt:
    return 1;
  default:
    return 0;
  }
}

/* ---- warnings */

/* A line of patch 1's buffer, "WARNING:  text": the level is upper-case
 * letters, then ":" and two spaces (elog.c's format). Returns the length of
 * that prefix, or 0 when the line has none. */
static size_t pg_level_prefix(const char *line, size_t len) {
  size_t i = 0;
  while (i < len && line[i] >= 'A' && line[i] <= 'Z') {
    i++;
  }
  if (i > 0 && i + 3 <= len && line[i] == ':' && line[i + 1] == ' ' && line[i + 2] == ' ') {
    return i + 3;
  }
  return 0;
}

int zusql_pg_add_warnings(zusql_result *r, int input, const char *buffer) {
  if (buffer == NULL) {
    return ZUSQL_ENOMEM;
  }
  size_t w0 = r->n_warnings;
  const char *line = buffer;
  while (*line != '\0') {
    const char *nl = strchr(line, '\n');
    size_t len = nl ? (size_t) (nl - line) : strlen(line);
    size_t skip = pg_level_prefix(line, len);
    if (zusql_add_warning(r, input, line + skip, len - skip) != ZUSQL_OK) {
      zusql_drop_warnings(r, w0);
      return ZUSQL_ENOMEM;
    }
    line += nl ? len + 1 : len;
  }
  return ZUSQL_OK;
}

/* ---- statements */

int zusql_pg_statements(zusql_result *r, int input, const char *s, size_t len) {
  /* NULL when libpg_query could not set up its memory context (patch 6). */
  MemoryContext ctx = pg_query_enter_memory_context();
  if (ctx == NULL) {
    return zusql_fail(r, ZUSQL_ENOMEM, input, 0, NULL);
  }
  PgQueryInternalParsetreeAndError p = pg_query_raw_parse(s, PG_QUERY_PARSE_DEFAULT);
  int status = ZUSQL_OK;
  if (p.error != NULL) {
    status = pg_error(r, input, p.error);
  } else {
    size_t n0 = r->n_stmts;
    zusql_cursor c;
    zusql_cursor_init(&c, s);
    ListCell *lc;
    foreach (lc, p.tree) {
      RawStmt *raw = lfirst_node(RawStmt, lc);
      zusql_stmt *st = zusql_add_stmt(r);
      if (st == NULL) {
        status = ZUSQL_ENOMEM;
        break;
      }
      /* As pg_query_split_with_parser(): a length of 0 means the rest of
       * the input. */
      size_t start = (size_t) raw->stmt_location;
      size_t end = raw->stmt_len == 0 ? len : start + (size_t) raw->stmt_len;
      st->input = input;
      st->byte_start = (int) start;
      st->byte_end = (int) end;
      zusql_cursor_span(&c, start, end, &st->start, &st->end);
      st->kind = pg_node_name(nodeTag(raw->stmt));
      st->is_query = pg_is_query(raw->stmt);
    }
    /* A parse that succeeds always copies its buffer, so a NULL one is a
     * copy that failed. */
    if (status == ZUSQL_OK) {
      status = zusql_pg_add_warnings(r, input, p.stderr_buffer);
    }
    if (status != ZUSQL_OK) {
      r->n_stmts = n0;
      zusql_fail(r, status, input, 0, NULL);
    }
  }
  if (p.error != NULL) {
    pg_query_free_error(p.error);
  }
  free(p.stderr_buffer);
  pg_query_exit_memory_context(ctx);
  return status;
}

int zusql_pg_split_scanner(zusql_result *r, int input, const char *s, size_t len) {
  (void) len;
  PgQuerySplitResult res = pg_query_split_with_scanner(s);
  int status = ZUSQL_OK;
  if (res.error != NULL) {
    status = pg_error(r, input, res.error);
  } else {
    size_t n0 = r->n_stmts;
    zusql_cursor c;
    zusql_cursor_init(&c, s);
    for (int k = 0; k < res.n_stmts; k++) {
      zusql_stmt *st = zusql_add_stmt(r);
      if (st == NULL) {
        status = ZUSQL_ENOMEM;
        break;
      }
      size_t start = (size_t) res.stmts[k]->stmt_location;
      size_t end = start + (size_t) res.stmts[k]->stmt_len;
      st->input = input;
      st->byte_start = (int) start;
      st->byte_end = (int) end;
      zusql_cursor_span(&c, start, end, &st->start, &st->end);
      st->kind = NULL;
      st->is_query = -1;
    }
    if (status == ZUSQL_OK) {
      status = zusql_pg_add_warnings(r, input, res.stderr_buffer);
    }
    if (status != ZUSQL_OK) {
      r->n_stmts = n0;
      zusql_fail(r, status, input, 0, NULL);
    }
  }
  pg_query_free_split_result(res);
  return status;
}
