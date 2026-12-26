#!/usr/bin/env bash
# Build the Android NDK's runtime GLSL compiler for the optional Vulkan renderer.
set -euo pipefail
if [[ $# != 2 ]]; then
    echo "Usage: $0 /path/to/ndk/26.0.10792818 /path/to/build-directory" >&2
    exit 2
fi
ndk=$(cd "$1" && pwd)
mkdir -p "$2"
output=$(cd "$2" && pwd)
source="$ndk/sources/third_party/shaderc/Android.mk"
test -f "$source"
project="$output"
alias_dir=""
if [[ "$project" == *" "* ]]; then
    alias_dir=$(mktemp -d /tmp/soh-shaderc.XXXXXX)
    ln -s "$output" "$alias_dir/build"
    project="$alias_dir/build"
fi
cleanup() {
    if [[ -n "$alias_dir" ]]; then
        unlink "$alias_dir/build"
        rmdir "$alias_dir"
    fi
}
trap cleanup EXIT
"$ndk/ndk-build" NDK_PROJECT_PATH="$project" APP_BUILD_SCRIPT="$source" \
    APP_ABI=arm64-v8a APP_PLATFORM=android-24 APP_STL=c++_static APP_OPTIM=release \
    NDK_OUT="$project/obj" NDK_LIBS_OUT="$project/libs" \
    -j "${SOH_SHADERC_JOBS:-4}" libshaderc_combined >&2
archive="$output/libs/c++_static/arm64-v8a/libshaderc.a"
test -s "$archive"
printf '%s\n' "$archive"
