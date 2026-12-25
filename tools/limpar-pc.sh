#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# limpar-pc.sh [--ver] <packages of "make deps">: takes away what compiling
# PiscaLab left on this computer, to try PiscaLab.deb as a new user would.
#   --ver   only shows what would go
# Nothing is touched before the person confirms. Kept: the code, the saved
# circuits, the user's library and settings, and every package that was
# there before "make deps" or that another program needs.
set -eu
cd "$(dirname -- "$0")/.."
export LC_ALL=C

only_show=no
if [ "${1:-}" = --ver ]; then only_show=yes; shift; fi
deps=$*
# Common tools: installed on their own, they may be for other projects.
common=" build-essential cmake pkg-config git ninja-build python3-venv flex bison fonts-noto-cjk "

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# --- Packages: the log of apt tells what each "make deps" really added -------
logs() {
    for f in /var/log/apt/history.log.*.gz; do [ ! -r "$f" ] || zcat "$f"; echo; done
    [ ! -r /var/log/apt/history.log ] || cat /var/log/apt/history.log
}
: >"$tmp/remove"
if command -v apt-get >/dev/null && command -v dpkg-query >/dev/null; then
    logs | awk -v deps="$deps" -v common="$common" -v arch="$(dpkg --print-architecture)" '
        BEGIN { n = split(deps, d, " "); for (i = 1; i <= n; i++) ours[d[i]] = 1 }
        /^Start-Date:/ { mine = 0 }
        /^Commandline:/ {
            # Only installs that asked for nothing but our packages.
            seen = 0; special = 0; other = 0
            for (i = 2; i <= NF; i++) {
                if ($i == "install") { seen = 1; continue }
                if (!seen || $i ~ /^-/) continue
                if (!($i in ours)) other = 1
                else if (index(common, " " $i " ") == 0) special = 1
            }
            mine = special && !other
        }
        /^Install:/ && mine {
            sub(/^Install: /, "")
            gsub(/ \([^)]*\)/, "")
            m = split($0, p, ", ")
            for (i = 1; i <= m; i++) { sub(":" arch "$", "", p[i]); print p[i] }
        }' | sort -u >"$tmp/added"
    dpkg-query -W -f='${db:Status-Status} ${Package}\n${db:Status-Status} ${binary:Package}\n' |
        sed -n 's/^installed //p' | sort -u >"$tmp/installed"
    comm -12 "$tmp/added" "$tmp/installed" >"$tmp/candidates"

    # Ask apt, on a copy of its notes, what nobody would need any more.
    if [ -s "$tmp/candidates" ]; then
        state=/var/lib/apt/extended_states
        if [ -r "$state" ]; then cp "$state" "$tmp/state"; else : >"$tmp/state"; fi
        xargs apt-mark -o Dir::State::extended_states="$tmp/state" auto <"$tmp/candidates" >/dev/null
        apt-get -s -o Dir::State::extended_states="$tmp/state" autoremove |
            awk '$1 == "Remv" { print $2 }' | sort -u >"$tmp/unneeded"
        comm -12 "$tmp/candidates" "$tmp/unneeded" >"$tmp/remove"
    fi
fi

# --- Files -------------------------------------------------------------------
cache=${XDG_CACHE_HOME:-$HOME/.cache}/simcircuito
manifest=build/install_manifest.txt # only exists after "make install"
echo "Isto sai do computador:"
echo
for d in build build-ci build-esp32 "$cache"; do
    [ ! -d "$d" ] || echo "  pasta   $d ($(du -sh "$d" 2>/dev/null | cut -f1))"
done
echo "  icones  do programa compilado (menu e area de trabalho)"
[ ! -f "$manifest" ] || echo "  copia   instalada em /usr/local pelo make install"
if [ -s "$tmp/remove" ]; then
    echo "  pacotes $(wc -l <"$tmp/remove"), que entraram por causa do PiscaLab:"
    tr '\n' ' ' <"$tmp/remove" | fold -s -w 72 | sed 's/^/          /'
    echo
else
    echo "  pacotes nenhum (nao achei no registro do apt pacotes que so o PiscaLab usa)"
fi
echo
echo "Isto fica: o codigo, seus circuitos, sua biblioteca e suas configuracoes."
echo
[ "$only_show" = no ] || exit 0

printf 'Apagar tudo isso? Digite sim para continuar: '
read -r answer || answer=
case $answer in
[Ss][Ii][Mm]) ;;
*)
    echo "Nada foi apagado."
    exit 0
    ;;
esac

# The packages go first: if the password fails, everything is still there.
if [ -s "$tmp/remove" ]; then
    # shellcheck disable=SC2046
    sudo apt-get remove -y $(cat "$tmp/remove") || {
        echo "Nao consegui remover os pacotes; nada mais foi apagado."
        exit 1
    }
fi
if [ -f "$manifest" ]; then
    grep '^/usr/local/' "$manifest" | tr '\n' '\0' | sudo xargs -0 rm -f --
fi
sh tools/atalho.sh remover
rm -rf build build-ci build-esp32 "$cache"

echo
echo "Pronto. Agora de dois cliques no PiscaLab.deb para instalar."
for f in /usr/local/bin/simcircuito "$HOME/.local/bin/simcircuito"; do
    [ ! -e "$f" ] || echo "Atencao: ainda ha outra copia do programa em $f"
done
