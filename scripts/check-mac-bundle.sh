#!/bin/bash
# scripts/check-mac-bundle.sh <zip> [--pluginval]
# On Linux we can check the paths, links and licenses.
set -euo pipefail
if [[ $# != 1 && ( $# != 2 || $2 != --pluginval ) ]]; then
	echo "Usage: $0 <zip> [--pluginval]" >&2
	exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
zip=$1
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
bundle="$folder/DeluQ.vst3"
contents="$bundle/Contents"
failed=0
wrong() { echo "$*" >&2; failed=1; }

# Read the whole directory before unpacking. Never hand an unsafe zip to ditto.
python3 - "$zip" "$folder" <<'PY' || failed=1
from pathlib import Path, PureWindowsPath
import stat
import subprocess
import sys
import zipfile

archive, folder = sys.argv[1:]
try:
    with zipfile.ZipFile(archive) as z:
        safe = []
        for entry in z.infolist():
            name = entry.orig_filename
            path = PureWindowsPath(name)
            if path.anchor or ".." in path.parts or "\0" in name:
                print(f"Unsafe zip path: {name!r}", file=sys.stderr)
            elif stat.S_ISLNK(entry.external_attr >> 16):
                print(f"Symlink in zip: {name!r}", file=sys.stderr)
            else:
                safe.append(entry)
        bad = len(safe) != len(z.infolist())
        if sys.platform == "darwin" and not bad:
            subprocess.run(["ditto", "-x", "-k", str(Path(archive).resolve()), folder], check=True)
        else:
            # Even on a bad zip, the remaining files can tell us what else is wrong.
            z.extractall(folder, members=safe)
        sys.exit(int(bad))
except (OSError, zipfile.BadZipFile, RuntimeError, subprocess.CalledProcessError) as error:
    sys.exit(f"Cannot unpack {archive}: {error}")
PY

if [ ! -d "$bundle" ]; then
	wrong "Missing DeluQ.vst3 at the top of $zip"
elif links=$(find "$bundle" -type l); then
	[ -z "$links" ] || wrong "Symlink in DeluQ.vst3: $links"
else
	wrong "Cannot check DeluQ.vst3 for symlinks"
fi

system=$(uname -s)
if [ "$system" = Darwin ]; then
	plist="$contents/Info.plist"
	id=$(plutil -extract CFBundleIdentifier raw -o - "$plist") || id=missing
	[ "$id" = dev.ericdahl.deluq.plugin ] || wrong "CFBundleIdentifier: expected dev.ericdahl.deluq.plugin, got $id"

	if archs=$(lipo -archs "$contents/MacOS/DeluQ"); then
		python3 - "$here/../CMakePresets.json" "$archs" <<'PY' || failed=1
import json
import sys

try:
    with open(sys.argv[1]) as f:
        preset = next(p for p in json.load(f)["configurePresets"] if p["name"] == "macos-release")
    expected = preset["cacheVariables"]["CMAKE_OSX_ARCHITECTURES"].split(";")
except (OSError, ValueError, KeyError, StopIteration):
    sys.exit("Cannot read the macos-release architectures from CMakePresets.json")
if sorted(sys.argv[2].split()) != sorted(expected):
    sys.exit(f"DeluQ architectures: expected {' '.join(expected)}, got {sys.argv[2]}")
PY
	else
		wrong "lipo cannot read Contents/MacOS/DeluQ"
	fi
	codesign --verify --deep --strict --verbose=2 "$bundle" || wrong "Invalid signature on DeluQ.vst3"
fi

# The copies in the top-level Licenses folder don't count.
for name in LICENSE NOTICE.md M24-MIT.txt OFL-Barlow.txt OFL-ChakraPetch.txt OFL-Jost.txt OFL-Saira.txt \
	M24-stmlib.txt RXL-LICENSE.txt RXL-NOTICE.md 303-LICENSE.txt FM1-8P-LICENSE.txt; do
	file="$contents/Resources/Licenses/$name"
	[ -f "$file" ] && [ -s "$file" ] || wrong "Missing or empty license: Contents/Resources/Licenses/$name"
done
[ "$failed" = 0 ] || exit 1

if [ "$system" = Darwin ] && [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
	version=$(plutil -extract CFBundleShortVersionString raw -o - "$plist")
	commit=$(git rev-parse HEAD)
	sum=$(shasum -a 256 "$zip")
	printf '### DeluQ %s\n\n- Commit %s\n- SHA-256 %s\n' "$version" "$commit" "$sum" >>"$GITHUB_STEP_SUMMARY"
fi
if [ "${2:-}" = --pluginval ]; then
	"$here/pluginval.sh" "$bundle"
fi
