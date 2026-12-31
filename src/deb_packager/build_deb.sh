#!/usr/bin/env bash
set -euo pipefail
umask 022

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
ROOT_DIR="$(cd "${SRC_DIR}/.." && pwd)"
DIST_DIR="${SRC_DIR}/dist"
OSS_DIR="${ROOT_DIR}/release_oss"
OUT_DIR="${ROOT_DIR}/packages"

PKG_NAME="logdecoder2"
PKG_VERSION="${PKG_VERSION:-2.0.0}"
PKG_REV="${PKG_REV:-1}"
PKG_ARCH="$(dpkg --print-architecture)"
DEB_FILE="${OUT_DIR}/${PKG_NAME}_${PKG_VERSION}-${PKG_REV}_${PKG_ARCH}.deb"

if [ ! -x "${DIST_DIR}/logdecoder2" ]; then
    echo "[deb] ERROR: ${DIST_DIR}/logdecoder2 not found. Run 'make deploy' first." >&2
    exit 1
fi

if [ ! -f "${OSS_DIR}/THIRD_PARTY_NOTICES_LINUX.md" ] || [ ! -d "${OSS_DIR}/licenses" ]; then
    echo "[deb] OSS license files not found; running collect_oss_licenses.sh ..."
    bash "${SCRIPT_DIR}/collect_oss_licenses.sh"
fi

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "${WORK_DIR}"' EXIT

STAGE_DIR="${WORK_DIR}/${PKG_NAME}_${PKG_VERSION}-${PKG_REV}_${PKG_ARCH}"
mkdir -p \
    "${STAGE_DIR}/DEBIAN" \
    "${STAGE_DIR}/opt/${PKG_NAME}/plugins" \
    "${STAGE_DIR}/opt/${PKG_NAME}/definitions" \
    "${STAGE_DIR}/usr/bin" \
    "${STAGE_DIR}/usr/share/applications" \
    "${STAGE_DIR}/usr/share/doc/${PKG_NAME}/licenses"

# 1. Install executable and plugins
install -m 0755 "${DIST_DIR}/logdecoder2" "${STAGE_DIR}/opt/${PKG_NAME}/logdecoder2"

if [ -d "${DIST_DIR}/plugins" ]; then
    for so in "${DIST_DIR}/plugins/"*.so; do
        [ -f "${so}" ] || continue
        install -m 0644 "${so}" "${STAGE_DIR}/opt/${PKG_NAME}/plugins/$(basename "${so}")"
    done
fi

# 2. Install packet definitions
if [ -d "${DIST_DIR}/definitions" ]; then
    for def in "${DIST_DIR}/definitions/"*.jsonc; do
        [ -f "${def}" ] || continue
        base="$(basename "${def}")"
        install -m 0644 "${def}" "${STAGE_DIR}/opt/${PKG_NAME}/definitions/${base}"
    done
fi

# 3. Install wrapper script /usr/bin/logdecoder2
cat <<EOF > "${STAGE_DIR}/usr/bin/${PKG_NAME}"
#!/bin/sh
exec /opt/${PKG_NAME}/logdecoder2 "\$@"
EOF
chmod 0755 "${STAGE_DIR}/usr/bin/${PKG_NAME}"

# 4. Install optional icon if present
ICON_FIELD=""
for icon_candidate in \
    "${SCRIPT_DIR}/logdecoder2.png" \
    "${SRC_DIR}/gui/logdecoder2.png" \
    "${ROOT_DIR}/doc/logdecoder2.png"; do
    if [ -f "${icon_candidate}" ]; then
        mkdir -p "${STAGE_DIR}/usr/share/icons/hicolor/256x256/apps"
        install -m 0644 "${icon_candidate}" "${STAGE_DIR}/usr/share/icons/hicolor/256x256/apps/${PKG_NAME}.png"
        ICON_FIELD="Icon=${PKG_NAME}"
        break
    fi
done

