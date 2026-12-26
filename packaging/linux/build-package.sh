#!/bin/bash
# SPDX-License-Identifier: MIT
# Builds one Linux package inside a container of its distribution, as root:
#
#   docker run --rm -v "$PWD":/src:ro -v "$PWD/dist":/out <image> \
#       /src/packaging/linux/build-package.sh <deb|rpm|arch|appimage> <label>
#
# <label> names the system in the file name (debian13, ubuntu26.04, fedora45).
# VELLUM_VERSION sets the version; without it, the latest v* tag.
# The AppImage is built on the oldest system supported, with its own SDL3.
set -euo pipefail

kind=$1
label=${2:-}
work=/work
export CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}

apt_common=(build-essential cmake ninja-build git python3 pkg-config curl ca-certificates
    libvulkan-dev libcurl4-openssl-dev libfontconfig-dev libfreetype-dev libexpat1-dev
    libjpeg-dev libwebp-dev bison flex patch file)

case $kind in
    deb | appimage)
        export DEBIAN_FRONTEND=noninteractive
        apt-get update -qq
        if [ "$kind" = deb ]; then
            apt-get install -y -qq --no-install-recommends "${apt_common[@]}" libsdl3-dev dpkg-dev
        else
            # What SDL3 needs to open windows on X11 and Wayland, with input methods.
            apt-get install -y -qq --no-install-recommends "${apt_common[@]}" libx11-dev \
                libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev \
                libxtst-dev libxkbcommon-dev libdrm-dev libgbm-dev libegl1-mesa-dev \
                libdbus-1-dev libibus-1.0-dev libudev-dev libwayland-dev wayland-protocols \
                libdecor-0-dev
        fi
        ;;
    rpm)
        dnf install -y -q gcc gcc-c++ cmake ninja-build git python3 pkgconf curl which \
            vulkan-loader-devel vulkan-headers libcurl-devel fontconfig-devel freetype-devel \
            expat-devel libjpeg-turbo-devel libwebp-devel bison flex patch SDL3-devel rpm-build
        ;;
    arch)
        pacman -Syu --noconfirm --needed base-devel cmake ninja git python sdl3 \
            vulkan-headers vulkan-icd-loader curl fontconfig freetype2 expat \
            libjpeg-turbo libwebp bison flex patch
        ;;
    *)
        echo "usage: build-package.sh <deb|rpm|arch|appimage> <label>" >&2
        exit 2
        ;;
esac

# A writable copy without build products; the source mount stays untouched.
mkdir -p "$work" /out
tar -C /src --exclude=./build --exclude=./dist --exclude=./.claude --exclude=./third_party/skia/out -cf - . |
    tar -C "$work" --no-same-owner -xf -
git config --system --add safe.directory '*'
cd "$work"

if [ "$kind" = arch ]; then
    useradd -m builder
    chown -R builder "$work"
    (cd packaging/arch && runuser -u builder -- env VELLUM_VERSION="${VELLUM_VERSION:-}" \
        makepkg -d --noconfirm)
    for package in packaging/arch/vellum-*-x86_64.pkg.tar.zst; do
        name=$(basename "$package" -x86_64.pkg.tar.zst)
        cp "$package" "/out/${name%-*}-arch-x86_64.pkg.tar.zst"
    done
else
    if [ "$kind" = appimage ]; then
        sdl=3.4.22
        curl -fsSL -o /tmp/sdl.tar.gz \
            "https://github.com/libsdl-org/SDL/releases/download/release-$sdl/SDL3-$sdl.tar.gz"
        echo "60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427  /tmp/sdl.tar.gz" |
            sha256sum -c -
        tar -C /tmp -xzf /tmp/sdl.tar.gz
        cmake -S "/tmp/SDL3-$sdl" -B /tmp/sdl-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DSDL_AUDIO=OFF -DSDL_TESTS=OFF
        cmake --build /tmp/sdl-build
        cmake --install /tmp/sdl-build --prefix /usr/local
        ldconfig
    fi

    options=(-DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DSKIA_CONFIG=release
        -DVELLUM_BUILD_TESTS=OFF)
    if [ -n "${VELLUM_VERSION:-}" ]; then options+=(-DVELLUM_VERSION="$VELLUM_VERSION"); fi
    cmake -S . -B build/package -G Ninja "${options[@]}"
    cmake --build build/package
    version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' build/package/CMakeCache.txt)

    case $kind in
        deb)
            (cd build/package && cpack -G DEB -D CPACK_PACKAGE_FILE_NAME="vellum-$version-$label-amd64")
            cp build/package/*.deb /out/
            ;;
        rpm)
            (cd build/package && cpack -G RPM -D CPACK_PACKAGE_FILE_NAME="vellum-$version-$label-x86_64")
            cp build/package/*.rpm /out/
            ;;
        appimage)
            DESTDIR=/tmp/AppDir cmake --install build/package --component vellum
            tools=https://github.com
            curl -fsSL -o /tmp/linuxdeploy \
                "$tools/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage"
            curl -fsSL -o /tmp/runtime \
                "$tools/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
            sha256sum -c - <<SUMS
c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d  /tmp/linuxdeploy
2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d  /tmp/runtime
SUMS
            chmod +x /tmp/linuxdeploy
            # No FUSE in a container: the tool unpacks itself instead.
            APPIMAGE_EXTRACT_AND_RUN=1 LDAI_RUNTIME_FILE=/tmp/runtime \
                LDAI_OUTPUT="/out/vellum-$version-x86_64.AppImage" \
                /tmp/linuxdeploy --appdir /tmp/AppDir \
                --desktop-file /tmp/AppDir/usr/share/applications/vellum.desktop \
                --icon-file /tmp/AppDir/usr/share/icons/hicolor/scalable/apps/vellum.svg \
                --output appimage
            ;;
    esac
fi

if [ -n "${OUT_OWNER:-}" ]; then chown -R "$OUT_OWNER" /out; fi
ls -l /out
