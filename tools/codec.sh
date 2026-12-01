#!/bin/sh
# Builds the two decoders of FFmpeg that are used, of music and speech and of films, under the LGPL, for the packages of Windows and macOS: their own FFmpeg is
# a GPL build of dozens of libraries. Downloads FFmpeg's sources, of the version and checksum that Debian 13 has.
# usage: tools/codec.sh PREFIX, an absolute path
set -eu
[ $# -eq 1 ] || { sed -n '4p' "$0" >&2; exit 2; }
prefix=$1 version=7.1.5 sum=de668509caf9e35e3cd162473441fdb29538c6d96ed080292b3cf9e6fc5d558f
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
# Runs a step, and if it fails tells its name and the end of what it said, each line so that tools/annotate.sh shows it.
step() {
	name=$1
	shift
	if "$@" >"$work/said.txt" 2>&1; then
		echo "codec: $name"
		return
	fi
	echo "error: codec: $name failed"
	# What a test program of configure's said is only there.
	if [ "$name" = configure ] && [ -f ffbuild/config.log ]; then tail -12 ffbuild/config.log >>"$work/said.txt"; fi
	tail -20 "$work/said.txt" | awk -v name="$name" '{ printf "error: codec: %s %02d: %s\n", name, NR, $0 }'
	exit 1
}
# By itself, as the programs for it are called differently on the systems and take their lists in different ways.
check() {
	if command -v sha256sum >/dev/null 2>&1; then found=$(sha256sum <av.tar.xz); else found=$(shasum -a 256 <av.tar.xz); fi
	[ "${found%% *}" = "$sum" ] || { echo "another file: ${found%% *}"; return 1; }
}
step download curl -fsSL --retry 5 --retry-all-errors -o av.tar.xz "https://ffmpeg.org/releases/ffmpeg-$version.tar.xz"
step checksum check
step unpack tar -xf av.tar.xz
cd "ffmpeg-$version"
# The longer paths of libraries on macOS need the room.
case $(uname -s) in Darwin) set -- --extra-ldflags=-Wl,-headerpad_max_install_names ;; *) set -- ;; esac
step configure ./configure --prefix="$prefix" --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-x86asm \
	--disable-avdevice --disable-avformat --disable-avfilter --disable-swscale --disable-swresample --disable-static --enable-shared \
	--enable-decoder=atrac3p,h264 "$@"
step make make -j4
step install make install
step license cp COPYING.LGPLv2.1 "$prefix/"
# MSYS2's shells and makefiles want /d/a, and its compilers D:/a.
if command -v cygpath >/dev/null 2>&1; then
	step paths sed -i "s|$prefix|$(cygpath -m "$prefix")|g" "$prefix"/lib/pkgconfig/*.pc
fi
step found test -f "$prefix/lib/pkgconfig/libavcodec.pc"
