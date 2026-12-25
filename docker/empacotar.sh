#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# "make deb": builds PiscaLab.deb, which installs with two clicks (docs/instalar.md).
# "make docker": builds the image and writes one installer file (docs/docker.md).
# Both go to build-docker/, with the source code that has to go along.
set -eu
cd "$(dirname "$0")/.."
. docker/app.conf
out=$PWD/build-docker
mkdir -p "$out"
docker buildx version >/dev/null 2>&1 || {
    echo "Falta o Docker ou o docker-buildx. Rode: sudo apt install docker.io docker-buildx"
    exit 1
}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

[ -z "$(git status --porcelain)" ] || echo "Aviso: há mudanças sem commit; o pacote de fontes só leva o último commit."
build() { # extra words come from the environment, so they are split on purpose
    # shellcheck disable=SC2086
    docker build -f "${DOCKERFILE:-docker/Dockerfile}" ${DOCKER_BUILD_ARGS:-} "$@" .
}
build --target source --output "$tmp/source"
source=$out/$APP_NAME-fontes.tar
git archive --prefix="$APP_ID/" -o "$tmp/source/$APP_ID-fonte.tar.gz" HEAD
tar -cf "$source" -C "$tmp/source" .
echo "Código-fonte, para entregar junto: $source ($(du -h "$source" | cut -f1))"

if [ "${1:-docker}" = deb ]; then
    build --target deb --output "$out"
    echo "Pronto: $out/PiscaLab.deb ($(du -h "$out/PiscaLab.deb" | cut -f1))"
    exit 0
fi

build -t "$APP_ID:latest"
conf=$(grep '^APP_' docker/app.conf)
fill() { awk -v c="$conf" '/^#@APP_CONF@$/ {print c; next} {print}' "$1"; }
fill docker/abrir.sh >"$tmp/abrir.sh"
cp "$APP_ICON" "$tmp/icone.svg"
echo "Compactando a imagem…"
docker save "$APP_ID:latest" | gzip >"$tmp/imagem.tar.gz"

file=$out/$APP_NAME-docker.run
fill docker/instalador.sh >"$tmp/head"
lines=$(($(wc -l <"$tmp/head") + 1))
sed "s/^PAYLOAD_LINE=@LINE@\$/PAYLOAD_LINE=$lines/" "$tmp/head" >"$file"
tar -c -C "$tmp" imagem.tar.gz abrir.sh icone.svg >>"$file"
chmod +x "$file"
echo "Pronto: $file ($(du -h "$file" | cut -f1))"
