#!/usr/bin/env bash
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BIN="${DIR}/build/lossless-scaling-linux"

if [[ ! -x "${BIN}" ]]; then
    echo "Building Release binary first..."
    cmake -S "${DIR}" -B "${DIR}/build" -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build "${DIR}/build"
fi

mkdir -p "${HOME}/.local/share/applications" "${HOME}/.local/share/icons/hicolor/128x128/apps"
cp "${DIR}/resources/icon32.png" "${HOME}/.local/share/icons/hicolor/128x128/apps/lossless-scaling-linux.png"

cat > "${HOME}/.local/share/applications/lossless-scaling-linux.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Lossless Scaling Linux
Comment=Native LSFG 3.1 Frame Generation & Scaling for Linux
Exec="${BIN}"
Icon=lossless-scaling-linux
Categories=Utility;Game;
Terminal=false
EOF

echo "Installed desktop entry: ${HOME}/.local/share/applications/lossless-scaling-linux.desktop"
