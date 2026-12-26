#!/usr/bin/env bash
# Builds the plugin and stages it into ./dist/linux/studio-ai-filters.
# Optional argument: the build folder (default ./build/linux).
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
build="${1:-$root/build/linux}"

cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build "$build" --parallel
cmake --install "$build" --strip

echo "Staged in $root/dist/linux/studio-ai-filters"
