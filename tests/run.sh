#!/bin/sh
# Host tests for the parts of devd that do not touch the Astia kernel: the
# index compiler's output format and device matching.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=${DEVD_TEST_BUILD:-${TMPDIR:-/tmp}/astia-devd-test-build}
cc=${CC:-cc}
cflags="-std=c11 -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -Wall -Wextra -Werror -I $root"

rm -rf "$out"
mkdir -p "$out"

# shellcheck disable=SC2086
$cc $cflags "$root/tests/index_test.c" "$root/index.c" -o "$out/index_test"
"$out/index_test"

# shellcheck disable=SC2086
$cc $cflags "$root/tests/match_test.c" "$root/match.c" "$root/index.c" \
    -o "$out/match_test"
"$out/match_test"
