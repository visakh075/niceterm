# Changelog

All notable changes to NiceTerm are documented in this file.

## [1.1.0] - 2026-11-03

### Added
- **Local Terminal Integration**:
  - Native local terminal support with auto-detected shells across Linux and Windows (Bash, Zsh, PowerShell, CMD).
  - Configurable working directory, custom shell arguments, and dedicated "New Local Terminal" shortcut (`Ctrl+Alt+T`) and toolbar action.
- **Persistent Serial Device & USB Topology Tracking**:
  - Multi-strategy device tracking: Chip Serial Number, Physical USB Port Topology path (`UsbPath`), and Fixed Port name.
  - Automatic port remapping across reboots when kernel enumeration order reallocates `/dev/ttyUSB*` or `COM*` names.
  - Strict exact device match enforcement option (`serialRequireExactMatch`) preventing accidental connection to unintended microcontrollers or gateways.
  - Dynamic port persistence directly into saved session configuration.
  - Comprehensive diagnostic connection error banners displaying device name, physical USB port number, serial number, and VID:PID.
  - Preserved saved configuration view in SessionDialog when inspecting or editing offline devices without losing hardware metadata.
- **Pane Reconnect Controls**:
  - One-click Reconnect button in terminal pane headers that automatically appears upon disconnect or connection error.
  - Smooth header layout integration where the reconnect button collapses from the stretch spacer without shifting other pane action buttons.
  - Context menu "Reconnect Session" action when disconnected.
  - Dynamic configuration synchronization with `ConfigManager` when sessions are modified in the background.
- **Font Customization & Dynamic Zoom**:
  - Configurable monospace font family and font size in Application Preferences and Session Settings with live preview.
  - Dynamic interactive font zoom shortcuts (`Ctrl++` / `Ctrl+=` to zoom in, `Ctrl+-` to zoom out, `Ctrl+0` to reset).
- **Session Navigator Enhancements**:
  - Inline session and folder renaming via `F2` or context menu.
  - Drag-and-drop session and folder reorganization with automatic tree structure saving.
  - Folder creation inside existing selected folders with automatic expansion.

### Fixed
- Fixed CSI escape sequences handling for Kitty Keyboard Protocol (`\x1b[=5u`, `\x1b[=0u`) and `modifyOtherKeys` to prevent cursor jumping or attribute distortion in modern shells.
- Fixed status bar and session navigator showing `127.0.0.1:22` instead of serial port and baud rate for Serial sessions.
- Fixed literal `<b>` tag rendering in master password unlock prompt.
- Fixed SessionDialog defaulting to `ttyS0` and overwriting disconnected serial configs on save.

---

## [1.0.0] - 2026-11-01

### Added
- **Tabs & Tiling Panes Engine**:
  - Flexible tiling layouts: Single, Split Vertical, Split Horizontal, 2x2 Grid, 1+2 Layout, and free nested draggable splits.
  - Pane duplication (`Ctrl+Shift+D`) with identical session settings.
  - Tab clubbing, reordering, and pane detachment to new tabs.
- **Session Navigator**:
  - Hierarchical tree view with folder support and real-time session search filter.
  - Portable JSON configuration storage (`sessions.json`).
- **Connection Transports**:
  - OpenSSH client integration with system, bundled, and custom SSH binary options.
  - Mock interactive diagnostic shell backend.
- **Session Logging**:
  - Tera Term-style logging in Plain Text, Raw Stream, or Timestamped formats.
  - Individual pane and tab-wide synchronized logging.
- **Security & 2FA**:
  - Encrypted credential storage with master password protection.
  - Built-in TOTP two-factor authentication generator and automated prompt detection.
- **Packaging & Windows Distribution**:
  - Standalone Windows distribution and NSIS installer (`NiceTerm-Setup-1.0.0.exe`).
  - High-resolution application icons and Windows resource embedding.
