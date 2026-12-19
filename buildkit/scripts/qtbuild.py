#!/usr/bin/env python3
"""
qtbuild.py - Unified Cross-Platform Build, Test & Packaging CLI for Qt 6 Apps
Part of qt-buildkit

Supports:
- Local native Linux builds & .tar.gz packaging
- Local native Windows builds (MSVC / MinGW) with windeployqt & NSIS installer
- Linux-hosted MinGW cross-builds with minimal DLL isolation
- Drone CI automated pipelines
"""

import os
import sys
import json
import shutil
import tarfile
import zipfile
import hashlib
import platform
import argparse
import subprocess

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
BUILDKIT_DIR = os.path.dirname(SCRIPT_DIR)
TEMPLATES_DIR = os.path.join(BUILDKIT_DIR, "templates")

def load_qtapp_metadata(root_dir):
    """Load and validate qtapp.json."""
    manifest_path = os.path.join(root_dir, "qtapp.json")
    if not os.path.exists(manifest_path):
        print(f"[qtbuild] Error: Missing qtapp.json in project root: {root_dir}", file=sys.stderr)
        sys.exit(1)

    with open(manifest_path, "r", encoding="utf-8") as f:
        meta = json.load(f)

    # Defaults
    meta.setdefault("name", os.path.basename(root_dir))
    meta.setdefault("id", meta["name"].lower())
    meta.setdefault("version", "1.0.0")
    meta.setdefault("publisher", f"{meta['name']} Project")
    meta.setdefault("description", f"{meta['name']} Application")
    meta.setdefault("main_executable", meta["id"])
    meta.setdefault("helper_executables", [])
    meta.setdefault("extra_dlls", [])
    meta.setdefault("qt_plugins", ["platforms/qwindows.dll"])
    meta.setdefault("desktop_categories", "Utility;")
    meta.setdefault("desktop_keywords", "")

    # Prefer exact Git / Drone tag version, falling back to latest reachable tag (e.g. v1.2.3 -> 1.2.3)
    tag = os.environ.get("DRONE_TAG", "").strip()
    if not tag:
        for git_cmd in (
            ["git", "describe", "--tags", "--exact-match", "HEAD"],
            ["git", "describe", "--tags", "--abbrev=0"],
        ):
            try:
                tag = subprocess.check_output(
                    git_cmd, cwd=root_dir, stderr=subprocess.DEVNULL, text=True
                ).strip()
                if tag:
                    break
            except Exception:
                tag = ""
    if tag:
        import re
        m = re.match(r"^v?(\d+\.\d+\.\d+)$", tag)
        if m:
            meta["version"] = m.group(1)

    return meta

def render_template(template_path, substitutions, output_path):
    """Replace @KEY@ markers in template."""
    with open(template_path, "r", encoding="utf-8") as f:
        content = f.read()

    for k, v in substitutions.items():
        content = content.replace(f"@{k}@", str(v))

    os.makedirs(os.path.dirname(os.path.abspath(output_path)), exist_ok=True)
    with open(output_path, "w", encoding="utf-8") as f:
        f.write(content)

def run_command(cmd, cwd=None, env=None):
    """Execute a subprocess command printing output."""
    print(f"[qtbuild] $ {' '.join(cmd)}")
    sys.stdout.flush()
    res = subprocess.run(cmd, cwd=cwd, env=env)
    if res.returncode != 0:
        print(f"[qtbuild] Command failed with exit code {res.returncode}", file=sys.stderr)
        sys.exit(res.returncode)

def detect_default_preset(target=None):
    """Select the best preset based on current platform or requested target."""
    if target:
        if target == "linux":
            return "linux-release"
        elif target in ["windows-cross", "win-cross"]:
            return "win-cross-release"
        elif target in ["windows-mingw", "win-mingw"]:
            return "win-mingw-release"
        elif target in ["windows-msvc", "win-msvc"]:
            return "win-msvc-release"

    current_os = platform.system().lower()
    if current_os == "linux":
        if shutil.which("ninja"):
            return "linux-release"
        return "linux-make-release"
    elif current_os == "windows":
        if shutil.which("cl.exe"):
            return "win-msvc-release"
        return "win-mingw-release"
    return "linux-release"

