#!/bin/bash
# Builds the Linux release on a Linux system (here: WSL Ubuntu 24.04): dist/3dnewland-<version>-<arch>.AppImage, where
# <arch> is this system's (x86_64 or aarch64; build the aarch64 one on an AArch64 Linux system).
#   tools/package/appimage.sh [build folder] [SDL2 source folder] [zstd source folder]
# Needs: cmake, ninja, g++, the Vulkan headers and loader (libvulkan-dev), glslc or glslangValidator, libpng and zlib
# headers, and SDL2: the system's (libsdl2-dev), or built statically from a source folder (the second argument; the
# emulator-based build's externals/sdl2/SDL is one); zstd the same way (libzstd-dev, or the third argument: the
# emulator-based build's externals/zstd). LINUXDEPLOY: the linuxdeploy AppImage (it collects libpng and
# the others the program links; the system keeps glibc, the Vulkan loader, X11, Wayland and the sound servers).
# NL_JOBS: parallel compiles (default 8). The AppImage holds the program, recomp/ (the recompiler: the launcher
# builds the native code from the player's dump with it), recomplauncher.json (RecompLauncher's profile) and the
# licenses. No game code or data.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
build="${1:-$HOME/3dnewland-build}"
mkdir -p "$build" && build="$(cd "$build" && pwd)"   # (absolute: linuxdeploy runs from inside it)
sdl="${2:-}"
zstd="${3:-}"
jobs="${NL_JOBS:-8}"
arch="$(uname -m)"
case "$arch" in x86_64|aarch64) ;; *) echo "no AppImage for $arch (x86_64 or aarch64)" >&2; exit 1 ;; esac
linuxdeploy="${LINUXDEPLOY:-$HOME/samus-build/build/appimage-tools/linuxdeploy-$arch.AppImage}"
version="$(sed -n 's/^set(NL_NATIVE_VERSION "\([^"]*\)").*/\1/p' "$root/native/CMakeLists.txt" | tr -d '\r')"
[ -n "$version" ] || { echo "no NL_NATIVE_VERSION in native/CMakeLists.txt" >&2; exit 1; }
[ -x "$linuxdeploy" ] || { echo "no linuxdeploy at $linuxdeploy (set LINUXDEPLOY)" >&2; exit 1; }

# NL_NETDEPS: online co-op's libraries (tools/build_netdeps.sh; default ~/3dnewland-netdeps, built there when missing)
netdeps="${NL_NETDEPS:-$HOME/3dnewland-netdeps}"
bash "$root/tools/build_netdeps.sh" "$netdeps"
cmake -S "$root/native" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DNL_NETDEPS="$netdeps" ${sdl:+-DNL_SDL2_SOURCE="$sdl"} \
      ${zstd:+-DNL_ZSTD_SOURCE="$zstd"}
ninja -C "$build" -j "$jobs" 3dnewland

appdir="$build/AppDir"
rm -rf "$appdir"
mkdir -p "$appdir/usr/bin" "$appdir/usr/share/3dnewland" "$appdir/usr/share/applications" \
         "$appdir/usr/share/icons/hicolor/512x512/apps" "$appdir/usr/share/doc/3dnewland"
cp "$build/3dnewland" "$appdir/usr/bin/3dnewland"
strip -s "$appdir/usr/bin/3dnewland"
# the recompiler, where the launcher looks for it: usr/share/3dnewland/recomp/tools/nl/recomp/build_module.py
grep -v '^#' "$root/tools/nl/recomp/bundle_files.txt" | tr -d '\r' | while read -r file; do
  [ -n "$file" ] || continue
  mkdir -p "$appdir/usr/share/3dnewland/recomp/$(dirname "$file")"
  cp "$root/$file" "$appdir/usr/share/3dnewland/recomp/$file"
done
# the open-source 3DS system archives (native/runtime/sysdata.c: sysdata/ beside the program) and their notes
mkdir -p "$appdir/usr/bin/sysdata"
for file in mii.app.romfs bad_word_list.app.romfs shared_font.app.romfs README.md OFL-Montserrat.txt; do
  cp "$root/externals/open_source_archives/$file" "$appdir/usr/bin/sysdata/$file"
done
# RecompLauncher's profile (its Easy Setup), at the AppDir's root, where it reads it from the AppImage
cp "$root/recomplauncher.json" "$appdir/recomplauncher.json"
cp "$root/tools/package/README.txt" "$appdir/usr/share/doc/3dnewland/README.txt"
cp "$root/native/LICENSE" "$appdir/usr/share/doc/3dnewland/LICENSE-GPL-3.0.txt"
cp "$root/license.txt" "$appdir/usr/share/doc/3dnewland/LICENSE-GPL-2.0.txt"
cp "$root/externals/nl-imgui/LICENSE.txt" "$appdir/usr/share/doc/3dnewland/LICENSE-Dear-ImGui.txt"
for f in "$netdeps"/licenses/*; do cp "$f" "$appdir/usr/share/doc/3dnewland/LICENSE-online-$(basename "$f")"; done   # online co-op's libraries
cp "$root/native/runtime/shaders/fsr/LICENSE-AMD-FidelityFX.txt" "$appdir/usr/share/doc/3dnewland/"
cp "$root/native/runtime/drm_lease/LICENSE-MHGU-Recomp.txt" "$appdir/usr/share/doc/3dnewland/"   # the leased second display, MIT
if [ -n "$zstd" ]; then cp "$zstd/LICENSE" "$appdir/usr/share/doc/3dnewland/LICENSE-zstd.txt"   # zstd, BSD
elif [ -f /usr/share/doc/libzstd1/copyright ]; then cp /usr/share/doc/libzstd1/copyright "$appdir/usr/share/doc/3dnewland/LICENSE-zstd.txt"; fi
cp "$root/tools/package/3dnewland.png" "$appdir/usr/share/icons/hicolor/512x512/apps/3dnewland.png"
cat > "$appdir/usr/share/applications/3dnewland.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=3DNewLand
Comment=3DNewLand $version: Super Mario 3D Land's code built from your own dump, without an emulator
Exec=3dnewland
Icon=3dnewland
Categories=Game;
Terminal=false
EOF

mkdir -p "$root/dist"
export APPIMAGE_EXTRACT_AND_RUN=1 OUTPUT="$root/dist/3dnewland-$version-$arch.AppImage"
rm -f "$OUTPUT"
(cd "$build" && "$linuxdeploy" --appdir "$appdir" --executable "$appdir/usr/bin/3dnewland" \
  --desktop-file "$appdir/usr/share/applications/3dnewland.desktop" \
  --icon-file "$appdir/usr/share/icons/hicolor/512x512/apps/3dnewland.png" \
  --exclude-library "libvulkan.so*" --output appimage)   # the system's Vulkan loader finds its own drivers
ls -la "$OUTPUT"
