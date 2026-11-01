#!/usr/bin/env bash
set -e

IMAGE_NAME="niceterm-win-builder"

echo "=== 1. Building Docker image ($IMAGE_NAME) ==="
docker build -t "$IMAGE_NAME" .

echo "=== 2. Compiling NiceTerm for Windows (x86_64) ==="
docker run --rm -v "$(pwd):/app" "$IMAGE_NAME"

echo "=== 3. Packaging standalone Windows distribution in ./dist/ ==="
docker run --rm -v "$(pwd):/app" "$IMAGE_NAME" bash -c '
    set -e
    SYSROOT="/usr/x86_64-w64-mingw32/sys-root/mingw"
    DIST_DIR="/app/dist"

    mkdir -p "$DIST_DIR/platforms"

    # Copy executables & themes
    cp /app/build-win/niceterm.exe "$DIST_DIR/"
    cp /app/build-win/niceterm-askpass.exe "$DIST_DIR/"
    cp -r /app/themes "$DIST_DIR/"

    # Copy Qt Windows platform plugin (required to display GUI)
    cp "$SYSROOT/lib/qt5/plugins/platforms/qwindows.dll" "$DIST_DIR/platforms/"

    cp "$SYSROOT/bin"/*.dll "$DIST_DIR/"
    
    # Copy essential MinGW, Qt, OpenSSL runtime DLLs
    for dll in \
        Qt5Core.dll Qt5Gui.dll Qt5Widgets.dll Qt5Network.dll Qt5Svg.dll Qt5SerialPort.dll \
        libcrypto-*.dll libssl-*.dll \
        libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll \
        zlib1.dll libpcre2-16-0.dll libharfbuzz-0.dll libpng16-16.dll
    do
        cp "$SYSROOT/bin"/$dll "$DIST_DIR/" 2>/dev/null || true
    done
'

# Read version directly from CMakeLists.txt
APP_VERSION=$(grep -E '^\s*project\(niceterm VERSION' CMakeLists.txt | sed -E 's/.*VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/')
if [ -z "$APP_VERSION" ]; then
    APP_VERSION="1.1.0"
fi

echo "=== 4. Creating Windows Installer (v$APP_VERSION) with NSIS ==="
docker run --rm -v "$(pwd):/app" "$IMAGE_NAME" makensis -DPRODUCT_VERSION="${APP_VERSION}" /app/installer.nsi

echo "=== Done! ==="
echo "Official Installer:  ./NiceTerm-Setup-${APP_VERSION}.exe"
echo "Portable Directory:  ./dist/"
echo "Ready to distribute to Windows users!"

