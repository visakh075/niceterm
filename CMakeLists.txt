cmake_minimum_required(VERSION 3.16)
project(niceterm VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Version & Git Metadata
set(NICETERM_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(NICETERM_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(NICETERM_VERSION_PATCH ${PROJECT_VERSION_PATCH})
set(NICETERM_VERSION_STRING "${PROJECT_VERSION}")

execute_process(
    COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE NICETERM_GIT_HASH
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT NICETERM_GIT_HASH)
    set(NICETERM_GIT_HASH "release")
endif()

# Configure generated headers and resources
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/Version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h
    @ONLY
)
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/niceterm.rc.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/niceterm.rc
    @ONLY
)

# Find Qt (Qt5 or Qt6) including SerialPort
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets Network Test Svg SerialPort)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets Network Test Svg SerialPort)

# Find OpenSSL for authenticated AES-256-GCM encryption
find_package(OpenSSL REQUIRED)

# Source files
set(NICETERM_SOURCES
    src/core/AppConfig.h
    src/core/AppConfig.cpp
    src/core/CryptoHelper.h
    src/core/CryptoHelper.cpp
    src/core/SessionConfig.h
    src/core/ConfigManager.h
    src/core/ConfigManager.cpp
    src/core/TotpGenerator.h
    src/core/TotpGenerator.cpp
    src/backend/ITerminalBackend.h
    src/backend/MockBackend.h
    src/backend/MockBackend.cpp
    src/backend/SshBackend.h
    src/backend/SshBackend.cpp
    src/backend/SshConfigParser.h
    src/backend/SshConfigParser.cpp
    src/backend/SerialBackend.h
    src/backend/SerialBackend.cpp
    src/backend/SerialDeviceResolver.h
    src/backend/SerialDeviceResolver.cpp
    src/backend/LocalBackend.h
    src/backend/LocalBackend.cpp
    src/logging/SessionLogger.h
    src/logging/SessionLogger.cpp
    src/terminal/TerminalCell.h
    src/terminal/TerminalCell.cpp
    src/terminal/VtParser.h
    src/terminal/VtParser.cpp
    src/terminal/TerminalWidget.h
    src/terminal/TerminalWidget.cpp
    src/ui/IconHelper.h
    src/ui/IconHelper.cpp
    src/ui/DropOverlayWidget.h
    src/ui/DropOverlayWidget.cpp
    src/ui/NiceTabBar.h
    src/ui/NiceTabBar.cpp
    src/ui/TerminalPane.h
    src/ui/TerminalPane.cpp
    src/ui/TilingContainer.h
    src/ui/TilingContainer.cpp
    src/ui/TabManager.h
    src/ui/TabManager.cpp
    src/ui/SessionDialog.h
    src/ui/SessionDialog.cpp
    src/ui/LoggingConfigDialog.h
    src/ui/LoggingConfigDialog.cpp
    src/ui/SessionUnlockDialog.h
    src/ui/SessionUnlockDialog.cpp
    src/ui/SessionSetupDialog.h
    src/ui/SessionSetupDialog.cpp
    src/ui/SshConfigImportDialog.h
    src/ui/SshConfigImportDialog.cpp
    src/ui/AuthPromptDialog.h
    src/ui/AuthPromptDialog.cpp
    src/ui/SessionNavigator.h
    src/ui/SessionNavigator.cpp
    src/ui/Theme.h
    src/ui/Theme.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/backend/PtyProcess.h
    src/backend/PtyProcess.cpp
    resources/niceterm.qrc
)

