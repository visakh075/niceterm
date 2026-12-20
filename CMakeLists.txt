cmake_minimum_required(VERSION 3.23)
project(niceterm VERSION 2.4.0 LANGUAGES CXX)

# Include qt-buildkit modules
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/buildkit/cmake")
include(QtAppDefaults)
include(QtAppTesting)
include(QtAppInstall)

# Initialize application metadata, versioning, resource generation, and Qt setup
qtapp_init()

# Find OpenSSL
find_package(OpenSSL REQUIRED)

# Source files
set(NICETERM_SOURCES
    src/core/AppConfig.h
    src/core/AppConfig.cpp
    src/core/AppLogger.h
    src/core/AppLogger.cpp
    src/core/CryptoHelper.h
    src/core/CryptoHelper.cpp
    src/core/SessionConfig.h
    src/core/WorkspaceConfig.h
    src/core/EmbeddedKeyConfig.h
    src/core/EmbeddedKeyMaterializer.h
    src/core/EmbeddedKeyMaterializer.cpp
    src/core/ProxyJumpResolver.h
    src/core/ProxyJumpResolver.cpp
    src/core/ConfigManager.h
    src/core/ConfigManager.cpp
    src/core/TotpGenerator.h
    src/core/TotpGenerator.cpp
    src/backend/ITerminalBackend.h
    src/backend/MockBackend.h
    src/backend/MockBackend.cpp
    src/backend/SshBackend.h
    src/backend/SshBackend.cpp
    src/backend/SftpClient.h
    src/backend/SftpClient.cpp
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
    src/ui/TerminalComponent.h
    src/ui/TerminalComponent.cpp
    src/ui/TerminalPane.h
    src/ui/TerminalPane.cpp
    src/ui/TilingContainer.h
    src/ui/TilingContainer.cpp
    src/ui/TabManager.h
    src/ui/TabManager.cpp
    src/ui/SessionDialog.h
    src/ui/SessionDialog.cpp
    src/ui/SftpBrowserDialog.h
    src/ui/SftpBrowserDialog.cpp
    src/ui/PortForwardDialog.h
    src/ui/PortForwardDialog.cpp
    src/ui/LoggingConfigDialog.h
    src/ui/LoggingConfigDialog.cpp
    src/ui/SessionUnlockDialog.h
    src/ui/SessionUnlockDialog.cpp
    src/ui/SessionSetupDialog.h
    src/ui/SessionSetupDialog.cpp
    src/ui/KeyVaultDialog.h
    src/ui/KeyVaultDialog.cpp
    src/ui/SshConfigImportDialog.h
    src/ui/SshConfigImportDialog.cpp
    src/ui/AuthPromptDialog.h
    src/ui/AuthPromptDialog.cpp
    src/ui/SessionNavigator.h
    src/ui/SessionNavigator.cpp
    src/ui/Theme.h
    src/ui/Theme.cpp
    src/ui/PreferencesDialog.h
    src/ui/PreferencesDialog.cpp
    src/ui/ThemeSettingsDialog.h
    src/ui/ThemeSettingsDialog.cpp
    src/ui/WelcomeWidget.h
    src/ui/WelcomeWidget.cpp
    src/ui/AppLogWidget.h
    src/ui/AppLogWidget.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/backend/PtyProcess.h
    src/backend/PtyProcess.cpp
    resources/niceterm.qrc
)

# Core Library (OBJECT library so all object files link without static archive ordering issues on MinGW)
add_library(niceterm_core OBJECT ${NICETERM_SOURCES})
target_compile_definitions(niceterm_core PUBLIC NICETERM_ENABLE_SERIAL)
target_include_directories(niceterm_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/resources
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
target_link_libraries(niceterm_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Svg
    Qt6::SerialPort
    OpenSSL::Crypto
    OpenSSL::SSL
)
if(WIN32)
    target_link_libraries(niceterm_core PUBLIC advapi32)
endif()

# Executables
qtapp_add_gui_executable(niceterm SOURCES src/main.cpp LINKS niceterm_core)
qtapp_add_gui_executable(niceterm-askpass SOURCES src/askpass_main.cpp LINKS niceterm_core)

# Installation Rules
qtapp_install_targets(niceterm niceterm-askpass)
qtapp_install_directory("${CMAKE_CURRENT_SOURCE_DIR}/themes")
qtapp_install_linux_metadata(ICONS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources")

# Copy themes folder into build tree for local in-tree runs
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/themes DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

# Automated Test Suites
qtapp_enable_testing()

qtapp_add_test(test_app_config SOURCES tests/test_app_config.cpp LINKS niceterm_core)
qtapp_add_test(test_config SOURCES tests/test_config.cpp LINKS niceterm_core)
qtapp_add_test(test_logger SOURCES tests/test_logger.cpp LINKS niceterm_core)
qtapp_add_test(test_vtparser SOURCES tests/test_vtparser.cpp LINKS niceterm_core)
qtapp_add_test(test_tiling SOURCES tests/test_tiling.cpp LINKS niceterm_core)
qtapp_add_test(test_ssh_config_parser SOURCES tests/test_ssh_config_parser.cpp LINKS niceterm_core)
qtapp_add_test(test_sftp SOURCES tests/test_sftp.cpp LINKS niceterm_core)
qtapp_add_test(test_totp SOURCES tests/test_totp.cpp LINKS niceterm_core)
qtapp_add_test(test_askpass SOURCES tests/test_askpass.cpp LINKS niceterm_core)
qtapp_add_test(test_unicode_vtparser SOURCES tests/test_unicode_vtparser.cpp LINKS niceterm_core)

if(NOT WIN32)
    qtapp_add_test(test_pty_resize SOURCES tests/test_pty_resize.cpp LINKS niceterm_core)
endif()

qtapp_add_test(test_tui_and_control_keys SOURCES tests/test_tui_and_control_keys.cpp LINKS niceterm_core)
qtapp_add_test(test_escape_filtering SOURCES tests/test_escape_filtering.cpp LINKS niceterm_core)
qtapp_add_test(test_mouse_tracking SOURCES tests/test_mouse_tracking.cpp LINKS niceterm_core)
qtapp_add_test(test_theme SOURCES tests/test_theme.cpp LINKS niceterm_core DEFS SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
qtapp_add_test(test_serial SOURCES tests/test_serial.cpp LINKS niceterm_core)
qtapp_add_test(test_terminal_component SOURCES tests/test_terminal_component.cpp LINKS niceterm_core)
qtapp_add_test(test_workspace SOURCES tests/test_workspace.cpp LINKS niceterm_core)
qtapp_add_test(test_embedded_key_vault SOURCES tests/test_embedded_key_vault.cpp LINKS niceterm_core)
