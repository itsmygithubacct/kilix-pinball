#!/bin/sh
# Command-line contract tests. Usage: tests/cli.sh path/to/kilix-pinball
set -eu
bin=${1:-bin/kilix-pinball}
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -f "$work"/*.png "$work"/*.ppm "$work"/out "$work"/data/kilix-pinball/*; \
    rmdir "$work"/data/kilix-pinball "$work"/data 2>/dev/null; rmdir "$work"' EXIT
pass=0
fail=0
ok() { pass=$((pass + 1)); }
bad() { fail=$((fail + 1)); echo "  FAIL: $1"; }
expect_status() { # want description command...
    want=$1; what=$2; shift 2
    set +e; "$@" >"$work/out" 2>&1; got=$?; set -e
    if [ "$got" -eq "$want" ]; then ok; else bad "$what (exit $got, wanted $want)"; fi
}

expect_status 0 "--help" "$bin" --help
grep -q -- "--render-test OUTPUT SCENE" "$work/out" && ok || bad "--help lists --render-test"
grep -q "KILIX_PINBALL_DATA_DIR" "$work/out" && ok || bad "--help documents the data dir"
expect_status 0 "--version" "$bin" --version
grep -Eq '^kilix-pinball [0-9]+\.[0-9]+\.[0-9]+$' "$work/out" && ok || bad "--version format"
expect_status 2 "unknown option" "$bin" --bogus
expect_status 2 "bad renderer" "$bin" --renderer=vulkan
# Without a Wayland session the native window is refused with a hint, not a crash.
expect_status 1 "--renderer=gl without Wayland" env -u WAYLAND_DISPLAY XDG_DATA_HOME="$work/data" \
    KILIX_PINBALL_MUTE=1 "$bin" --renderer=gl </dev/null
grep -q -- "--renderer=scalar" "$work/out" && ok || bad "--renderer=gl failure suggests scalar"
expect_status 0 "--list-scenes" "$bin" --list-scenes
grep -q '^title ' "$work/out" && ok || bad "scene list has title"

expect_status 0 "render title" "$bin" --render-test "$work/title.png" title
head -c 8 "$work/title.png" | od -An -tx1 | tr -d ' \n' | grep -q '^89504e470d0a1a0a$' && ok || bad "PNG signature"
expect_status 0 "render ppm at a custom size" "$bin" --render-test "$work/s.ppm" play --size=320x240
head -c 2 "$work/s.ppm" | grep -q P6 && ok || bad "PPM header"
expect_status 1 "unknown scene" "$bin" --render-test "$work/x.png" nosuchscene
expect_status 2 "bad size" "$bin" --render-test "$work/x.png" play --size=12x
expect_status 1 "unwritable output" "$bin" --render-test "$work/missing/dir/x.png" title

KILIX_PINBALL_DATA_DIR="$root" expect_status 0 "asset check from the source tree" "$bin" --asset-check
KILIX_PINBALL_DATA_DIR="$work" expect_status 1 "asset check with an empty data dir" "$bin" --asset-check

expect_status 0 "selftest" "$bin" --selftest 2 5
grep -q "replay determinism: identical" "$work/out" && ok || bad "selftest reports determinism"
expect_status 2 "selftest bad count" "$bin" --selftest 0

echo "cli: $pass checks, $fail failures"
[ "$fail" -eq 0 ]
