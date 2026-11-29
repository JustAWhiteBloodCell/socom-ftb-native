#!/bin/sh
# Copy every file of a disc image into .harness/re/NAME (ignored by git), for the checkers here.
# usage: extract.sh IMAGE NAME     needs build/release/disc_files
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
image=$(realpath "$1")
exec flatpak run --filesystem="$root" --filesystem="$image:ro" --command=sh org.freedesktop.Sdk -c '
set -eu
cd "$1"; out=.harness/re/$3; mkdir -p "$out"
build/release/disc_files "$2" > "$out.txt"
while read -r crc size path; do
	mkdir -p "$out/$(dirname "$path")"
	build/release/disc_files "$2" "$path" > "$out/$path"
done < "$out.txt"' sh "$root" "$image" "$2"
