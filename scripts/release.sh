#!/usr/bin/env bash
set -e

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

LINUX_IMAGE="niceterm-linux-builder"
LINUX_DOCKERFILE="buildkit/docker/Dockerfile.linux-qt6"
WIN_IMAGE="niceterm-win-builder"
WIN_DOCKERFILE="buildkit/docker/Dockerfile.win-mingw-qt6"

BUILD_IMAGES=false
NATIVE_LINUX=false
BUILD_LINUX=true
BUILD_WINDOWS=true
for arg in "$@"; do
    case "$arg" in
        --build-image|--build-images) BUILD_IMAGES=true ;;
        --native-linux) NATIVE_LINUX=true ;;
        --linux-only) BUILD_LINUX=true; BUILD_WINDOWS=false ;;
        --win-only|--windows-only) BUILD_LINUX=false; BUILD_WINDOWS=true ;;
    esac
done

LATEST_TAG="${DRONE_TAG:-$(git describe --tags --abbrev=0 --match "v[0-9]*.[0-9]*.[0-9]*" 2>/dev/null || git tag -l "v*" --sort=-v:refname | head -n 1)}"
if [ -n "$LATEST_TAG" ]; then
    export DRONE_TAG="$LATEST_TAG"
fi
RELEASE_VERSION="${DRONE_TAG#v}"
RELEASE_VERSION="${RELEASE_VERSION:-1.2.0}"

echo "================================================================="
echo " NiceTerm Full Release Builder (Linux + Windows)"
echo " Release Tag: ${DRONE_TAG:-<from qtapp.json>}"
echo "================================================================="

rm -rf releases/NiceTerm-* releases/SHA256SUMS.txt releases/*.sha256

if [[ "$BUILD_LINUX" == "true" ]]; then
echo "=== 1. Building, Testing, and Packaging Linux Release ==="
if [[ "$NATIVE_LINUX" == "false" ]] && command -v docker >/dev/null 2>&1; then
    if [[ "$BUILD_IMAGES" == "true" || -z "$(docker images -q "$LINUX_IMAGE" 2>/dev/null)" ]]; then
        echo "Building Linux Qt 6 Docker image ($LINUX_IMAGE)..."
        docker build -t "$LINUX_IMAGE" -f "$LINUX_DOCKERFILE" "$ROOT_DIR"
    fi
    docker run --rm -u "$(id -u):$(id -g)" -e DRONE_TAG="${DRONE_TAG}" -v "${ROOT_DIR}:/workspace" "$LINUX_IMAGE" \
        bash -c "python3 buildkit/scripts/qtbuild.py configure --preset linux-release && python3 buildkit/scripts/qtbuild.py build --preset linux-release && python3 buildkit/scripts/qtbuild.py test --preset linux-release && python3 buildkit/scripts/qtbuild.py package --preset linux-release && cmake -S standalone -B build/standalone-linux -DCMAKE_BUILD_TYPE=Release && cmake --build build/standalone-linux -j && QT_QPA_PLATFORM=offscreen ctest --test-dir build/standalone-linux --output-on-failure"
else
    LINUX_PRESET="${LINUX_PRESET:-linux-make-release}"
    python3 buildkit/scripts/qtbuild.py configure --preset "$LINUX_PRESET"
    python3 buildkit/scripts/qtbuild.py test --preset "$LINUX_PRESET"
    python3 buildkit/scripts/qtbuild.py package --preset "$LINUX_PRESET"
    cmake -S standalone -B build/standalone-linux -DCMAKE_BUILD_TYPE=Release
    cmake --build build/standalone-linux -j
    QT_QPA_PLATFORM=offscreen ctest --test-dir build/standalone-linux --output-on-failure
fi
echo "Packaging Linux standalone CLI release..."
mkdir -p "${ROOT_DIR}/releases"
tar -czf "${ROOT_DIR}/releases/NiceTerm-CLI-${RELEASE_VERSION}-linux-x86_64.tar.gz" \
    -C "${ROOT_DIR}/build/standalone-linux" niceterm-cli
fi

if [[ "$BUILD_WINDOWS" == "true" ]]; then
echo "=== 2. Cross-Compiling and Packaging Windows Release (MinGW-w64 Qt 6) ==="
if command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
    python3 buildkit/scripts/qtbuild.py configure --preset win-cross-release
    python3 buildkit/scripts/qtbuild.py package --preset win-cross-release
elif command -v docker >/dev/null 2>&1; then
    if [[ "$BUILD_IMAGES" == "true" || -z "$(docker images -q "$WIN_IMAGE" 2>/dev/null)" ]]; then
        echo "Building Windows cross-compile Docker image ($WIN_IMAGE)..."
        docker build -t "$WIN_IMAGE" -f "$WIN_DOCKERFILE" "$ROOT_DIR"
    fi
    docker run --rm -u "$(id -u):$(id -g)" -e DRONE_TAG="${DRONE_TAG}" -v "${ROOT_DIR}:/workspace" "$WIN_IMAGE" \
        bash -c "python3 buildkit/scripts/qtbuild.py configure --preset win-cross-release && python3 buildkit/scripts/qtbuild.py package --preset win-cross-release"
else
    echo "Error: Neither x86_64-w64-mingw32-g++ nor docker is available to build Windows executables." >&2
    exit 1
fi
fi

echo "=== 3. Generating SHA256SUMS.txt ==="
(
    cd "${ROOT_DIR}/releases"
    sha256sum NiceTerm-* > SHA256SUMS.txt
    cat SHA256SUMS.txt
)

echo "=== Release Complete! ==="
ls -lh "${ROOT_DIR}/releases"
