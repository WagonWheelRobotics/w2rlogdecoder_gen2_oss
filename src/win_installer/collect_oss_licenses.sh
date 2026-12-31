#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"
OUT_LIC="${ROOT_DIR}/release_oss/licenses"
MSYS_LIC="/mingw64/share/licenses"

echo "[oss] Collecting OSS license texts into ${OUT_LIC} ..."
rm -rf "${OUT_LIC}"
mkdir -p "${OUT_LIC}/msys2"

copy_first() {
    local dst="$1"
    shift
    for src in "$@"; do
        if [ -f "${src}" ]; then
            cp -f "${src}" "${dst}"
            return 0
        fi
    done
    return 0
}

# Collect core library licenses from local lib/ source builds or MSYS2 packages
copy_first "${OUT_LIC}/MPL-2.0.txt" \
    "${ROOT_DIR}/lib/eigen/temp_mingw/eigen/COPYING.MPL2" \
    "${ROOT_DIR}/lib/eigen/temp/eigen/COPYING.MPL2" \
    "${MSYS_LIC}/eigen3/COPYING.MPL2"
copy_first "${OUT_LIC}/nlohmann_json_LICENSE.MIT" \
    "${ROOT_DIR}/lib/json/temp_mingw/json/LICENSE.MIT" \
    "${ROOT_DIR}/lib/json/temp/json/LICENSE.MIT" \
    "${MSYS_LIC}/nlohmann-json/LICENSE.MIT"
copy_first "${OUT_LIC}/wxWidgets_licence.txt" \
    "${ROOT_DIR}/lib/wx/temp_mingw/wxWidgets/docs/licence.txt" \
    "${ROOT_DIR}/lib/wx/temp/wxWidgets/docs/licence.txt"
copy_first "${OUT_LIC}/LGPL-2.0.txt" \
    "${ROOT_DIR}/lib/wx/temp_mingw/wxWidgets/docs/lgpl.txt" \
    "${ROOT_DIR}/lib/wx/temp/wxWidgets/docs/lgpl.txt"
copy_first "${OUT_LIC}/wx_builtin_libpng_LICENSE.txt" \
    "${ROOT_DIR}/lib/wx/temp_mingw/wxWidgets/src/png/LICENSE" \
    "${ROOT_DIR}/lib/wx/temp/wxWidgets/src/png/LICENSE"
copy_first "${OUT_LIC}/wx_builtin_pcre2_LICENCE.txt" \
    "${ROOT_DIR}/lib/wx/temp_mingw/wxWidgets/src/regex/LICENCE" \
    "${ROOT_DIR}/lib/wx/temp/wxWidgets/src/regex/LICENCE"
copy_first "${OUT_LIC}/wx_builtin_zlib_LICENSE.txt" \
    "${ROOT_DIR}/lib/wx/temp_mingw/wxWidgets/src/zlib/README" \
    "${ROOT_DIR}/lib/wx/temp/wxWidgets/src/zlib/README"
copy_first "${OUT_LIC}/curl_COPYING.txt" \
    "${MSYS_LIC}/curl/COPYING"

# Collect MSYS2 DLL license directories
MSYS_PKGS=(
    brotli
    crt
    curl
    gcc
    gettext-runtime
    libgcc
    libiconv
    libidn2
    libpsl
    libssh2
    libstdc++
    libunistring
    libwinpthread
    nghttp2
    nghttp3
    ngtcp2
    openssl
    zlib
    zstd
)

for pkg in "${MSYS_PKGS[@]}"; do
    if [ -d "${MSYS_LIC}/${pkg}" ]; then
        mkdir -p "${OUT_LIC}/msys2/${pkg}"
        cp -rf "${MSYS_LIC}/${pkg}/"* "${OUT_LIC}/msys2/${pkg}/" 2>/dev/null || true
    elif [ -d "${REF_LIC}/msys2/${pkg}" ]; then
        mkdir -p "${OUT_LIC}/msys2/${pkg}"
        cp -rf "${REF_LIC}/msys2/${pkg}/"* "${OUT_LIC}/msys2/${pkg}/" 2>/dev/null || true
    fi
done

# Ensure libstdc++ has GCC COPYING3 / COPYING.RUNTIME if packaged under gcc
if [ ! -d "${OUT_LIC}/msys2/libstdc++" ] && [ -d "${OUT_LIC}/msys2/gcc" ]; then
    mkdir -p "${OUT_LIC}/msys2/libstdc++"
    cp -rf "${OUT_LIC}/msys2/gcc/"* "${OUT_LIC}/msys2/libstdc++/" 2>/dev/null || true
fi

echo "[oss] Collected $(find "${OUT_LIC}" -type f | wc -l) license files."
