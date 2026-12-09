#!/bin/sh
# libpg_query's own test cases as fixtures under
# tests/testthat/fixtures/libpg_query/, at the commit src/vendor/PROVENANCE
# pins (design section 10, "PostgreSQL upstream cases"). Run from the
# package root after tools/vendor/libpg_query.sh vendor <tag>:
#
#   tools/vendor/libpg_query-fixtures.sh
#
# Each array in upstream's test/*_tests.c becomes one .tsv file: a header
# naming the tag, commit, source file and array, then a line of column
# names, then one case per line. tools/vendor/fixture-dump.c prints them,
# compiled once per array, so the compiler reads upstream's string literals.
# PL/pgSQL's samples are copied as they are. summary_tests.c is code, not
# arrays, and waits for the stage that adds sql_tables() (roadmap).
# tests/c reads the .tsv files; later stages' R tests read them too.
#
# Needs curl, tar, a C compiler (cc, or $CC) and sha256sum or shasum.
set -eu

REPO=https://github.com/pganalyze/libpg_query
PROV=src/vendor/PROVENANCE
OUT=tests/testthat/fixtures/libpg_query
DUMP=tools/vendor/fixture-dump.c
CC=${CC:-cc}

sha256() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$@"
  else
    shasum -a 256 "$@"
  fi
}

prov_field() {
  awk -v f="$1" '
    /^Library: / { on = ($2 == "libpg_query") }
    on && index($0, f ": ") == 1 { sub("^" f ": ", ""); print; exit }
  ' "$PROV"
}

TAG=$(prov_field Tag)
COMMIT=$(prov_field Commit)
[ -n "$TAG" ] && [ -n "$COMMIT" ] || { echo "no libpg_query pin in $PROV" >&2; exit 1; }

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/up"
curl -fsSL --retry 3 --retry-delay 2 --retry-connrefused \
  "$REPO/archive/$COMMIT.tar.gz" | tar xzf - -C "$WORK/up" --strip-components 1

rm -rf "$OUT"
mkdir -p "$OUT"

# fixture <out name> <test file> <array> <stride> <column names...>
fixture() {
  name=$1 file=$2 array=$3 stride=$4
  shift 4
  "$CC" -std=c99 -I"$WORK/up/test" -DFIXTURE="\"$file\"" -DARRAY="$array" \
    -DSTRIDE="$stride" -o "$WORK/dump" "$DUMP"
  {
    echo "# libpg_query $TAG ($COMMIT), test/$file, array $array."
    echo "# Written by tools/vendor/libpg_query-fixtures.sh: do not edit."
    printf '%s\n' '# One case per line, fields separated by tabs; \\, \t, \n, \r and' \
      '# \xHH (other control bytes, a leading #) are escapes.'
    printf '%s' "$1"
    shift
    for col in "$@"; do printf '\t%s' "$col"; done
    printf '\n'
    "$WORK/dump"
  } > "$OUT/$name.tsv"
  echo "$OUT/$name.tsv: $(($(wc -l < "$OUT/$name.tsv") - 5)) cases"
}

fixture parse parse_tests.c tests 2 input parse_tree
fixture parse_errors parse_tests.c error_tests 2 input message
fixture parse_opts parse_opts_tests.c tests 3 input options parse_tree
fixture scan scan_tests.c tests 2 input tokens
fixture split split_tests.c tests 3 input scanner parser
fixture deparse deparse_tests.c tests 1 input
fixture fingerprint fingerprint_tests.c tests 2 input fingerprint
fixture fingerprint_opts fingerprint_opts_tests.c tests 3 input mode fingerprint
fixture fingerprint_options fingerprint_opts_tests.c fingerprint_option_tests 3 \
  input options fingerprint
fixture normalize normalize_tests.c tests 2 input normalized
fixture normalize_utility normalize_utility_tests.c tests 2 input normalized

cp "$WORK/up/test/plpgsql_samples.sql" "$WORK/up/test/plpgsql_samples.expected.json" "$OUT/"

# The source of every fixture, with the SHA-256 of the upstream file.
{
  echo "libpg_query $TAG, commit $COMMIT, from $REPO/tree/$COMMIT/test"
  echo "Written by tools/vendor/libpg_query-fixtures.sh; licence: libpg_query's"
  echo "(BSD-3-Clause, src/vendor/libpg_query/LICENSE)."
  echo
  (cd "$WORK/up/test" && sha256 parse_tests.c parse_opts_tests.c scan_tests.c \
    split_tests.c deparse_tests.c fingerprint_tests.c fingerprint_opts_tests.c \
    normalize_tests.c normalize_utility_tests.c plpgsql_samples.sql \
    plpgsql_samples.expected.json)
} > "$OUT/SOURCE"
echo "==> fixtures from libpg_query $TAG written to $OUT"
