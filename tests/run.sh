#!/bin/sh
# Host tests for the parts of devd that do not touch the Astia kernel: the
# YAML manifest reader and device matching.
#
#   ASTIAUTILS_DIR=/path/to/astiautils sh tests/run.sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
astiautils=${ASTIAUTILS_DIR:-}
out=${DEVD_TEST_BUILD:-${TMPDIR:-/tmp}/astia-devd-test-build}
cc=${CC:-cc}

if [ -z "$astiautils" ] || [ ! -f "$astiautils/src/yaml.c" ]; then
    echo "ASTIAUTILS_DIR must name an astiautils checkout with the YAML parser" >&2
    exit 2
fi

cflags="-std=c11 -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -Wall -Wextra -Werror"
cflags="$cflags -I $root -I $astiautils/include"

rm -rf "$out"
mkdir -p "$out"

# shellcheck disable=SC2086
$cc $cflags "$root/tests/rules_test.c" "$root/rules.c" "$astiautils/src/yaml.c" \
    -o "$out/rules_test"
"$out/rules_test"

# shellcheck disable=SC2086
$cc $cflags "$root/tests/match_test.c" "$root/match.c" "$root/rules.c" \
    "$astiautils/src/yaml.c" -o "$out/match_test"
"$out/match_test"
