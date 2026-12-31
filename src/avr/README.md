# Simulador de AVR

Simulador de microcontroladores AVR de 8 bits, escrito do zero em C++17. Ele
executa o programa compilado, instrução por instrução, com a contagem de ciclos
do chip real, e simula os periféricos: timers, serial, ADC, I²C, SPI e outros.

É uma biblioteca **sem nenhuma dependência** além do C++ padrão. Nasceu dentro do
PiscaLab, um simulador de circuitos para Linux, onde os pinos do chip se ligam a
um circuito de verdade.

- **13 chips**, descritos como dados, e não como casos no código.
- **Tempo de datasheet:** `_delay_ms`, PWM e serial duram o que duram no chip.
- **Rápido:** os periféricos só trabalham quando algo vai acontecer. O exemplo
  abaixo simula 2 segundos de um ATmega328P a 16 MHz em menos de 0,2 segundo.
- **Escrito a partir dos manuais:** o "AVR Instruction Set Manual" e os datasheets.
  Nenhum código foi copiado ou traduzido de outro simulador.

## Chips

| Família | Chips |
|---|---|
| ATmega de 28 pinos | ATmega8, ATmega88P, ATmega168P, ATmega328, ATmega328P |
| ATmega de 40 pinos | ATmega16, ATmega32, ATmega644P, ATmega1284P |
| ATmega de 100 pinos | ATmega2560 |
| ATtiny | ATtiny2313, ATtiny84, ATtiny85 |

## Compilar e testar

Precisa de um compilador C++17 e do CMake 3.16 ou mais novo. No Ubuntu e no Mint:

```sh
sudo apt install build-essential cmake
```

Na pasta deste README:

```sh
cmake -B build
cmake --build build
```

Para rodar o exemplo, compile um programa para o chip (só isto precisa do
compilador de AVR):

```sh
sudo apt install gcc-avr avr-libc
avr-gcc -mmcu=atmega328p -Os exemplos/pisca.c -o pisca.elf
avr-objcopy -O binary pisca.elf pisca.bin
./build/rodar atmega328p pisca.bin 2
```

O programa mostra cada mudança dos pinos e cada byte da serial. Um trecho:

```
    2.082 ms  serial 0: 0x69
  500.003 ms  PB5 = 0
 1000.003 ms  PB5 = 1
 1500.003 ms  PB5 = 0
```

`./build/rodar` sem nada mostra o nome de todos os chips.

## Usar no seu projeto

Copie esta pasta e ligue a biblioteca no seu CMake:

```cmake
add_subdirectory(avr)
target_link_libraries(meu_programa PRIVATE simc::avr)
```

O mínimo para rodar um programa:

```cpp
#include "simc/avr/Machine.h"
#include <cstdio>

using namespace simc::avr;

void rodar(const std::vector<std::uint8_t>& programa) {
    Machine avr(*chip("atmega328p"), 16e6); // chip e clock em Hz
    avr.loadFlash(programa);

    // O chip mudou algum pino.
    avr.onOutput = [&](int port, std::uint8_t mudou) {
        if (port == 1 && (mudou & 0x20)) // porta B, bit 5
            std::printf("PB5 = %d\n", avr.port(port).drive >> 5 & 1);
    };

    avr.setInput(Machine::parsePin("PD2"), false);  // botão apertado em PD2
    avr.setSupply(5.0, 5.0);                        // VCC e AREF, em volts
    avr.setVoltage(avr.pinOf("ADC0"), 2.5);         // 2,5 V na entrada A0

    avr.run(avr.cycle() + 16000000); // um segundo a 16 MHz
}
```

