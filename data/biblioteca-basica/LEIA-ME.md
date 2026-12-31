# Biblioteca básica (comunidade)

Somente leitura. Instalada em `/usr/share/simcircuito/biblioteca-basica`
(`make install` copia esta pasta). Licença de todo o conteúdo: CC0-1.0.

Só o básico, com comportamento ideal, genérico ou parâmetros padrão do SPICE e
sem nada de fabricante: 175 componentes (passivos, fontes, conectores, semicondutores
genéricos, circuitos integrados ideais, portas, blocos digitais, chaves e motores)
e o grupo "Microcontroladores" com o ATmega328P e outros AVR da Microchip (simulados pelo próprio app; cada um com `exemplos/pisca-led.hex`). O ESP32 (módulo e placa)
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
Com módulos (`docs/modulos.md`): `distancia` lê o HC-SR04, `dht11-lcd` mostra o DHT11 num LCD
e `teclado-senha` lê o teclado 4x4. Na `placa-esp32`, `sensores.bin` lê os dois sensores.
Com I²C: `i2c-mestre` e `i2c-escravo` são dois chips conversando, `estacao-i2c` mostra o DS3231 e o
BMP280 num LCD, e `nivel-mpu` desenha a inclinação do MPU6050 num OLED.
Com SPI: `spi-mestre` e `spi-escravo` são dois chips conversando, e `registrador-sd` grava a tensão
de um potenciômetro num arquivo do cartão SD.
Com displays: `contador-7seg` conta num display de 4 dígitos, `lcd-16-pinos` usa todos os
pinos do LCD e lê o que está nele, `lcd-paralelo`
escreve num LCD 16x2 ligado nos pinos, `lcd-i2c` no mesmo LCD com o adaptador
I²C e `oled-i2c` desenha num OLED 128x64. `matriz-texto` faz
um letreiro com a matriz de LED 32x8 e `tft-bola` desenha na tela colorida de
128x160 (compilado para 8 MHz, porque o chip está em 3,3 V). Na `placa-esp32`,
`oled-i2c.bin` mostra os segundos num OLED e `tft-medidor.bin` mostra a tensão
de um potenciômetro na tela colorida de 240x320 (`docs/displays.md`).

Formato: `docs/formato-biblioteca.md`. Para ajustar um componente, coloque-o
no circuito, mude os valores e use "Salvar na minha biblioteca…".