# 5. Install desktop entry
{
    echo "[Desktop Entry]"
    echo "Type=Application"
    echo "Name=w2rLogDecoder Gen2"
    echo "Comment=Multi-format GPS/IMU/INS binary log decoder and visualizer"
    echo "Exec=/usr/bin/${PKG_NAME} %F"
    if [ -n "${ICON_FIELD}" ]; then
        echo "${ICON_FIELD}"
    fi
    echo "Terminal=false"
    echo "Categories=Development;Engineering;Science;"
} > "${STAGE_DIR}/usr/share/applications/${PKG_NAME}.desktop"
chmod 0644 "${STAGE_DIR}/usr/share/applications/${PKG_NAME}.desktop"

# 6. Install license notices and texts
install -m 0644 "${OSS_DIR}/THIRD_PARTY_NOTICES_LINUX.md" "${STAGE_DIR}/usr/share/doc/${PKG_NAME}/THIRD_PARTY_NOTICES.md"
cp -r "${OSS_DIR}/licenses/." "${STAGE_DIR}/usr/share/doc/${PKG_NAME}/licenses/"
find "${STAGE_DIR}/usr/share/doc/${PKG_NAME}/licenses" -type d -exec chmod 0755 {} +
find "${STAGE_DIR}/usr/share/doc/${PKG_NAME}/licenses" -type f -exec chmod 0644 {} +

# 7. Resolve shared library dependencies using dpkg-shlibdeps
SHLIB_WORK="${WORK_DIR}/shlibdeps"
mkdir -p "${SHLIB_WORK}/debian"
cat <<EOF > "${SHLIB_WORK}/debian/control"
Source: ${PKG_NAME}
Maintainer: Wagon Wheel Robotics <support@wagonwheelrobotics.com>

Package: ${PKG_NAME}
Architecture: ${PKG_ARCH}
Description: w2rLogDecoder Gen2
EOF

SHLIB_TARGETS=("${STAGE_DIR}/opt/${PKG_NAME}/logdecoder2")
for so in "${STAGE_DIR}/opt/${PKG_NAME}/plugins/"*.so; do
    [ -f "${so}" ] && SHLIB_TARGETS+=("${so}")
done

SHLIBS_OUT="$(cd "${SHLIB_WORK}" && dpkg-shlibdeps -O "${SHLIB_TARGETS[@]}")"
DEPENDS_LINE="$(echo "${SHLIBS_OUT}" | sed -n 's/^shlibs:Depends=//p')"

# 8. Generate DEBIAN/control, DEBIAN/postinst, DEBIAN/postrm
INSTALLED_SIZE="$(du -sk "${STAGE_DIR}" | awk '{print $1}')"

cat <<EOF > "${STAGE_DIR}/DEBIAN/control"
Package: ${PKG_NAME}
Version: ${PKG_VERSION}-${PKG_REV}
Section: utils
Priority: optional
Architecture: ${PKG_ARCH}
Installed-Size: ${INSTALLED_SIZE}
Maintainer: Wagon Wheel Robotics <support@wagonwheelrobotics.com>
Depends: ${DEPENDS_LINE}
Description: w2rLogDecoder Gen2 - GPS/IMU/INS binary log decoder and visualizer
 Cross-platform GUI application for decoding, time-synchronizing, visualizing,
 and post-processing multi-format GPS, IMU, and INS binary log files.
EOF
chmod 0644 "${STAGE_DIR}/DEBIAN/control"

cat <<'EOF' > "${STAGE_DIR}/DEBIAN/postinst"
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1 && [ -d /usr/share/icons/hicolor ]; then
    gtk-update-icon-cache -q -f /usr/share/icons/hicolor || true
fi
exit 0
EOF
chmod 0755 "${STAGE_DIR}/DEBIAN/postinst"

cat <<'EOF' > "${STAGE_DIR}/DEBIAN/postrm"
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1 && [ -d /usr/share/icons/hicolor ]; then
    gtk-update-icon-cache -q -f /usr/share/icons/hicolor || true
fi
exit 0
EOF
chmod 0755 "${STAGE_DIR}/DEBIAN/postrm"

# 9. Build .deb package
find "${STAGE_DIR}" -type d -exec chmod 0755 {} +
mkdir -p "${OUT_DIR}"
dpkg-deb --root-owner-group --build "${STAGE_DIR}" "${DEB_FILE}"
echo "[deb] Built package: ${DEB_FILE}"
