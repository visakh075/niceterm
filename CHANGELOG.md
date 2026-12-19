# Changelog

All notable changes to NiceTerm are documented in this file.

## [2.3.0] - 2026-12-19

### Added
- **SFTP Live PTY Progress & Transfer Statistics**:
  - Updated `SftpClient` to execute file transfers over a PTY on Unix with `progress` enabled, parsing OpenSSH `sftp`'s real server-acknowledged progress (`%`, bytes, speed, ETA) and interpolating smoothly between 1s ticks for uploads while reading live disk size for downloads.
  - Added resizable columns and **Transferred** / **Remaining** byte statistics in the SFTP Transfers table.
- **Embedded Key Vault Import during SSH Config Import**:
  - Added **"Import referenced private keys into Embedded Key Vault"** in `SshConfigImportDialog` (GUI) and `k` / confirmation prompt / `--import-vault-keys` in `niceterm-cli`, deduplicating shared keys and linking `embeddedKeyId`.
- **`niceterm-cli` Feature Parity & Enhancements**:
  - Added **Embedded Key Vault** TUI (`Ctrl+K`, `--vault`, `--list-keys`), **Session File Security / Password...** TUI menu (encrypt, change passphrase with vault re-wrapping, decrypt), and `ProxyJumpResolver` support.
  - Added **Application Logs** (`~/.niceterm/logs/niceterm-cli.log`) with TUI viewer (`Ctrl+G`) and `--logs` CLI flag.
  - Added **Test 2FA OTP** verification and a per-entry list editor (`Local Forwards`, `Remote Forwards`, `Extra -o Options`) in the CLI Session Editor.
  - Synced CLI SSH Config Import with recursive `Include` expansion, `ssh -G` evaluation, wildcard templates, port forward normalization, and upsert support.

## [2.2.0] - 2026-12-18

### Added
- **Multi-line Local Startup Commands**:
  - Added **Startup Commands** (`QPlainTextEdit`) to **Local Shell Settings** in `SessionDialog`, executed by `LocalBackend` once the local shell starts.
  - Updated `LocalBackend` to parse `localShellArgs` via `QProcess::splitCommand()` so quoted arguments work properly.
- **Expanded Application Log Diagnostics**:
  - Added `[SessionLogger]` start, stop (with byte count), pause, resume, and open-error logs.
  - Added non-secret lifecycle/error logs for `SshBackend`, `SerialBackend`, `LocalBackend`, `ConfigManager`, and `TabManager` workspace restores.

### Changed
- Updated `CMakeLists.txt` project version to `2.2.0` and refreshed `README.md` build prerequisites/commands for Qt 6, CMake 3.23+, OpenSSL, and `./scripts/release.sh`.

## [2.1.1] - 2026-12-18

### Added
- **Workspace Dirty Indicator**:
  - Tracks workspace layout/tab modifications (`TabManager::workspaceModified()`) and displays `[Workspace: <name>*]` in the main window title until saved.

## [2.1.0] - 2026-12-18

### Added
- **Live SSH ControlMaster Port Manager**:
  - Added a **Manage Live Port Forwards** (`linkIcon`) button to SSH pane headers and **Manage Live Port Forwards...** to the pane context menu (`PortForwardDialog`).
  - Supports adding and cancelling Local (`-L`), Remote (`-R`), and Dynamic SOCKS5 (`-D`) forwards on active Linux/macOS SSH sessions via `ssh -O forward` / `ssh -O cancel` without reconnecting or re-authenticating 2FA, with optional saving back to the session config.
- **Workspace Management & Tab Renaming**:
  - Added persistent tab renaming (double-click tab or right-click **Rename Tab...** / **Reset Tab Name**) preserved across workspace save/open.
  - Added `[Workspace: <name>]` to the main window title, dynamic workspace listing in `File -> Workspace`, and **Manage Workspaces...** (`Workspace Manager` with Open, Rename, Duplicate, Delete).

### Fixed
- **Workspace 2FA Staggering**:
  - Deferred SFTP panes and `ProxyJump` SSH panes during `TabManager::restoreWorkspace()` until their matching-host / jump-host SSH pane receives its first shell output (`firstOutputReceived()`), preventing simultaneous 2FA/TOTP replay errors.
- **UI Consistency**:
  - Converted `Browse...` and `Open Folder` `QToolButton`s in `PreferencesDialog` to themed `QPushButton`s with icons.

## [2.0.0] - 2026-12-18

### Added
- **Embedded SSH Key Vault (Portable Encrypted Key Storage)**:
  - Store SSH private keys inside encrypted `sessions_enc.json` (`"keys"` vault) wrapped with memory-hard **scrypt** (`N=32768`, `r=8`, `p=1`) + **AES-256-GCM** and `OPENSSL_cleanse()` memory scrubbing.
  - Strictly blocks writing embedded keys to unencrypted session files; materializes keys only to `0600` files in RAM-backed `tmpfs` (`RuntimeLocation`) during active connections and zero-wipes/deletes them on disconnect.
  - Dedicated **Embedded SSH Key Vault** manager (`File -> Embedded Key Vault...`) with **Import**, **Paste**, **View**, **Passphrase** (add/remove OpenSSH key passphrase), **Export** (locked `.ntkey` backup or OpenSSH passphrase-protected key), **Rename**, and **Delete**.
  - **Import to Vault** button and **Embedded Key (Vault)** selector in `SessionDialog`, with `NICETERM_KEY_PASSPHRASE` auto-fill support across `SshBackend`, `SftpClient`, and `niceterm-askpass`.
