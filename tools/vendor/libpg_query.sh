#!/bin/sh
# libpg_query under src/vendor/libpg_query/: fetch it, record it, verify it.
# Run from the package root. Design section 4.1 (the files compiled), 4.6
# (the patches), D2 (vendored whole at a release tag), D18 (no upstream flags).
#
#   tools/vendor/libpg_query.sh vendor <tag>
#       Fetch <tag>, copy the file set below into src/vendor/libpg_query/,
#       record each file's SHA-256 before patching in src/vendor/PROVENANCE,
#       apply tools/patches/libpg_query/*.patch in order, and write
#       src/zusql_pins.h and the object list in src/Makevars.
#   tools/vendor/libpg_query.sh verify
#       Re-derive the tree from the commit and checksums in PROVENANCE plus
#       exactly the patches it lists, and fail on any other difference.
#   tools/vendor/libpg_query.sh verify --canary
#       The same with the first patch left out: verification must FAIL.
#
# Re-pinning (D20, a minor version): run `vendor` with the new tag, refresh
# the patches until they apply, run tools/vendor/verify, then the full CI
# profile, and record the pin in NEWS.md.
#
# Needs curl, tar, patch, awk, and sha256sum or shasum.
set -eu

REPO=https://github.com/pganalyze/libpg_query
DIR=src/vendor/libpg_query
PATCHES=tools/patches/libpg_query
PROV=src/vendor/PROVENANCE
PINS=src/zusql_pins.h
MAKEVARS=src/Makevars

sha256() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$@"
  else
    shasum -a 256 "$@"
  fi
}

# The vendored file set, relative to libpg_query's root, one per line,
# sorted: everything the Makefile compiles and everything that includes,
# by whole directories, with the licences. Not the C++ protobuf path
# (pg_query.pb.*, src/*.cc; D19), and not the build files, tests and
# scripts that compile nothing.
file_set() {
  (
    cd "$1"
    printf '%s\n' LICENSE pg_query.h pg_query_scan_tokens.h postgres_deparse.h \
      protobuf/pg_query.upb.h protobuf/pg_query.upb_minitable.c \
      protobuf/pg_query.upb_minitable.h \
      vendor/upb/LICENSE vendor/upb/VERSION vendor/upb/upb.c
    find src -type f ! -name '*.cc'
    find vendor/xxhash vendor/upb/upb vendor/upb/third_party -type f
  ) | LC_ALL=C sort
}

# The C files the Makefile compiles, as paths under src/.
compiled() {
  file_set "$1" |
    grep -E '^(src/[^/]+\.c|src/postgres/[^/]+\.c|vendor/xxhash/xxhash\.c|vendor/upb/upb\.c|vendor/upb/third_party/utf8_range/utf8_range\.c|protobuf/pg_query\.upb_minitable\.c)$' |
    sed "s#^#vendor/libpg_query/#"
}

# fetch <commit> <dir>: the upstream tree at <commit>. Integrity rests on
# the per-file SHA-256s, not on the archive, whose bytes GitHub may change.
fetch() {
  mkdir -p "$2"
  curl -fsSL --retry 3 --retry-delay 2 --retry-connrefused \
    "$REPO/archive/$1.tar.gz" | tar xzf - -C "$2" --strip-components 1
}

