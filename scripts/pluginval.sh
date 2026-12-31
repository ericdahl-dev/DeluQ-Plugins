#!/bin/bash
# scripts/pluginval.sh <DeluQ.vst3>
set -euo pipefail
bundle=$1
[ -d "$bundle" ] || { echo "No plugin at $bundle" >&2; exit 1; }

tag=v1.0.4
case "$(uname -s)" in
	Darwin) platform=macOS; sha=3c4c533bda0c5059eea3ddaea752d757ee2025041f0f47e6bcb0e87f6082b29f ;;
	Linux)  platform=Linux; sha=c01c49d8063965c4c2dea8324468336768f5c9139e0b1caebde14c2400b55352 ;;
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
