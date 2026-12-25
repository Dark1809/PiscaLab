#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# Icon in the menu and on the desktop for who compiles the code ("make"
# creates them, "make sem-atalho" takes them away):
#   atalho.sh criar <program>  |  atalho.sh remover
# The folder of the project may have spaces and accents. The desktop icon is
# only created the first time, so it does not come back if the person deletes it.
set -eu

here=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
menu=${XDG_DATA_HOME:-$HOME/.local/share}/applications/piscalab-codigo.desktop
desktop=$(xdg-user-dir DESKTOP 2>/dev/null) || desktop=
case $desktop in "$HOME" | "$HOME/") desktop= ;; esac # no desktop folder
icon=${desktop:+$desktop/piscalab-codigo.desktop}

if [ "$1" = remover ]; then
    rm -f "$menu"
    [ -z "$icon" ] || rm -f "$icon"
    echo "Atalhos do PiscaLab removidos."
    exit 0
fi

# Nothing to do without a screen (servers, automatic builds) or as root.
[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && [ "$(id -u)" != 0 ] || exit 0

program=$(CDPATH='' cd -- "$(dirname -- "$2")" && pwd)/$(basename -- "$2")
# The two layers of quoting of the "Exec" key of the desktop entry format.
quoted=$(printf '%s' "$program" | sed -e 's/[\\"$`]/\\&/g' -e 's/\\/\\\\/g' -e 's/%/%%/g')
plain() { printf '%s' "$1" | sed 's/\\/\\\\/g'; }
name=PiscaLab
[ ! -e /usr/share/applications/piscalab.desktop ] || name="PiscaLab (código)"

new=$(mktemp)
trap 'rm -f "$new"' EXIT
sed -e '/^Name=/d' -e '/^Exec=/d' -e '/^Icon=/d' "$here/deb/piscalab.desktop" >"$new"
{
    echo "Name=$name"
    echo "Exec=\"$quoted\" %f"
    echo "TryExec=$(plain "$program")" # no icon in the menu if the build is gone
    echo "Icon=$(plain "$here")/data/marca/piscalab.svg"
} >>"$new"

[ -e "$menu" ] && first=no || first=yes
if ! cmp -s "$new" "$menu"; then
    mkdir -p "$(dirname "$menu")"
    install -m 644 "$new" "$menu"
fi
if [ -n "$icon" ] && [ -d "$desktop" ] && { [ "$first" = yes ] || [ -e "$icon" ]; } && ! cmp -s "$new" "$icon"; then
    install -m 755 "$new" "$icon"
    # GNOME only opens desktop icons marked as trusted.
    gio set "$icon" metadata::trusted true >/dev/null 2>&1 || true
    # XFCE asks to "mark as executable" unless it finds the sum of the file.
    sum=$(sha256sum "$icon")
    gio set "$icon" metadata::xfce-exe-checksum "${sum%% *}" >/dev/null 2>&1 || true
fi
where="no menu do sistema"
[ -n "$icon" ] && [ -e "$icon" ] && where="$where e na area de trabalho"
echo "Icone do $name: $where"
