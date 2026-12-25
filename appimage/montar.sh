#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# Turns the installed files into one file that runs on any Linux:
#   montar.sh <installed files> <AppImage runtime> <output folder>
# Runs inside appimage/Dockerfile ("make appimage").
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
app=$1
runtime=$2
out=$3
system=/usr/lib/x86_64-linux-gnu
qt=/usr/local
lib=$app/usr/lib
mkdir -p "$lib" "$out"

# Plugins of Qt: the window (X11, which Wayland desktops also show), pictures
# and secure connections. qt.conf tells Qt where they are.
for p in platforms/libqxcb.so platforms/libqoffscreen.so imageformats/libqjpeg.so \
    imageformats/libqgif.so tls/libqopensslbackend.so platforminputcontexts/libcomposeplatforminputcontextplugin.so \
    platforminputcontexts/libibusplatforminputcontextplugin.so platformthemes/libqxdgdesktopportal.so; do
    install -D -m 755 "$qt/plugins/$p" "$app/usr/plugins/$p"
done
mkdir -p "$app/usr/translations"
cp "$qt"/translations/qtbase_*.qm "$app/usr/translations/"
printf '[Paths]\nPrefix = ..\nPlugins = plugins\nTranslations = translations\n' >"$app/usr/bin/qt.conf"

# ngspice: its digital models and a start-up file without fixed paths.
models=$lib/simcircuito/ngspice
mkdir -p "$models/scripts"
cp /usr/local/lib/ngspice/*.cm "$models/"
sed -e '/codemodel/d' -e '/^ *osdi /d' /usr/local/share/ngspice/scripts/spinit >"$models/scripts/spinit"

# Every library they use goes along, except the C library, which has to be the
# one of the system (and is why this is built on an old one). libssl is opened
# by Qt when it needs it.
programs() { find "$app/usr/bin" "$app/usr/plugins" "$lib" -type f \( -perm -u+x -o -name '*.so*' -o -name '*.cm' \) ; }
cp -L "$system/libssl.so.3" "$system/libcrypto.so.3" "$lib/"
programs | while read -r f; do ldd "$f" 2>/dev/null || true; done >/tmp/ldd
if grep "not found" /tmp/ldd; then exit 1; fi
awk '$2 == "=>" && $3 ~ /^\// {print $3}' /tmp/ldd | sort -u | while read -r f; do
    case ${f##*/} in
    ld-linux* | libc.so.* | libm.so.* | libdl.so.* | libpthread.so.* | librt.so.* | libresolv.so.* | libutil.so.* | libanl.so.*) ;;
    *) [ -e "$lib/${f##*/}" ] || cp -L "$f" "$lib/" ;;
    esac
done
# They find each other by their place, without changing the environment: what
# the program opens (browser, PDF reader) uses the libraries of the system.
programs | while read -r f; do
    [ "$(head -c 4 "$f" | tail -c 3)" = ELF ] || continue
    patchelf --force-rpath --set-rpath "\$ORIGIN/$(realpath --relative-to="$(dirname "$f")" "$lib")" "$f"
done

# Licences of what goes along, and which package each library came from.
notes=$app/usr/share/doc/simcircuito/bibliotecas
mkdir -p "$notes"
for f in "$lib"/*.so*; do
    dpkg -S "*/${f##*/}" 2>/dev/null | head -n 1 | cut -d: -f1
done | sort -u | while read -r p; do
    [ ! -e "/usr/share/doc/$p/copyright" ] || cp -L "/usr/share/doc/$p/copyright" "$notes/$p.txt"
    dpkg-query -W -f '${Package} ${Version} (${source:Package} ${source:Version})\n' "$p" >>"$notes/PACOTES-UBUNTU-22.04.txt"
done
for p in ngspice poppler tomlplusplus qt6-base qt6-translations; do cp "/sources/$p/debian/copyright" "$notes/$p.txt"; done

install -m 755 "$here/AppRun" "$app/AppRun"
sed -e 's|^Exec=.*|Exec=simcircuito %f|' -e 's|^Icon=.*|Icon=piscalab|' "$here/../deb/piscalab.desktop" >"$app/piscalab.desktop"
install -D -m 644 "$app/piscalab.desktop" "$app/usr/share/applications/piscalab.desktop"
cp "$here/../data/marca/piscalab.svg" "$app/piscalab.svg"
ln -sf piscalab.svg "$app/.DirIcon"

mksquashfs "$app" /tmp/app.squashfs -root-owned -noappend -no-progress -comp zstd -Xcompression-level 19 >/dev/null
cat "$runtime" /tmp/app.squashfs >"$out/PiscaLab.AppImage"
chmod 755 "$out/PiscaLab.AppImage"
