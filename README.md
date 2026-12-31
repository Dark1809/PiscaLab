<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="data/marca/piscalab-fundo-escuro.svg">
    <img src="data/marca/piscalab-fundo-claro.svg" alt="PiscaLab" width="420">
  </picture>
</p>

<p align="center"><b>Português</b> · <a href="README.en.md">English</a> · <a href="README.zh-TW.md">繁體中文</a></p>

<p align="center"><b>Simulador de circuitos eletrônicos e embarcados, livre, para Linux.</b></p>

Monte o circuito com o mouse, aperte **F5** e veja funcionando: o LED acende, o
texto aparece no LCD e o osciloscópio mostra as ondas. O programa do seu ATmega328P,
STM32 ou ESP32 roda junto com os resistores, transistores e portas lógicas em volta.
Depois, transforme o mesmo circuito numa placa.

O **[manual de uso em PDF](docs/manual/PiscaLab-manual-pt.pdf)** mostra tudo passo a passo, com imagens.

![LCD 16x2 ligado num ATmega328P, com o programa rodando](docs/imagens/atmega328p-lcd.png)

## O que dá para fazer

- **Circuitos analógicos** com o motor do ngspice: transitório, ponto de operação,
  resposta em frequência (AC) e varredura DC.
- **Circuitos digitais:** portas, flip-flops, contadores, decodificadores e
  memórias, com analisador lógico. Há um modo rápido e um modo preciso.
- **Microcontroladores com o seu programa** (`.hex` ou `.elf` nos AVR, `.bin` no
  ESP32, qualquer um dos três no STM32), rodando dentro do circuito. O **Monitor serial**
  mostra o que o chip escreve, desenha o gráfico e envia o que você digita.
- **Mexer com a simulação rodando:** clique em botões e chaves, gire
  potenciômetros, arraste um joystick, aperte as teclas de um teclado 4x4 e mude a
  distância e a temperatura dos sensores (HC-SR04 e DHT11).
- **Instrumentos** que se comportam como os reais: osciloscópio de 2 canais,
  multímetro, voltímetro e amperímetro. Ligados errado, eles avisam.
- **Displays:** 7 segmentos, LCD 16x2 e 20x4 (com fios ou I²C), OLED 128x64,
  telas coloridas TFT e matriz de LED.
- **Gerador de sinais:** seno, quadrada, PWM, triangular, serra, pulso, AM, FM,
  ruído e outros.
- **Criar os seus componentes**, sem escrever SPICE: a partir dos números do
  datasheet, abrindo o PDF dele ou importando o modelo do fabricante.
- **Placa de circuito impresso (PCB)** a partir do circuito, com trilhas automáticas, vista
  em 3D, arquivos Gerber para a fábrica e G-code para fresar em casa numa CNC.
- **Folha para imprimir**, com moldura, legenda e o seu logo, em PDF de A4 a A0. O mesmo
  projeto pode ter várias folhas.
- **191 componentes prontos**, vários projetos em abas, cinco temas e três idiomas.

| | |
|---|---|
| ![Tela inicial](docs/imagens/tela-inicial.png) | ![Joystick e dois servos](docs/imagens/joystick-servos.png) |
| Tela inicial, com exemplos prontos | Joystick movendo dois servos |
| ![Contador de 0 a 99](docs/imagens/contador-0-99.png) | ![Osciloscópio](docs/imagens/osciloscopio-rc.png) |
| Contador digital de 0 a 99 | Carga e descarga de um capacitor |
| ![Placa com as trilhas prontas](docs/imagens/placa.png) | ![Placa em 3D](docs/imagens/placa-3d.png) |
| A placa do circuito, com trilhas automáticas | A mesma placa em 3D |

## Microcontroladores

