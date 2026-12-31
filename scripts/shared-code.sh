#!/bin/bash
# Lists the shared files that differ from the shared code's repo and may not (docs/SHARED-CODE.md). Exit 1 if there are any.
#   scripts/shared-code.sh [repo folder]
# It works without the network: the commit it compares with is in this repo's history, since it was merged and not squashed.
set -euo pipefail
cd "${1:-$(dirname "$0")/..}"

# The commit of https://github.com/Skeyelab/deluge-vst that was merged last
commit=15f4e275a1a93b81f912488dd5d2bcf4f5ac8202

# The files with hooks for DeluQ. Every changed place in them names DeluQ or DELUQ.
hooks='common/param_bridge.h
engine/CMakeLists.txt
engine/deluge/modulation/params/param.h
engine/deluge/modulation/params/param_manager.cpp
engine/deluge/processing/sound/sound.cpp
engine/deluge/processing/sound/sound.h
plugins/deluge_fx/FxProcessor.cpp
plugins/deluge_synth/SynthProcessor.cpp
plugins/deluge_synth/SynthProcessor.h
tests/CMakeLists.txt'

if ! git merge-base --is-ancestor "$commit" HEAD 2>/dev/null; then
	echo "$commit isn't in this history: a merge was squashed, or the clone isn't whole"
	exit 1
fi
failed=0
listed() { grep -qxF -- "$1" <<<"$hooks"; }
shared=(common engine plugins/deluge_synth plugins/deluge_fx UPSTREAM_SYNC.md ':!engine/hosted')
# In tests, what DeluQ adds is its own; a file that came from there is shared
changed=$({
	git diff --no-renames --name-only "$commit" -- "${shared[@]}"
	git ls-files --others --exclude-standard -- "${shared[@]}"
	git diff --no-renames --name-only --diff-filter=a "$commit" -- tests
} | sort -u)
while IFS= read -r file; do
	[ -n "$file" ] || continue
	if ! listed "$file"; then
		echo "differs: $file"
		failed=1
		continue
	fi
	unmarked=$(git diff --no-renames "$commit" -- "$file" | awk '
		function done() { if (place != "" && !marked) print place }
		/^@@/ { done(); place = $3; marked = 0; next }
		place != "" && /^[-+]/ && tolower($0) ~ /deluq/ { marked = 1 }
		END { done() }')
	if [ -n "$unmarked" ]; then
		echo "changed without a mark: $file" $unmarked
		failed=1
	fi
done <<<"$changed"
while IFS= read -r file; do
	grep -qxF -- "$file" <<<"$changed" || { echo "listed as a hook, but the same: $file"; failed=1; }
done <<<"$hooks"
[ $failed = 1 ] || echo "The shared files are those of ${commit:0:8}, but for the hooks in $(wc -l <<<"$hooks") files"
exit $failed
