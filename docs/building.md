# Building vellum

This page is for Linux. For Windows see [building-windows.md](building-windows.md).

## Tools and libraries (Linux)

| What | Why |
|---|---|
| CMake 3.24 or later, Ninja, Git, Python 3 | build system; Skia's scripts |
| GCC or Clang with C11 and C++20 | compiler |
| bison, flex, patch, expat | the Graphviz built with vellum |
| SDL3, libcurl, fontconfig, FreeType, libjpeg, libwebp | libraries |
| Vulkan loader and headers | drawing |

To **run** vellum you also need a Vulkan 1.2 driver: RADV or ANV (Mesa), or NVIDIA's.

### Arch Linux

```bash
sudo pacman -S --needed cmake ninja python git base-devel bison flex patch expat sdl3 curl \
  fontconfig freetype2 libjpeg-turbo libwebp vulkan-icd-loader vulkan-headers
```

### Debian 13 (trixie)

```bash
sudo apt install ca-certificates git cmake ninja-build python3 build-essential pkg-config \
  bison flex patch libexpat1-dev libsdl3-dev libcurl4-openssl-dev libfontconfig-dev \
  libfreetype-dev libjpeg-dev libwebp-dev libvulkan-dev
```

### Fedora 45

```bash
sudo dnf install git cmake ninja-build python3 gcc-c++ pkgconf-pkg-config bison flex patch \
  expat-devel SDL3-devel libcurl-devel fontconfig-devel freetype-devel libjpeg-turbo-devel \
  libwebp-devel vulkan-loader-devel vulkan-headers
```

Older releases without an SDL3 package (Debian 12, Ubuntu 24.04) need SDL3 built from source.

### What has been tried

| System | Compiler | Result (2026-12-25) |
|---|---|---|
| Arch Linux | GCC | builds, all tests pass, used day to day |
| Fedora 45, clean container | GCC 16.2 | builds from a fresh clone, all 149 tests pass |
| Debian 13, clean container | GCC 14.2 | builds from a fresh clone; the 2 reference image tests fail (below) |

In the containers vellum was built and tested, not opened or installed. Other distributions,
Ubuntu among them, have not been tried.

On Debian 13 the two `[golden]` tests find a few dozen pixels of difference in the smoothing of
thin strokes: the reference images were drawn on Arch. The pictures look the same.

The first build also downloads Skia, MicroTeX and Graphviz. Keep about 15 GB of disk free.

## Get the source

```bash
git clone --recurse-submodules git@github.com:jhonsferg/vellum.git
cd vellum
```

If you cloned without submodules:

```bash
git submodule update --init --recursive
```

## Configure and build

```bash
cmake --preset dev            # development build
cmake --build build/dev
```

Other presets: `dev-asan` (AddressSanitizer and UBSan) and `release`.

> The first build downloads and compiles Skia (`scripts/skia/`, pinned in
> `third_party/skia.version`). It takes a long while and about 10 GB of disk. Later builds are
> incremental.

### Options

| Option | Default | Effect |
|---|---|---|
| `VELLUM_GRAPHVIZ` | bundled | `system` uses the installed Graphviz; `off` leaves it out |
| `VELLUM_ENABLE_MATH` | `ON` | LaTeX formulas with MicroTeX |
| `VELLUM_ENABLE_SCRIPTING` | `OFF` | drive the application from a script, for tests and screenshots |
| `VELLUM_BUILD_TESTS` | `ON` | build the test suite |

`VELLUM_MATH_DIR` tells a binary run outside the build tree where the formula resources are.

Graphviz is downloaded at configure time, patched with
[`graphviz-leaks.patch`](../cmake/patches/graphviz-leaks.patch) (without it, `dot` leaks a few
KB per diagram) and linked statically. md4c is compiled from a patched copy that lets a table interrupt a
paragraph, as GitHub does ([`apply-md4c.cmake`](../cmake/patches/apply-md4c.cmake)).

## Install

On Arch Linux, as a package `pacman` can remove:

```bash
cd packaging/arch && makepkg -si
```

Elsewhere, `./install.sh` installs into `/usr/local`. Both install the executable, icon, menu
entry (which offers vellum for `.md` files), fonts, dictionaries and licences, and add
**Open with Vellum** to the file managers.

For that entry, some file managers need one more package:

| File manager | Arch | Debian | Fedora |
|---|---|---|---|
| Files (GNOME) | `nautilus-python` | `python3-nautilus` | `nautilus-python` |
| Caja (MATE) | `python-caja` | `python3-caja` | `python3-caja` |

Thunar (Xfce) keeps its menu per user: after installing a package run `vellum-thunar-action`
once, then `thunar -q`. See the [user guide](user-guide.md#from-the-file-manager-linux).

To make vellum the default Markdown viewer:

```bash
xdg-mime default vellum.desktop text/markdown
```

## Test

```bash
ctest --preset dev
```

The suite uses Catch2, one executable per module.

### Reference images

The `[golden]` tests draw fixed documents on the CPU and compare them with the PNGs in
`tests/golden/`. After an intended change of appearance, regenerate them and look at the result
before committing:

```bash
VELLUM_UPDATE_GOLDEN=1 build/dev/tests/vellum_test_images "[golden]"
```

A failing comparison keeps what was drawn in the temporary folder, under `vellum-golden/`.

## Other targets

```bash
cmake --build build/dev --target tidy    # clang-tidy over the whole tree
python3 scripts/format.py                # apply .clang-format (--check only verifies)
mkdir -p build && doxygen Doxyfile       # API reference in build/doxygen/
```

## Screenshots

The pictures in `docs/images/` are made from the documents in `docs/demo/` by a build with
`VELLUM_ENABLE_SCRIPTING=ON`:

```bash
python3 scripts/screenshots.py --exe build/script/src/app/vellum
```

`build/script` is a build made with `cmake -S . -B build/script -G Ninja
-DVELLUM_ENABLE_SCRIPTING=ON`. The script opens windows; on KDE they can be kept off the desktop
by running it inside `kwin_wayland --virtual`.

The status bar shows the folder of the documents; `--folder` chooses it (it must be empty).

## Continuous integration and releases

`ci.yml` builds and tests on Linux (Arch container) and Windows on pushes to `main`,
with Skia cached. A `v*` tag creates a **draft** release with the Windows
installer; publishing it is manual.
