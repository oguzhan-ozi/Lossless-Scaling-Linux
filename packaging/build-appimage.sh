#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT}/build-appimage"
APPDIR="${BUILD_DIR}/AppDir"
DIST_DIR="${ROOT}/dist"
VERSION="$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' "${ROOT}/CMakeLists.txt")"

rm -rf "${APPDIR}"
cmake -S "${ROOT}" -B "${BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "${BUILD_DIR}" -j"$(nproc)"
DESTDIR="${APPDIR}" cmake --install "${BUILD_DIR}"

cp "${ROOT}/data/lossless-scaling-linux.desktop" "${APPDIR}/lossless-scaling-linux.desktop"
cp "${ROOT}/data/icons/256x256/apps/lossless-scaling-linux.png" "${APPDIR}/lossless-scaling-linux.png"
ln -sf "lossless-scaling-linux.png" "${APPDIR}/.DirIcon"

cat > "${APPDIR}/AppRun" <<'EOF'
#!/usr/bin/env bash
HERE="$(dirname "$(readlink -f "${0}")")"
export LD_LIBRARY_PATH="${HERE}/usr/lib:${LD_LIBRARY_PATH:-}"
export QT_PLUGIN_PATH="${HERE}/usr/plugins:${QT_PLUGIN_PATH:-}"
exec "${HERE}/usr/bin/lossless-scaling-linux" "$@"
EOF
chmod +x "${APPDIR}/AppRun"

mkdir -p "${DIST_DIR}"
OUT="${DIST_DIR}/Lossless-Scaling-Linux-${VERSION}-x86_64.AppImage"

if command -v linuxdeploy >/dev/null 2>&1; then
    OUTPUT="${OUT}" linuxdeploy --appdir "${APPDIR}" \
        --desktop-file "${APPDIR}/lossless-scaling-linux.desktop" \
        --icon-file "${APPDIR}/lossless-scaling-linux.png" \
        --output appimage
elif command -v appimagetool >/dev/null 2>&1; then
    ARCH=x86_64 appimagetool "${APPDIR}" "${OUT}"
else
    echo "Error: install linuxdeploy or appimagetool to produce ${OUT}" >&2
    exit 1
fi
ls -lh "${OUT}"