# ------------------------------------------------------------------------------
# Subcommands
# ------------------------------------------------------------------------------

def cmd_check(args, meta, root_dir):
    """Inspect local toolchain components."""
    print("=== Toolchain Environment Check ===")
    tools = {
        "cmake": shutil.which("cmake"),
        "ninja": shutil.which("ninja"),
        "python3": sys.executable,
        "x86_64-w64-mingw32-gcc": shutil.which("x86_64-w64-mingw32-gcc"),
        "x86_64-w64-mingw32-objdump": shutil.which("x86_64-w64-mingw32-objdump"),
        "makensis": shutil.which("makensis"),
        "windeployqt": shutil.which("windeployqt"),
        "linuxdeploy": shutil.which("linuxdeploy"),
        "linuxdeploy-plugin-qt": shutil.which("linuxdeploy-plugin-qt"),
        "appimagetool": shutil.which("appimagetool"),
        "qmake6": shutil.which("qmake6") or shutil.which("qmake")
    }
    for tool, p in tools.items():
        status = p if p else "Not found"
        print(f"  {tool.ljust(28)}: {status}")

def cmd_configure(args, meta, root_dir):
    """Run cmake --preset."""
    preset = args.preset or detect_default_preset(args.target)
    cmd = ["cmake", "--preset", preset]
    if getattr(args, "cmake_args", None):
        cmd.extend(args.cmake_args)
    run_command(cmd, cwd=root_dir)

def cmd_build(args, meta, root_dir):
    """Run cmake --build --preset."""
    preset = args.preset or detect_default_preset(args.target)
    build_dir = os.path.join(root_dir, "build", preset)
    if not os.path.exists(build_dir):
        print(f"[qtbuild] Preset build directory {build_dir} not configured. Configuring first...")
        cmd_configure(args, meta, root_dir)

    cmd = ["cmake", "--build", "--preset", preset]
    run_command(cmd, cwd=root_dir)

def cmd_test(args, meta, root_dir):
    """Run ctest --preset."""
    preset = args.preset or detect_default_preset(args.target)
    build_dir = os.path.join(root_dir, "build", preset)
    if not os.path.exists(build_dir):
        print(f"[qtbuild] Build directory {build_dir} missing. Building first...")
        cmd_build(args, meta, root_dir)

    # Use ctest with offscreen environment
    env = os.environ.copy()
    env["QT_QPA_PLATFORM"] = "offscreen"
    cmd = ["ctest", "--test-dir", build_dir, "--output-on-failure"]
    run_command(cmd, cwd=root_dir, env=env)

