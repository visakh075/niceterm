# NiceTerm

**NiceTerm** is a modern, cross-platform C++ (Qt) desktop terminal client engineered as a powerful alternative to Tera Term, built for **Linux and Windows**.

It focuses on SSH and Serial connectivity with an advanced **Tabs & Tiling Panes** architecture, instant **Pane Duplication**, **Session Logging** (Raw, Plain, Timestamped), and a **Hierarchical Session Navigator**.

---

## Key Features

1. **Tabs & Tiling Panes Hierarchy**:
   - **Tabs**: Top-level containers grouping multiple terminal panes.
   - **Panes**: Individual terminal instances with their own connection, scrollback, mini-status bar, and logging controls.
   - **Tiling Arrangements**:
     - Single Pane
     - Split Vertical (Side-by-Side)
     - Split Horizontal (Top / Bottom)
     - 2x2 Grid (Quad)
     - 1+2 Layout (1 dominant pane + 2 stacked panes)
     - Dynamic arbitrary nested splits via draggable splitter handles.
   - **Pane Duplication (`Ctrl+Shift+D`)**: Instantly duplicates an active session in a new adjacent pane with identical settings.
   - **Workspaces (`File -> Workspace`)**: Save and reopen complete multi-tab and split-pane arrangements (including SSH, Serial, Local, and SFTP panes) inside your sessions file and from the Welcome tab.
   - **Embedded SSH Key Vault (`File -> Embedded Key Vault...`)**: Store SSH keys encrypted (`scrypt` + `AES-256-GCM`) inside `sessions_enc.json` for portable use, with `0600` `tmpfs` materialization and automatic key passphrase handling.
   - **Session-Aware ProxyJump & Diagnostics**: Resolve `ProxyJump` hops directly from saved NiceTerm sessions and inspect live SSH/ProxyJump commands in **Tools -> Application Logs**.
   - **Live Port Manager (`ControlMaster`)**: Add or cancel `-L`, `-R`, and `-D` port forwards on an active SSH pane from the pane header bar without reconnecting.
   - **Multi-line Local Startup Commands**: Configure multi-line startup commands for Local shell sessions in **Local Shell Settings** (`Startup Commands`).

2. **Session Navigator**:
   - Sidebar tree view with recursive folders and session configurations.
   - Instant search/filter box for session names, hosts, or protocols.
   - Right-click context menus to Connect, Connect in New Tab, Connect in Split Right / Split Down.
   - Add, edit, duplicate, and delete sessions and folders.
   - Stored in clean, portable JSON format (`sessions.json`).

3. **Session Logging (Tera Term Style)**:
   - **Plain Text**: Strips ANSI escape codes for clean text logs.
   - **Raw Stream**: Preserves exact byte streams and ANSI escapes.
   - **Timestamped**: Prepends `[YYYY-MM-DD hh:mm:ss.zzz]` to every line.
   - Start, stop, pause, resume logging on active panes with visual status badges (`[REC: file.log]`).

4. **Terminal Emulation Engine (VT100 / xterm-256color)**:
   - High-DPI double-buffered custom Qt painting with integer font metrics snapping.
   - Eliminates platform-specific font tearing, cursor drifting, or resize thrashing.
   - Full 256-color and 24-bit TrueColor SGR support.
   - Alternate screen buffer (for `htop`, `vi`, `nano`, `top`).
   - Monospace font family and size selection with live preview and interactive zoom (`Ctrl++`, `Ctrl+-`, `Ctrl+0`).
   - Customizable color schemes (*NiceTerm Dark*, *TeraTerm Green*, *Solarized Dark*, *Classic Light*).
   - Selection, copy (`Ctrl+Shift+C`), paste (`Ctrl+Shift+V`), auto-copy on select.

5. **Extensible Connection Transport Layer**:
   - `ITerminalBackend`: Unified abstract transport interface.
   - `SshBackend`: Non-blocking OpenSSH bridge (standard on Windows 10/11 and Linux).
   - `SerialBackend`: High-performance serial port transport with baud rate, parity, flow control, and persistent hardware identification (Chip Serial Number, Physical USB topology path, or fixed port).
   - `LocalBackend`: Embedded local terminal bridge with shell auto-detection (Bash, Zsh, PowerShell, CMD).
   - `MockBackend`: Loopback interactive diagnostic shell with color test commands.

---

## Keyboard Shortcuts

