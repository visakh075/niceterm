# NiceTerm v1.1.0 Release Notes

> **Release Version:** `v1.1.0`  
> **Release Date:** November 3, 2026  
> **Tag:** `v1.1.0`  

We are excited to announce the release of **NiceTerm v1.1.0**! 

This release introduces native **Local Terminal** shell integration, persistent **Serial USB Hardware Topology Tracking** (eliminating port cross-talk and reboot port-shuffling), one-click **Pane Reconnect Controls**, dynamic **Font Zoom & Typography Customization**, and inline **Session Navigator drag-and-drop management**.

---

## 🌟 What's New in v1.1.0

### 1. 💻 Embedded Local Terminal Shells
NiceTerm is no longer limited to remote sessions. You can now spawn native local shells right alongside your SSH and Serial connections:
- **Auto-Detection**: Automatically detects your platform’s preferred shell (Bash, Zsh on Linux; PowerShell, CMD on Windows).
- **Customizable Environment**: Configure startup directories, login shell flags (`-l`), or custom shell binary paths.
- **Quick Launch**: Open a new local terminal instantly with `Ctrl+Alt+T`, via the top menu bar, or from the main toolbar button (`>_`).

---

### 2. 🔌 Persistent Serial Device & USB Topology Tracking
Operating system port reallocations (`/dev/ttyUSB0` swapping with `/dev/ttyUSB1` or Windows COM port reassignment on reboot) can cause terminal clients to connect to the wrong hardware. NiceTerm v1.1.0 introduces hardware-enforced device binding:

- **Physical USB Port Topology (`UsbPath`)**: Tracks the exact physical USB socket hierarchy (e.g., `usb-0:4:1.0`). If you have two identical microcontrollers with the same generic serial number (e.g. `0001`), NiceTerm will always bind to the device in that exact USB port.
- **Chip Serial Number (`HardwareId`)**: Binds to the microcontroller’s unique chip serial number, allowing you to move the device to any USB port freely.
- **Strict Exact Match Enforcement (`serialRequireExactMatch`)**: Guarantees zero cross-connection. If the exact target hardware is not plugged in, NiceTerm restricts connection and notifies you rather than opening an unintended port.
- **Dynamic Config Persistence**: When a device's OS port name changes across reboots, NiceTerm automatically resolves the new port and transparently persists the updated port back to your session config.
- **Preserved Disconnected Configuration**: Opening the session editor while a serial device is unplugged retains all saved hardware IDs, avoiding accidental overwrites by default system ports.
- **Hardware Diagnostic Banners**: If a target serial device is missing, NiceTerm prints clear diagnostic details indicating the expected device name, USB socket, serial number, and VID:PID.

---

### 3. 🔄 One-Click Pane Reconnect Controls
- **Smart Disconnected Button**: Whenever a session is disconnected or fails to connect, a dedicated **Reconnect** button (`↻`) appears directly in the pane header bar alongside your split, duplicate, and close controls.
- **Zero Layout Shift**: Positioned smoothly before the pane control group so the surrounding buttons never move under your cursor when the reconnect button toggles visibility.
- **Context Menu Integration**: Right-click anywhere inside a disconnected pane to select **Reconnect Session**.
- **Live Config Sync**: If you update session settings or credentials while disconnected, clicking Reconnect immediately uses your updated parameters.

---

### 4. 🔤 Font Customization & Interactive Zoom
- **Typography Controls**: Choose your favorite monospace programming font (JetBrains Mono, Fira Code, Cascadia Code, Consolas, Hack) and base font size with live preview in preferences.
- **Dynamic Zoom Shortcuts**:
  - `Ctrl + +` / `Ctrl + =`: Zoom in (increase font size)
  - `Ctrl + -`: Zoom out (decrease font size)
  - `Ctrl + 0`: Reset zoom to default size

---

### 5. 📁 Session Navigator Drag & Drop and Inline Renaming
- **Inline Renaming (`F2`)**: Rename any folder or session directly in the sidebar tree.
- **Drag-and-Drop Organization**: Reorganize your sessions and nest folders with natural drag-and-drop gestures.
- **Folder Scoping**: Right-click any folder to create a new session or subfolder directly within that folder.

