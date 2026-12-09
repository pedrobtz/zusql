/* zusql's R-free shared layer (src/zusql_common.c) and PostgreSQL glue
 * (src/zusql_pg.c), tested with no R (design D9, roadmap Stage 2). Built
 * by tests/c/GNUmakefile: `make check` runs it after test_vendor, and the
 * mutation build (`make mutation`, .github/workflows/mutation.yaml) runs it
 * under Mull, which passes no arguments, so the fixtures directory is
 * compiled in (ZUSQL_FIXTURES) and an argument only overrides it.
 *
 *   test_glue [<fixtures dir>]
 *
 * Each check compares with something that knows the answer:
 * - UTF-8: an independent decoder (the code point's value against RFC
 *   3629's ranges, where the layer checks byte ranges), over every
 *   sequence of up to three bytes, four-byte ones from the boundary
 *   values, and seeded random strings;
 * - offsets: characters counted by that decoder;
 * - limits: max_bytes at the input's size - 1, the size and + 1;
 * - result tables: what was stored, read back after growth and rollback;
 * - tokens: scan.tsv's token dump, rebuilt from zusql_token rows;
 * - token classes: design section 8.2's table, by token name, over every
 *   token number;
 * - statements: split.tsv's parser offsets, parse.tsv's root kinds (in its
 *   JSON) and pg_query_is_utility_stmt() for is_query; the scanner split:
 *   split.tsv's scanner offsets;
 * - errors: parse_errors.tsv's messages and pg_query_parse()'s cursorpos.
 * The last line is "glue ok <n>" or "glue FAILED <k> of <n>"; exit status
 * 0 when every check passed. Development and CI only: not built by R. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "harness.h"
#include "pg_query.h"
#include "zusql_common.h"
#include "zusql_pg.h"

#ifndef ZUSQL_FIXTURES
#define ZUSQL_FIXTURES "../testthat/fixtures/libpg_query"
#endif

/* ---- the oracle for UTF-8 and offsets */

/* The length of the character at s[0, len), or 0 when it is not valid
 * UTF-8: the length from the lead byte's high bits, the value from the
 * payload bits, then RFC 3629's rules on the value (the shortest form, no
 * surrogate, nothing past U+10FFFF). */
