#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Compila um programa feito com a HAL para o STM32F103C8 (Blue Pill), sem o
# STM32CubeIDE. É como foram feitos os .bin dos exemplos e dos testes.
#
#   tools/stm32/compilar.sh <pasta das bibliotecas> programa.c programa.bin [mais opções do gcc]
#
# Precisa dos pacotes gcc-arm-none-eabi e libnewlib-arm-none-eabi e, na pasta
# das bibliotecas, de três projetos (não baixados por este script):
#   hal_f1    github.com/STMicroelectronics/stm32f1xx_hal_driver
#   cmsis_f1  github.com/STMicroelectronics/cmsis_device_f1
#   cmsis5    github.com/ARM-software/CMSIS_5
set -euo pipefail
if [ $# -lt 3 ]; then sed -n '3,15p' "$0"; exit 1; fi
here=$(cd "$(dirname "$0")" && pwd)
libs=$(cd "$1" && pwd); source=$2; bin=$3; shift 3

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp "$libs/hal_f1/Inc/stm32f1xx_hal_conf_template.h" "$work/stm32f1xx_hal_conf.h"
flags=(-mcpu=cortex-m3 -mthumb -Os -ffunction-sections -fdata-sections -DSTM32F103xB -DUSE_HAL_DRIVER -DHSE_VALUE=8000000U
       "-I$work" "-I$libs/hal_f1/Inc" "-I$libs/cmsis_f1/Include" "-I$libs/cmsis5/CMSIS/Core/Include")
objects=()
for f in "$libs"/hal_f1/Src/stm32f1xx_hal*.c "$libs/cmsis_f1/Source/Templates/system_stm32f1xx.c"; do
    case $f in *template*) continue ;; esac
    objects+=("$work/$(basename "$f" .c).o")
    arm-none-eabi-gcc "${flags[@]}" -w -c "$f" -o "${objects[-1]}" &
    while [ "$(jobs -rp | wc -l)" -ge "$(nproc)" ]; do wait -n; done
done
wait
arm-none-eabi-gcc "${flags[@]}" -Wall "$source" "$@" "$libs/cmsis_f1/Source/Templates/gcc/startup_stm32f103xb.s" "${objects[@]}" \
    -T "$here/stm32f103c8.ld" --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections,--no-warn-rwx-segments,--no-warnings -lm -o "$work/program.elf" 2> "$work/messages" || { cat "$work/messages"; exit 1; }
grep -E "warning|error" "$work/messages" | grep -v "note: the\|nosys\|closer\|lseekr\|readr\|writer\|is not implemented" || true
arm-none-eabi-objcopy -O binary "$work/program.elf" "$bin"
chmod 644 "$bin"
ls -l "$bin"
