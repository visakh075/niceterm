#!/usr/bin/env python3
"""
pe_deps.py - Recursive MinGW PE Import Dependency Resolver
Part of qt-buildkit

Recursively inspects PE (.exe, .dll) binaries using x86_64-w64-mingw32-objdump,
isolates transitive non-system runtime DLL dependencies from the MinGW sysroot,
and copies only the required dependencies into the destination directory.
"""

import os
import sys
import shutil
import subprocess
import argparse
import re

# Standard Windows system DLLs that should NOT be bundled
SYSTEM_DLLS = {
    "advapi32.dll", "bcrypt.dll", "cfgmgr32.dll", "combase.dll", "comctl32.dll",
    "comdlg32.dll", "crypt32.dll", "d3d11.dll", "d3d9.dll", "dwrite.dll",
    "dxgi.dll", "dwmapi.dll", "dnsapi.dll", "gdi32.dll", "gdiplus.dll",
    "imm32.dll", "iphlpapi.dll", "kernel32.dll", "kernelbase.dll", "mpr.dll",
    "msvcrt.dll", "msvcp_win.dll", "netapi32.dll", "ntdll.dll", "ole32.dll",
    "oleaut32.dll", "psapi.dll", "rpcrt4.dll", "secur32.dll", "setupapi.dll",
    "shell32.dll", "shlwapi.dll", "shcore.dll", "sspicli.dll", "ucrtbase.dll",
    "user32.dll", "userenv.dll", "uxtheme.dll", "version.dll", "winmm.dll",
    "wldap32.dll", "ws2_32.dll", "wsock32.dll", "wtsapi32.dll"
}

def get_objdump_tool():
    for candidate in ["x86_64-w64-mingw32-objdump", "objdump", "llvm-objdump"]:
        if shutil.which(candidate):
            return candidate
    return None

def extract_dll_imports(file_path, objdump_bin):
    """Run objdump -p to find 'DLL Name:' imports."""
    imports = set()
    try:
        res = subprocess.run(
            [objdump_bin, "-p", file_path],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            check=True
        )
        for match in re.finditer(r"DLL Name:\s*([^\r\n]+)", res.stdout):
            dll_name = match.group(1).strip()
            imports.add(dll_name)
    except Exception as e:
        print(f"[pe_deps] Warning: Failed to inspect {file_path}: {e}", file=sys.stderr)
    return imports

def resolve_dependencies(root_files, sysroot_bin_dirs, objdump_bin):
    """Recursively resolve required non-system DLLs."""
    needed = set()
    visited = set()
    queue = list(root_files)

    # Build a lookup map of lowercased DLL name -> full path in search dirs
    dll_map = {}
    for search_dir in sysroot_bin_dirs:
        if os.path.isdir(search_dir):
            for entry in os.listdir(search_dir):
                if entry.lower().endswith(".dll"):
                    dll_map[entry.lower()] = os.path.join(search_dir, entry)

    while queue:
        current = queue.pop(0)
        norm_current = os.path.abspath(current)
        if norm_current in visited:
            continue
        visited.add(norm_current)

        if not os.path.exists(current):
            continue

        direct_imports = extract_dll_imports(current, objdump_bin)
        for dll in direct_imports:
            dll_lower = dll.lower()
            if dll_lower in SYSTEM_DLLS:
                continue

            if dll_lower in dll_map:
                resolved_path = dll_map[dll_lower]
                if resolved_path not in needed:
                    needed.add(resolved_path)
                    queue.append(resolved_path)
            else:
                # Could be a plugin or app-local DLL
                pass

    return needed

def main():
    parser = argparse.ArgumentParser(description="Isolate and deploy minimal MinGW DLL dependencies")
    parser.add_argument("inputs", nargs="+", help="Input .exe or .dll files to scan")
    parser.add_argument("--sysroot-bin", action="append", default=[], help="Sysroot bin directories to search for DLLs")
    parser.add_argument("--destination", "-d", required=True, help="Destination directory to copy dependencies to")
    parser.add_argument("--extra-dll", action="append", default=[], help="Extra DLL name patterns to always include")
    args = parser.parse_args()

    objdump = get_objdump_tool()
    if not objdump:
        print("[pe_deps] Error: Neither x86_64-w64-mingw32-objdump nor objdump found in PATH.", file=sys.stderr)
        sys.exit(1)

    # Default fallback search paths if none provided
    search_dirs = args.sysroot_bin
    if not search_dirs:
        env_prefix = os.environ.get("MINGW_PREFIX")
        if env_prefix and os.path.isdir(os.path.join(env_prefix, "bin")):
            search_dirs.append(os.path.join(env_prefix, "bin"))
        for candidate in [
            "/usr/x86_64-w64-mingw32/sys-root/mingw/bin",
            "/usr/x86_64-w64-mingw32/bin"
        ]:
            if os.path.isdir(candidate):
                search_dirs.append(candidate)

    os.makedirs(args.destination, exist_ok=True)

    print(f"[pe_deps] Scanning {len(args.inputs)} root binary target(s)...")
    resolved_dlls = resolve_dependencies(args.inputs, search_dirs, objdump)

    # Handle extra explicit DLLs
    for extra_pattern in args.extra_dll:
        found_any = False
        for sdir in search_dirs:
            if not os.path.isdir(sdir):
                continue
            for fname in os.listdir(sdir):
                if re.search(extra_pattern, fname, re.IGNORECASE):
                    full_p = os.path.join(sdir, fname)
                    resolved_dlls.add(full_p)
                    found_any = True
        if not found_any:
            print(f"[pe_deps] Notice: Extra DLL pattern '{extra_pattern}' matched no files.")

    total_bytes = 0
    copied_count = 0
    for src in sorted(resolved_dlls):
        dest = os.path.join(args.destination, os.path.basename(src))
        size = os.path.getsize(src)
        total_bytes += size
        shutil.copy2(src, dest)
        copied_count += 1
        print(f"  + {os.path.basename(src)} ({size // 1024} KB)")

    print(f"[pe_deps] Successfully deployed {copied_count} minimal runtime DLLs ({total_bytes / (1024 * 1024):.2f} MB total).")

if __name__ == "__main__":
    main()