def cmd_stage(args, meta, root_dir):
    """Install binaries and stage runtime files for packaging."""
    preset = args.preset or detect_default_preset(args.target)
    is_windows = "win" in preset
    build_dir = os.path.join(root_dir, "build", preset)
    
    stage_dir = os.path.join(build_dir, "stage")
    if os.path.exists(stage_dir):
        shutil.rmtree(stage_dir)
    os.makedirs(stage_dir, exist_ok=True)

    print(f"[qtbuild] Staging {meta['name']} from {build_dir} into {stage_dir}...")
    run_command(["cmake", "--install", build_dir, "--prefix", stage_dir], cwd=root_dir)

    # Linux Staging enhancements: render install.sh and .desktop
    if not is_windows:
        substitutions = {
            "QTAPP_NAME": meta["name"],
            "QTAPP_ID": meta["id"],
            "QTAPP_VERSION": meta["version"],
            "QTAPP_PUBLISHER": meta["publisher"],
            "QTAPP_DESCRIPTION": meta["description"],
            "QTAPP_MAIN_EXE": meta["main_executable"],
            "QTAPP_DESKTOP_CATEGORIES": meta["desktop_categories"],
            "QTAPP_DESKTOP_KEYWORDS": meta["desktop_keywords"]
        }
        
        # Render install.sh into root of stage dir
        install_sh_dest = os.path.join(stage_dir, "install.sh")
        render_template(os.path.join(TEMPLATES_DIR, "linux-install.sh.in"), substitutions, install_sh_dest)
        os.chmod(install_sh_dest, 0o755)

        # Render .desktop into share/applications
        desktop_dest = os.path.join(stage_dir, "share", "applications", f"{meta['id']}.desktop")
        render_template(os.path.join(TEMPLATES_DIR, "app.desktop.in"), substitutions, desktop_dest)

        # Copy documentation if present
        for doc in ["README.md", "CHANGELOG.md", "LICENSE"]:
            doc_path = os.path.join(root_dir, doc)
            if os.path.exists(doc_path):
                shutil.copy2(doc_path, os.path.join(stage_dir, doc))

    # Windows Staging enhancements: deploy plugins and runtime DLLs
    else:
        # Cross-compilation staging (MinGW)
        if "cross" in preset:
            print("[qtbuild] Resolving minimal MinGW runtime DLLs via pe_deps.py...")
            sysroot = os.environ.get("MINGW_PREFIX", "/usr/x86_64-w64-mingw32/sys-root/mingw")
            
            # Stage required Qt plugins
            for plugin in meta.get("qt_plugins", ["platforms/qwindows.dll"]):
                plugin_src = os.path.join(sysroot, "lib", "qt6", "plugins", plugin)
                if not os.path.exists(plugin_src):
                    plugin_src = os.path.join(sysroot, "lib64", "qt6", "plugins", plugin)
                if not os.path.exists(plugin_src):
                    # Check qt5 fallback path if qt6 layout differs
                    plugin_src = os.path.join(sysroot, "lib", "qt5", "plugins", plugin)
                if os.path.exists(plugin_src):
                    plugin_dest = os.path.join(stage_dir, plugin)
                    os.makedirs(os.path.dirname(plugin_dest), exist_ok=True)
                    shutil.copy2(plugin_src, plugin_dest)
                    print(f"  + Qt plugin: {plugin}")

            # Collect binaries to inspect
            root_binaries = []
            for fname in os.listdir(stage_dir):
                if fname.lower().endswith((".exe", ".dll")):
                    root_binaries.append(os.path.join(stage_dir, fname))
            for root, _, files in os.walk(stage_dir):
                for f in files:
                    if f.lower().endswith(".dll"):
                        root_binaries.append(os.path.join(root, f))

            # Run pe_deps.py
            pe_script = os.path.join(SCRIPT_DIR, "pe_deps.py")
            pe_cmd = [sys.executable, pe_script] + root_binaries + ["--destination", stage_dir]
            for extra in meta.get("extra_dlls", []):
                pe_cmd.extend(["--extra-dll", extra])
            run_command(pe_cmd, cwd=root_dir)

        # Native Windows staging (MSVC or native MinGW)
        else:
            windeployqt = shutil.which("windeployqt")
            if windeployqt:
                main_exe_path = os.path.join(stage_dir, f"{meta['main_executable']}.exe")
                if os.path.exists(main_exe_path):
                    print(f"[qtbuild] Running windeployqt on {main_exe_path}...")
                    deploy_cmd = [windeployqt, "--release", "--no-translations", main_exe_path]
                    run_command(deploy_cmd, cwd=stage_dir)

    print(f"[qtbuild] Staging complete: {stage_dir}")
    return stage_dir