| Shortcut | Action |
| :--- | :--- |
| `Ctrl+T` | Open New Tab |
| `Ctrl+Alt+T` | **Open New Local Terminal** |
| `Ctrl+W` | Close Current Pane / Tab |
| `Ctrl+Shift+D` | **Duplicate Current Pane** |
| `Ctrl+Shift+E` | **Split Pane Vertically** (Side-by-Side) |
| `Ctrl+Shift+O` | **Split Pane Horizontally** (Top / Bottom) |
| `Ctrl+B` | Toggle Session Navigator Sidebar |
| `F2` | Rename Selected Session or Folder |
| `Ctrl++` / `Ctrl+=` | Zoom In Font Size |
| `Ctrl+-` | Zoom Out Font Size |
| `Ctrl+0` | Reset Font Size to Default |
| `Ctrl+Shift+C` | Copy Selected Text |
| `Ctrl+Shift+V` | Paste Text |

---

## Building and Running

### Prerequisites
- CMake 3.23+
- C++17 compatible compiler (GCC, Clang, or MSVC)
- Qt 6 (Core, Gui, Widgets, Network, Svg, SerialPort, Test)
- OpenSSL (`libssl-dev` / OpenSSL 3.x)

### Linux Build
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/niceterm
```

### Release & Docker Build (`qt-buildkit`)
```bash
# Build, test, and package Linux release (and standalone niceterm-cli)
./scripts/release.sh --linux-only

# Build, test, and package both Linux and Windows releases
./scripts/release.sh
```

### Windows Build (Qt 6 / MinGW or MSVC)
```cmd
cmake -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.8.2/msvc2022_64"
cmake --build build --config Release
.\build\Release\niceterm.exe
```

### Running Automated Tests
```bash
ctest --test-dir build --output-on-failure
```

---

## Headless Server CLI (`niceterm-cli`)

`standalone/` provides **`niceterm-cli`**, a **zero-Qt** (pure C++17 + OpenSSL + POSIX) terminal client designed for headless Linux servers, `tmux`, and **Termux (Android)**:

- **Compatible Vaults & Session Security**: Reads and writes NiceTerm's `sessions.json` (plain or AES-256-GCM encrypted `formatVersion: 3`), with in-TUI **Session File Security / Password...** management and **Embedded Key Vault** (`Ctrl+K`, `--vault`, `--list-keys`).
- **Interactive TUI Workspace**: Collapsible folder tree (`Enter`/`Space`/`Right` to expand, `Left` to collapse), live search filter, bottom details bar, and **Application Logs** viewer (`Ctrl+G` / `--logs`).
- **Full Session Editor & File Browser**: Create/edit SSH, UART/Serial, and Local sessions with a POSIX file browser, per-entry list editor for `-L`/`-R`/extra `-o` options, and live **Test 2FA OTP** verification.
- **SSH Config Import**: Import hosts from `~/.ssh/config` (`Ctrl+S` or `--import-ssh`) with `Include` expansion, `ssh -G` resolution, wildcard templates, port forwards, upsert support, and optional vault key import (`k` / `--import-vault-keys`).
- **SSH, Keys, 2FA & Proxy**: Supports SSH keys, `ProxyJump` (`-J`), `ProxyCommand`, `-L`/`-R`/`-D` port forwards, and automatic TOTP 2FA submission (`--totp` or saved `totpSecret`).
- **UART / Serial**: Pure POSIX `termios` serial support (`--serial /dev/ttyUSB0 --baud 115200`).
- **Session Logging**: `Plain` (ANSI-stripped), `Raw`, and `Timestamped` modes with `autoLog`, `-l`/`--log`, and `Ctrl+]` in-session controls (`l` toggle log, `p` pause/resume, `r` redraw, `q` disconnect).

### Building `niceterm-cli` (Linux & Termux)
```bash
# Linux (requires CMake, C++17 compiler, OpenSSL dev)
cmake -S standalone -B build/standalone -DCMAKE_BUILD_TYPE=Release
cmake --build build/standalone -j$(nproc)
ctest --test-dir build/standalone --output-on-failure
./build/standalone/niceterm-cli

# Termux (Android)
pkg update && pkg install -y git clang cmake make openssl openssh
cmake -S standalone -B build/standalone -DCMAKE_BUILD_TYPE=Release
cmake --build build/standalone -j$(nproc)
cp build/standalone/niceterm-cli "$PREFIX/bin/"
```

## License

NiceTerm is licensed under the **GNU General Public License v3.0 (GPL-3.0)**. See [LICENSE](LICENSE) for the full license text.

