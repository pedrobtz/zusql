/* zusql's shared layer, free of R (see zusql_common.h). */
#include "zusql_common.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const char *const class_names[ZUSQL_N_CLASSES] = {
  NULL,       "keyword",   "identifier", "string",     "number",
  "operator", "parameter", "comment",    "punctuation"};

const char *zusql_class_name(int cls) {
  if (cls <= ZUSQL_CLASS_NONE || cls >= ZUSQL_N_CLASSES) {
    return NULL;
  }
  return class_names[cls];
}

zusql_result *zusql_result_new(void) {
  return calloc(1, sizeof(zusql_result));
}

void zusql_result_free(zusql_result *r) {
  if (r == NULL) {
    return;
  }
  for (size_t i = 0; i < r->n_warnings; i++) {
    free(r->warnings[i].text);
  }
  free(r->tokens);
  free(r->stmts);
  free(r->warnings);
  free(r->err_message);
  free(r);
}

/* Makes room for one more element of `size` bytes in *v, which holds n of
 * cap. 0 on success; -1, with *v unchanged, when out of memory. */
static int grow(void **v, size_t *cap, size_t n, size_t size) {
  if (n < *cap) {
    return 0;
  }
  size_t new_cap = *cap ? *cap * 2 : 64;
  if (new_cap < *cap || new_cap > SIZE_MAX / size) {
    return -1;
  }
  void *p = realloc(*v, new_cap * size);
  if (p == NULL) {
    return -1;
  }
  *v = p;
  *cap = new_cap;
  return 0;
}

zusql_token *zusql_add_token(zusql_result *r) {
  if (grow((void **) &r->tokens, &r->cap_tokens, r->n_tokens, sizeof(zusql_token)) != 0) {
    return NULL;
  }
  zusql_token *t = &r->tokens[r->n_tokens++];
  memset(t, 0, sizeof(*t));
  return t;
}

zusql_stmt *zusql_add_stmt(zusql_result *r) {
  if (grow((void **) &r->stmts, &r->cap_stmts, r->n_stmts, sizeof(zusql_stmt)) != 0) {
    return NULL;
  }
  zusql_stmt *s = &r->stmts[r->n_stmts++];
  memset(s, 0, sizeof(*s));
  return s;
}

static char *copy_bytes(const char *s, size_t n) {
  char *out = malloc(n + 1);
  if (out != NULL) {
    memcpy(out, s, n);
    out[n] = '\0';
  }
  return out;
}

int zusql_add_warning(zusql_result *r, int input, const char *text, size_t len) {
  if (len == 0) {
    return ZUSQL_OK;
  }
  if (grow((void **) &r->warnings, &r->cap_warnings, r->n_warnings, sizeof(zusql_warning)) != 0) {
    return ZUSQL_ENOMEM;
  }
  char *copy = copy_bytes(text, len);
  if (copy == NULL) {
    return ZUSQL_ENOMEM;
  }
  r->warnings[r->n_warnings].input = input;
  r->warnings[r->n_warnings].text = copy;
  r->n_warnings++;
  return ZUSQL_OK;
}

void zusql_drop_warnings(zusql_result *r, size_t n) {
  while (r->n_warnings > n) {
    free(r->warnings[--r->n_warnings].text);
  }
}

int zusql_fail(zusql_result *r, int status, int input, long position, const char *message) {
  free(r->err_message);
  r->err_message = NULL;
  if (message != NULL) {
    r->err_message = copy_bytes(message, strlen(message));
    if (r->err_message == NULL) {
      status = ZUSQL_ENOMEM;
    }
  }
  r->status = status;
  r->err_input = input;
  r->err_position = position;
  r->err_size = 0;
  return status;
}

void zusql_clear_error(zusql_result *r) {
  free(r->err_message);
  r->err_message = NULL;
  r->status = ZUSQL_OK;
  r->err_input = 0;
  r->err_position = 0;
  r->err_size = 0;
}

/* RFC 3629, section 4: the byte sequences that are UTF-8. */
size_t zusql_utf8_valid_prefix(const char *s, size_t len) {
  const unsigned char *p = (const unsigned char *) s;
  size_t i = 0;
  while (i < len) {
    unsigned char c = p[i];
    size_t need;
    unsigned char lo = 0x80, hi = 0xBF; /* range of the second byte */
    if (c < 0x80) {
      i++;
      continue;
    } else if (c >= 0xC2 && c <= 0xDF) {
      need = 1;
    } else if (c >= 0xE0 && c <= 0xEF) {
      need = 2;
      if (c == 0xE0) {
        lo = 0xA0; /* no overlong forms */
      } else if (c == 0xED) {
        hi = 0x9F; /* no surrogates */
      }
    } else if (c >= 0xF0 && c <= 0xF4) {
      need = 3;
      if (c == 0xF0) {
        lo = 0x90; /* no overlong forms */
      } else if (c == 0xF4) {
        hi = 0x8F; /* nothing past U+10FFFF */
      }
    } else {
      return i; /* 0x80 to 0xC1, 0xF5 to 0xFF */
    }
    if (len - i <= need) {
      return i; /* truncated */
    }
    if (p[i + 1] < lo || p[i + 1] > hi) {
      return i;
    }
    for (size_t k = 2; k <= need; k++) {
      if (p[i + k] < 0x80 || p[i + k] > 0xBF) {
        return i;
      }
    }
    i += need + 1;
  }
  return len;
}

void zusql_cursor_init(zusql_cursor *c, const char *s) {
  c->s = s;
  c->byte = 0;
  c->chars = 0;
}

long zusql_cursor_chars(zusql_cursor *c, size_t byte) {
  if (byte < c->byte) {
    c->byte = 0;
    c->chars = 0;
  }
  const unsigned char *p = (const unsigned char *) c->s;
  for (size_t i = c->byte; i < byte; i++) {
    if ((p[i] & 0xC0) != 0x80) {
      c->chars++; /* a byte that starts a character */
    }
  }
  c->byte = byte;
  return c->chars;
}

void zusql_cursor_span(zusql_cursor *c, size_t byte_start, size_t byte_end, int *start,
                       int *end) {
  *start = (int) zusql_cursor_chars(c, byte_start) + 1;
  *end = (int) zusql_cursor_chars(c, byte_end);
}

int zusql_check_input(zusql_result *r, int input, const char *s, size_t len, double max_bytes) {
  if ((double) len > max_bytes) {
    zusql_fail(r, ZUSQL_ELIMIT, input, 0, NULL);
    r->err_size = (double) len;
    return ZUSQL_ELIMIT;
  }
  size_t valid = zusql_utf8_valid_prefix(s, len);
  if (valid < len) {
    return zusql_fail(r, ZUSQL_EENCODING, input, (long) valid + 1, NULL);
  }
  return ZUSQL_OK;
}
