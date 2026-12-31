#!/bin/bash
# The parts of scripts/check-mac-bundle.sh that Linux can check.
set -euo pipefail
cd "$(dirname "$0")/.."
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT

python3 - "$folder" <<'PY'
from pathlib import Path
import stat
import sys
from zipfile import ZipFile, ZipInfo

licenses = """LICENSE NOTICE.md M24-MIT.txt M24-stmlib.txt RXL-LICENSE.txt RXL-NOTICE.md
              303-LICENSE.txt FM1-8P-LICENSE.txt OFL-Barlow.txt OFL-ChakraPetch.txt OFL-Jost.txt OFL-Saira.txt"""
resources = "DeluQ.vst3/Contents/Resources/"
space = "DeluQ Space.vst3/Contents/Resources/Licenses/"
for case in ("good", "absolute", "parent", "link", "licenses", "space", "several"):
    with ZipFile(Path(sys.argv[1]) / (case + ".zip"), "w") as z:
        z.writestr("Presets/A..B.XML", "preset")
        for name in licenses.split():
            if case in ("licenses", "several") and name == "RXL-NOTICE.md":
                z.writestr("Licenses/" + name, "only at the top")
                continue
            empty = case == "licenses" and name == "M24-stmlib.txt"
            z.writestr(resources + "Licenses/" + name, "" if empty else "text")
        for name in "LICENSE NOTICE.md HAZE-MIT.txt HAZE-stmlib.txt".split():
            if case != "space" or name != "HAZE-MIT.txt":
                z.writestr(space + name, "text")
        if case in ("absolute", "several"):
            z.writestr("/absolute", "bad")
        if case in ("parent", "several"):
            z.writestr("Presets/../outside", "bad")
        if case in ("link", "several"):
            link = ZipInfo(resources + "link")
            link.create_system = 3
            link.external_attr = (stat.S_IFLNK | 0o777) << 16
            z.writestr(link, "missing")
PY

expect() {
	local status=0 log name=$1
	log=$(scripts/check-mac-bundle.sh "$folder/$name.zip" 2>&1) || status=$?
	if [ "$status" != "$2" ]; then
		echo "FAILED  $name: exit $status, expected $2. $log"
		exit 1
	fi
	shift 2
	for message in "$@"; do
		grep -qF -- "$message" <<<"$log" || { echo "FAILED  $name: didn't report $message. $log"; exit 1; }
	done
	echo "ok      $name"
}
expect good 0
expect absolute 1 /absolute
expect parent 1 Presets/../outside
expect link 1 'Symlink' Resources/link
expect licenses 1 RXL-NOTICE.md M24-stmlib.txt
expect space 1 'DeluQ Space.vst3/Contents/Resources/Licenses/HAZE-MIT.txt'
expect several 1 /absolute Presets/../outside Resources/link RXL-NOTICE.md