# Core Library (OBJECT library so all object files link without static archive ordering issues on MinGW)
add_library(niceterm_core OBJECT ${NICETERM_SOURCES})
target_include_directories(niceterm_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/resources
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
target_link_libraries(niceterm_core PUBLIC
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Svg
    Qt${QT_VERSION_MAJOR}::SerialPort
    OpenSSL::Crypto
    OpenSSL::SSL       # 2. Linked explicitly to ensure all OpenSSL symbols resolve on MinGW
)

# Windows Resource (Embed icon and version into .exe binary)
set(WIN32_RESOURCES "")
if(WIN32)
    set(WIN32_RESOURCES ${CMAKE_CURRENT_BINARY_DIR}/generated/niceterm.rc)
endif()

# 3. Main Executable (WIN32 flag hides the background black console box on Windows)
add_executable(niceterm WIN32 src/main.cpp ${WIN32_RESOURCES})
target_link_libraries(niceterm PRIVATE niceterm_core)

# Askpass Helper Executable (WIN32 flag hides the console window here too)
add_executable(niceterm-askpass WIN32 src/askpass_main.cpp ${WIN32_RESOURCES})
target_link_libraries(niceterm-askpass PRIVATE niceterm_core)

# Tests (Kept as console applications so test output dumps to the terminal)
enable_testing()

add_executable(test_app_config tests/test_app_config.cpp)
target_link_libraries(test_app_config PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_app_config COMMAND test_app_config)
set_tests_properties(test_app_config PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_config tests/test_config.cpp)
target_link_libraries(test_config PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_config COMMAND test_config)
set_tests_properties(test_config PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_logger tests/test_logger.cpp)
target_link_libraries(test_logger PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_logger COMMAND test_logger)
set_tests_properties(test_logger PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_vtparser tests/test_vtparser.cpp)
target_link_libraries(test_vtparser PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_vtparser COMMAND test_vtparser)
set_tests_properties(test_vtparser PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_tiling tests/test_tiling.cpp)
target_link_libraries(test_tiling PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_tiling COMMAND test_tiling)
set_tests_properties(test_tiling PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_ssh_config_parser tests/test_ssh_config_parser.cpp)
target_link_libraries(test_ssh_config_parser PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_ssh_config_parser COMMAND test_ssh_config_parser)
set_tests_properties(test_ssh_config_parser PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_totp tests/test_totp.cpp)
target_link_libraries(test_totp PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_totp COMMAND test_totp)
set_tests_properties(test_totp PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_askpass tests/test_askpass.cpp)
target_link_libraries(test_askpass PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_askpass COMMAND test_askpass)
set_tests_properties(test_askpass PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_unicode_vtparser tests/test_unicode_vtparser.cpp)
target_link_libraries(test_unicode_vtparser PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_unicode_vtparser COMMAND test_unicode_vtparser)
set_tests_properties(test_unicode_vtparser PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# 4. Conditionally include Linux-specific test files
if(NOT WIN32)
    add_executable(test_pty_resize tests/test_pty_resize.cpp)
    target_link_libraries(test_pty_resize PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME test_pty_resize COMMAND test_pty_resize)
    set_tests_properties(test_pty_resize PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_tui_and_control_keys tests/test_tui_and_control_keys.cpp)
target_link_libraries(test_tui_and_control_keys PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_tui_and_control_keys COMMAND test_tui_and_control_keys)
set_tests_properties(test_tui_and_control_keys PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_escape_filtering tests/test_escape_filtering.cpp)
target_link_libraries(test_escape_filtering PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_escape_filtering COMMAND test_escape_filtering)
set_tests_properties(test_escape_filtering PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_mouse_tracking tests/test_mouse_tracking.cpp)
target_link_libraries(test_mouse_tracking PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_mouse_tracking COMMAND test_mouse_tracking)
set_tests_properties(test_mouse_tracking PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_theme tests/test_theme.cpp)
target_link_libraries(test_theme PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
target_compile_definitions(test_theme PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME test_theme COMMAND test_theme)
set_tests_properties(test_theme PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test_serial tests/test_serial.cpp)
target_link_libraries(test_serial PRIVATE niceterm_core Qt${QT_VERSION_MAJOR}::Test)
add_test(NAME test_serial COMMAND test_serial)
set_tests_properties(test_serial PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Copy themes folder into build tree
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/themes DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
