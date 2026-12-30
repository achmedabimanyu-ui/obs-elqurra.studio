#!/bin/bash
# Build El Qurra Studio untuk Mac (Apple Silicon dan Intel sekaligus), lalu membuat zip siap pasang.
# Perlu Xcode Command Line Tools. Sisanya diunduh ke build-mac/alat dari rilis resmi OBS dan CMake.
set -euo pipefail
cd "$(dirname "$0")"
OBS=30.2.3
DEPS=2024-05-08
ALAT="$PWD/build-mac/alat"
mkdir -p "$ALAT/deps" "$ALAT/qt6" "$ALAT/cmake"

if ! xcrun --find clang++ >/dev/null 2>&1; then
  echo "Xcode Command Line Tools belum ada. Jalankan: xcode-select --install"; exit 1
fi

ambil() { # alamat, sha256, folder tujuan
  [ -f "$3/.selesai" ] && return
  curl -fsSL --retry 3 -o "$ALAT/unduhan.tar" "$1"
  echo "$2  $ALAT/unduhan.tar" | shasum -a 256 -c -
  tar -xf "$ALAT/unduhan.tar" -C "$3"
  rm "$ALAT/unduhan.tar"
  touch "$3/.selesai"
}
URL="https://github.com/obsproject/obs-deps/releases/download/$DEPS"
# sha256 dari buildspec.json milik OBS 30.2.3
ambil "$URL/macos-deps-$DEPS-universal.tar.xz" da3167a3efecfa67dd72e4f2b7964c3456d74c639d4c62aa21ec300ebd5007a8 "$ALAT/deps"
ambil "$URL/macos-deps-qt6-$DEPS-universal.tar.xz" 248fb342e7ddf574af0960aaedeffb832deda1485dc81583302646e979593a6e "$ALAT/qt6"
if ! command -v cmake >/dev/null; then
  ambil "https://github.com/Kitware/CMake/releases/download/v3.31.6/cmake-3.31.6-macos-universal.tar.gz" 330b9514f5112e5ed4fb08b8b05803b776fd9b539a6ae12927d14dcc0ee2ba8d "$ALAT/cmake"
  PATH="$ALAT/cmake/cmake-3.31.6-macos-universal/CMake.app/Contents/bin:$PATH"
fi
if [ ! -d "$ALAT/obs/libobs" ]; then
  rm -rf "$ALAT/obs"
  git clone -q --depth 1 --branch "$OBS" https://github.com/obsproject/obs-studio.git "$ALAT/obs"
fi

cmake -S . -B build-mac/build -DCMAKE_BUILD_TYPE=Release \
  "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  "-DCMAKE_PREFIX_PATH=$ALAT/qt6;$ALAT/deps" "-DOBS_SOURCE_DIR=$ALAT/obs" "-DOBS_DEPS_DIR=$ALAT/deps"
cmake --build build-mac/build -j "$(sysctl -n hw.ncpu)"

OUT=build-mac/paket/El-Qurra-Studio
rm -rf build-mac/paket && mkdir -p "$OUT"
cp -R build-mac/build/el-qurra-studio.plugin "$OUT/"
cp installer/mac/*.command LICENSE "$OUT/"
chmod +x "$OUT"/*.command
strip -x "$OUT/el-qurra-studio.plugin/Contents/MacOS/el-qurra-studio"
codesign --force --sign - "$OUT/el-qurra-studio.plugin" # tanda tangan lokal, wajib di Apple Silicon
codesign --verify --strict "$OUT/el-qurra-studio.plugin"
ditto -c -k --norsrc --keepParent "$OUT" "build-mac/El-Qurra-Studio-Mac.zip"
lipo -archs "$OUT/el-qurra-studio.plugin/Contents/MacOS/el-qurra-studio"
ls -l build-mac/*.zip
echo "Selesai. Pasang dengan: bash $OUT/Pasang.command"