---

### 6. 🛠️ Parser & Terminal Emulation Fixes
- **Kitty Keyboard & `modifyOtherKeys` Filtering**: Filtered vendor CSI escape prefixes (`=`, `>`, `<`) preventing cursor position resets (`ANSI.SYS` home) and text attribute corruption in modern shells like Fish or Zsh.
- **Status Indicators**: Accurate serial baud rate and port indicators in the status bar and navigator (replacing default `127.0.0.1:22` text).

---

## ⌨️ Updated Keyboard Shortcuts

| Shortcut | Action |
| :--- | :--- |
| `Ctrl + T` | Open New Tab |
| `Ctrl + Alt + T` | **Open New Local Terminal** |
| `Ctrl + W` | Close Current Pane / Tab |
| `Ctrl + Shift + D` | **Duplicate Current Pane** |
| `Ctrl + Shift + E` | **Split Pane Vertically** (Side-by-Side) |
| `Ctrl + Shift + O` | **Split Pane Horizontally** (Top / Bottom) |
| `Ctrl + B` | Toggle Session Navigator Sidebar |
| `F2` | **Rename Selected Session or Folder** |
| `Ctrl + +` / `Ctrl + =` | **Zoom In Font Size** |
| `Ctrl + -` | **Zoom Out Font Size** |
| `Ctrl + 0` | **Reset Font Size to Default** |
| `Ctrl + Shift + C` | Copy Selected Text |
| `Ctrl + Shift + V` | Paste Text |

---

## 📦 Downloads & Artifacts

| File | Platform | Size | Description |
| :--- | :--- | :--- | :--- |
| **`NiceTerm-Setup-1.1.0.exe`** | Windows (x64) | 69 MB | Official Windows Installer (with Start Menu shortcuts & uninstaller) |
| **`NiceTerm-v1.1.0-windows-x64.zip`** | Windows (x64) | 69 MB | Standalone Portable ZIP (extract & run without installation) |
| **`NiceTerm-v1.1.0-linux-x86_64.tar.gz`** | Linux (x86_64) | 1.4 MB | Standalone Linux binaries, themes, desktop launcher, icons & `install.sh` |
| **`NiceTerm-v1.1.0-source.tar.gz`** | All | 362 KB | Tagged source code archive (`tar.gz`) |
| **`NiceTerm-v1.1.0-source.zip`** | All | 408 KB | Tagged source code archive (`zip`) |

### SHA-256 Checksums (`SHA256SUMS.txt`)

```text
1cf7fbaf5240310765d753cf2675f6351b3d09f997b2f15473dec5636ea010ef  NiceTerm-Setup-1.1.0.exe
ab32872e750075090a1f89b88414c368801ba5596c9f00b02638dafc3a0a88bf  NiceTerm-v1.1.0-windows-x64.zip
b9c9aa6364199358724836fe5f32e92427e911eb0e6cc5235602c77500a3b6da  NiceTerm-v1.1.0-linux-x86_64.tar.gz
7306251d6a19b3f9c3e9fd986118806811ad2302532cb73bd6e90d54e80e8cd3  NiceTerm-v1.1.0-source.tar.gz
b376c708729333e501b832213e880ccf9abf286eb1ffac4304ec366f4a7875b5  NiceTerm-v1.1.0-source.zip
```

---

## 🚀 Quick Install Instructions

### Linux
Extract and run the included installer script:
```bash
tar -xzvf NiceTerm-v1.1.0-linux-x86_64.tar.gz
cd NiceTerm-v1.1.0-linux-x86_64
./install.sh
```
*(Installs to `~/.local` for standard users, or `/usr/local` if run with `sudo`).*

### Windows
Run **`NiceTerm-Setup-1.1.0.exe`** to install via the setup wizard, or extract **`NiceTerm-v1.1.0-windows-x64.zip`** and run `niceterm.exe` directly.

