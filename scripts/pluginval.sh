#!/bin/bash
# scripts/pluginval.sh <DeluQ.vst3>
set -euo pipefail
bundle=$1
[ -d "$bundle" ] || { echo "No plugin at $bundle" >&2; exit 1; }

tag=v1.0.4
case "$(uname -s)" in
	Darwin) platform=macOS; sha=REPLACE_WITH_PLUGINVAL_MACOS_SHA256 ;;
	Linux)  platform=Linux; sha=REPLACE_WITH_PLUGINVAL_LINUX_SHA256 ;;
	*) echo "No pluginval download for this system" >&2; exit 1 ;;
esac
asset=pluginval_$platform.zip
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
curl -fsSL --retry 3 --max-time 120 "https://github.com/Tracktion/pluginval/releases/download/$tag/$asset" -o "$folder/$asset"
got=$(shasum -a 256 "$folder/$asset" | cut -d' ' -f1)
[ "$got" = "$sha" ] || { echo "$tag/$asset has the SHA-256 $got, not $sha" >&2; exit 1; }
unzip -q "$folder/$asset" -d "$folder"
if [ "$platform" = macOS ]; then
	tool="$folder/pluginval.app/Contents/MacOS/pluginval"
else
	tool=$(find "$folder" -type f -name pluginval)
fi
chmod +x "$tool"
"$tool" --strictness-level 8 --validate-in-process --timeout-ms 120000 --validate "$bundle"
