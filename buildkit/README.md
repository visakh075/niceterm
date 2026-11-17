# qt-buildkit

A generalized, repeatable build, test, and release toolkit for modern Qt 6 C++ desktop applications across **Linux**, **Windows**, and **Drone CI**.

---

## Features

- **Declarative Project Manifest (`qtapp.json`)**: Define identity, version, publisher, desktop metadata, and Windows runtime dependencies in a single JSON file.
- **Modular CMake Modules (`cmake/`)**:
  - `QtAppDefaults.cmake`: Configures C++17/20, AUTOMOC/AUTORCC/AUTOUIC, Git commit tracking, and generates `Version.h` and Windows `.rc` resources automatically.
  - `QtAppTesting.cmake`: Adds test targets with automatic headless offscreen environment (`QT_QPA_PLATFORM=offscreen`).
  - `QtAppInstall.cmake`: Standardizes Linux FHS (`bin/`, `share/applications/`, `share/icons/hicolor/...`) vs Windows flat portable directories.
- **Predefined Presets (`presets/QtAppPresets.json`)**: CMake Presets (v4/6) supporting `linux-release`, `linux-debug`, `win-mingw-release`, `win-msvc-release`, and `win-cross-release`.
- **Minimal Windows DLL Dependency Resolver (`pe_deps.py`)**: Recursively walks PE import tables using `objdump -p` to copy **only** required transitive MinGW runtime DLLs from the sysroot, eliminating hundreds of megabytes of unused DLL bloat.
- **Cross-Platform CLI (`qtbuild.py`)**: One tool to configure, build, test, stage, package (`.tar.gz`, `.zip`, NSIS `.exe`), and generate SHA-256 checksums.
- **Containerized Environments (`docker/`)**: Pinned Linux Qt 6 (`Dockerfile.linux-qt6`) and Fedora MinGW-w64 Qt 6 cross-build (`Dockerfile.win-mingw-qt6`) environments.
- **Drone CI Ready (`templates/drone.yml.template`)**: Multi-pipeline Docker workflow building Linux and Windows artifacts in parallel and generating releases on Git tag.

---

## Quick Start for Any Qt 6 App

### 1. Add `qt-buildkit` as a Git Submodule
```bash
git submodule add https://git.visakh075.com/visakh/qt-buildkit.git buildkit
```

### 2. Create `qtapp.json` in Your App Root
```json
{
  "name": "NiceTerm",
  "id": "niceterm",
  "version": "1.1.0",
  "publisher": "NiceTerm Project",
  "description": "Modern Tiling Terminal Client for SSH & Serial",
  "main_executable": "niceterm",
  "helper_executables": ["niceterm-askpass"],
  "qt_components": ["Core", "Gui", "Widgets", "Network", "Svg", "SerialPort", "Test"],
  "extra_dlls": ["libcrypto-.*\\.dll", "libssl-.*\\.dll"],
  "desktop_categories": "System;TerminalEmulator;Network;",
  "desktop_keywords": "terminal;ssh;serial;putty;"
}
```

### 3. Add `CMakePresets.json` to Your App Root
```json
{
  "version": 4,
  "include": [
    "buildkit/presets/QtAppPresets.json"
  ]
}
```

### 4. Use `buildkit` in `CMakeLists.txt`
```cmake
cmake_minimum_required(VERSION 3.23)
project(myapp VERSION 1.0.0 LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/buildkit/cmake")
include(QtAppDefaults)
include(QtAppTesting)
include(QtAppInstall)

qtapp_init()

# Define your library / sources
add_library(myapp_core OBJECT ...)
target_link_libraries(myapp_core PUBLIC Qt6::Core Qt6::Widgets ...)

# Add main executable
qtapp_add_gui_executable(myapp SOURCES src/main.cpp LINKS myapp_core)

# Install rules
qtapp_install_targets(myapp)
qtapp_install_linux_metadata(
    DESKTOP_FILE "${CMAKE_CURRENT_SOURCE_DIR}/resources/myapp.desktop"
    ICONS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources"
)
```

---

## Building & Packaging

### Linux (Native)
```bash
# Check toolchain
./buildkit/scripts/build.sh check

# Build & Test
./buildkit/scripts/build.sh build --preset linux-release
./buildkit/scripts/build.sh test --preset linux-release

# Package .tar.gz (with install.sh and .desktop launcher)
./buildkit/scripts/build.sh package --target linux
```

### Windows (Native MSVC or MinGW)
```powershell
# From PowerShell on Windows
.\buildkit\scripts\build.ps1 build --preset win-msvc-release
.\buildkit\scripts\build.ps1 package --target windows-msvc
# Outputs: releases/AppName-vX.Y.Z-windows-x64.zip and AppName-Setup-X.Y.Z.exe
```

### Windows (Cross-Compiling on Linux via Docker)
```bash
docker run --rm -v "$(pwd):/workspace" visakh/qt6-win-mingw-builder:latest \
    python3 buildkit/scripts/qtbuild.py package --target windows-cross
```

### Release Generation (Tarball, Zip, Installer, SHA-256 Checksums)
```bash
./buildkit/scripts/build.sh release
```
All release files are output into `releases/` with `SHA256SUMS.txt`.
