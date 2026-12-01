#!/bin/sh
# Builds the two decoders of FFmpeg that are used, of music and speech and of films, under the LGPL, for the packages of Windows and macOS: their own FFmpeg is
# a GPL build of dozens of libraries. Downloads FFmpeg's sources, of the version and checksum that Debian 13 has.
# usage: tools/codec.sh PREFIX, an absolute path
set -eu
[ $# -eq 1 ] || { sed -n '4p' "$0" >&2; exit 2; }
prefix=$1 version=7.1.5
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
curl -fsSL --retry 5 --retry-all-errors -o av.tar.xz "https://ffmpeg.org/releases/ffmpeg-$version.tar.xz"
if command -v sha256sum >/dev/null; then sum=sha256sum; else sum='shasum -a 256'; fi
echo 'de668509caf9e35e3cd162473441fdb29538c6d96ed080292b3cf9e6fc5d558f  av.tar.xz' | $sum -c
tar -xf av.tar.xz
cd "ffmpeg-$version"
# The longer paths of libraries on macOS need the room.
case $(uname -s) in Darwin) set -- --extra-ldflags=-Wl,-headerpad_max_install_names ;; *) set -- ;; esac
./configure --prefix="$prefix" --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-x86asm \
	--disable-avdevice --disable-avformat --disable-avfilter --disable-swscale --disable-swresample --disable-static --enable-shared \
	--enable-decoder=atrac3p,h264 "$@" 2>&1 | tail -20
make -j4 install 2>&1 | tail -5
cp COPYING.LGPLv2.1 "$prefix/"
# MSYS2's shells and makefiles want /d/a, and its compilers D:/a.
if command -v cygpath >/dev/null; then
	sed -i "s|$prefix|$(cygpath -m "$prefix")|g" "$prefix"/lib/pkgconfig/*.pc
fi
test -f "$prefix/lib/pkgconfig/libavcodec.pc"
