#!/usr/bin/env bash
# Fetch and build the pinned PPSSPPHeadless into .harness/, inside the Flatpak SDK (no sudo needed).
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
source "$root/tools/harness/pin.env"
src=$root/.harness/ppsspp
if [ ! -d "$src/.git" ]; then
	mkdir -p "$root/.harness"
	git clone "${PPSSPP_LOCAL:-$PPSSPP_URL}" "$src"
fi
# From the official remote, not the clone's source: relative submodules and refetches depend on it.
git -C "$src" remote set-url origin "$PPSSPP_URL"
git -C "$src" cat-file -e "$PPSSPP_REV^{commit}" 2>/dev/null || git -C "$src" fetch origin "$PPSSPP_REV"
if [ "$(git -C "$src" rev-parse HEAD)" != "$PPSSPP_REV" ]; then
	git -C "$src" checkout --detach "$PPSSPP_REV"
fi
# Without context lines, so no PPSSPP code is copied here. Skips a patch that is already applied.
for patch in "$root"/tools/harness/patches/*.patch; do
	git -C "$src" apply --unidiff-zero --reverse --check "$patch" 2>/dev/null ||
		git -C "$src" apply --unidiff-zero "$patch"
done
# GLEW_NO_GLU below: the SDK ships no GL/glu.h.
# Skip submodules the Linux headless build has no use for.
mapfile -t subs < <(git -C "$src" config -f .gitmodules --get-regexp 'path$' | awk '{print $2}' |
	grep -vE '^(frametests|pspautotests|libretro/|ext/(oboe|libadrenotools|discord-rpc))')
git -C "$src" submodule update --init --recursive --depth 1 "${subs[@]}"
flatpak run --filesystem="$root" --share=network --command=bash org.freedesktop.Sdk -c "
	set -e
	cmake -S '$src' -B '$src/build' -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
		-DHEADLESS=ON -DUSE_DISCORD=OFF -DUSE_SYSTEM_FFMPEG=ON \
		-DCMAKE_C_FLAGS=-DGLEW_NO_GLU -DCMAKE_CXX_FLAGS=-DGLEW_NO_GLU
	ninja -C '$src/build' -k 0 -j${JOBS:-3} PPSSPPHeadless"
