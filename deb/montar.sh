#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# Turns the installed files into a .deb: montar.sh <installed files> <output>.
# Runs inside docker/Dockerfile ("make deb"), on the Ubuntu it is made for.
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
root=$1
out=$2
version=$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' "$here/../CMakeLists.txt")
# The date of the commit makes every package newer than the one before.
version=$version+$(TZ=UTC git -C "$here" log -1 --date=format-local:%Y%m%d.%H%M --format=%cd)

doc=$root/usr/share/doc/piscalab
mkdir -p "$doc" "$root/DEBIAN"
for old in "$root"/usr/share/doc/*; do # the name CMake gave to the folder
    [ "$old" = "$doc" ] || { mv "$old"/* "$doc/"; rmdir "$old"; }
done
rm -f "$doc/LICENSE" # the same text as /usr/share/common-licenses/GPL-3
install -m 644 "$here/copyright" "$doc/copyright"
install -D -m 644 "$here/piscalab.desktop" "$root/usr/share/applications/piscalab.desktop"
install -m 644 "$here/piscalab-desinstalar.desktop" "$root/usr/share/applications/"
install -D -m 755 "$here/desinstalar" "$root/usr/lib/simcircuito/desinstalar"
install -D -m 644 "$here/../data/marca/piscalab.svg" "$root/usr/share/icons/hicolor/scalable/apps/piscalab.svg"
install -m 755 "$here/postinst" "$here/prerm" "$root/DEBIAN/"

# The packages the programs are linked to, found by the distribution's tool.
work=$(mktemp -d)
mkdir "$work/debian"
printf 'Source: piscalab\n\nPackage: piscalab\nArchitecture: any\n' >"$work/debian/control"
libs=$(cd "$work" && dpkg-shlibdeps -O "$root/usr/bin/simcircuito" "$root"/usr/lib/simcircuito/qemu-esp32/qemu-system-* |
    sed -n 's/^shlibs:Depends=//p')
rm -rf "$work"

# ngspice: its digital models; qt6-qpa-plugins: the window itself;
# zenity and pkexec: the windows of the uninstaller; libssl3t64 and
# ca-certificates: Qt loads them to ask GitHub for new versions.
cat >"$root/DEBIAN/control" <<END
Package: piscalab
Version: $version
Architecture: amd64
Maintainer: The PiscaLab contributors <piscalab@localhost>
Installed-Size: $(du -sk --exclude=DEBIAN "$root" | cut -f1)
Depends: $libs, ngspice, qt6-qpa-plugins, qt6-translations-l10n, fonts-dejavu-core, zenity, pkexec, libssl3t64, ca-certificates
Recommends: fonts-wqy-zenhei | fonts-noto-cjk, xdg-user-dirs, libglib2.0-bin
Section: electronics
Priority: optional
Description: Simulador de circuitos eletrônicos e embarcados
 Monte circuitos com o mouse e veja funcionando: resistores, transistores,
 portas lógicas, motores, Arduino (ATmega328P e outros AVR), STM32 e ESP32,
 com osciloscópio, multímetro e analisador lógico. O mesmo circuito vira uma
 placa (PCB), com trilhas automáticas, vista em 3D e arquivos Gerber.
 .
 Programa livre, em português, inglês e mandarim.
END
mkdir -p "$out"
dpkg-deb --root-owner-group -Zxz --build "$root" "$out/PiscaLab.deb"
