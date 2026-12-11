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
- CMake 3.16+
- C++17 compatible compiler (GCC, Clang, or MSVC)
- Qt 5 (Core, Gui, Widgets, Network, Test) or Qt 6

### Linux Build
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/niceterm
```

### Windows Build (MSVC or MinGW)
```cmd
cmake -B build -DCMAKE_PREFIX_PATH="C:/Qt/5.15.2/msvc2019_64"
cmake --build build --config Release
.\build\Release\niceterm.exe
```

### Running Automated Tests
```bash
ctest --test-dir build --output-on-failure
```

## License

NiceTerm is licensed under the **GNU General Public License v3.0 (GPL-3.0)**. See [LICENSE](LICENSE) for the full license text.

