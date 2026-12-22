#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
export ANDROID_HOME="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/opt/android-sdk}}"
export ANDROID_NDK_VERSION="${ANDROID_NDK_VERSION:-27.2.12479018}"
if [[ -x "$PWD/build/toolchains/cargo/bin/cargo" ]]; then
  export CARGO_HOME="$PWD/build/toolchains/cargo"
  export RUSTUP_HOME="$PWD/build/toolchains/rustup"
  export PATH="$CARGO_HOME/bin:$PATH"
fi
if [[ -x "$PWD/build/venv/bin/python3" ]]; then
  export PATH="$PWD/build/venv/bin:$PATH"
fi
command -v cargo >/dev/null || { echo 'Install Rust with the aarch64-linux-android target first.' >&2; exit 1; }
[[ -f snapshot/CURRENT.txt ]] || python3 tools/sync_decomp.py
# Never discover host Linux libraries for the Android target.
mkdir -p build/android-pkgconfig
export PKG_CONFIG_LIBDIR="$PWD/build/android-pkgconfig"
export PKG_CONFIG_PATH=""
cmake -S . -B build/android-arm64 -G Ninja -U '*sqlite3*'  \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_HOME/ndk/$ANDROID_NDK_VERSION/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_shared \
  -DPython3_EXECUTABLE="$(command -v python3)" \
  -DCMAKE_BUILD_TYPE=Release -DXD_ADDR_WINDOW=OFF -DXD_FAITHFUL_ONLY=ON \
  -DXD_LIBUSB=OFF -DAURORA_DAWN_PROVIDER=package -DAURORA_NOD_PROVIDER=vendor \
  -DRust_CARGO_TARGET=aarch64-linux-android \
  -DBOREALIS_APP_DESCRIBE=0.9.13-faithful -DBOREALIS_APP_VERSION_CODE=91301
cmake --build build/android-arm64 --target xd_android_main --parallel "${BUILD_JOBS:-2}"
(cd android && ./gradlew --no-daemon :app:assembleRelease)
mkdir -p dist
cp android/app/build/outputs/apk/release/app-release.apk dist/Pokemon-XD-faithful-arm64.apk
