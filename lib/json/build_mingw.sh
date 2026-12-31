#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
mkdir -p "$SCRIPT_DIR/../mingw"
install_path="$(cd "$SCRIPT_DIR/../mingw" && pwd)"

if [ -f "$install_path/include/nlohmann/json.hpp" ]; then
    echo "nlohmann/json already installed at $install_path"
    exit 0
fi

TEMP_DIR="$SCRIPT_DIR/temp_mingw"
mkdir -p "$TEMP_DIR"
pushd "$TEMP_DIR"

rm -rf json
git clone --depth 1 https://github.com/nlohmann/json.git -b v3.11.3
cd json
mkdir -p build
cmake -G "MinGW Makefiles" -S . -B ./build/ \
    -DCMAKE_INSTALL_PREFIX:PATH="$install_path" \
    -DJSON_BuildTests=OFF
cmake --build ./build
cmake --install ./build

popd
echo "nlohmann/json installed to $install_path"