static size_t decode_one(const unsigned char *s, size_t len) {
  static const uint32_t shortest[5] = {0, 0, 0x80, 0x800, 0x10000};
  unsigned char b = s[0];
  size_t n;
  uint32_t cp;
  if (b < 0x80) {
    return 1;
  } else if ((b & 0xE0) == 0xC0) {
    n = 2;
    cp = b & 0x1F;
  } else if ((b & 0xF0) == 0xE0) {
    n = 3;
    cp = b & 0x0F;
  } else if ((b & 0xF8) == 0xF0) {
    n = 4;
    cp = b & 0x07;
  } else {
    return 0;
  }
  if (len < n) {
    return 0;
  }
  for (size_t k = 1; k < n; k++) {
    if ((s[k] & 0xC0) != 0x80) {
      return 0;
    }
    cp = (cp << 6) | (s[k] & 0x3F);
  }
  if (cp < shortest[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    return 0;
  }
  return n;
}

static size_t oracle_prefix(const unsigned char *s, size_t len) {
  size_t i = 0;
  while (i < len) {
    size_t n = decode_one(s + i, len - i);
    if (n == 0) {
      return i;
    }
    i += n;
  }
  return len;
}

/* Characters in s[0, byte) of valid UTF-8. */
static long oracle_chars(const char *s, size_t byte) {
  const unsigned char *p = (const unsigned char *) s;
  long chars = 0;
  for (size_t i = 0; i < byte; chars++) {
    size_t n = decode_one(p + i, byte - i);
    i += n ? n : 1;
  }
  return chars;
}

static void hex(const unsigned char *s, size_t len, char *out, size_t size) {
  size_t used = 0;
  out[0] = '\0';
  for (size_t i = 0; i < len && used + 4 < size; i++) {
    used += (size_t) snprintf(out + used, size - used, "%s%02X", i ? " " : "", s[i]);
  }
}

static int utf8_failures = 0;

/* The layer's prefix against the oracle's, for s alone and between ASCII. */
static void utf8_case(const unsigned char *s, size_t len) {
  unsigned char buf[16];
  size_t want = oracle_prefix(s, len), got = zusql_utf8_valid_prefix((const char *) s, len);
  int ok = want == got;
  buf[0] = 'a';
  memcpy(buf + 1, s, len);
  buf[len + 1] = 'b';
  size_t want2 = oracle_prefix(buf, len + 2);
  size_t got2 = zusql_utf8_valid_prefix((const char *) buf, len + 2);
  ok = ok && want2 == got2;
  n_checks++;
  if (!ok) {
    n_failed++;
    /* Every failure would flood the log: the first 20 are enough. */
    if (utf8_failures++ < 20) {
      char in[64];
      hex(s, len, in, sizeof(in));
      logf_("FAIL utf8 valid prefix\n  input:    %s\n  expected: %zu, %zu\n  actual:   %zu, %zu\n",
            in, want, want2, got, got2);
    }
  }
}

static uint64_t rng_state = 0x9E3779B97F4A7C15u;

static uint64_t rng(void) {
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 7;
  rng_state ^= rng_state << 17;
  return rng_state;
}

static void run_utf8(void) {
  /* Each byte value that starts, ends or straddles a range RFC 3629's
   * table draws. */
  static const unsigned char edge[] = {0x00, 0x41, 0x7F, 0x80, 0x81, 0x8F, 0x90, 0x9F, 0xA0,
                                       0xBF, 0xC0, 0xC1, 0xC2, 0xDF, 0xE0, 0xE1, 0xEC, 0xED,
                                       0xEE, 0xEF, 0xF0, 0xF1, 0xF3, 0xF4, 0xF5, 0xF7, 0xF8,
                                       0xFF};
  const size_t n_edge = sizeof(edge);
  unsigned char s[8];
  utf8_case(s, 0);
  for (unsigned a = 0; a < 256; a++) {
    s[0] = (unsigned char) a;
    utf8_case(s, 1);
    for (unsigned b = 0; b < 256; b++) {
      s[1] = (unsigned char) b;
      utf8_case(s, 2);
      if (a >= 0xE0) {
        for (unsigned c = 0; c < 256; c++) {
          s[2] = (unsigned char) c;
          utf8_case(s, 3);
        }
      }
    }
  }
  /* Three-byte sequences under a two-byte or ASCII lead, and four bytes. */
  for (size_t i = 0; i < n_edge; i++) {
    for (size_t j = 0; j < n_edge; j++) {
      for (size_t k = 0; k < n_edge; k++) {
        s[0] = edge[i];
        s[1] = edge[j];
        s[2] = edge[k];
        utf8_case(s, 3);
        for (size_t l = 0; l < n_edge; l++) {
          s[3] = edge[l];
          utf8_case(s, 4);
        }
      }
    }
  }
  for (unsigned a = 0xF0; a < 0xF8; a++) {
    for (unsigned b = 0; b < 256; b++) {
      for (size_t k = 0; k < n_edge; k++) {
        for (size_t l = 0; l < n_edge; l++) {
          s[0] = (unsigned char) a;
          s[1] = (unsigned char) b;
          s[2] = edge[k];
          s[3] = edge[l];
          utf8_case(s, 4);
        }
      }
    }
  }
  /* Random strings of valid characters and stray bytes, seeded. */
  for (int iter = 0; iter < 20000; iter++) {
    unsigned char buf[14];
    size_t len = 0, want_len = (size_t) (rng() % 12);
    while (len < want_len) {
      uint64_t r = rng();
      if (r % 4 == 0) {
        buf[len++] = (unsigned char) (r >> 8);
        continue;
      }
      uint32_t cp = (uint32_t) ((r >> 8) % 0x110000);
      if (cp >= 0xD800 && cp <= 0xDFFF) {
        cp = 0xFFFD;
      }
      if (cp < 0x80 && len + 1 <= want_len) {
        buf[len++] = (unsigned char) cp;
      } else if (cp < 0x800 && len + 2 <= want_len) {
        buf[len++] = (unsigned char) (0xC0 | (cp >> 6));
        buf[len++] = (unsigned char) (0x80 | (cp & 0x3F));
      } else if (cp < 0x10000 && len + 3 <= want_len) {
        buf[len++] = (unsigned char) (0xE0 | (cp >> 12));
        buf[len++] = (unsigned char) (0x80 | ((cp >> 6) & 0x3F));
        buf[len++] = (unsigned char) (0x80 | (cp & 0x3F));
      } else if (len + 4 <= want_len) {
        buf[len++] = (unsigned char) (0xF0 | (cp >> 18));
        buf[len++] = (unsigned char) (0x80 | ((cp >> 12) & 0x3F));
        buf[len++] = (unsigned char) (0x80 | ((cp >> 6) & 0x3F));
        buf[len++] = (unsigned char) (0x80 | (cp & 0x3F));
      } else {
        buf[len++] = 'x';
      }
    }
    utf8_case(buf, len);
  }
}

/* ---- byte to character offsets */

static void run_cursor(void) {
  /* One-, two-, three- and four-byte characters: a é € 😀, then ASCII. */
  const char *s = "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80z";
  const size_t len = strlen(s);
  size_t bounds[16];
  int n_bounds = 0;
  for (size_t b = 0; b <= len; b++) {
    if (b == len || ((unsigned char) s[b] & 0xC0) != 0x80) {
      bounds[n_bounds++] = b;
    }
  }
  check_int(6, n_bounds, "cursor test input: five characters", s);
  zusql_cursor c;
  zusql_cursor_init(&c, s);
  char what[96];
  /* Forward, the way the glue walks a parser's rows. */
  for (int i = 0; i < n_bounds; i++) {
    snprintf(what, sizeof(what), "characters before byte %zu, moving forward", bounds[i]);
    check_int(oracle_chars(s, bounds[i]), zusql_cursor_chars(&c, bounds[i]), what, s);
  }
  /* Back again, which starts over. */
  for (int i = n_bounds - 1; i >= 0; i--) {
    snprintf(what, sizeof(what), "characters before byte %zu, moving back", bounds[i]);
    check_int(oracle_chars(s, bounds[i]), zusql_cursor_chars(&c, bounds[i]), what, s);
  }
  /* The same offset twice. */
  check_int(3, zusql_cursor_chars(&c, 6), "characters before byte 6", s);
  check_int(3, zusql_cursor_chars(&c, 6), "characters before byte 6, asked again", s);
  /* Every span between two boundaries, so substr(x, start, end) is it. */
  for (int i = 0; i < n_bounds; i++) {
    for (int j = i; j < n_bounds; j++) {
      int start = -1, end = -1;
      zusql_cursor_span(&c, bounds[i], bounds[j], &start, &end);
      snprintf(what, sizeof(what), "span of bytes [%zu, %zu): start", bounds[i], bounds[j]);
      check_int(i + 1, start, what, s);
      snprintf(what, sizeof(what), "span of bytes [%zu, %zu): end", bounds[i], bounds[j]);
      check_int(j, end, what, s);
    }
  }
  /* An empty span ends just before it starts. */
  int start = 0, end = 0;
  zusql_cursor_span(&c, 3, 3, &start, &end);
  check(start == 3 && end == 2, "an empty span at byte 3 is [3, 2]", s, "3, 2", "");
}

/* ---- the result tables */

static void run_classes(void) {
  const char *names[] = {NULL,       "keyword",   "identifier", "string",     "number",
                         "operator", "parameter", "comment",    "punctuation"};
  for (int cls = -1; cls <= ZUSQL_N_CLASSES; cls++) {
    const char *want = (cls >= 0 && cls < ZUSQL_N_CLASSES) ? names[cls] : NULL;
    char what[64];
    snprintf(what, sizeof(what), "zusql_class_name(%d)", cls);
    check_str(want, zusql_class_name(cls), what, "");
  }
  check_int(9, ZUSQL_N_CLASSES, "nine classes, NONE included", "");
}

static void run_tables(void) {
  zusql_result *r = zusql_result_new();
  check(r != NULL && r->n_tokens == 0 && r->status == ZUSQL_OK && r->err_message == NULL,
        "a new result is empty", "", "", "");
  if (r == NULL) {
    return;
  }
  /* Growth: every row stored is read back after the table moved. */
  int ok = 1;
  for (int i = 0; i < 1000; i++) {
    zusql_token *t = zusql_add_token(r);
    if (t == NULL) {
      ok = 0;
      break;
    }
    ok = ok && t->input == 0 && t->start == 0 && t->token == NULL && t->cls == 0;
    t->input = i;
    t->byte_start = 2 * i;
    t->end = 3 * i;
    if (i == 0 || i == 63) {
      check_int(64, (long) r->cap_tokens, "the first allocation holds 64 rows", "");
    }
    if (i == 64) {
      check_int(128, (long) r->cap_tokens, "the 65th row doubles it", "");
    }
  }
  check(ok, "1000 new token rows, each zeroed", "", "", "");
  check_int(1000, (long) r->n_tokens, "1000 token rows", "");
  check_int(1024, (long) r->cap_tokens, "room for 1024 after doubling from 64", "");
  ok = 1;
  for (int i = 0; i < 1000 && r->n_tokens == 1000; i++) {
    ok = ok && r->tokens[i].input == i && r->tokens[i].byte_start == 2 * i &&
         r->tokens[i].end == 3 * i;
  }
  check(ok, "every token row reads back after growth", "", "", "");
  /* A rollback, as a failed input does, then a new row is zeroed again. */
  r->n_tokens = 10;
  zusql_token *t = zusql_add_token(r);
  check(t == &r->tokens[10] && t->input == 0 && t->byte_start == 0 && t->end == 0,
        "a row added after a rollback is zeroed", "", "", "");

  for (int i = 0; i < 70; i++) {
    zusql_stmt *st = zusql_add_stmt(r);
    if (st == NULL) {
      break;
    }
    check(st->kind == NULL && st->is_query == 0 && st->input == 0, "a new statement row is zeroed",
          "", "", "");
    st->input = i + 1;
    st->is_query = -1;
  }
  check_int(70, (long) r->n_stmts, "70 statement rows", "");
  check_int(128, (long) r->cap_stmts, "statement rows grow as token rows", "");
  check(r->n_stmts == 70 && r->stmts[0].input == 1 && r->stmts[69].input == 70 &&
          r->stmts[69].is_query == -1,
        "statement rows read back", "", "", "");

  /* Warnings: len bytes copied, nothing for len 0. */
  char text[] = "first line";
  check_int(ZUSQL_OK, zusql_add_warning(r, 3, text, 0), "an empty warning is no error", "");
  check_int(0, (long) r->n_warnings, "an empty warning adds nothing", "");
  check_int(ZUSQL_OK, zusql_add_warning(r, 3, text, 5), "a warning is added", "");
  text[0] = 'F';
  check(r->n_warnings == 1 && r->warnings[0].input == 3 && r->warnings[0].text != text &&
          strcmp(r->warnings[0].text, "first") == 0,
        "a warning keeps its own copy of len bytes and its input", "first", "first",
        r->warnings[0].text);
  for (int i = 0; i < 100; i++) {
    zusql_add_warning(r, i, "more", 4);
  }
  check(r->n_warnings == 101 && strcmp(r->warnings[0].text, "first") == 0 &&
          r->warnings[100].input == 99 && strcmp(r->warnings[100].text, "more") == 0,
        "warnings grow and read back", "", "", "");
  zusql_drop_warnings(r, 1);
  check(r->n_warnings == 1 && strcmp(r->warnings[0].text, "first") == 0,
        "zusql_drop_warnings() keeps the first n", "", "", "");
  zusql_drop_warnings(r, 5);
  check_int(1, (long) r->n_warnings, "dropping to more than there are drops nothing", "");

  /* A table that cannot grow: its size would overflow. Nothing changes. */
  size_t n = r->n_tokens, cap = r->cap_tokens;
  zusql_token *saved = r->tokens;
  r->tokens = NULL;
  r->n_tokens = r->cap_tokens = SIZE_MAX / 2 + 1;
  check(zusql_add_token(r) == NULL && r->n_tokens == SIZE_MAX / 2 + 1 && r->tokens == NULL,
        "a token table whose doubled count overflows does not grow", "", "", "");
  r->n_tokens = r->cap_tokens = SIZE_MAX / sizeof(zusql_token) / 2 + 1;
  check(zusql_add_token(r) == NULL && r->tokens == NULL,
        "a token table whose doubled size in bytes overflows does not grow", "", "", "");
  r->tokens = saved;
  r->n_tokens = n;
  r->cap_tokens = cap;

  zusql_result_free(r);
  zusql_result_free(NULL);
}

static void run_errors(void) {
  zusql_result *r = zusql_result_new();
  if (r == NULL) {
    check(0, "zusql_result_new()", "", "", "");
    return;
  }
  char message[] = "syntax error";
  int status = zusql_fail(r, ZUSQL_EPARSE, 4, 17, message);
  message[0] = 'S';
  check(status == ZUSQL_EPARSE && r->status == ZUSQL_EPARSE && r->err_input == 4 &&
          r->err_position == 17 && r->err_message != NULL && r->err_message != message &&
          strcmp(r->err_message, "syntax error") == 0,
        "zusql_fail() records status, input, position and a copy of the message", "",
        "4, 4, 17, syntax error", r->err_message);
  status = zusql_fail(r, ZUSQL_ENOMEM, 5, 0, NULL);
  check(status == ZUSQL_ENOMEM && r->status == ZUSQL_ENOMEM && r->err_input == 5 &&
          r->err_position == 0 && r->err_message == NULL,
        "a second zusql_fail() replaces the first, message included", "", "", "");
  zusql_clear_error(r);
  check(r->status == ZUSQL_OK && r->err_input == 0 && r->err_position == 0 &&
          r->err_size == 0 && r->err_message == NULL,
        "zusql_clear_error() forgets the error", "", "", "");
  zusql_fail(r, ZUSQL_EPARSE, 1, 2, "x");
  zusql_clear_error(r);
  check(r->err_message == NULL, "zusql_clear_error() frees the message", "", "", "");

  /* zusql_pg_error(): which of libpg_query's errors is which. */
  check_int(ZUSQL_ENOMEM, zusql_pg_error(r, 2, NULL, 5), "no message is ZUSQL_ENOMEM", "");
  check(r->err_input == 2 && r->err_position == 0 && r->err_message == NULL,
        "ZUSQL_ENOMEM has no position and no message", "", "", "");
  check_int(ZUSQL_ENOMEM, zusql_pg_error(r, 2, "out of memory", 5),
            "\"out of memory\" is ZUSQL_ENOMEM", "");
  check(r->err_message == NULL && r->err_position == 0,
        "\"out of memory\" keeps no message", "", "", "");
  check_int(ZUSQL_EPARSE, zusql_pg_error(r, 3, "out of memory!", 5),
            "only exactly \"out of memory\" is ZUSQL_ENOMEM", "");
  check_int(ZUSQL_EPARSE, zusql_pg_error(r, 3, "syntax error at or near \"x\"", 9),
            "a parser's message is ZUSQL_EPARSE", "");
  check(r->err_input == 3 && r->err_position == 9 && r->err_message != NULL &&
          strcmp(r->err_message, "syntax error at or near \"x\"") == 0,
        "ZUSQL_EPARSE keeps the input, position and message", "", "", r->err_message);
  zusql_pg_error(r, 3, "e", 1);
  check_int(1, r->err_position, "cursorpos 1 is position 1", "");
  zusql_pg_error(r, 3, "e", 0);
  check_int(0, r->err_position, "cursorpos 0 is no position", "");
  zusql_pg_error(r, 3, "e", -1);
  check_int(0, r->err_position, "a negative cursorpos is no position", "");
  zusql_result_free(r);
}

/* ---- zusql_check_input(): the limit, then UTF-8 */

static void run_check_input(void) {
  zusql_result *r = zusql_result_new();
  if (r == NULL) {
    check(0, "zusql_result_new()", "", "", "");
    return;
  }
  const char *s = "SELECT 1;\xC3\xA9"; /* 11 bytes, 10 characters */
  const size_t len = strlen(s);
  check_int(ZUSQL_OK, zusql_check_input(r, 1, s, len, (double) len + 1),
            "max_bytes one above the size", s);
  check_int(ZUSQL_OK, zusql_check_input(r, 1, s, len, (double) len), "max_bytes at the size", s);
  check_int(ZUSQL_OK, r->status, "nothing recorded at the limit", s);
  check_int(ZUSQL_ELIMIT, zusql_check_input(r, 6, s, len, (double) len - 1),
            "max_bytes one below the size", s);
  check(r->status == ZUSQL_ELIMIT && r->err_input == 6 && r->err_size == (double) len &&
          r->err_position == 0 && r->err_message == NULL,
        "ZUSQL_ELIMIT records the input and its size in bytes", s, "6, 11", "");
  /* A later error clears the size. */
  zusql_fail(r, ZUSQL_EPARSE, 1, 1, "x");
  check(r->err_size == 0, "a later error has no size", "", "", "");
  zusql_clear_error(r);

  /* Invalid UTF-8: the 1-based byte that starts no character. */
  const char *bad = "ab\xC3(";
  check_int(ZUSQL_EENCODING, zusql_check_input(r, 2, bad, 4, 100), "invalid UTF-8", "ab C3 (");
  check(r->status == ZUSQL_EENCODING && r->err_input == 2 && r->err_position == 3,
        "ZUSQL_EENCODING records the first invalid byte", "ab C3 (", "2, 3", "");
  zusql_clear_error(r);
  check_int(ZUSQL_EENCODING, zusql_check_input(r, 2, "\xFF", 1, 100),
            "invalid UTF-8 at the first byte", "FF");
  check_int(1, r->err_position, "the first byte is byte 1", "FF");
  zusql_clear_error(r);
  /* Over the limit and invalid: the limit comes first. */
  check_int(ZUSQL_ELIMIT, zusql_check_input(r, 2, bad, 4, 3),
            "an invalid input over the limit is a limit error", "ab C3 (");
  zusql_clear_error(r);
  check_int(ZUSQL_OK, zusql_check_input(r, 1, "", 0, 1), "the empty input", "");
  zusql_result_free(r);
}

/* ---- PostgreSQL tokens */

/* Design section 8.2's classes by PostgreSQL's token name. A token not
 * listed is NONE without a keyword category: the scanner returns keywords
 * with one, and never returns the grammar's own tokens. */
static const struct {
  const char *name;
  int cls;
} pg_classes[] = {
  {"IDENT", ZUSQL_CLASS_IDENTIFIER},
  {"UIDENT", ZUSQL_CLASS_IDENTIFIER},
  {"SCONST", ZUSQL_CLASS_STRING},
  {"USCONST", ZUSQL_CLASS_STRING},
  {"BCONST", ZUSQL_CLASS_STRING},
  {"XCONST", ZUSQL_CLASS_STRING},
  {"ICONST", ZUSQL_CLASS_NUMBER},
  {"FCONST", ZUSQL_CLASS_NUMBER},
  {"PARAM", ZUSQL_CLASS_PARAMETER},
  {"SQL_COMMENT", ZUSQL_CLASS_COMMENT},
  {"C_COMMENT", ZUSQL_CLASS_COMMENT},
  {"Op", ZUSQL_CLASS_OPERATOR},
  {"TYPECAST", ZUSQL_CLASS_OPERATOR},
  {"DOT_DOT", ZUSQL_CLASS_OPERATOR},
  {"COLON_EQUALS", ZUSQL_CLASS_OPERATOR},
  {"EQUALS_GREATER", ZUSQL_CLASS_OPERATOR},
  {"LESS_EQUALS", ZUSQL_CLASS_OPERATOR},
  {"GREATER_EQUALS", ZUSQL_CLASS_OPERATOR},
  {"NOT_EQUALS", ZUSQL_CLASS_OPERATOR},
  {"ASCII_37", ZUSQL_CLASS_OPERATOR},    /* % */
  {"ASCII_42", ZUSQL_CLASS_OPERATOR},    /* * */
  {"ASCII_43", ZUSQL_CLASS_OPERATOR},    /* + */
  {"ASCII_45", ZUSQL_CLASS_OPERATOR},    /* - */
  {"ASCII_47", ZUSQL_CLASS_OPERATOR},    /* / */
  {"ASCII_60", ZUSQL_CLASS_OPERATOR},    /* < */
  {"ASCII_61", ZUSQL_CLASS_OPERATOR},    /* = */
  {"ASCII_62", ZUSQL_CLASS_OPERATOR},    /* > */
  {"ASCII_63", ZUSQL_CLASS_OPERATOR},    /* ? */
  {"ASCII_94", ZUSQL_CLASS_OPERATOR},    /* ^ */
  {"ASCII_36", ZUSQL_CLASS_PUNCTUATION}, /* $ */
  {"ASCII_40", ZUSQL_CLASS_PUNCTUATION}, /* ( */
  {"ASCII_41", ZUSQL_CLASS_PUNCTUATION}, /* ) */
  {"ASCII_44", ZUSQL_CLASS_PUNCTUATION}, /* , */
  {"ASCII_46", ZUSQL_CLASS_PUNCTUATION}, /* . */
  {"ASCII_58", ZUSQL_CLASS_PUNCTUATION}, /* : */
  {"ASCII_59", ZUSQL_CLASS_PUNCTUATION}, /* ; */
  {"ASCII_91", ZUSQL_CLASS_PUNCTUATION}, /* [ */
  {"ASCII_92", ZUSQL_CLASS_PUNCTUATION}, /* \ */
  {"ASCII_93", ZUSQL_CLASS_PUNCTUATION}, /* ] */
};

static int expected_class(const char *name) {
  for (size_t i = 0; i < sizeof(pg_classes) / sizeof(pg_classes[0]); i++) {
    if (strcmp(pg_classes[i].name, name) == 0) {
      return pg_classes[i].cls;
    }
  }
  return ZUSQL_CLASS_NONE;
}

static void run_token_classes(void) {
  int named = 0, listed = 0;
  for (int tok = 0; tok <= PG_QUERY_TOKEN_UMINUS; tok++) {
    const char *name = pg_query_token_name((PgQueryToken) tok);
    if (name == NULL) {
      continue;
    }
    named++;
    int want = expected_class(name);
    listed += want != ZUSQL_CLASS_NONE;
    char what[96];
    snprintf(what, sizeof(what), "class of token %s without a keyword category", name);
    check_int(want, zusql_pg_token_class(tok, PG_QUERY_NO_KEYWORD), what, name);
    for (int kw = PG_QUERY_UNRESERVED_KEYWORD; kw <= PG_QUERY_RESERVED_KEYWORD; kw++) {
      snprintf(what, sizeof(what), "class of token %s with keyword category %d", name, kw);
      check_int(ZUSQL_CLASS_KEYWORD, zusql_pg_token_class(tok, kw), what, name);
    }
  }
  check_int((long) (sizeof(pg_classes) / sizeof(pg_classes[0])), listed,
            "every class table entry names a token", "");
  check(named > 500, "pg_query_token_name() names the scanner's tokens", "", "> 500", "");
}

/* scan.tsv's dump ("text = TOKEN, KEYWORD_KIND\n" per token), rebuilt from
 * zusql_pg_tokens()'s rows, with offsets counted by the oracle. */
static void run_tokens(const char *dir) {
  table t;
  if (!read_table(dir, "scan", 2, &t)) {
    return;
  }
  zusql_result *r = zusql_result_new();
  for (int i = 0; r != NULL && i < t.n_rows; i++) {
    const char *in = cell(&t, i, 0);
    size_t n0 = r->n_tokens;
    int status = zusql_pg_tokens(r, i + 1, in, strlen(in));
    char buf[8192] = "";
    size_t used = 0;
    int offsets = 1, classes = 1;
    for (size_t k = n0; status == ZUSQL_OK && k < r->n_tokens; k++) {
      const zusql_token *tok = &r->tokens[k];
      int n = snprintf(buf + used, sizeof(buf) - used, "%.*s = %s, %s\n",
                       tok->byte_end - tok->byte_start, in + tok->byte_start,
                       tok->token ? tok->token : "(null)", tok->keyword ? tok->keyword : "(null)");
      if (n < 0 || (size_t) n >= sizeof(buf) - used) {
        break;
      }
      used += (size_t) n;
      offsets = offsets && tok->input == i + 1 &&
                tok->start == oracle_chars(in, (size_t) tok->byte_start) + 1 &&
                tok->end == oracle_chars(in, (size_t) tok->byte_end);
      classes = classes && tok->cls != ZUSQL_CLASS_NONE &&
                (tok->cls == ZUSQL_CLASS_KEYWORD) == (strcmp(tok->keyword, "NO_KEYWORD") != 0);
    }
    check(status == ZUSQL_OK && strcmp(buf, cell(&t, i, 1)) == 0, "zusql_pg_tokens(): scan.tsv",
          in, cell(&t, i, 1), status == ZUSQL_OK ? buf : r->err_message);
    check(offsets, "zusql_pg_tokens(): input and character offsets", in, "", "");
    check(classes, "zusql_pg_tokens(): a class for each token, keyword iff a category", in, "",
          "");
  }
  free_table(&t);
  if (r == NULL) {
    return;
  }
  /* Non-ASCII: offsets in characters. */
  const char *in = "SELECT '\xC3\xA9', x";
  size_t n0 = r->n_tokens;
  zusql_pg_tokens(r, 9, in, strlen(in));
  int want[][2] = {{1, 6}, {8, 10}, {11, 11}, {13, 13}};
  int ok = r->n_tokens - n0 == 4;
  for (int k = 0; ok && k < 4; k++) {
    ok = r->tokens[n0 + k].start == want[k][0] && r->tokens[n0 + k].end == want[k][1];
  }
  check(ok, "token offsets of non-ASCII input are characters", in, "1-6 8-10 11-11 13-13", "");
  /* A scanner error: no rows for that input, the position in characters. */
  n0 = r->n_tokens;
  in = "SELECT '\xC3\xA9' || 'open";
  int status = zusql_pg_tokens(r, 10, in, strlen(in));
  check(status == ZUSQL_EPARSE && r->n_tokens == n0 && r->err_input == 10 &&
          r->err_position == 15 && r->err_message != NULL &&
          strcmp(r->err_message, "unterminated quoted string at or near \"'open\"") == 0,
        "an unterminated string is ZUSQL_EPARSE at its quote, with no rows", in,
        "EPARSE at 15, unterminated quoted string at or near \"'open\"", r->err_message);
  zusql_clear_error(r);
  zusql_result_free(r);
}

/* ---- PostgreSQL statements */

static const char *json_skip_string(const char *p) {
  for (p++; *p && *p != '"'; p++) {
    if (*p == '\\' && p[1]) {
      p++;
    }
  }
  return *p ? p + 1 : NULL;
}

/* Past the JSON value at p; NULL when malformed. */
static const char *json_skip(const char *p) {
  if (*p == '"') {
    return json_skip_string(p);
  }
  if (*p != '{' && *p != '[') {
    while (*p && *p != ',' && *p != '}' && *p != ']') {
      p++;
    }
    return p;
  }
  int depth = 0;
  while (*p) {
    if (*p == '"') {
      p = json_skip_string(p);
      if (p == NULL) {
        return NULL;
      }
      continue;
    }
    if (*p == '{' || *p == '[') {
      depth++;
    } else if (*p == '}' || *p == ']') {
      if (--depth == 0) {
        return p + 1;
      }
    }
    p++;
  }
  return NULL;
}

/* The root kind of each statement in upstream's JSON,
 * {"version":N,"stmts":[{"stmt":{"<Kind>":...},...},...]}: their count, or
 * -1 when the JSON is not in that shape. */
static int json_kinds(const char *json, char kinds[][64], int max) {
  const char *p = json;
  if (strncmp(p, "{\"version\":", 11) != 0) {
    return -1;
  }
  p = json_skip(p + 11);
  if (p == NULL) {
    return -1;
  }
  if (*p == '}') {
    return 0;
  }
  if (strncmp(p, ",\"stmts\":[", 10) != 0) {
    return -1;
  }
  p += 10;
  int n = 0;
  while (*p == '{' && n < max) {
    if (strncmp(p, "{\"stmt\":{\"", 10) != 0) {
      return -1;
    }
    const char *name = p + 10, *end = strchr(name, '"');
    if (end == NULL || end - name >= 64) {
      return -1;
    }
    memcpy(kinds[n], name, (size_t) (end - name));
    kinds[n][end - name] = '\0';
    n++;
    p = json_skip(p);
    if (p == NULL) {
      return -1;
    }
    if (*p == ',') {
      p++;
    }
  }
  return *p == ']' ? n : -1;
}

static void run_statements(const char *dir) {
  table t;
  zusql_result *r = zusql_result_new();
  if (r == NULL) {
    check(0, "zusql_result_new()", "", "", "");
    return;
  }
  /* parse.tsv: kinds from its JSON, is_query from libpg_query. */
  if (read_table(dir, "parse", 2, &t)) {
    for (int i = 0; i < t.n_rows; i++) {
      const char *in = cell(&t, i, 0);
      char kinds[64][64];
      int n = json_kinds(cell(&t, i, 1), kinds, 64);
      check(n >= 0, "parse.tsv's JSON gives the statements' kinds", in, "", cell(&t, i, 1));
      size_t n0 = r->n_stmts;
      int status = zusql_pg_statements(r, i + 1, in, strlen(in));
      check_int(ZUSQL_OK, status, "zusql_pg_statements(): parse.tsv parses", in);
      if (status != ZUSQL_OK || n < 0) {
        zusql_clear_error(r);
        continue;
      }
      check_int(n, (long) (r->n_stmts - n0), "zusql_pg_statements(): one row per statement", in);
      PgQueryIsUtilityResult u = pg_query_is_utility_stmt(in);
      check(u.error == NULL && u.length == n, "pg_query_is_utility_stmt() sees them too", in, "",
            "");
      for (int k = 0; k < n && n0 + (size_t) k < r->n_stmts; k++) {
        const zusql_stmt *st = &r->stmts[n0 + (size_t) k];
        check_str(kinds[k], st->kind, "zusql_pg_statements(): the root's kind", in);
        check_int(i + 1, st->input, "zusql_pg_statements(): the input", in);
        if (u.error == NULL && k < u.length) {
          check_int(!u.items[k], st->is_query,
                    "zusql_pg_statements(): is_query is not pg_query_is_utility_stmt()", in);
        }
      }
      pg_query_free_is_utility_result(u);
    }
    free_table(&t);
  }
  /* split.tsv: the parser's offsets and the scanner's. */
  if (read_table(dir, "split", 3, &t)) {
    for (int i = 0; i < t.n_rows; i++) {
      const char *in = cell(&t, i, 0);
      for (int scanner = 0; scanner <= 1; scanner++) {
        size_t n0 = r->n_stmts;
        int status = scanner ? zusql_pg_split_scanner(r, i + 1, in, strlen(in))
                             : zusql_pg_statements(r, i + 1, in, strlen(in));
        char buf[4096] = "";
        size_t used = 0;
        int offsets = 1, unknown = 1;
        for (size_t k = n0; status == ZUSQL_OK && k < r->n_stmts; k++) {
          const zusql_stmt *st = &r->stmts[k];
          int m = snprintf(buf + used, sizeof(buf) - used, "%sloc=%d,len=%d", k > n0 ? ";" : "",
                           st->byte_start, st->byte_end - st->byte_start);
          if (m < 0 || (size_t) m >= sizeof(buf) - used) {
            break;
          }
          used += (size_t) m;
          offsets = offsets && st->input == i + 1 &&
                    st->start == oracle_chars(in, (size_t) st->byte_start) + 1 &&
                    st->end == oracle_chars(in, (size_t) st->byte_end);
          unknown = unknown && (scanner ? st->kind == NULL && st->is_query == -1
                                        : st->kind != NULL && st->is_query >= 0);
        }
        const char *want = cell(&t, i, scanner ? 1 : 2);
        check(status == ZUSQL_OK && strcmp(buf, want) == 0,
              scanner ? "zusql_pg_split_scanner(): split.tsv" : "zusql_pg_statements(): split.tsv",
              in, want, status == ZUSQL_OK ? buf : r->err_message);
        check(offsets, "statement offsets in characters", in, "", "");
        check(unknown, scanner ? "the scanner knows no kind and no is_query"
                               : "the parser gives each statement's kind and is_query",
              in, "", "");
        zusql_clear_error(r);
      }
    }
    free_table(&t);
  }
  /* parse_errors.tsv: libpg_query's message and position, and no rows. */
  if (read_table(dir, "parse_errors", 2, &t)) {
    for (int i = 0; i < t.n_rows; i++) {
      const char *in = cell(&t, i, 0);
      size_t n0 = r->n_stmts;
      int status = zusql_pg_statements(r, 7, in, strlen(in));
      PgQueryParseResult p = pg_query_parse(in);
      long pos = (p.error && p.error->cursorpos > 0) ? p.error->cursorpos : 0;
      check(status == ZUSQL_EPARSE && r->status == ZUSQL_EPARSE && r->err_input == 7 &&
              r->n_stmts == n0 && r->err_message != NULL &&
              strcmp(r->err_message, cell(&t, i, 1)) == 0,
            "zusql_pg_statements(): parse_errors.tsv's message, and no rows", in, cell(&t, i, 1),
            r->err_message);
      check_int(pos, r->err_position, "zusql_pg_statements(): pg_query_parse()'s cursorpos", in);
      pg_query_free_parse_result(p);
      zusql_clear_error(r);
    }
    free_table(&t);
  }
  /* Non-ASCII statement offsets, and a statement that runs to the end: the
   * parser's statement starts at its first token. */
  const char *in = "SELECT '\xC3\xA9'; SELECT 2 ";
  size_t n0 = r->n_stmts;
  zusql_pg_statements(r, 1, in, strlen(in));
  check(r->n_stmts - n0 == 2 && r->stmts[n0].start == 1 && r->stmts[n0].end == 10 &&
          r->stmts[n0 + 1].start == 13 && r->stmts[n0 + 1].end == 21 &&
          r->stmts[n0 + 1].byte_end == (int) strlen(in),
        "statement offsets in characters; the last runs to the end", in, "1-10, 13-21", "");
  zusql_result_free(r);
}

/* Patch 1's buffer, line by line, without the level. */
static void run_warning_lines(void) {
  zusql_result *r = zusql_result_new();
  if (r == NULL) {
    check(0, "zusql_result_new()", "", "", "");
    return;
  }
  const char *buffer = "WARNING:  first\nNOTICE:  second: with  colons\n\nno level\n"
                       "lower:  kept\nWARNING:  \nAZ:  y\n:  z\nWARNING: one space\nlast";
  const char *want[] = {"first", "second: with  colons", "no level", "lower:  kept",
                        "y",     ":  z",                 "WARNING: one space", "last"};
  const int n_want = (int) (sizeof(want) / sizeof(want[0]));
  check_int(ZUSQL_OK, zusql_pg_add_warnings(r, 6, buffer), "a buffer of warnings", buffer);
  check_int(n_want, (long) r->n_warnings, "one warning per non-empty line", buffer);
  for (int k = 0; k < n_want && k < (int) r->n_warnings; k++) {
    check_str(want[k], r->warnings[k].text, "a warning's line, without its level", buffer);
    check_int(6, r->warnings[k].input, "a warning's input", buffer);
  }
  size_t n = r->n_warnings;
  check_int(ZUSQL_OK, zusql_pg_add_warnings(r, 7, ""), "an empty buffer", "");
  check_int((long) n, (long) r->n_warnings, "an empty buffer adds nothing", "");
  /* libpg_query copies its buffer whenever a call succeeds: NULL is a copy
   * that failed, not "no warnings". */
  check_int(ZUSQL_ENOMEM, zusql_pg_add_warnings(r, 7, NULL), "a NULL buffer is out of memory",
            "");
  check_int((long) n, (long) r->n_warnings, "a NULL buffer adds nothing", "");
  /* A line that cannot be kept drops the lines of that buffer kept before
   * it: only a failed allocation reaches that, so alloc-failure.yaml runs
   * it, not this file (a known mutation survivor). */
  zusql_result_free(r);
}

/* Patch 1's WARNING text, as zusql_pg_statements() keeps it. */
static void run_warnings(void) {
  zusql_result *r = zusql_result_new();
  if (r == NULL) {
    check(0, "zusql_result_new()", "", "", "");
    return;
  }
  const char *in = "CREATE GLOBAL TEMPORARY TABLE t (a int)";
  const char *want = "GLOBAL is deprecated in temporary table creation";
  int status = zusql_pg_statements(r, 4, in, strlen(in));
  check(status == ZUSQL_OK && r->n_warnings == 1 && r->warnings[0].input == 4 &&
          strcmp(r->warnings[0].text, want) == 0,
        "a WARNING is kept with its input, without its level", in, want,
        r->n_warnings ? r->warnings[0].text : "(none)");
  in = "CREATE GLOBAL TEMPORARY TABLE t (a int); CREATE GLOBAL TEMP TABLE u (a int)";
  status = zusql_pg_statements(r, 5, in, strlen(in));
  check(status == ZUSQL_OK && r->n_warnings == 3 && r->warnings[1].input == 5 &&
          r->warnings[2].input == 5 && strcmp(r->warnings[2].text, want) == 0,
        "two WARNINGs of one input are two warnings", in, "", "");
  r->n_warnings = 1;
  for (size_t k = 1; k < 3; k++) {
    free(r->warnings[k].text);
  }
  status = zusql_pg_statements(r, 5, "SELECT 1", 8);
  check(status == ZUSQL_OK && r->n_warnings == 1, "a statement with no WARNING adds none",
        "SELECT 1", "", "");
  /* libpg_query returns the WARNING text of a parse that succeeds only. */
  in = "CREATE GLOBAL TEMPORARY TABLE t (a int); SELECT FROM WHERE";
  status = zusql_pg_statements(r, 6, in, strlen(in));
  check(status == ZUSQL_EPARSE && r->n_warnings == 1,
        "a rejected input adds no warning, as libpg_query returns none", in, "", "");
  zusql_clear_error(r);
  /* No room for the warning: ZUSQL_ENOMEM, and the statement rows of that
   * input rolled back. */
  size_t n = r->n_warnings, cap = r->cap_warnings, n_stmts = r->n_stmts;
  zusql_warning *saved = r->warnings;
  r->warnings = NULL;
  r->n_warnings = r->cap_warnings = SIZE_MAX / 2 + 1;
  status = zusql_pg_statements(r, 8, "CREATE GLOBAL TEMP TABLE u (a int)", 34);
  check(status == ZUSQL_ENOMEM && r->status == ZUSQL_ENOMEM && r->err_input == 8 &&
          r->n_stmts == n_stmts,
        "a warning that cannot be kept is ZUSQL_ENOMEM, with no rows", "", "", "");
  r->warnings = saved;
  r->n_warnings = n;
  r->cap_warnings = cap;
  zusql_result_free(r);
}

/* A result whose tables cannot grow: each glue function gives ZUSQL_ENOMEM
 * for the input and leaves the table as it was. */
static void run_no_room(void) {
  zusql_result *r = zusql_result_new();
  if (r == NULL) {
    check(0, "zusql_result_new()", "", "", "");
    return;
  }
  const size_t full = SIZE_MAX / 2 + 1;
  r->n_tokens = r->cap_tokens = full;
  int status = zusql_pg_tokens(r, 3, "SELECT 1", 8);
  check(status == ZUSQL_ENOMEM && r->status == ZUSQL_ENOMEM && r->err_input == 3 &&
          r->n_tokens == full,
        "zusql_pg_tokens() with no room: ZUSQL_ENOMEM, no rows", "SELECT 1", "", "");
  r->n_tokens = r->cap_tokens = 0;
  zusql_clear_error(r);
  r->n_stmts = r->cap_stmts = full;
  status = zusql_pg_statements(r, 4, "SELECT 1", 8);
  check(status == ZUSQL_ENOMEM && r->err_input == 4 && r->n_stmts == full,
        "zusql_pg_statements() with no room: ZUSQL_ENOMEM, no rows", "SELECT 1", "", "");
  zusql_clear_error(r);
  status = zusql_pg_split_scanner(r, 5, "SELECT 1", 8);
  check(status == ZUSQL_ENOMEM && r->err_input == 5 && r->n_stmts == full,
        "zusql_pg_split_scanner() with no room: ZUSQL_ENOMEM, no rows", "SELECT 1", "", "");
  r->n_stmts = r->cap_stmts = 0;
  zusql_result_free(r);
}

int main(int argc, char **argv) {
  const char *fixtures = argc > 1 ? argv[1] : ZUSQL_FIXTURES;
  run_utf8();
  run_cursor();
  run_classes();
  run_tables();
  run_errors();
  run_check_input();
  run_token_classes();
  run_tokens(fixtures);
  run_statements(fixtures);
  run_warning_lines();
  run_warnings();
  run_no_room();
  zusql_pg_exit(); /* frees libpg_query's context, for the leak checkers */

  if (log_len > 0) {
    fwrite(log_buf, 1, log_len, stdout);
  }
  free(log_buf);
  if (n_failed > 0) {
    printf("glue FAILED %d of %d\n", n_failed, n_checks);
    return 1;
  }
  printf("glue ok %d\n", n_checks);
  return 0;
}
