#!/usr/bin/env bash
# Copies the staged plugin into the current user's OBS Studio plugin folder.
# Use --uninstall to remove it. No root needed.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
stage="$root/dist/linux/studio-ai-filters"
dest="${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins/studio-ai-filters"

if pgrep -x obs >/dev/null; then
    echo "OBS Studio is running. Close it first, then run this script again." >&2
    exit 1
fi

if [ "${1:-}" = "--uninstall" ]; then
    rm -rf "$dest"
    echo "Removed $dest"
    exit 0
fi

if [ ! -f "$stage/bin/64bit/studio-ai-filters.so" ]; then
    echo "Nothing staged in $stage. Run scripts/linux/build.sh first." >&2
    exit 1
fi

mkdir -p "$dest"
cp -r "$stage/." "$dest/"
echo "Installed to $dest"