- **NiceTerm Session-Aware `ProxyJump` Resolver**:
  - `ProxyJumpResolver` resolves NiceTerm session names (including chained/nested `ProxyJump` and `ProxyCommand` hops) into an ephemeral `-F` SSH config in `tmpfs`, supporting external and embedded vault keys with cycle detection.
- **Application Logs Tab & Diagnostics**:
  - Live **Application Logs** tab (`Tools -> Application Logs` / `Help -> Application Logs`) tailing `niceterm.log` with filtering, auto-scroll, copy, and sanitized SSH/ProxyJump command logging.

### Changed / Fixed
- Upgraded `CryptoHelper::encryptPayload()` to `600,000` PBKDF2-SHA256 iterations (backward-compatible with `100,000`-iteration files).
- Escaped `&` (`&&`) in `SessionDialog` group box titles, added global button icon spacing (`ButtonIconSpacingFilter`), and made dialogs freely resizable with `QScrollArea` and size grips.

## [1.2.9] - 2026-12-17

### Added
- **Workspaces (Multi-Tab & Split Layout Persistence)**:
  - Save and restore all open tabs and nested `QSplitter` split-pane layouts (`SSH`, `Serial`, `Local`, and `SFTP` panes, including splitter orientations, sizes, active tab, and active pane).
  - Stored inside `sessions.json` (and encrypted automatically when `sessions_enc.json` is locked).
  - Accessible via `File -> Workspace` (`Save`, `Save As...`, `Open...`) and directly from the **Saved Workspaces** section on the Welcome tab.
- **Splittable SFTP Tabs & Transfer Controls**:
  - Host SFTP browsers directly inside `TerminalPane` tabs so SFTP panes can be split alongside terminal/serial panes.
  - Split SFTP browse and concurrent transfer pipelines with per-ID pause/resume/cancel controls and cleaner transfer bar layout.

## [1.2.8] - 2026-12-16

### Added
- **Zero-Qt Headless Server CLI (`niceterm-cli`)**:
  - Pure C++17 + OpenSSL + POSIX terminal client in `standalone/` with zero Qt dependencies, runnable on headless Linux servers, inside `tmux`, and on **Termux (Android)**.
  - Interactive TUI Workspace with an **expandable/collapsible folder tree**, live type-to-filter search, and a bottom details/badge bar.
  - Built-in POSIX **file browser** for selecting SSH private keys, custom `-F` SSH configs, UART `/dev` devices, log directories, and `sessions.json` files.
  - Full scrollable **Session Editor** supporting SSH (`ProxyJump`, `ProxyCommand`, `-L`/`-R`/`-D` port forwards, `-A` agent forwarding, `-C` compression, keepalive, extra `-o` options, 2FA TOTP), UART/Serial (`termios`), Local Shell, and auto-logging settings.
  - **SSH Config Import** from `~/.ssh/config` via the TUI menu or `--import-ssh`.
  - Session file management CLI flags (`--list-sessions`, `--add-session`, `--delete-session`, `--init-sessions`, `--encrypt-sessions`, `--decrypt-sessions`, `--sessions-file`, `--passphrase`).
  - Persistent bottom status bar (`DECSTBM`) preserved across `Ctrl+L` / screen clears, with `Ctrl+]` in-session controls for toggling/pausing logging.
- **Reusable `TerminalComponent` Widget**:
  - Extracted `TerminalComponent` from `TerminalPane` for standalone/embeddable Qt terminal reuse with SSH key, 2FA, and `SessionLogger` support.
- **CI & Release Packaging**:
  - Added `niceterm-cli` build, test, and `NiceTerm-CLI-<version>-linux-x86_64.tar.gz` artifact packaging to `.drone.yml` and `scripts/release.sh`.

### Fixed
- **2FA / Password Prompt Detection (`SshBackend` & `niceterm-cli`)**:
  - Stripped ANSI escape codes and anchored 2FA/password regexes to the end of the prompt (`[:?]\s*$`) with cooldown and login-window guards, preventing false-positive TOTP popups/injections during normal shell or TUI output.
- **UI Theme Consistency (`Theme` & `QFileDialog`)**:
  - Added `Theme::buildPalette()` applied via `qApp->setPalette()` and scoped `QFileDialog` item-view styles so `QFileDialog` and `SessionNavigator` follow the active theme cleanly.
- **CLI Logging**:
  - Stripped ISO-2022 charset sequences (`\x1b(B`), flushed partial timestamped lines on `stop()`, supported `%M`/`%D`/`%h`/`%s`/`%n` filename placeholders, and added recursive log directory creation with `$TMPDIR` fallback.

---

## [1.2.0] - 2026-11-29

### Added
- **Dockable SFTP File Manager**:
  - Integrated SFTP browser dock with directory navigation, uploads, downloads, and remote file operations.
  - Built-in transfer queue with pause/resume support.
- **Welcome Screen**:
  - Added Welcome Screen widget on startup instead of auto-connecting, displaying quick actions and saved sessions.
  - Full dynamic theme support across Welcome Screen cards, headers, and action buttons.
- **UI & Terminal Theming System**:
  - Complete UI and terminal theme customization with built-in dark/light presets (`niceterm-dark`, `arc-dark`, `arc-light`, `nord-dark`, `nord-light`, `solarized-dark`).
  - Full 16-color ANSI palette customization and unified Preferences dialog consolidating application and theme settings.
  - Automatic discovery and migration of legacy theme paths to `~/.niceterm`.
- **Cross-Platform Packaging (`qt-buildkit`)**:
  - Added `qt-buildkit` CMake presets, packaging scripts, and CI pipeline configuration.

### Fixed
- Ensured theme and preferences persistence across restarts.
- Removed SFTP actions from Serial sessions where SFTP is not applicable.
- Scaled and constrained tooltip fonts to a compact 11px size.

---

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