| O que | Como |
|---|---|
| Programa | `loadFlash` e `loadEeprom` recebem os bytes da memória (`.bin`) |
| Tempo | `run(ciclo)` roda até aquele ciclo; `cycle()` diz onde está |
| Saídas | `onOutput` avisa na hora; `port(n)` diz direção, nível e pull-up |
| Entradas | `setInput` (nível) e `setVoltage` (ADC e comparador) |
| Serial | `onSerial` recebe; `serialWaiting`, `nextSerial` e `serialArrived` enviam |
| I²C | uma classe sua, derivada de `TwiBus`, em `avr.twi`; para chamar este chip como escravo, `avr.twiSlave` |
| SPI | uma classe sua, derivada de `SpiBus`, em `avr.spi`; para chamar este chip como escravo, `avr.spiSlave` |

`run` devolve `false` quando o programa sai do próprio código, sinal de programa
quebrado ou feito para outro chip.

## O que é simulado

| Parte | O que faz |
|---|---|
| Processador | as instruções dos chips acima, com flags e ciclos (`SPM` não grava) |
| Portas | DDR, PORT, PIN e pull-up |
| Timers | modos de 8 e 16 bits, PWM, prescaler, captura, clock externo, cristal de 32 kHz, Timer1 do ATtiny85 com PLL |
| Interrupções | INT, PCINT e as dos periféricos |
| Serial (USART) | os bits saem também no pino TX |
| SPI | como mestre e como escravo |
| I²C (TWI) | como mestre e como escravo |
| USI | nos ATtiny |
| ADC | referências, tempo de conversão, disparo por timer, entradas diferenciais (menos no ATtiny84) |
| Comparador analógico | inclusive captura do Timer1 |
| EEPROM, watchdog, modos de dormir | com os tempos do datasheet |

## O que ainda não faz

- Gravar a flash pelo próprio programa (bootloader).
- `PRR` e `CLKPR` (desligar periféricos e dividir o clock).
- A disputa entre dois mestres de I²C que começam juntos.
- Ler `.hex` ou `.elf` direto: converta para `.bin` com o `avr-objcopy`.

## Por dentro

1. **Decodificar.** Cada instrução da flash é decodificada uma vez, antes de rodar.
2. **Executar.** O processador faz uma instrução por vez e soma os ciclos dela.
   Essa soma é o relógio de tudo.
3. **Eventos.** Um timer não é atualizado a cada ciclo. Ele calcula em que ciclo
   vai trocar o pino ou estourar, e só é chamado nesse ciclo.
4. **Interrupções.** Com a flag e a permissão ligadas, o chip guarda o endereço de
   volta e pula para a rotina. A de número menor vai primeiro.

| Arquivo | Conteúdo |
|---|---|
| `src/Cpu.cpp` | instruções |
| `src/Machine.cpp` | memória, pinos, interrupções e o laço principal |
| `src/Timers.cpp` | timers e PWM |
| `src/PinInterrupts.cpp` | INT e PCINT |
| `src/Serial.cpp` | USART, SPI, I²C e USI |
| `src/Analog.cpp` | ADC e comparador |
| `src/System.cpp` | EEPROM e watchdog |
| `src/ChipData.cpp` | os chips e a função de cada pino |
| `src/ChipRegisters.inc` | endereços dos registradores, gerado por um script |

## Como foi conferido

- Contas com todos os pares de bytes e o tempo das instruções do manual.
- PWM, serial, SPI, I²C, ADC, EEPROM e watchdog contra as fórmulas do datasheet.
- Cada instrução, com registradores sorteados, comparada com outro
  simulador de AVR. As diferenças foram decididas pelo datasheet.
- Programas e registradores aleatórios em todos os chips, para garantir que um
  programa quebrado não derruba o simulador.

Ainda **não foi comparado com um chip físico na bancada**. Se um programa se
comportar diferente do chip real, abra uma issue com o `.hex`, o nome do chip e o
clock.

## Licença

GPL-3.0 ou posterior; o texto está em [LICENSE](LICENSE). Os números dos
registradores foram lidos dos cabeçalhos da avr-libc (licença BSD); nenhum código
dela foi copiado.

AVR, ATmega e ATtiny são marcas da Microchip. Este projeto não tem ligação com a
Microchip.
