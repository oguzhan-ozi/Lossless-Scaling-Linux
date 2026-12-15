#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT}/build-rpm"
DIST_DIR="${ROOT}/dist"

cmake -S "${ROOT}" -B "${BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "${BUILD_DIR}" -j"$(nproc)"
mkdir -p "${DIST_DIR}"
(cd "${BUILD_DIR}" && cpack -G RPM -B "${DIST_DIR}")
ls -lh "${DIST_DIR}"/*.rpm