# The patches present, in order.
patch_list() {
  ls "$PATCHES"/*.patch 2>/dev/null | xargs -n1 basename 2>/dev/null || true
}

# apply <tree> [skip-first]: apply the patch series to <tree>.
apply_patches() {
  skip=${2:-0}
  for p in $(patch_list); do
    if [ "$skip" -eq 1 ]; then
      echo "==> canary: leaving out $p"
      skip=0
      continue
    fi
    patch -s -p1 -d "$1" < "$PATCHES/$p" || {
      echo "FAIL: $PATCHES/$p does not apply cleanly" >&2
      return 1
    }
  done
  find "$1" \( -name '*.orig' -o -name '*.rej' \) -exec rm -f {} +
}

# A field of the libpg_query record in PROVENANCE.
prov_field() {
  awk -v f="$1" '
    /^Library: / { on = ($2 == "libpg_query") }
    on && index($0, f ": ") == 1 { sub("^" f ": ", ""); print; exit }
  ' "$PROV"
}

# A multi-line field's continuation lines, without the leading space.
prov_lines() {
  awk -v f="$1" '
    /^Library: / { on = ($2 == "libpg_query") }
    on && index($0, f ":") == 1 { in_f = 1; next }
    in_f && /^ / { sub(/^ /, ""); print; next }
    in_f { exit }
  ' "$PROV"
}

part_versions() {
  pg=$(sed -n 's/^#define PG_VERSION "\(.*\)"$/\1/p' "$1/pg_query.h")
  upb=$(sed -n '1s/^v//p' "$1/vendor/upb/VERSION")
  xxh=$(awk '/^#define XXH_VERSION_(MAJOR|MINOR|RELEASE) / {v = v sep $3; sep = "."} END {print v}' \
    "$1/vendor/xxhash/xxhash.h")
  printf ' libpg_query %s BSD-3-Clause .\n' "$TAG"
  printf ' PostgreSQL %s PostgreSQL src/postgres\n' "$pg"
  printf ' upb %s BSD-3-Clause vendor/upb\n' "$upb"
  printf ' utf8_range %s MIT vendor/upb/third_party/utf8_range\n' "$upb"
  printf ' xxHash %s BSD-2-Clause vendor/xxhash\n' "$xxh"
}

write_record() { # <upstream tree> <hashes file>
  {
    echo "Library: libpg_query"
    echo "Dialect: postgres"
    echo "Directory: $DIR"
    echo "Upstream: $REPO"
    echo "Tag: $TAG"
    echo "Commit: $COMMIT"
    echo "Imported: $(date -u +%Y-%m-%d)"
    echo "Parts: part, version, licence, path under Directory"
    part_versions "$1"
    echo "Patches: SHA-256 and file under $PATCHES/, applied in this order"
    for p in $(patch_list); do
      printf ' %s  %s\n' "$(sha256 "$PATCHES/$p" | cut -d' ' -f1)" "$p"
    done
    echo "Files: SHA-256 of each upstream file before patching"
    sed 's/^/ /' "$2"
  } > "$WORK/record"
  # PROVENANCE keeps one record per vendored library; replace this one.
  if [ -f "$PROV" ]; then
    awk 'BEGIN { RS = ""; ORS = "\n\n" } !/(^|\n)Library: libpg_query\n/' "$PROV" > "$WORK/prov"
  else
    cat > "$WORK/prov" <<'EOF'
# What src/vendor/ holds and where it came from, one record per vendored
# library (Debian control format, read.dcf()). Each record is written by
# that library's script in tools/vendor/ and checked by tools/vendor/verify,
# which re-derives the tree from the pin, the checksums and exactly the
# patches listed, and fails on any other difference. zusql_info() reports
# the Parts; tests/testthat/test-info.R compares the two. Licences are
# summarised in inst/COPYRIGHTS.

EOF
  fi
  cat "$WORK/prov" "$WORK/record" | awk 'NF || prev_nf { print } { prev_nf = NF }' > "$PROV"
}

pins_text() { # <tree holding vendor/upb/VERSION>
  upb=$(sed -n '1s/^v//p' "$1/vendor/upb/VERSION")
  cat <<EOF
/* Written by tools/vendor/libpg_query.sh from src/vendor/PROVENANCE and
 * checked by tools/vendor/verify. The versions that upstream's own headers
 * carry (PG_VERSION, XXH_VERSION_*) are read from those headers instead. */
#ifndef ZUSQL_PINS_H
#define ZUSQL_PINS_H
#define ZUSQL_LIBPG_QUERY_TAG "$TAG"
#define ZUSQL_LIBPG_QUERY_COMMIT "$COMMIT"
#define ZUSQL_UPB_VERSION "$upb"
#endif
EOF
}

write_pins() {
  pins_text "$DIR" > "$PINS"
}

# The object list between the markers in src/Makevars.
objects_block() {
  echo "# BEGIN libpg_query objects: written by tools/vendor/libpg_query.sh"
  echo "LIBPG_QUERY_OBJECTS = \\"
  compiled "$1" | sed 's/\.c$/.o/' | awk '{ lines[NR] = $0 } END {
    for (i = 1; i <= NR; i++) print "\t" lines[i] (i < NR ? " \\" : "") }'
  echo "# END libpg_query objects"
}

write_objects() {
  objects_block "$1" > "$WORK/objects"
  awk -v f="$WORK/objects" '
    /^# BEGIN libpg_query objects/ { while ((getline l < f) > 0) print l; skip = 1; next }
    /^# END libpg_query objects/ { skip = 0; next }
    !skip { print }
  ' "$MAKEVARS" > "$WORK/makevars"
  cp "$WORK/makevars" "$MAKEVARS"
}

vendor() {
  TAG=${1:?usage: tools/vendor/libpg_query.sh vendor <tag>}
  COMMIT=$(git ls-remote "$REPO" "refs/tags/$TAG^{}" | cut -f1)
  [ -n "$COMMIT" ] || COMMIT=$(git ls-remote "$REPO" "refs/tags/$TAG" | cut -f1)
  [ -n "$COMMIT" ] || { echo "no tag $TAG in $REPO" >&2; exit 1; }
  echo "==> libpg_query $TAG is $COMMIT"

  fetch "$COMMIT" "$WORK/up"
  file_set "$WORK/up" > "$WORK/files"
  (cd "$WORK/up" && while read -r f; do sha256 "$f"; done) < "$WORK/files" > "$WORK/hashes"

  rm -rf "$DIR"
  mkdir -p "$DIR"
  while read -r f; do
    mkdir -p "$DIR/$(dirname "$f")"
    cp "$WORK/up/$f" "$DIR/$f"
  done < "$WORK/files"
  apply_patches "$DIR"

  write_record "$WORK/up" "$WORK/hashes"
  write_pins
  write_objects "$WORK/up"
  echo "==> vendored libpg_query $TAG ($(wc -l < "$WORK/files" | tr -d ' ') files," \
    "$(patch_list | wc -l | tr -d ' ') patches); now run tools/vendor/verify"
}

