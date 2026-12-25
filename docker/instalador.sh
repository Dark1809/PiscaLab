#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# Installer in a single file: this script followed by a tar with the image
# and the launcher. Written by docker/empacotar.sh; run with "bash <file>".
set -eu
#@APP_CONF@
PAYLOAD_LINE=@LINE@

ask() { local a; read -r -p "$1 [S/n] " a </dev/tty || a=n; case $a in [nN]*) return 1 ;; esac; }

if [ "$(id -u)" = 0 ]; then
    echo "Rode sem sudo: o $APP_NAME é instalado para o seu usuário. A senha só é pedida se precisar."
    exit 1
fi
[ "$(uname -m)" = x86_64 ] || { echo "Este pacote é só para computadores de 64 bits Intel ou AMD (x86_64)."; exit 1; }

echo "== Instalação do $APP_NAME =="
if ! command -v docker >/dev/null; then
    command -v apt-get >/dev/null || { echo "Instale o Docker pela sua distribuição e rode este arquivo de novo."; exit 1; }
    ask "O Docker não está instalado. Instalar agora (pede a sua senha)?" || { echo "Sem o Docker não dá para continuar."; exit 1; }
    sudo apt-get update
    sudo apt-get install -y docker.io
    sudo systemctl enable --now docker 2>/dev/null || true
fi

DOCKER=(docker)
if ! docker info >/dev/null 2>&1; then
    DOCKER=(sudo docker)
    "${DOCKER[@]}" info >/dev/null 2>&1 || sudo systemctl enable --now docker 2>/dev/null || true
    "${DOCKER[@]}" info >/dev/null 2>&1 || { echo "O Docker não está rodando. Reinicie o computador e tente de novo."; exit 1; }
    if ! id -nG "$(id -un)" | grep -qw docker; then
        echo "Para abrir pelo menu sem senha, seu usuário precisa entrar no grupo \"docker\"."
        echo "Atenção: quem está nesse grupo tem, na prática, poder de administrador neste computador."
        ask "Colocar $(id -un) no grupo docker?" || { echo "Instalação cancelada; nada do $APP_NAME foi instalado."; exit 1; }
        sudo usermod -aG docker "$(id -un)"
    fi
fi

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
echo "Carregando o $APP_NAME no Docker (um ou dois minutos)…"
tail -n +"$PAYLOAD_LINE" "$0" | tar -x -C "$tmp"
"${DOCKER[@]}" load -q -i "$tmp/imagem.tar.gz"

icons=$HOME/.local/share/icons/hicolor/scalable/apps
mkdir -p "$HOME/.local/bin" "$HOME/.local/share/applications" "$icons"
install -m 644 "$tmp/icone.svg" "$icons/$APP_ID.svg"
install -m 755 "$tmp/abrir.sh" "$HOME/.local/bin/$APP_ID"
cat >"$HOME/.local/share/applications/$APP_ID.desktop" <<END
[Desktop Entry]
Type=Application
Name=$APP_NAME
Comment=$APP_COMMENT
Exec="$HOME/.local/bin/$APP_ID" %f
Icon=$icons/$APP_ID.svg
Categories=Education;Electronics;Science;
Terminal=false
END

echo
echo "Pronto! Abra o menu e procure por $APP_NAME."
echo "Para remover depois:  ~/.local/bin/$APP_ID --desinstalar"
exit 0
