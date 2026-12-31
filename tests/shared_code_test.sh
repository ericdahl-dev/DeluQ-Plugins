#!/bin/bash
# scripts/shared-code.sh, on a copy of this repo: it passes as it is, and names each kind of change that isn't allowed.
set -euo pipefail
cd "$(dirname "$0")/.."
script=$PWD/scripts/shared-code.sh
copy=$(mktemp -d)
trap 'rm -rf "$copy"' EXIT
git clone -q --no-hardlinks . "$copy"
failed=0
# expect <0 or 1> <text> <what>
expect() {
	local got=0 said
	said=$("$script" "$copy" 2>&1) || got=$?
	if [ "$got" = "$1" ] && grep -qF -- "$2" <<<"$said"; then echo "ok      $3"; else echo "FAILED  $3: $got, $said"; failed=1; fi
	git -C "$copy" reset -q --hard
	git -C "$copy" clean -qfd
}
expect 0 'The shared files are those of' 'as it is'
echo '// more' >>"$copy/common/transport_sync.cpp"
expect 1 'differs: common/transport_sync.cpp' 'a change to a shared file'
echo '// more' >"$copy/common/more.h"
expect 1 'differs: common/more.h' 'a new file among the shared ones'
echo '// more' >>"$copy/tests/unit/transport_sync_test.cpp"
expect 1 'differs: tests/unit/transport_sync_test.cpp' 'a change to a shared test'
echo '// more' >"$copy/tests/unit/more_test.cpp"
expect 0 'The shared files are those of' "a test of DeluQ's own"
echo '// more' >>"$copy/engine/hosted/CMakeLists.txt"
expect 0 'The shared files are those of' "a change to DeluQ's synths"
sed -i.bak '1i// more' "$copy/engine/deluge/processing/sound/sound.cpp" && rm "$copy/engine/deluge/processing/sound/sound.cpp.bak"
expect 1 'changed without a mark: engine/deluge/processing/sound/sound.cpp' 'a change without a mark beside the hooks'
git -C "$copy" checkout -q "$(sed -n 's/^commit=//p' "$copy/scripts/shared-code.sh")" -- plugins/deluge_synth/SynthProcessor.h
expect 1 'listed as a hook, but the same: plugins/deluge_synth/SynthProcessor.h' 'a hook that is gone'
git -C "$copy" checkout -q --orphan squashed
git -C "$copy" -c user.name=x -c user.email=x@example.com commit -q -m squashed
expect 1 "isn't in this history" 'a merge that was squashed'
exit $failed
