# Biblioteca básica (comunidade)

Somente leitura. Instalada em `/usr/share/simcircuito/biblioteca-basica`
(`make install` copia esta pasta). Licença de todo o conteúdo: CC0-1.0.

Só o básico, com comportamento ideal, genérico ou parâmetros padrão do SPICE e
sem nada de fabricante: 163 componentes (passivos, fontes, semicondutores
genéricos, circuitos integrados ideais, portas, blocos digitais, chaves e motores)
e o grupo "Microcontroladores" com o ATmega328P e outros AVR da Microchip (simulados pelo simavr; cada um com `exemplos/pisca-led.hex`). O ESP32 (módulo e placa)
roda no QEMU, um programa separado (`make esp32`); os exemplos dele estão em
`esp32-wroom-32/exemplos/` e `placa-esp32/exemplos/`, com as licenças em
`LICENCAS-esp32.txt`. A lista
está em `docs/guia-das-fases.md`.

A pasta `atmega328p/exemplos/` traz programas de exemplo (código-fonte `.c`
nosso, CC0; os `.hex` levam o código de partida da avr-libc, licença em
`LICENCA-avr-libc.txt`): `pisca-led` pisca o PB5 (D13 nas placas) a cada meio
segundo, `botao-led` acende o LED enquanto um botão no PD2 (D2) estiver
apertado, `pot-pisca` muda a velocidade do pisca com a tensão no PC0 (A0), `joystick-servos`
posiciona dois servos (PB1 e PB2) com um joystick em PC0, PC1 e PD2.
Com displays: `contador-7seg` conta num display de 4 dígitos, `lcd-16-pinos` usa todos os
pinos do LCD e lê o que está nele, `lcd-paralelo`
escreve num LCD 16x2 ligado nos pinos, `lcd-i2c` no mesmo LCD com o adaptador
I²C e `oled-i2c` desenha num OLED 128x64. Na `placa-esp32`, `oled-i2c.bin`
mostra os segundos num OLED (`docs/displays.md`).

Formato: `docs/formato-biblioteca.md`. Para ajustar um componente, coloque-o
no circuito, mude os valores e use "Salvar na minha biblioteca…".
