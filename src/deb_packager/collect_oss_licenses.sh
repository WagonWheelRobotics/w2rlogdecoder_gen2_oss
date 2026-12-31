#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
ROOT_DIR="$(cd "${SRC_DIR}/.." && pwd)"
DIST_DIR="${SRC_DIR}/dist"
OUT_ROOT="${ROOT_DIR}/release_oss"
OUT_LIC="${OUT_ROOT}/licenses"
OUT_NOTICE="${OUT_ROOT}/THIRD_PARTY_NOTICES_LINUX.md"

if [ ! -f "${DIST_DIR}/logdecoder2" ]; then
    echo "[oss] ERROR: ${DIST_DIR}/logdecoder2 not found. Run 'make deploy' first." >&2
    exit 1
fi

echo "[oss] Collecting Linux OSS license texts into ${OUT_LIC} ..."
rm -rf "${OUT_LIC}"
mkdir -p "${OUT_LIC}/ubuntu"

# 1. Header-only libraries (Eigen MPL-2.0, nlohmann/json MIT)
EIGEN_LIC_FOUND=""
for candidate in \
    "${ROOT_DIR}/lib/eigen/temp/eigen/COPYING.MPL2" \
    "/usr/share/doc/libeigen3-dev/copyright"; do
    if [ -f "${candidate}" ]; then
        cp -f "${candidate}" "${OUT_LIC}/MPL-2.0.txt"
        EIGEN_LIC_FOUND="${candidate}"
        break
    fi
done
if [ -z "${EIGEN_LIC_FOUND}" ]; then
    echo "[oss] WARNING: Eigen MPL-2.0 license text not found." >&2
fi

JSON_LIC_FOUND=""
for candidate in \
    "${ROOT_DIR}/lib/json/temp/json/LICENSE.MIT" \
    "/usr/share/doc/nlohmann-json3-dev/copyright"; do
    if [ -f "${candidate}" ]; then
        cp -f "${candidate}" "${OUT_LIC}/nlohmann_json_LICENSE.MIT"
        JSON_LIC_FOUND="${candidate}"
        break
    fi
done
if [ -z "${JSON_LIC_FOUND}" ]; then
    echo "[oss] WARNING: nlohmann/json MIT license text not found." >&2
fi

# 2. Directly linked Ubuntu shared library packages (readelf -d + ldd + dpkg -S)
BINARIES=("${DIST_DIR}/logdecoder2")
if [ -d "${DIST_DIR}/plugins" ]; then
    for so in "${DIST_DIR}/plugins/"*.so; do
        [ -f "${so}" ] && BINARIES+=("${so}")
    done
fi

declare -A NEEDED_SONAMES=()
declare -A LIB_PATHS=()
declare -A PKG_SONAMES=()

for bin in "${BINARIES[@]}"; do
    while IFS= read -r soname; do
        [ -n "${soname}" ] && NEEDED_SONAMES["${soname}"]=1
    done < <(readelf -d "${bin}" 2>/dev/null | awk '/\(NEEDED\)/ {gsub(/[\[\]]/, "", $5); print $5}')

    while IFS= read -r line; do
        soname="$(echo "${line}" | awk '{print $1}')"
        resolved="$(echo "${line}" | awk '{if ($2 == "=>") print $3; else print $1}')"
        if [ -n "${soname}" ] && [ -n "${resolved}" ] && [ -e "${resolved}" ]; then
            if [ -n "${NEEDED_SONAMES[${soname}]+x}" ]; then
                LIB_PATHS["${soname}"]="${resolved}"
            fi
        fi
    done < <(ldd "${bin}" 2>/dev/null || true)
done

