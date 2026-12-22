#!/bin/sh
# End-to-end tests for dupfind. Run from the project root: make test
set -eu

TMPDIR_TEST="$(mktemp -d)"
trap 'rm -rf "$TMPDIR_TEST"' EXIT

fail() {
    echo "FAIL: $1" >&2
    exit 1
}

mkdir -p "$TMPDIR_TEST/nested/deeper"
printf 'hello duplicate world\n' > "$TMPDIR_TEST/a.txt"
printf 'hello duplicate world\n' > "$TMPDIR_TEST/nested/b.txt"
printf 'hello duplicate world\n' > "$TMPDIR_TEST/nested/deeper/c.txt"
printf 'a completely different file\n' > "$TMPDIR_TEST/unique.txt"
# Same size as a.txt but different content: must NOT be grouped with it.
printf 'HELLO DUPLICATE WORLD\n' > "$TMPDIR_TEST/samesize.txt"

OUT="$(./dupfind "$TMPDIR_TEST")"
echo "$OUT" | grep -q "Duplicate group (3 copies" \
    || fail "expected one group of 3 copies, got: $OUT"
echo "$OUT" | grep -q "a.txt" || fail "a.txt missing from group"
echo "$OUT" | grep -q "nested/b.txt" || fail "nested duplicate missing"
if echo "$OUT" | grep -q "samesize.txt"; then
    fail "same-size different-content file was grouped as duplicate"
fi
if echo "$OUT" | grep -q "unique.txt"; then
    fail "unique file was reported as duplicate"
fi
echo "$OUT" | grep -q "Nothing was deleted" || fail "safety note missing"

# --min-size should filter these small files out entirely.
OUT="$(./dupfind "$TMPDIR_TEST" --min-size 1MB)"
echo "$OUT" | grep -q "No duplicates found" \
    || fail "--min-size filter failed: $OUT"

# A clean folder reports no duplicates.
mkdir -p "$TMPDIR_TEST/clean"
printf 'only file here\n' > "$TMPDIR_TEST/clean/only.txt"
./dupfind "$TMPDIR_TEST/clean" | grep -q "No duplicates found" \
    || fail "clean folder should have no duplicates"

# Bad directory is an error, not a crash.
if ./dupfind "$TMPDIR_TEST/does-not-exist" 2>/dev/null; then
    fail "missing directory should exit non-zero"
fi

echo "All dupfind tests passed."
