#!/bin/sh
# SPDX-License-Identifier: MIT
# Runs inside a clean container, with the package in /pkg: installs it and
# converts a document, which needs the fonts and resources in their place.
#   smoke-test.sh <deb|rpm|arch|appimage>
set -eu
case $1 in
    deb | appimage)
        export DEBIAN_FRONTEND=noninteractive
        apt-get update -qq
        if [ "$1" = deb ]; then
            apt-get install -y -qq --no-install-recommends /pkg/*.deb >/dev/null
        else
            # What an AppImage takes from the system, present on any desktop.
            apt-get install -y -qq libexpat1 libfreetype6 libfontconfig1 libcom-err2 >/dev/null
        fi
        ;;
    rpm) dnf install -y -q /pkg/*.rpm >/dev/null ;;
    arch)
        pacman -Syu --noconfirm >/dev/null
        pacman -U --noconfirm /pkg/*.pkg.tar.zst >/dev/null
        ;;
esac

cd /tmp
if [ "$1" = appimage ]; then
    cp /pkg/*.AppImage ./vellum
    chmod +x ./vellum
    export APPIMAGE_EXTRACT_AND_RUN=1
    vellum=./vellum
else
    vellum=vellum
fi
printf '# Title\n\nText, *emphasis* and $x^2$.\n\n```dot\ndigraph { a -> b }\n```\n' >a.md
$vellum --export a.pdf a.md
$vellum --export a.html a.md
test -s a.pdf
test -s a.html
echo "smoke test passed"