| Família | Chips e placas | Quem simula |
|---|---|---|
| AVR | ATmega328P, 328, 168P, 88P, 8, 16, 32, 644P, 1284P e 2560; ATtiny85, 84 e 2313 | simulador próprio, escrito do zero ([docs/avr.md](docs/avr.md)) |
| STM32 | STM32F103C8: o chip e a placa Blue Pill | simulador próprio, escrito do zero ([docs/stm32.md](docs/stm32.md)) |
| ESP32 | módulos ESP32, ESP32-C3 e ESP32-S3, e cinco placas | [QEMU](https://github.com/lcgamboa/qemu), em um programa separado |

O programa é compilado fora do PiscaLab, na ferramenta que você já usa (IDE do
Arduino, PlatformIO, avr-gcc, STM32CubeIDE, ESP-IDF). Depois, escolha o arquivo no painel
**Propriedades** do chip. Quando você compila de novo, o PiscaLab recarrega o programa.

## Instalar

Funciona nas distribuições Linux de 2022 em diante, em computadores de 64 bits (Intel
ou AMD): Ubuntu, Linux Mint, Debian, Fedora, Arch, openSUSE e outras. Há dois arquivos
na página **Releases** deste repositório. Baixe só um.

### Em qualquer Linux: `PiscaLab.AppImage`

É um arquivo só, com tudo dentro. Não precisa instalar nem usar a senha.

1. Baixe o `PiscaLab.AppImage`.
2. Clique nele com o botão direito, abra **Propriedades → Permissões** e marque a opção
   de **permitir executar como programa**.
3. Dê dois cliques nele.

Pelo terminal: `chmod +x PiscaLab.AppImage && ./PiscaLab.AppImage`

### No Linux Mint 22 e no Ubuntu 24.04: `PiscaLab.deb`

Instala com dois cliques e põe o ícone do **PiscaLab** no menu e na área de trabalho.

Detalhes, atualização e remoção: [docs/instalar.md](docs/instalar.md).

### Compilando o código

O `make all` instala os pacotes sozinho no Linux Mint 22 e no Ubuntu 24.04. Em outra
distribuição, veja [o que instalar antes](docs/instalar.md#compilar-em-outra-distribuição).

Baixe o código (botão **Code** desta página), abra um terminal na pasta e rode:

```sh
make all     # instala o que falta, compila e testa
make run     # abre o PiscaLab
```

Na primeira vez leva vários minutos, porque o simulador do ESP32 também é
compilado. O sistema pede a sua senha só para instalar os pacotes que faltarem.
Nas próximas vezes o comando refaz apenas o que mudou.

<details>
<summary>Outros comandos</summary>

| Comando | O que faz |
|---|---|
| `make` | compila só o aplicativo |
| `make deps` | instala os pacotes do sistema |
| `make esp32` | baixa e compila o simulador do ESP32 (opcional) |
| `make test` | roda os testes |
| `make ci` | compila do zero em outra pasta e testa tudo |
| `make deb` | gera o `PiscaLab.deb` (precisa do Docker) |
| `make appimage` | gera o `PiscaLab.AppImage` (precisa do Docker) |
| `make install` | instala em `/usr/local` |
| `make sem-atalho` | tira o ícone do menu e da área de trabalho |
| `make help` | lista todos |

O `Makefile` só chama o CMake, então estes também funcionam:

```sh
cmake -B build
cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/bin/simcircuito
```

</details>

## Primeiros passos

1. Na tela inicial, abra o exemplo **ATmega328P com botão**.
2. Aperte **F5** (Rodar).
3. Segure o botão do desenho: o LED acende enquanto o programa roda.
4. Aperte **Parar** para voltar a editar. Com **A** você abre a biblioteca, com
   **W** desenha fios e com **F1** vê todos os atalhos.

Para fazer o seu, clique em **Novo projeto**. Os circuitos são salvos em arquivos
`.simc`, de texto.

## O que ainda não faz

- Placa: uma ou duas faces, sem recortes no meio ([docs/pcb.md](docs/pcb.md)). Nenhuma placa
  feita com o PiscaLab foi fabricada ainda. Abra os arquivos num visualizador de Gerber e
  confira as medidas das peças antes de encomendar.
- STM32: só o F103 por enquanto, sem USB nem CAN.
- ESP32: sem Bluetooth e sem rede Wi-Fi de verdade. Por I²C e SPI ele é sempre o mestre.
- O cartão SD e a conversa entre dois chips funcionam nos AVR e nos ESP32, não no STM32.
- Nas placas ESP32-C3 e ESP32-S3, um programa compilado com a serial pela USB escreve no
  Monitor serial, mas não recebe o que você digita.
- A simulação interativa roda até você apertar Parar, mas o gráfico guarda só o último minuto.
- O gerador de modelo a partir do datasheet é só para diodos.

A lista completa está em [docs/estado-do-projeto.md](docs/estado-do-projeto.md).
É um projeto novo: confira os resultados antes de usar em algo importante.

## Documentação

O [manual de uso](docs/manual/PiscaLab-manual-pt.pdf) é o melhor começo. Ele também existe em
[inglês](docs/manual/PiscaLab-manual-en.pdf) e em
[mandarim tradicional](docs/manual/PiscaLab-manual-zh-TW.pdf).

| Para quem usa | Para quem mexe no código |
|---|---|
| [Montar um circuito](docs/editor.md) | [Arquitetura](docs/arquitetura.md) |
| [Instrumentos](docs/instrumentos.md) | [Chip e circuito juntos](docs/co-simulacao.md) |
| [Displays](docs/displays.md) | [ESP32 com o QEMU](docs/esp32-qemu.md) |
| [Placa (PCB)](docs/pcb.md) | [Simulador de AVR](docs/avr.md) |
| [O que cada chip simula: STM32](docs/stm32.md) | [Publicar no GitHub](docs/publicar-no-github.md) |
| [Criar um componente](docs/criar-componente.md) | [Formato da biblioteca](docs/formato-biblioteca.md) |
| [Componentes digitais](docs/componentes-digitais.md) | [Formato do arquivo `.simc`](docs/formato-esquema.md) |
| [Como cada parte funciona](docs/guia-das-fases.md) | [Traduções e temas](docs/traducao.md) |

## Organização do código

Escrito em C++17 com Qt 6. O núcleo não depende do Qt e é testado sem abrir a tela.

```
src/core          circuito, nós, netlist, unidades
src/sim-analog    ngspice, e o chip andando junto com o circuito
src/sim-digital   simulação digital
src/instruments   multímetro, osciloscópio, analisador lógico
src/displays      7 segmentos, LCD e OLED
src/library       bibliotecas de componentes
src/modelgen      modelo a partir do datasheet
src/importer      importar modelo do fabricante
src/avr           simulador de AVR, sem dependências
src/stm32         simulador de STM32, sem dependências
src/mcu           liga os microcontroladores (AVR, STM32 e QEMU) ao app
src/pcb           placa: footprints, trilhas automáticas, conferência e Gerber
src/ui            aplicativo
data/             biblioteca básica, exemplos, traduções, logo
docs/             documentação e manual em PDF
tests/            testes automatizados
tools/            scripts de apoio
```

## Venha fazer junto

O PiscaLab começou com uma pessoa só, e uma pessoa só não consegue fazer tudo. Toda ajuda
conta, com ou sem programação: testar, relatar defeitos, traduzir, criar componentes e
exemplos, ensinar.

Onde mais falta ajuda no código:

- curva de transistores a partir do datasheet;
- mais chips, como outros STM32 e ESP32;
- conversa entre chips no STM32, e ESP32 como escravo no I²C e no SPI;
- testar a placa de verdade: fabricar ou fresar uma e contar como ficou.

Abra uma *issue* contando o que você quer fazer, para duas pessoas não fazerem a mesma
coisa, e comece por algo pequeno.

- **Achou um defeito?** No PiscaLab, abra **Ajuda → Relatar um defeito**. Ele junta o
  circuito, o programa do chip e a versão num `.zip`, sem enviar nada sozinho. Depois
  anexe o `.zip` numa [issue nova](../../issues/new/choose). O formulário está em três idiomas.
- **Quer mandar código?** Rode `make ci` antes. O código e os comentários são em
  inglês; a documentação e os textos da tela, em português.
- **Traduções:** [docs/traducao.md](docs/traducao.md).

## Licença

O código é **GPL-3.0 ou posterior** ([LICENSE](LICENSE)). As bibliotecas usadas e
os dados de terceiros, com as licenças de cada um, estão em
[THIRD_PARTY.md](THIRD_PARTY.md).

LTspice, Proteus, Arduino, AVR, ESP32, STM32 e os outros nomes citados são marcas de seus
donos. O PiscaLab não tem ligação com eles e não usa arquivos desses programas.
