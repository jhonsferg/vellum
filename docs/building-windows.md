# Building and installing vellum on Windows

For Linux, see [building.md](building.md). The pictures below are of vellum running on Windows.

![vellum on Windows](images/windows/window.png)

## What has been tried

Built and tested on Windows 11 with a laptop that has two GPUs (AMD and NVIDIA). **Not tried
yet:** Windows 10, uninstalling, installing for a clean user, the Vulkan validation layers,
and a machine without the tools already on it (in particular, the `winget` commands below).

## Tools

| Tool | Version used | `winget` package |
|---|---|---|
| Visual Studio with "Desktop development with C++" | 2026 (18.13) | see below |
| LLVM (`clang-cl`), in `C:\Program Files\LLVM` | 23.1.7 | `LLVM.LLVM` |
| CMake (3.24 or later) | 4.5.2 | `Kitware.CMake` |
| Ninja | 1.13.2 | `Ninja-build.Ninja` |
| Python 3 | 3.15 | `Python.Python.3.12` |
| Git (it also brings `patch.exe`) | 2.55 | `Git.Git` |
| win_flex_bison (`win_bison`, `win_flex` on `PATH`) | 2.5.25 | `WinFlexBison.win_flex_bison` |
| vcpkg | December 2026 | cloned, see below |
| NSIS, only to make the installer | 3.13 | `NSIS.NSIS` |

To run vellum you also need the Vulkan driver of your GPU vendor. The Vulkan SDK
(`KhronosGroup.VulkanSDK`) is only needed for the validation layers.

Keep about 20 GB of disk free: Skia alone takes 10 GB.

### Installing them

The script reports what is missing, and installs nothing unless told to:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\windows\bootstrap.ps1 -CheckOnly
powershell -ExecutionPolicy Bypass -File scripts\windows\bootstrap.ps1 -InstallTools
```

`-InstallTools` uses `winget` and clones vcpkg into `%USERPROFILE%\vcpkg`; for Visual Studio it
asks for the 2022 Build Tools. It does not install NSIS. By hand, the equivalent is one
`winget install --exact --id <package>` per row, and for vcpkg:

```powershell
git clone https://github.com/microsoft/vcpkg.git $env:USERPROFILE\vcpkg
& $env:USERPROFILE\vcpkg\bootstrap-vcpkg.bat -disableMetrics
```

The tools installed by hand here were downloaded from their own sites. Ninja and
win_flex_bison are zip files: add their folders to `PATH`.

## Get the source

Use a short path, because Skia's tree is deep, and do not enable `core.autocrlf`:

```powershell
git clone --recurse-submodules git@github.com:jhonsferg/vellum.git C:\dev\vellum
cd C:\dev\vellum
```

The repository is private: authenticate first.

## Build and test

One command does everything: it loads the Visual Studio environment, builds Skia the first time
(which takes a long while), then configures, builds, runs the tests and the application scripts.

```powershell
powershell -ExecutionPolicy Bypass -File scripts\windows\bootstrap.ps1
```

By hand, from an "x64 Native Tools Command Prompt", with `VCPKG_ROOT` pointing at vcpkg:

```bat
python scripts/skia/fetch_skia.py
python scripts/skia/build_skia.py --config release
cmake --preset windows-dev -DPATCH_PROGRAM="C:/Program Files/Git/usr/bin/patch.exe"
cmake --build --preset windows-dev
ctest --preset windows-dev
python .claude/testing/run_app_scripts.py --exe build/windows-dev/src/app/vellum.exe
```

The program is `build\windows-dev\src\app\vellum.exe`. `windows-dev` has the tests and the
scripting commands; it is optimised with debug information, because a plain `Debug` build does
not link against Skia.

## Make the installer

```bat
cmake --preset windows-release -DPATCH_PROGRAM="C:/Program Files/Git/usr/bin/patch.exe"
cmake --build --preset windows-release
cd build\windows-release
cpack -B paquete
```

`build\windows-release\paquete\` then holds `vellum-<version>-windows-x64.exe` (the installer)
and `.zip` (portable). Both carry the fonts, dictionaries, licences and the Visual C++ runtime.

## Install and uninstall

There are no published binaries yet: make the installer as above. Installing has been tried on
the development machine (files, Start menu and registry entries checked); **uninstalling has not**.

- Run `vellum-<version>-windows-x64.exe`. It installs for all users, so it asks for
  administrator rights, and it adds Start menu shortcuts.

| | |
|---|---|
| ![Welcome page](images/windows/installer-welcome.png) | ![Licence page](images/windows/installer-license.png) |
| ![Folder page](images/windows/installer-folder.png) | ![Last page](images/windows/installer-finish.png) |

- For `.md`, `.markdown`, `.mdown` and `.mkd` files it adds **Open with Vellum** ("Abrir con
  Vellum" on a Spanish system) to the context menu, and vellum to the **Open with** list. It
  does not change your default program.
- On Windows 11 the context menu entry is under **Show more options** (or `Shift` + right
  click).
- Uninstall from **Settings → Apps → Installed apps**. Installing a new version offers to
  uninstall the old one first.

The portable zip needs no installation: unpack it and run `vellum.exe`. It adds nothing to the
context menu.

Settings are kept in `%APPDATA%\vellum` and the cache in `%LOCALAPPDATA%\vellum`; uninstalling
leaves them.

The open dialog is vellum's own; going up from the root of a drive lists the drives:

![The drives in the open dialog](images/windows/drives.png)

## Screenshots

```powershell
pwsh -File scripts\windows\screenshots.ps1
```

It takes the pictures of `docs\images\windows\` from a `windows-dev` build, through a temporary
drive so that no user name shows. Look at each one before committing.

## Common problems

| Symptom | Cause and fix |
|---|---|
| Skia takes the wrong Visual Studio | `build_skia.py` reads `VCINSTALLDIR`: run it from the Native Tools prompt, or use `bootstrap.ps1` |
| `cl` or the Windows headers are not found | Ask `vswhere` for `-requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64`: other products, such as SQL Server Management Studio, also count as "Visual Studio" |
| Configuring asks for `patch` | Pass `-DPATCH_PROGRAM` as above |
| Graphviz fails to build | Check `win_bison` and `win_flex` are on `PATH`; `-DVELLUM_GRAPHVIZ=off` leaves it out |
| CMake configures but Skia libraries are missing | Build Skia before configuring |
| Every test with an accent in its name fails without running | CMake read the names with another code page: `chcp 65001`, delete the test programs and build again |
| A plain `Debug` build does not link | Use the `windows-dev` preset |
| vellum does not start: GPU context error | Install or update the Vulkan driver of your GPU |