def package_appimage(meta, root_dir, build_dir, stage_dir, releases_dir):
    """Build a portable Linux AppImage from staged files if linuxdeploy/appimagetool is available."""
    linuxdeploy = shutil.which("linuxdeploy")
    appimagetool = shutil.which("appimagetool")
    if not linuxdeploy and not appimagetool:
        print("[qtbuild] Notice: linuxdeploy/appimagetool not found. Skipping AppImage generation.")
        return

    app_name = meta["name"]
    app_id = meta["id"]
    version = meta["version"]
    appimage_name = f"{app_name}-v{version}-linux-x86_64.AppImage"
    appimage_path = os.path.join(releases_dir, appimage_name)

    appdir = os.path.join(build_dir, "AppDir")
    if os.path.exists(appdir):
        shutil.rmtree(appdir)
    usr_dir = os.path.join(appdir, "usr")
    shutil.copytree(stage_dir, usr_dir, symlinks=True)

    desktop_src = os.path.join(stage_dir, "share", "applications", f"{app_id}.desktop")
    desktop_dest = os.path.join(appdir, f"{app_id}.desktop")
    if os.path.exists(desktop_src):
        shutil.copy2(desktop_src, desktop_dest)

    icon_dest = os.path.join(appdir, f"{app_id}.png")
    for candidate in (
        os.path.join(root_dir, "resources", f"{app_id}.png"),
        os.path.join(root_dir, "resources", f"{app_id}-256.png"),
        os.path.join(stage_dir, "share", "icons", "hicolor", "256x256", "apps", f"{app_id}.png"),
    ):
        if os.path.exists(candidate):
            shutil.copy2(candidate, icon_dest)
            break

    if linuxdeploy:
        env = os.environ.copy()
        env["APPIMAGE_EXTRACT_AND_RUN"] = "1"
        env["VERSION"] = version
        env["OUTPUT"] = appimage_path
        qmake = shutil.which("qmake6") or shutil.which("qmake")
        if qmake:
            env["QMAKE"] = qmake
        cmd = [linuxdeploy, "--appdir", appdir]
        main_bin = os.path.join(usr_dir, "bin", meta["main_executable"])
        if os.path.exists(main_bin):
            cmd.extend(["--executable", main_bin])
        for helper in meta.get("helper_executables", []):
            helper_bin = os.path.join(usr_dir, "bin", helper)
            if os.path.exists(helper_bin):
                cmd.extend(["--executable", helper_bin])
        if os.path.exists(desktop_dest):
            cmd.extend(["--desktop-file", desktop_dest])
        if os.path.exists(icon_dest):
            cmd.extend(["--icon-file", icon_dest])
        if shutil.which("linuxdeploy-plugin-qt"):
            cmd.extend(["--plugin", "qt"])
        cmd.extend(["--output", "appimage"])
        print(f"[qtbuild] Creating Linux AppImage: {appimage_path}...")
        run_command(cmd, cwd=releases_dir, env=env)
    else:
        apprun_path = os.path.join(appdir, "AppRun")
        with open(apprun_path, "w", encoding="utf-8") as f:
            f.write("#!/usr/bin/env bash\n")
            f.write('HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"\n')
            f.write(f'exec "$HERE/usr/bin/{meta["main_executable"]}" "$@"\n')
        os.chmod(apprun_path, 0o755)
        print(f"[qtbuild] Creating Linux AppImage: {appimage_path}...")
        env = os.environ.copy()
        env["APPIMAGE_EXTRACT_AND_RUN"] = "1"
        run_command([appimagetool, appdir, appimage_path], cwd=releases_dir, env=env)

    if os.path.exists(appimage_path):
        size_mb = os.path.getsize(appimage_path) / (1024 * 1024)
        print(f"[qtbuild] Created: {appimage_name} ({size_mb:.2f} MB)")


