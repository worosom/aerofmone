#!/bin/sh
set -e
ROOT="$(cd "$(dirname "$0")" && pwd)"
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$ROOT/vendor/jieli-linux-toolchains-20250324.1}"
export AC79_SDK="${AC79_SDK:-$ROOT/vendor/ac79}"
exec "$ROOT/fm1/build.sh" "$@"
