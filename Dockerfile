FROM fedora:latest

# Install MinGW cross-compiler, CMake, Qt5 and OpenSSL for Windows
RUN dnf install -y \
    cmake \
    make \
    ninja-build \
    mingw64-gcc-c++ \
    mingw64-cmake \
    mingw64-qt5-qtbase-devel \
    mingw64-qt5-qtsvg \
    mingw64-qt5-qtserialport \
    mingw64-qt5-qttools-tools \
    mingw64-openssl \
    mingw32-nsis \
    mingw64-nsis \
    && dnf clean all

WORKDIR /app

# Run mingw64-cmake which automatically configures the toolchain and sysroot
CMD ["bash", "-c", "mingw64-cmake -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-win"]
