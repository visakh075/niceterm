#!/usr/bin/env bash
set -e

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

WIN_IMAGE="niceterm-win-builder"
WIN_DOCKERFILE="buildkit/docker/Dockerfile.win-mingw-qt6"
LINUX_PRESET="${LINUX_PRESET:-linux-make-release}"

echo "================================================================="
echo " NiceTerm Full Release Builder (Linux + Windows)"
echo "================================================================="

echo "=== 1. Building and Testing Linux Release (${LINUX_PRESET}) ==="
python3 buildkit/scripts/qtbuild.py test --preset "$LINUX_PRESET"
python3 buildkit/scripts/qtbuild.py package --preset "$LINUX_PRESET"

echo "=== 2. Building Windows Release (MinGW-w64 Qt 6) ==="
if command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
    python3 buildkit/scripts/qtbuild.py package --preset win-cross-release
elif command -v docker >/dev/null 2>&1; then
    if [[ "$1" == "--build-image" || -z "$(docker images -q "$WIN_IMAGE" 2>/dev/null)" ]]; then
        echo "Building Windows cross-compile Docker image ($WIN_IMAGE)..."
        docker build -t "$WIN_IMAGE" -f "$WIN_DOCKERFILE" "$ROOT_DIR"
    fi
    docker run --rm -u "$(id -u):$(id -g)" -v "${ROOT_DIR}:/workspace" "$WIN_IMAGE" \
        python3 buildkit/scripts/qtbuild.py package --preset win-cross-release
else
    echo "Error: Neither x86_64-w64-mingw32-g++ nor docker is available to build Windows executables." >&2
    exit 1
fi

echo "=== 3. Generating SHA256SUMS.txt ==="
(
    cd "${ROOT_DIR}/releases"
    sha256sum NiceTerm-* > SHA256SUMS.txt
    cat SHA256SUMS.txt
)

echo "=== Release Complete! ==="
ls -lh "${ROOT_DIR}/releases"
