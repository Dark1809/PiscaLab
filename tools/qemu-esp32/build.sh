#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# Builds the ESP32 simulator ("make esp32", docs/esp32-qemu.md): downloads
# one exact version of the PICSimLab fork of QEMU (GPL-2.0), applies our
# patch and leaves the programs in build-esp32/dist
# (one for the ESP32 and ESP32-S3, one for the ESP32-C3). QEMU stays a program of
# its own; it is never linked into PiscaLab.
set -eu

URL=https://github.com/lcgamboa/qemu.git
COMMIT=1d913c12dcc73f03b511d803592183382d818fd9 # branch picsimlab-esp32, QEMU 9.2.2

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:-$here/../../build-esp32}
jobs=${JOBS:-$(nproc 2>/dev/null || echo 4)}
mkdir -p "$out"
out=$(CDPATH= cd -- "$out" && pwd)
# QEMU refuses to build in a folder whose path has spaces or colons, and a
# disk shared with Windows may not take its links: build in the user's cache.
work=${XDG_CACHE_HOME:-${HOME:-/var/tmp}/.cache}/simcircuito
case $work in
*[!A-Za-z0-9/._-]*) work=/var/tmp/simcircuito-$(id -u) ;;
esac
src=$work/qemu-esp32
dist=$out/dist
log=$out/build.log

fail() {
    echo
    echo "Erro: $1"
    if [ -s "$log" ]; then
        echo "Últimas linhas do registro:"
        tail -n 8 "$log" | sed 's/^/    /'
        echo "O registro completo está em $log"
    fi
    exit 1
}

# Nothing to do when this version is already built.
version="$COMMIT $(cat "$here/simcircuito.patch" "$here/build.sh" | sha256sum | cut -d' ' -f1)"
if [ -x "$dist/qemu-system-xtensa" ] && [ -x "$dist/qemu-system-riscv32" ] && [ "$(cat "$dist/version" 2>/dev/null)" = "$version" ]; then
    echo "O simulador do ESP32, ESP32-C3 e ESP32-S3 já está pronto em $dist"
    exit 0
fi

missing=
for tool in git ninja python3 pkg-config flex bison cc; do
    command -v "$tool" >/dev/null 2>&1 || missing="$missing $tool"
done
for lib in glib-2.0 pixman-1 slirp libgcrypt; do
    pkg-config --exists "$lib" 2>/dev/null || missing="$missing $lib"
done
python3 -c 'import venv, ensurepip' 2>/dev/null || missing="$missing python3-venv"
: >"$log"
[ -z "$missing" ] || fail "faltam programas para compilar:$missing. Rode \"make deps\" e tente de novo."

echo "Preparando o simulador do ESP32 (só na primeira vez; leva alguns minutos)."
echo "A compilação usa a pasta $src"
echo "1/3  Baixando o código do QEMU (cerca de 50 MB)…"
mkdir -p "$work" || fail "não consegui criar a pasta $work."
rm -rf "$out/src" # where earlier versions of this script worked
if [ ! -d "$src/.git" ]; then
    rm -rf "$src"
    git init -q "$src" >>"$log" 2>&1
fi
if ! git -C "$src" cat-file -e "$COMMIT^{commit}" 2>/dev/null; then
    git -C "$src" fetch -q --depth 1 "$URL" "$COMMIT" >>"$log" 2>&1 ||
        fail "não consegui baixar o código. Confira a internet e tente de novo."
fi
git -C "$src" checkout -q -f "$COMMIT" >>"$log" 2>&1 || fail "não consegui abrir o código baixado."
# Files the patch creates would stop it from applying a second time.
git -C "$src" clean -q -f -- hw include >>"$log" 2>&1
git -C "$src" apply "$here/simcircuito.patch" >>"$log" 2>&1 || fail "a nossa alteração não encaixou no código do QEMU."

echo "2/3  Configurando…"
mkdir -p "$src/build"
cd "$src/build"
# Only what the ESP32 needs: every optional feature off, except these.
flags=$(../configure --help 2>/dev/null | sed -n 's/^  \([a-z][a-z0-9_-]*\) .*/\1/p' | tail -n +2 |
    grep -v '^pie$' | sed 's/^/--disable-/' | tr '\n' ' ')
# shellcheck disable=SC2086
../configure --target-list=xtensa-softmmu,riscv32-softmmu $flags --enable-tcg --enable-system --enable-gcrypt --enable-slirp \
    --disable-werror >>"$log" 2>&1 || fail "a configuração do QEMU falhou."

echo "3/3  Compilando com $jobs processos…"
ninja -j "$jobs" qemu-system-xtensa qemu-system-riscv32 >>"$log" 2>&1 || fail "a compilação do QEMU falhou."

rm -rf "$dist"
mkdir -p "$dist/rom"
cp qemu-system-xtensa qemu-system-riscv32 "$dist/"
strip "$dist/qemu-system-xtensa" "$dist/qemu-system-riscv32" 2>/dev/null || true
for rom in esp32-v3-rom esp32-v3-rom-app esp32c3-rom esp32s3_rev0_rom; do
    cp "../pc-bios/$rom.bin" "$dist/rom/"
done
# GPL-2.0: the licence, our changes and where the source comes from.
cp ../COPYING "$here/simcircuito.patch" "$dist/"
printf 'QEMU (GPL-2.0), %s\ncommit %s\ncom as alterações de simcircuito.patch\n' "$URL" "$COMMIT" >"$dist/ORIGEM.txt"
echo "$version" >"$dist/version"
echo
echo "Pronto: o ESP32, o ESP32-C3 e o ESP32-S3 já rodam no PiscaLab."
