#!/bin/sh
# Makes an AppImage, or only the folder of one, of what is built. It has no game content, and downloads nothing.
# usage: tools/appimage.sh BUILD FOLDER [OUT.AppImage APPIMAGETOOL RUNTIME]
# Build with -DCMAKE_BUILD_RPATH='$ORIGIN/../lib' and -DCMAKE_EXE_LINKER_FLAGS='-static-libstdc++ -static-libgcc': the
# graphics drivers of a system need its own libstdc++, and there is one of each library in a program.
set -eu
[ $# -eq 2 ] || [ $# -eq 5 ] || { sed -n '3p' "$0" >&2; exit 2; }
build=$1 folder=$2
[ ! -e "$folder" ] || { echo "$folder exists" >&2; exit 1; }
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$folder/usr/bin" "$folder/usr/lib" "$folder/usr/share/doc/socom-me"
for program in socom_launcher socom_menu socom_play; do
	cp "$build/$program" "$folder/usr/bin/"
done
# Brought along, as many systems lack them. What else is needed must be one that every desktop has.
for program in socom_launcher socom_menu socom_play; do
	ldd "$build/$program" | while read -r name _ path _; do
		case $name in
		libSDL3.so.0 | libvulkan.so.1 | libavcodec.so.* | libavutil.so.*) cp -L "$path" "$folder/usr/lib/$name" ;;
		linux-vdso.so.1 | /lib*/ld-linux-* | libc.so.6 | libm.so.6 | libz.so.1 | libEGL.so.1 | libGLdispatch.so.0 | libOpenGL.so.0) ;;
		*) echo "$program needs $name, which is neither brought along nor everywhere" >&2; exit 1 ;;
		esac
	done
done
# SDL looks for the rest of what it needs at run time.
for library in "$folder"/usr/lib/*; do
	ldd "$library" | while read -r name _; do
		case $name in
		linux-vdso.so.1 | /lib*/ld-linux-* | libc.so.6 | libm.so.6 | libavutil.so.*) ;;
		*) echo "$library needs $name, which is not everywhere" >&2; exit 1 ;;
		esac
	done
done
# The licenses of this, of what is brought along as Debian has them, and others named in SOCOM_LICENSES.
for license in /usr/share/doc/libvulkan1/copyright ${SOCOM_LICENSES:-}; do
	if [ -f "$license" ]; then
		cp "$license" "$folder/usr/share/doc/socom-me/$(basename "$(dirname "$license")")-$(basename "$license")"
	fi
done
cp "$root/LICENSE" "$folder/usr/share/doc/socom-me/LICENSE"
ln -s usr/bin/socom_launcher "$folder/AppRun"
cat >"$folder/socom-me.desktop" <<'END'
[Desktop Entry]
Type=Application
Name=socom-me
Comment=Plays Fireteam Bravo 2 from your own disc image
Exec=socom_launcher
Icon=socom-me
Categories=Game;
END
cat >"$folder/socom-me.svg" <<'END'
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="64" height="64"><rect width="64" height="64" rx="10" fill="#12161a"/><path d="M24 18v28l22-14z" fill="#7ec88c"/></svg>
END
[ $# -eq 5 ] || exit 0
# Without FUSE, which a container lacks.
APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 "$4" --no-appstream --runtime-file "$5" "$folder" "$3"
