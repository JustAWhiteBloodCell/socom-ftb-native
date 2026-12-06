#!/bin/sh
# Builds the disc viewer if needed and runs it. usage: tools/view.sh IMAGE [FILE] [options], see socom_assets_view.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
[ $# -ge 1 ] || { echo "usage: tools/view.sh IMAGE [FILE] [options]" >&2; exit 2; }
image=$(realpath "$1")
shift
program=${SOCOM_PROGRAM:-socom_assets_view}
cache=${XDG_CACHE_HOME:-$HOME/.cache}/socom-me
data=${XDG_DATA_HOME:-$HOME/.local/share}/socom-me
mkdir -p "$cache" "$data"
flatpak run $("$root/tools/build_env.sh") --filesystem="$root" --command=sh org.freedesktop.Sdk -c 'cd "$0"
	[ -f build/release/build.ninja ] || cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
	cmake --build build/release --target "$1"' "$root" "$program" >/dev/null
# GTK window decorations abort in the sandbox, so they are kept from loading.
exec flatpak run --filesystem="$image":ro --filesystem="$root" --filesystem="$cache" --env=XDG_CACHE_HOME="$(dirname "$cache")" \
	--filesystem="$data" --env=XDG_DATA_HOME="$(dirname "$data")" \
	--env=SOCOM_RENDERER="${SOCOM_RENDERER:-auto}" \
	--device=dri --socket=wayland --socket=pulseaudio --share=ipc --env=LIBDECOR_PLUGIN_DIR=/nonexistent \
	--command="$root/build/release/$program" org.freedesktop.Sdk "$image" "$@"
