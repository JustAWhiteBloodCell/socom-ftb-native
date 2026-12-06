#!/bin/sh
# Builds the launcher and what it runs, if needed, and opens it. usage: tools/launch.sh [IMAGE] [options], see socom_launcher
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
# An image is made a whole path, options stay as they are.
case ${1:-} in
"" | --*) ;;
*)
	image=$(realpath "$1")
	shift
	set -- "$image" "$@"
	;;
esac
cache=${XDG_CACHE_HOME:-$HOME/.cache}/socom-me
data=${XDG_DATA_HOME:-$HOME/.local/share}/socom-me
mkdir -p "$cache" "$data"
flatpak run $("$root/tools/build_env.sh") --filesystem="$root" --command=sh org.freedesktop.Sdk -c 'cd "$0"
	[ -f build/release/build.ninja ] || cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
	cmake --build build/release --target socom_launcher' "$root" >/dev/null
# Images may be anywhere, so it may read what the user can, which also keeps the paths that the file dialog gives.
# The rest is as in view.sh. Gamepads need all devices.
exec flatpak run --filesystem=host:ro --filesystem="$root" --filesystem="$cache" --env=XDG_CACHE_HOME="$(dirname "$cache")" \
	--filesystem="$data" --env=XDG_DATA_HOME="$(dirname "$data")" \
	--device=all --socket=wayland --socket=pulseaudio --share=ipc --env=LIBDECOR_PLUGIN_DIR=/nonexistent \
	--command="$root/build/release/socom_launcher" org.freedesktop.Sdk "$@"
