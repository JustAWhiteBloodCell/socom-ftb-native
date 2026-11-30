#!/bin/sh
# Builds the launcher and what it runs, if needed, and opens it. usage: tools/launch.sh [IMAGE]
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
[ $# -eq 0 ] || { image=$(realpath "$1"); set -- "$image"; }
cache=${XDG_CACHE_HOME:-$HOME/.cache}/socom-me
data=${XDG_DATA_HOME:-$HOME/.local/share}/socom-me
mkdir -p "$cache" "$data"
flatpak run --filesystem="$root" --command=sh org.freedesktop.Sdk -c 'cd "$0"
	[ -f build/release/build.ninja ] || cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
	cmake --build build/release --target socom_launcher' "$root" >/dev/null
# Images may be anywhere, so it may read what the user can, which also keeps the paths that the file dialog gives.
# The rest is as in view.sh. Gamepads need all devices.
exec flatpak run --filesystem=host:ro --filesystem="$root" --filesystem="$cache" --env=XDG_CACHE_HOME="$(dirname "$cache")" \
	--filesystem="$data" --env=XDG_DATA_HOME="$(dirname "$data")" \
	--device=all --socket=wayland --share=ipc --env=LIBDECOR_PLUGIN_DIR=/nonexistent \
	--command="$root/build/release/socom_launcher" org.freedesktop.Sdk "$@"