def cmd_package(args, meta, root_dir):
    """Package staged files into distribution archives (.tar.gz, .AppImage, .zip, NSIS .exe)."""
    preset = args.preset or detect_default_preset(args.target)
    is_windows = "win" in preset
    build_dir = os.path.join(root_dir, "build", preset)
    
    # 1. Build and Stage
    cmd_build(args, meta, root_dir)
    stage_dir = cmd_stage(args, meta, root_dir)

    releases_dir = os.path.join(root_dir, "releases")
    os.makedirs(releases_dir, exist_ok=True)

    app_name = meta["name"]
    version = meta["version"]

    # 2. Package Linux Tarball + AppImage
    if not is_windows:
        tar_name = f"{app_name}-v{version}-linux-x86_64.tar.gz"
        tar_path = os.path.join(releases_dir, tar_name)
        archive_root_name = f"{app_name}-v{version}-linux-x86_64"

        print(f"[qtbuild] Creating Linux archive: {tar_path}...")
        with tarfile.open(tar_path, "w:gz") as tar:
            tar.add(stage_dir, arcname=archive_root_name)
        size_mb = os.path.getsize(tar_path) / (1024 * 1024)
        print(f"[qtbuild] Created: {tar_name} ({size_mb:.2f} MB)")

        package_appimage(meta, root_dir, build_dir, stage_dir, releases_dir)

    # 3. Package Windows Zip + Portable Zip + NSIS Installer
    else:
        # Standard Zip
        zip_name = f"{app_name}-v{version}-windows-x64.zip"
        zip_path = os.path.join(releases_dir, zip_name)
        print(f"[qtbuild] Creating Windows ZIP: {zip_path}...")
        with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
            for root, _, files in os.walk(stage_dir):
                for f in files:
                    full_p = os.path.join(root, f)
                    rel_p = os.path.relpath(full_p, stage_dir)
                    zf.write(full_p, arcname=rel_p)
        size_mb = os.path.getsize(zip_path) / (1024 * 1024)
        print(f"[qtbuild] Created: {zip_name} ({size_mb:.2f} MB)")

        # Portable USB Zip (includes 'portable' marker file at root)
        portable_zip_name = f"{app_name}-v{version}-windows-x64-portable.zip"
        portable_zip_path = os.path.join(releases_dir, portable_zip_name)
        print(f"[qtbuild] Creating Windows Portable USB ZIP: {portable_zip_path}...")
        with zipfile.ZipFile(portable_zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
            for root, _, files in os.walk(stage_dir):
                for f in files:
                    full_p = os.path.join(root, f)
                    rel_p = os.path.relpath(full_p, stage_dir)
                    zf.write(full_p, arcname=rel_p)
            zf.writestr("portable", "NiceTerm Portable Mode\n")
        p_size_mb = os.path.getsize(portable_zip_path) / (1024 * 1024)
        print(f"[qtbuild] Created: {portable_zip_name} ({p_size_mb:.2f} MB)")

        # NSIS Installer
        makensis = shutil.which("makensis")
        if makensis:
            nsi_substitutions = {
                "QTAPP_NAME": app_name,
                "QTAPP_VERSION": version,
                "QTAPP_PUBLISHER": meta["publisher"],
                "QTAPP_MAIN_EXE": f"{meta['main_executable']}.exe",
                "QTAPP_DIST_DIR": stage_dir.replace("\\", "/"),
                "QTAPP_ICO_PATH": os.path.join(root_dir, "resources", f"{meta['id']}.ico").replace("\\", "/")
            }
            nsi_script = os.path.join(root_dir, "build", f"installer-{preset}.nsi")
            render_template(os.path.join(TEMPLATES_DIR, "installer.nsi.in"), nsi_substitutions, nsi_script)

            print(f"[qtbuild] Compiling NSIS Installer: {app_name}-Setup-{version}.exe...")
            nsis_cmd = [makensis, f"-DPRODUCT_VERSION={version}", nsi_script]
            run_command(nsis_cmd, cwd=releases_dir)
            installer_name = f"{app_name}-Setup-{version}.exe"
            installer_path = os.path.join(releases_dir, installer_name)
            nsi_dir_installer = os.path.join(os.path.dirname(nsi_script), installer_name)
            if not os.path.exists(installer_path) and os.path.exists(nsi_dir_installer):
                shutil.move(nsi_dir_installer, installer_path)
            if os.path.exists(installer_path):
                ins_size = os.path.getsize(installer_path) / (1024 * 1024)
                print(f"[qtbuild] Created: {os.path.basename(installer_path)} ({ins_size:.2f} MB)")
        else:
            print("[qtbuild] Notice: makensis not found. Skipping NSIS installer generation.")

def cmd_release(args, meta, root_dir):
    """Package targets and generate SHA256SUMS.txt."""
    releases_dir = os.path.join(root_dir, "releases")
    os.makedirs(releases_dir, exist_ok=True)

    if args.target == "all":
        targets = ["linux", "windows-cross"] if platform.system().lower() == "linux" else ["windows-msvc"]
        for t in targets:
            t_args = argparse.Namespace(**vars(args))
            t_args.target = t
            t_args.preset = None
            cmd_package(t_args, meta, root_dir)
    elif not args.target and not args.preset and platform.system().lower() == "linux":
        cmd_package(args, meta, root_dir)
        if shutil.which("x86_64-w64-mingw32-gcc"):
            win_args = argparse.Namespace(**vars(args))
            win_args.target = "windows-cross"
            win_args.preset = None
            cmd_package(win_args, meta, root_dir)
    else:
        cmd_package(args, meta, root_dir)

    print("[qtbuild] Generating releases/SHA256SUMS.txt...")
    sums = []
    for fname in sorted(os.listdir(releases_dir)):
        if fname == "SHA256SUMS.txt":
            continue
        full_p = os.path.join(releases_dir, fname)
        if os.path.isfile(full_p):
            hasher = hashlib.sha256()
            with open(full_p, "rb") as f:
                while chunk := f.read(65536):
                    hasher.update(chunk)
            sums.append(f"{hasher.hexdigest()}  {fname}")

    sums_path = os.path.join(releases_dir, "SHA256SUMS.txt")
    with open(sums_path, "w", encoding="utf-8") as f:
        f.write("\n".join(sums) + "\n")

    print("=== Release Artifacts Generated ===")
    for s in sums:
        print(f"  {s}")

# ------------------------------------------------------------------------------
# Entrypoint
# ------------------------------------------------------------------------------

def main():
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--root", default=os.getcwd(), help="Project root directory")
    common.add_argument("--preset", help="CMake preset to use")
    common.add_argument("--target", choices=["linux", "windows-cross", "windows-mingw", "windows-msvc", "all"], help="Target platform")

    parser = argparse.ArgumentParser(description="qt-buildkit unified build CLI", parents=[common])
    subparsers = parser.add_subparsers(dest="command", required=True)
    
    # Subcommands
    subparsers.add_parser("check", help="Check build tools and compiler environment", parents=[common])
    
    p_conf = subparsers.add_parser("configure", help="Configure CMake project", parents=[common])
    p_conf.add_argument("cmake_args", nargs="*", help="Extra arguments passed to CMake")
    
    subparsers.add_parser("build", help="Build project using CMake preset", parents=[common])
    subparsers.add_parser("test", help="Run CTest suite using CMake preset", parents=[common])
    subparsers.add_parser("stage", help="Install into staging distribution folder", parents=[common])
    subparsers.add_parser("package", help="Create final distribution packages", parents=[common])
    subparsers.add_parser("release", help="Package and generate SHA256 checksums", parents=[common])

    args = parser.parse_args()
    root_dir = os.path.abspath(args.root)
    meta = load_qtapp_metadata(root_dir)

    commands = {
        "check": cmd_check,
        "configure": cmd_configure,
        "build": cmd_build,
        "test": cmd_test,
        "stage": cmd_stage,
        "package": cmd_package,
        "release": cmd_release
    }

    commands[args.command](args, meta, root_dir)

if __name__ == "__main__":
    main()
