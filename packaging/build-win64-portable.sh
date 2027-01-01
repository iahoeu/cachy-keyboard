#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 2 ]]; then
    echo "Usage: bash packaging/build-win64-portable.sh /path/to/win-build-directory /path/to/output-directory" >&2
    exit 2
fi

build_dir=$(realpath -m "$1")
out_dir=$(realpath -m "$2")
source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
prefix=${MINGW_PREFIX:-/ucrt64}

app_version=$(sed -n 's/^project(IahoKeyboardTool VERSION \([^ ]*\).*/\1/p' "$source_dir/CMakeLists.txt")
if [[ -z "$app_version" ]]; then
    echo "Could not determine project version from CMakeLists.txt." >&2
    exit 1
fi

export CFLAGS="-march=x86-64 -mtune=generic" CXXFLAGS="-march=x86-64 -mtune=generic"
cmake -S "$source_dir" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$build_dir" --parallel

export XLOCALEDIR="$prefix/share/X11/locale"
ctest --test-dir "$build_dir" --output-on-failure

stage_dir="$out_dir/IahoKeyboardTool-${app_version}-win64-portable"
rm -rf "$stage_dir"
mkdir -p "$stage_dir/share/X11"

cp "$build_dir/iaho-keyboard-tool.exe" "$source_dir/LICENSE" "$stage_dir/"
cp -r "$prefix/share/X11/xkb" "$prefix/share/X11/locale" "$stage_dir/share/X11/"
find "$stage_dir/share/X11/locale" -name Compose -exec sed -i 's|/usr/share/X11/locale/|%S/|g' {} +

windeployqt=$(command -v windeployqt6 || command -v windeployqt-qt6 || command -v windeployqt)
"$windeployqt" --no-translations --no-opengl-sw --no-system-d3d-compiler "$stage_dir/iaho-keyboard-tool.exe"

# Copy transitive runtime DLLs from MSYS2 prefix (xkbcommon, libxml2, libstdc++, icu, etc.).
while IFS= read -r dll; do
    cp -n "$dll" "$stage_dir/"
done < <(
    find "$stage_dir" -type f \( -name '*.exe' -o -name '*.dll' \) -print0 \
        | xargs -0 ldd \
        | awk -v p="$prefix/bin/" '$3 ~ "^" p { print $3 }' \
        | sort -u
)

# Add the licenses of every bundled MSYS2 package. XKB data and libraries can come from outside pacman,
# so their licenses are stored in the repository.
mkdir -p "$stage_dir/licenses"
cp -r "$source_dir/packaging/licenses-win64/." "$stage_dir/licenses/"
find "$prefix/bin" "$prefix/share/qt6/plugins" -name '*.dll' \
    | grep -F -f <(find "$stage_dir" -name '*.dll' -printf '/%f\n') > "$build_dir/bundled-dlls"
mapfile -t packages < <(xargs pacman -Qqo < "$build_dir/bundled-dlls" 2>/dev/null | sort -u)
pacman -Ql "${packages[@]}" > "$build_dir/package-files"
for package in "${packages[@]}"; do
    target="$stage_dir/licenses/${package#mingw-w64-ucrt-x86_64-}"
    mapfile -t files < <(awk -v p="$package" '$1 == p { sub(/^[^ ]+ /, ""); print }' "$build_dir/package-files" \
        | grep -E '/licenses/.*[^/]$|/LICENSE$' | sort -u)
    if [[ ${#files[@]} == 0 ]]; then
        echo "No license found for $package." >&2
        exit 1
    fi
    for file in "${files[@]}"; do
        relative=${file#*/licenses/*/}
        [[ $relative != "$file" ]] || relative=$(basename "$file")
        install -Dm644 "$file" "$target/$relative"
    done
done

echo "Portable Windows bundle staged at: $stage_dir"
