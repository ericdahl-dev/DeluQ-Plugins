#!/bin/bash
# Copies what the plugin needs of a checkout of DeluQ and applies the patches in patches/series to the copy, in order and with no fuzz.
#   patch.sh <checkout> <folder for the copy>    exit 1 if a patch doesn't fit
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
from=$1 to=$2
rm -rf "$to"
mkdir -p "$to/deluge/tests/unit/firmware"
cp -R "$from/deluge/src" "$from/deluge/hosted" "$from/deluge/CMakeLists.txt" "$to/deluge/"
cp -R "$from/deluge/tests/unit/firmware/host" "$to/deluge/tests/unit/firmware/"
while read -r name; do
	echo "patch $name"
	patch -d "$to" -p1 -F0 -N --no-backup-if-mismatch -s <"$here/patches/$name"
done < <(grep -v '^#' "$here/patches/series")
# Each patch that is there is in the series
for file in "$here"/patches/*.patch; do
	grep -qxF "$(basename "$file")" "$here/patches/series" || { echo "$(basename "$file") isn't in the series" >&2; exit 1; }
done
