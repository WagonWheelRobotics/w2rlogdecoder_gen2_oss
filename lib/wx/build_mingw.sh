#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

mkdir -p "$SCRIPT_DIR/../mingw"
install_path="$(cd "$SCRIPT_DIR/../mingw" && pwd)"

if [ -x "$install_path/bin/wx-config" ]; then
    echo "wxWidgets already installed at $install_path"
    exit 0
fi

TEMP_DIR="$SCRIPT_DIR/temp_mingw"
mkdir -p "$TEMP_DIR"
pushd "$TEMP_DIR"

if [ ! -d wxWidgets ]; then
    git clone --depth 1 --recurse-submodules https://github.com/wxWidgets/wxWidgets.git -b v3.2.10
fi
cd wxWidgets

mkdir -p build-autotools
cd build-autotools
../configure \
    --prefix="$install_path" \
    --enable-shared \
    --disable-debug \
    --without-libtiff \
    --without-libjpeg \
    --with-libpng=builtin \
    --with-zlib=builtin \
    --with-regex=builtin \
    --without-expat \
    --disable-secretstore \
    --disable-spellcheck \
    --disable-svg \
    --disable-richtext \
    --disable-debugreport

make -j"$(nproc)"
make install

popd
echo "wxWidgets installed to $install_path"