resolve_dpkg_pkg() {
    local libpath="$1"
    local realp
    realp="$(readlink -f "${libpath}" 2>/dev/null || echo "${libpath}")"
    local candidates=("${libpath}" "${realp}")
    if [[ "${libpath}" == /lib/* ]]; then
        candidates+=("/usr${libpath}")
    fi
    if [[ "${realp}" == /lib/* ]]; then
        candidates+=("/usr${realp}")
    fi
    for p in "${candidates[@]}"; do
        local out
        if out="$(dpkg -S "${p}" 2>/dev/null | head -n 1)"; then
            echo "${out%%:*}"
            return 0
        fi
    done
    return 1
}

for soname in $(printf '%s\n' "${!LIB_PATHS[@]}" | sort); do
    libpath="${LIB_PATHS[${soname}]}"
    if pkg="$(resolve_dpkg_pkg "${libpath}")"; then
        if [ -n "${PKG_SONAMES[${pkg}]+x}" ]; then
            PKG_SONAMES["${pkg}"]="${PKG_SONAMES[${pkg}]}, ${soname}"
        else
            PKG_SONAMES["${pkg}"]="${soname}"
        fi
    else
        echo "[oss] WARNING: Could not determine Ubuntu package for ${soname} (${libpath})" >&2
    fi
done

for pkg in $(printf '%s\n' "${!PKG_SONAMES[@]}" | sort); do
    pkg_base="${pkg%%:*}"
    copied=""
    for doc_dir in "/usr/share/doc/${pkg_base}" "/usr/share/doc/${pkg}"; do
        if [ -f "${doc_dir}/copyright" ]; then
            cp -f "${doc_dir}/copyright" "${OUT_LIC}/ubuntu/${pkg_base}.copyright"
            copied="${doc_dir}/copyright"
            break
        fi
    done
    if [ -z "${copied}" ]; then
        echo "[oss] WARNING: copyright file not found for package ${pkg_base}" >&2
    fi
done

# 3. Generate THIRD_PARTY_NOTICES_LINUX.md
{
    cat <<'EOF'
# THIRD-PARTY SOFTWARE NOTICES AND LICENSES (Linux Edition)

`w2rLogDecoder Gen2` (`logdecoder2`, Version 2.0.0) incorporates or dynamically links the following third-party software components on Linux. Each component is subject to its own copyright and license terms. Full license texts are included in the `licenses/` directory of this installation.

---

## 1. Header-Only C++ Libraries (Compiled In)

### Eigen (3.4.0)
- **License**: Mozilla Public License, Version 2.0 (MPL-2.0) (compiled with `-DEIGEN_MPL2_ONLY`)
- **Source**: https://gitlab.com/libeigen/eigen
- **License text**: `licenses/MPL-2.0.txt`

### nlohmann/json (v3.11.3)
- **License**: MIT
- **Copyright**: Copyright (c) 2013-2022 Niels Lohmann
- **Source**: https://github.com/nlohmann/json
- **License text**: `licenses/nlohmann_json_LICENSE.MIT`

---

## 2. Dynamically Linked System Libraries (Ubuntu / Debian Packages)

The Linux `.deb` package does **not** bundle shared libraries (such as wxWidgets, libcurl, OpenSSL, glibc, or GCC runtime libraries). Instead, `logdecoder2` and its plugins (`plugins/*.so`) dynamically link against the official system packages declared in the `.deb` `Depends:` field.

The copyright notices of the directly linked system packages on the build environment are included under `licenses/ubuntu/`:

| Package | Version (Build Env) | Directly Linked Shared Libraries | Copyright File |
|---|---|---|---|
EOF

    for pkg in $(printf '%s\n' "${!PKG_SONAMES[@]}" | sort); do
        pkg_base="${pkg%%:*}"
        pkg_ver="$(dpkg-query -W -f='${Version}' "${pkg}" 2>/dev/null || echo "unknown")"
        sonames="${PKG_SONAMES[${pkg}]}"
        lic_ref="\`licenses/ubuntu/${pkg_base}.copyright\`"
        echo "| \`${pkg_base}\` | \`${pkg_ver}\` | \`${sonames}\` | ${lic_ref} |"
    done

    cat <<'EOF'

---

## 3. Online Map Tile Services (Fetched at Runtime, Not Bundled)

The Map View feature optionally retrieves map tiles over the network from external providers (such as OpenStreetMap, Geospatial Information Authority of Japan [GSI], Google Maps, ESRI World Imagery, and Bing Maps). No map tile data is bundled in this package. Users are responsible for complying with the respective terms of use and attribution requirements of each tile provider.
EOF
} > "${OUT_NOTICE}"

echo "[oss] Generated ${OUT_NOTICE}"
echo "[oss] Collected $(find "${OUT_LIC}" -type f | wc -l) license files."
