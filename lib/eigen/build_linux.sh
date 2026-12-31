#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
mkdir -p "$SCRIPT_DIR/../linux"
install_path="$(cd "$SCRIPT_DIR/../linux" && pwd)"

eigen3_check="$install_path/include/eigen3/Eigen/Eigen"
if [ -f "$eigen3_check" ]; then
    echo "eigen3 already installed at $install_path"
    exit 0
fi

TEMP_DIR="$SCRIPT_DIR/temp"
mkdir -p "$TEMP_DIR"
pushd "$TEMP_DIR"

rm -rf eigen
git clone --depth 1 https://gitlab.com/libeigen/eigen.git -b 3.4.0
pushd eigen
mkdir -p build
cmake -S . -B ./build/ \
    -DCMAKE_INSTALL_PREFIX:PATH="$install_path"
cmake --install ./build
popd

if [ -f "$eigen3_check" ]; then
    echo "eigen3 installed to $install_path"
else
    echo "eigen3 install failed"
    exit 1
fi

popd
