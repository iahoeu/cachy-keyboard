#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 ]]; then
    echo "Usage: bash packaging/build-appimage.sh /path/to/appimagetool /path/to/linux-build-directory" >&2
    exit 2
fi

appimagetool=$(realpath "$1")
build_dir=$(realpath -m "$2")
source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)

if [[ $(uname -m) != x86_64 || ! -x "$appimagetool" ]]; then
    echo "An x86_64 host and an executable appimagetool are required." >&2
    exit 1
fi

cmake -S "$source_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release -DCACHY_APPIMAGE=ON
cmake --build "$build_dir" --parallel
ctest --test-dir "$build_dir" --output-on-failure

app_dir=$(mktemp -d "$build_dir/AppDir.XXXXXX")
chmod 755 "$app_dir"
cmake --install "$build_dir" --prefix "$app_dir/usr"
install -m 755 "$source_dir/packaging/AppRun" "$app_dir/AppRun"
install -m 644 "$source_dir/packaging/cachy-keyboard.desktop" "$app_dir"
install -m 644 "$source_dir/packaging/cachy-keyboard.png" "$app_dir"
install -Dm644 "$source_dir/packaging/cachy-keyboard.png" \
    "$app_dir/usr/share/icons/hicolor/256x256/apps/cachy-keyboard.png"

ARCH=x86_64 "$appimagetool" "$app_dir" "$build_dir/CachyKeyboard-x86_64.AppImage"