verify() {
  canary=0
  [ "${1:-}" = "--canary" ] && canary=1
  [ -f "$PROV" ] || { echo "missing $PROV" >&2; exit 1; }
  TAG=$(prov_field Tag)
  COMMIT=$(prov_field Commit)
  echo "==> pinned libpg_query $TAG ($COMMIT)"
  fails="$WORK/failures"
  : > "$fails"

  fetch "$COMMIT" "$WORK/up"
  file_set "$WORK/up" > "$WORK/files"
  prov_lines Files | awk '{ print $2 }' > "$WORK/recorded"
  cmp -s "$WORK/files" "$WORK/recorded" ||
    echo "FAIL: the file set at $COMMIT differs from the Files in $PROV" >> "$fails"
  prov_lines Files | sed 's/^/ /' | awk '{ print $1 "  " $2 }' > "$WORK/expected"
  (cd "$WORK/up" && sha256 -c "$WORK/expected" >/dev/null 2>&1) ||
    echo "FAIL: upstream files at $COMMIT do not match their SHA-256 in $PROV" >> "$fails"

  # The patch series is exactly what PROVENANCE lists, in order, unchanged.
  prov_lines Patches | awk '{ print $2 }' > "$WORK/listed"
  patch_list > "$WORK/present"
  cmp -s "$WORK/listed" "$WORK/present" ||
    echo "FAIL: $PATCHES/ does not match the Patches in $PROV" >> "$fails"
  prov_lines Patches | awk -v d="$PATCHES" '{ print $1 "  " d "/" $2 }' > "$WORK/patch-sums"
  sha256 -c "$WORK/patch-sums" >/dev/null 2>&1 ||
    echo "FAIL: a patch in $PATCHES/ differs from its SHA-256 in $PROV" >> "$fails"

  mkdir -p "$WORK/tree"
  while read -r f; do
    mkdir -p "$WORK/tree/$(dirname "$f")"
    cp "$WORK/up/$f" "$WORK/tree/$f"
  done < "$WORK/files"
  apply_patches "$WORK/tree" "$canary" || echo "FAIL: the patch series does not apply" >> "$fails"

  # Every file matches, and nothing is there that the derivation did not
  # produce. Build artefacts are ignored: R builds in place.
  (cd "$WORK/tree" && find . -type f | sed 's#^\./##' | LC_ALL=C sort) > "$WORK/derived"
  (cd "$DIR" && find . -type f ! -name '*.o' ! -name '*.so' ! -name '*.dll' \
    ! -name '*.dylib' ! -name '*.a' | sed 's#^\./##' | LC_ALL=C sort) > "$WORK/local"
  LC_ALL=C comm -3 "$WORK/derived" "$WORK/local" | sed 's/^[[:space:]]*//' |
    sed "s#^#FAIL: only on one side: $DIR/#" >> "$fails"
  LC_ALL=C comm -12 "$WORK/derived" "$WORK/local" > "$WORK/both"
  while read -r f; do
    cmp -s "$WORK/tree/$f" "$DIR/$f" ||
      echo "FAIL: $DIR/$f differs from upstream plus patches" >> "$fails"
  done < "$WORK/both"

  # The parts, the pins header and the object list follow from the tree.
  part_versions "$WORK/up" | sed 's/^ //' > "$WORK/parts"
  prov_lines Parts > "$WORK/parts-recorded"
  cmp -s "$WORK/parts" "$WORK/parts-recorded" ||
    echo "FAIL: the Parts in $PROV do not match the versions in the tree" >> "$fails"
  pins_text "$WORK/up" > "$WORK/pins"
  cmp -s "$WORK/pins" "$PINS" ||
    echo "FAIL: $PINS does not match $PROV" >> "$fails"
  objects_block "$WORK/up" > "$WORK/objects"
  awk '/^# BEGIN libpg_query objects/ { on = 1 } on { print } /^# END libpg_query objects/ { exit }' \
    "$MAKEVARS" > "$WORK/objects-recorded"
  cmp -s "$WORK/objects" "$WORK/objects-recorded" ||
    echo "FAIL: the libpg_query objects in $MAKEVARS are not the files compiled" >> "$fails"

  if [ "$canary" -eq 1 ]; then
    if [ -s "$fails" ]; then
      echo "==> canary OK: verification failed with a patch left out"
      return 0
    fi
    echo "CANARY FAILED: verification passed with a patch left out" >&2
    return 1
  fi
  if [ -s "$fails" ]; then
    cat "$fails" >&2
    echo "==> libpg_query FAILED verification" >&2
    return 1
  fi
  echo "==> libpg_query verified: $(wc -l < "$WORK/files" | tr -d ' ') files," \
    "tag $TAG plus $(wc -l < "$WORK/present" | tr -d ' ') patches"
}

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

case "${1:-}" in
  vendor) shift; vendor "$@" ;;
  verify) shift; verify "$@" ;;
  *) echo "usage: tools/vendor/libpg_query.sh vendor <tag> | verify [--canary]" >&2; exit 2 ;;
esac
