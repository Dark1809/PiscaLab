#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Compara o nosso processador com o do QEMU: o mesmo programa roda 60 mil
# instruções sorteadas nos dois, e as linhas que ele escreve têm de ser iguais.
# O QEMU entra só aqui, como programa de fora; o app não usa o ARM dele.
#
#   tools/stm32/comparar-qemu.sh [semente]
#
# Precisa de: gcc-arm-none-eabi, qemu-system-arm e o projeto compilado em build/.
# Com a semente padrão refaz também tests/stm32/instrucoes.bin.
set -euo pipefail
cd "$(dirname "$0")/../.."
seed=${1:-12345}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
kept=tests/stm32/instrucoes.bin
arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb -O1 -ffreestanding -nostdlib -Wall -Wl,--no-warn-rwx-segments "-DSEED=$seed" \
    -T tests/stm32/instrucoes.ld tests/stm32/instrucoes.c -lgcc -o "$work/program.elf"
arm-none-eabi-objcopy -O binary -j .text "$work/program.elf" "$work/program.bin"
if [ "$seed" = 12345 ]; then cp "$work/program.bin" "$kept"; fi
timeout 100 qemu-system-arm -M mps2-an385 -nographic -monitor none -serial none \
    -semihosting-config enable=on,target=native -kernel "$work/program.elf" > "$work/qemu.txt" 2>&1
SIMC_STM32_PROGRAMA="$work/program.bin" SIMC_STM32_SAIDA="$work/nosso.txt" build/bin/test_stm32 "STM32 instructions to compare" > /dev/null
echo "Linhas: $(wc -l < "$work/qemu.txt") no QEMU, $(wc -l < "$work/nosso.txt") no nosso."
if diff "$work/qemu.txt" "$work/nosso.txt" > "$work/diferencas.txt"; then echo "Nenhuma diferença."; else head -20 "$work/diferencas.txt"; exit 1; fi
