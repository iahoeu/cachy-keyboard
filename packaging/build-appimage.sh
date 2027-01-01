#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 2 ]]; then
    echo "Usage: bash packaging/build-appimage.sh /path/to/appimagetool /path/to/linux-build-directory [--system-libraries] [--update-info <string>]" >&2
    exit 2
fi

appimagetool=$(realpath "$1")
build_dir=$(realpath -m "$2")
shift 2
source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)

bundle_qt=ON
update_info=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --system-libraries)
            bundle_qt=OFF
            shift
            ;;
        --update-info)
            if [[ $# -lt 2 || -z "$2" ]]; then
                echo "Missing value for --update-info" >&2
                exit 2
            fi
            update_info=$2
            shift 2
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 2
            ;;
    esac
done

if [[ $(uname -m) != x86_64 || ! -x "$appimagetool" ]]; then
    echo "An x86_64 host and an executable appimagetool are required." >&2
    exit 1
fi

app_version=$(sed -n 's/^project(IahoKeyboardTool VERSION \([^ ]*\).*/\1/p' "$source_dir/CMakeLists.txt")
if [[ -z "$app_version" ]]; then
    echo "Could not determine project version from CMakeLists.txt." >&2
    exit 1
fi

output_name=IahoKeyboardTool-x86_64.AppImage
if [[ $bundle_qt == OFF ]]; then
    output_name="IahoKeyboardTool-${app_version}-x86_64.AppImage"
fi

# Release binaries must run on any x86-64 CPU, whatever the build host is tuned for.
export CFLAGS="-march=x86-64 -mtune=generic" CXXFLAGS="-march=x86-64 -mtune=generic"
# CachyOS start files mark every linked program as x86-64-v3 only, so drop that marker.
drop_isa_marker() { objcopy --remove-section=.note.gnu.property "$1"; }

cmake -S "$source_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release -DIAHO_APPIMAGE="$bundle_qt"
cmake --build "$build_dir" --parallel
ctest --test-dir "$build_dir" --output-on-failure

app_dir=$(mktemp -d "$build_dir/AppDir.XXXXXX")
chmod 755 "$app_dir"
cmake --install "$build_dir" --prefix "$app_dir/usr"
drop_isa_marker "$app_dir/usr/bin/iaho-keyboard-tool"
install -m 755 "$source_dir/packaging/AppRun" "$app_dir/AppRun"
install -m 644 "$source_dir/packaging/iaho-keyboard-tool.desktop" "$app_dir"
install -m 644 "$source_dir/packaging/iaho-keyboard-tool.png" "$app_dir"

runtime_args=()
if [[ $bundle_qt == OFF ]]; then
    runtime_revision=fedfad51acc2860b2916a1eef32ba4a500ff31ef
    runtime_dir=$(mktemp -d "$build_dir/runtime.XXXXXX")
    git -C "$runtime_dir" init --quiet
    git -C "$runtime_dir" fetch --quiet --depth 1 https://github.com/AppImage/type2-runtime.git "$runtime_revision"
    git -C "$runtime_dir" checkout --quiet --detach FETCH_HEAD
    # The upstream linker script marks its runtime as static. Our build links to system libraries.
    sed '/^  \.static : ALIGN(0x404)/,/^  }/d' "$runtime_dir/src/runtime/data_sections.ld" > "$runtime_dir/dynamic-sections.ld"
    # Arch/CachyOS libsquashfuse_ll links against libfuse.so.2, so link the runtime against fuse2 as well.
    read -r -a runtime_flags <<< "$(pkg-config --cflags --libs squashfuse squashfuse_ll fuse)"
    cc -std=gnu99 -Os -march=x86-64 -mtune=generic -D_FILE_OFFSET_BITS=64 "-DGIT_COMMIT=\"$runtime_revision\"" \
        -T "$runtime_dir/dynamic-sections.ld" "$runtime_dir/src/runtime/runtime.c" \
        "${runtime_flags[@]}" -o "$runtime_dir/runtime-x86_64"
    drop_isa_marker "$runtime_dir/runtime-x86_64"
    printf 'AI\002' | dd of="$runtime_dir/runtime-x86_64" bs=1 count=3 seek=8 conv=notrunc status=none
    install -Dm644 "$runtime_dir/LICENSE" "$app_dir/usr/share/licenses/appimage-runtime/LICENSE"
    runtime_args=(--runtime-file "$runtime_dir/runtime-x86_64")
fi
update_args=()
if [[ -n "$update_info" ]]; then
    update_args=(-u "$update_info")
fi
(cd "$build_dir" && ARCH=x86_64 "$appimagetool" "${runtime_args[@]}" "${update_args[@]}" "$app_dir" "$build_dir/$output_name")
