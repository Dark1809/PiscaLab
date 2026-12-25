#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# Opens the simulator that lives in the Docker image. Installed as
# ~/.local/bin/<APP_ID> by the installer (docs/docker.md).
set -u
#@APP_CONF@

say() { # to the terminal and, when opened from the menu, in a window
    echo "$1" >&2
    [ -t 2 ] && return
    if command -v zenity >/dev/null; then zenity --error --title="$APP_NAME" --no-markup --text="$1" 2>/dev/null
    elif command -v kdialog >/dev/null; then kdialog --title "$APP_NAME" --error "$1"
    elif command -v notify-send >/dev/null; then notify-send "$APP_NAME" "$1"
    fi
}

command -v docker >/dev/null || {
    say "O Docker não está instalado. Rode o instalador do $APP_NAME de novo."
    exit 1
}

if ! problem=$(docker info 2>&1 >/dev/null); then
    # The permission given by the installer only reaches new logins; "sg"
    # uses it right away.
    if [ -z "${SIMC_SG:-}" ] && command -v sg >/dev/null && id -nG "$(id -un)" | grep -qw docker; then
        export SIMC_SG=1
        exec sg docker -c "exec bash $(printf '%q ' "$(readlink -f "$0")" "$@")"
    fi
    case $problem in
    *"permission denied"*) say "Seu usuário não tem permissão para usar o Docker. Rode: sudo usermod -aG docker $(id -un)  e depois saia da sessão e entre de novo." ;;
    *) say "O Docker está instalado, mas não está rodando. Rode: sudo systemctl enable --now docker" ;;
    esac
    exit 1
fi

if [ "${1:-}" = --desinstalar ]; then
    if docker image inspect "$APP_ID:latest" >/dev/null 2>&1 && ! docker image rm "$APP_ID:latest" >/dev/null; then
        echo "Não consegui remover. Feche o $APP_NAME e tente de novo."
        exit 1
    fi
    rm -f "$HOME/.local/share/applications/$APP_ID.desktop" "$HOME/.local/bin/$APP_ID" \
        "$HOME/.local/share/icons/hicolor/scalable/apps/$APP_ID.svg"
    echo "$APP_NAME removido. Seus circuitos e a sua biblioteca (~/.local/share/$APP_ID) continuam no lugar."
    exit
fi

docker image inspect "$APP_ID:latest" >/dev/null 2>&1 || {
    say "A imagem do $APP_NAME não está no Docker. Rode o instalador de novo."
    exit 1
}
[ -n "${DISPLAY:-}" ] || {
    say "Não encontrei a tela (variável DISPLAY vazia). Abra pelo menu, dentro da sessão gráfica."
    exit 1
}

# Runs as the user, without network and without extra powers. It sees the
# home folder and the other disks at their usual paths, so circuits,
# datasheets and the user's library work as in a normal application.
uid=$(id -u)
gid=$(id -g "$(id -un)") # not the current group: under "sg" it is "docker"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# ngspice crashes when the user has no entry in /etc/passwd.
printf 'root:x:0:0:root:/root:/bin/sh\n%s:x:%s:%s::%s:/bin/sh\n' "$(id -un)" "$uid" "$gid" "$HOME" >"$work/passwd"
chmod 755 "$work"
chmod 644 "$work/passwd"

args=(--rm --init --network none --cap-drop ALL --security-opt no-new-privileges
    --user "$uid:$gid" -v "$work/passwd:/etc/passwd:ro" --hostname "$(uname -n)"
    --tmpfs "/run/simulador:mode=0700,uid=$uid,gid=$gid" -e XDG_RUNTIME_DIR=/run/simulador
    -e DISPLAY="$DISPLAY" -v /tmp/.X11-unix:/tmp/.X11-unix:ro
    -e HOME="$HOME" -v "$HOME:$HOME")
for disk in /media /mnt /run/media; do
    [ -d "$disk" ] || continue
    # "rslave" also shows a disk plugged in later; few systems do not allow it.
    case $(findmnt -no PROPAGATION -T "$disk" 2>/dev/null) in
    *shared* | *slave*) args+=(-v "$disk:$disk:rslave") ;;
    *) args+=(-v "$disk:$disk") ;;
    esac
done
xauth=${XAUTHORITY:-$HOME/.Xauthority}
[ -f "$xauth" ] && args+=(-e XAUTHORITY=/tmp/.xauthority -v "$xauth:/tmp/.xauthority:ro")
case ${LC_ALL:-${LC_MESSAGES:-${LANG:-}}} in # the languages of the interface
en*) args+=(-e LANG=en_US.UTF-8) ;;
zh*) args+=(-e LANG=zh_TW.UTF-8) ;;
esac
[ -f /etc/localtime ] && args+=(-v /etc/localtime:/etc/localtime:ro)
for v in XDG_DATA_HOME XDG_CONFIG_HOME QT_SCALE_FACTOR; do
    [ -n "${!v:-}" ] && args+=(-e "$v")
done
case $PWD/ in "$HOME"/* | /media/* | /mnt/* | /run/media/*) args+=(-w "$PWD") ;; *) args+=(-w "$HOME") ;; esac

error=$work/error
docker run "${args[@]}" "$APP_ID:latest" "$@" 2> >(tee "$error" >&2)
code=$?
if [ $code -ne 0 ]; then
    sleep 0.2 # tee may still be writing
    say "O $APP_NAME fechou com erro (código $code). $(tail -n 3 "$error")"
fi
exit $code
