#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# mudancas.sh <build folder>: makes the build notice every file that changed.
# make only compares dates, and code copied over an older copy (from a zip,
# for example) can bring new contents with a date from before the last build.
# This compares contents, and gives today's date to what changed.
set -eu
cd "$(dirname -- "$0")/.."
export LC_ALL=C

build=$1
list=$build/fontes.sha256
[ -d "$build" ] || exit 0 # nothing compiled yet: everything will be

now=$(mktemp)
changed=$(mktemp)
trap 'rm -f "$now" "$changed"' EXIT
find CMakeLists.txt cmake src tests data examples -type f -exec sha256sum {} + | sort >"$now"

if [ -f "$list" ]; then
    comm -13 "$list" "$now" | sed 's/^[0-9a-f]*  //' >"$changed"
else
    # Compiled before this list existed: there is no telling, so redo it all.
    sed 's/^[0-9a-f]*  //' "$now" >"$changed"
fi
# Dates in the future (a clock or time zone mix-up) would compile forever.
find CMakeLists.txt cmake src tests data examples -type f -newer "$now" >>"$changed"

if [ -s "$changed" ]; then
    echo "Arquivos que mudaram desde a ultima compilacao: $(sort -u "$changed" | wc -l)"
    tr '\n' '\0' <"$changed" | xargs -0 touch -c --
fi
# Written before compiling: the dates above already tell what is pending.
cp "$now" "$list"
