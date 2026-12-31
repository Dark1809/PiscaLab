# Dependências e dados de terceiros

Este arquivo lista tudo o que o PiscaLab usa e não foi escrito para ele.
Confira cada licença antes de distribuir o aplicativo: **isto não é
aconselhamento jurídico**.

| Componente | Uso | Licença | Como entra | Situação |
|---|---|---|---|---|
| Qt 6 (Core, Network, Widgets) | Interface gráfica | LGPLv3 (ou comercial) | Ligação dinâmica com o Qt do sistema | Em uso desde a Fase 0 |
| ngspice (libngspice) | Simulação analógica | BSD modificado (3 cláusulas); XSPICE em domínio público; partes com outras licenças livres, ver `COPYING` do ngspice | Ligação dinâmica com `libngspice0` do sistema | Em uso desde a Fase 1 |
| avr-libc (cabeçalhos dos chips) | Endereços dos registradores, bits e interrupções dos AVR | BSD (3 cláusulas) | Só os nomes e os números, extraídos por `tools/avr/gerar-registradores.py` para `src/avr/src/ChipRegisters.inc`; nenhum código é copiado nem ligado | Em uso desde o simulador próprio de AVR |
| QEMU (`qemu-system-arm` do sistema) | Comparar o nosso processador de STM32 com outro (`tools/stm32/comparar-qemu.sh`) | GPLv2 | Só para quem desenvolve, como programa separado. **O app não usa e o pacote não leva** | Desde o simulador de STM32 |
| toml++ (tomlplusplus) | Leitura dos arquivos `.toml` das bibliotecas | MIT | Ligação dinâmica com `libtomlplusplus` do sistema (pacote `libtomlplusplus-dev`) | Em uso desde a Fase 4 |
| libzip | Exportar e importar bibliotecas em `.zip` | BSD (3 cláusulas) | Ligação dinâmica com `libzip` do sistema (pacote `libzip-dev`) | Em uso desde a Fase 4 |
| Poppler (libpoppler-qt6) | Abrir o datasheet em PDF: mostrar a página e ler as palavras das tabelas | GPLv2 ou GPLv3 | Ligação dinâmica com `libpoppler-qt6` do sistema (pacote `libpoppler-qt6-dev`) | Em uso desde a leitura de PDF |
| Clipper 6 (polyclipping, de Angus Johnson) | Contas com polígonos do plano de terra da placa | BSL-1.0 | Ligação dinâmica com `libpolyclipping` do sistema (pacote `libpolyclipping-dev`) | Em uso desde o editor de PCB |
| Qt Linguist (lupdate, lrelease) | Juntar e compilar as traduções | GPLv3 com exceção do Qt | Só na compilação (pacotes `qt6-tools-dev`, `qt6-l10n-tools`) | Em uso desde os idiomas |
| QEMU, fork do PICSimLab (`github.com/lcgamboa/qemu`, commit `1d913c12`) | Simulação do ESP32, ESP32-C3 e ESP32-S3 | GPLv2 (com arquivos GPLv2+, LGPL, BSD e MIT) | **Programa separado**, nunca ligado ao app: `make esp32` baixa o código no computador do usuário, aplica o nosso patch (GPL-2.0 ou posterior, `tools/qemu-esp32/simcircuito.patch`) e compila | Opcional. O app conversa com ele por um socket, em texto |
| Bibliotecas do QEMU: GLib (LGPLv2.1+), pixman (MIT), libslirp (BSD-3), libgcrypt (LGPLv2.1+) | Usadas só pelo QEMU | ver ao lado | libgcrypt por ligação dinâmica; as outras vão dentro do executável do QEMU, tiradas dos pacotes do Ubuntu | Com `make esp32` e nos pacotes prontos |
| ROMs do ESP32, C3 e S3 (`esp32-v3-rom.bin`, `esp32-v3-rom-app.bin`, `esp32c3-rom.bin`, `esp32s3_rev0_rom.bin`) | Código que vem gravado no chip; o QEMU precisa dele | Apache-2.0: a Espressif publica a ROM em ELF com essa licença (`github.com/espressif/esp-rom-elfs`, versão 20241011) | Vêm com o código do QEMU baixado por `make esp32`; **não estão neste repositório** | Conferido: os quatro `.bin` são refeitos, byte a byte, a partir dos ELF da Espressif (`tools/esp32-rom/conferir.py`). O aviso e a licença vão no pacote |
| Catch2 v3 | Testes automatizados (não vai no pacote) | BSL-1.0 | Pacote `catch2` da distribuição | Em uso desde a Fase 0 |

## Consequência da GPLv3

O código do PiscaLab é GPLv3 ou posterior. O Poppler é GPL (versão 2 ou 3; aqui
vale a 3), então um binário que o inclua precisa ser distribuído sob GPLv3. Qt (LGPLv3) e ngspice
(BSD) são compatíveis com isso.

## QEMU (GPLv2) e PiscaLab (GPLv3)

O QEMU tem arquivos "só GPLv2", que não podem ser ligados a um app GPLv3. Por
isso ele roda em outro processo e os dois trocam mensagens de texto simples.
Quem compila o app usa `make esp32`; o pacote do `make docker` já leva o QEMU
compilado.

## Pacotes prontos (`make deb`, `make appimage` e `make docker`)

O `PiscaLab.AppImage` leva tudo dentro: o PiscaLab, o QEMU, o Qt, o ngspice, o
Poppler, o Clipper e as bibliotecas que eles usam. O Qt, o ngspice e o Poppler são
compilados sem alteração a partir dos pacotes-fonte do Ubuntu 24.04; as outras vêm
prontas do Ubuntu 22.04. A licença de cada uma e a lista com as versões ficam em
`usr/share/doc/simcircuito/bibliotecas/`, dentro do arquivo. O começo do arquivo é o
[type2-runtime](https://github.com/AppImage/type2-runtime) do AppImage (MIT). Vale a
mesma regra do fonte: o `PiscaLab-fontes.tar` vai junto e tem o código das que são GPL
ou LGPL e foram compiladas por nós; o das outras está no arquivo do Ubuntu.

O `PiscaLab.deb` leva só o PiscaLab e o QEMU; o resto é instalado pelo próprio
sistema. Vale para ele a mesma regra do fonte, explicada abaixo.

A imagem Docker junta o PiscaLab, o QEMU e pacotes do Ubuntu 24.04. Quem
passar o instalador adiante precisa entregar junto, no mesmo lugar, o arquivo
`-fontes.tar` que o `make docker` gera: ele tem o código exato do PiscaLab
(GPLv3) e do QEMU, já com o nosso patch (GPLv2). Os pacotes do Ubuntu vão sem
alteração; a licença de cada um está em `/usr/share/doc/<pacote>/copyright`
dentro da imagem, e o código-fonte está no arquivo do Ubuntu
(`apt-get source <pacote>`). Antes de publicar para o público, revise este
ponto: a GPL pode pedir que você também ofereça o fonte desses pacotes.

## Dados (modelos, símbolos, footprints)

A biblioteca básica (`data/biblioteca-basica/`) foi escrita para este
projeto, só com componentes ideais e parâmetros padrão do SPICE, e é
CC0-1.0. Ainda não há dados de terceiros no repositório. Regras que valem
quando entrarem (ver a especificação do projeto):

- Nada copiado do LTspice ou do Proteus.
- Nenhum arquivo SPICE de fabricante no repositório. Importar é ação do
  usuário e o arquivo fica só no computador dele.
- Símbolos e footprints da biblioteca oficial do KiCad (CC-BY-SA 4.0 com
  exceção) mantêm a atribuição, item por item, no `componente.toml`.
- Modelos genéricos feitos a partir de números de datasheet levam CC0 ou
  CC-BY-SA 4.0 e citam fabricante, part number, revisão e página/figura.

## Exemplos

`examples/mcu/blink.c`, `blink.hex` e `blink.elf` vieram do protótipo da
fase 1 (`fase1/simulador-fase1.zip`), escrito para este projeto.

`data/biblioteca-basica/atmega328p/exemplos/` (Fase 8): `pisca-led`,
`botao-led` e `pot-pisca`, código nosso em CC0. Os `.hex` foram compilados
com **avr-gcc** (GPLv3 com a exceção de biblioteca de runtime do GCC, que
deixa o programa compilado livre) e **avr-libc** (BSD modificada); o código
de partida da avr-libc vai dentro de cada `.hex`, e a licença BSD dela só
pede que o aviso de copyright acompanhe a distribuição: ele está ao lado,
em `exemplos/LICENCA-avr-libc.txt` (copiado do pacote `avr-libc`). Essas ferramentas
não fazem parte do app: só servem para recompilar os exemplos.

`data/biblioteca-basica/placa-blue-pill/exemplos/` e `tests/stm32/`: código nosso (CC0
nos exemplos, GPL nos testes). Os `.bin` levam partes da **HAL do STM32F1** (BSD de 3
cláusulas), dos arquivos de partida da ST e do **CMSIS** (Apache-2.0) e da **newlib**
(BSD e parecidas); `tests/stm32/tarefas.bin` leva também o **FreeRTOS** V11.1.0 (MIT).
Os textos estão ao lado, em `LICENCAS-stm32.txt` e `LICENCA-FreeRTOS.txt`. Nada disso
é ligado ao app nem baixado por ele.

As pastas `exemplos/` dos módulos e placas ESP32, ESP32-C3 e ESP32-S3 em
`data/biblioteca-basica/`: código nosso em CC0. Cada `.bin` leva partes do **Arduino core para ESP32** 3.3.13 (LGPL-2.1 ou
posterior), do **ESP-IDF** 5.5 (Apache-2.0) e do que vem com ele (FreeRTOS MIT,
newlib BSD). O aviso, os endereços do código e as licenças estão em
`LICENCAS-esp32.txt`, ao lado de cada um. O pinout dos módulos vem dos
datasheets e foi conferido com os símbolos do KiCad; o das placas C3 e S3, das
tabelas J1 e J3 dos guias da Espressif (DevKitM-1 e DevKitC-1). "ESP32" é marca da
Espressif, usada só para identificar o chip.

`tests/data/conta-ligadas-c3.bin` e `conta-ligadas-s3.bin`: o exemplo
`conta-ligadas.ino` (CC0) compilado para o ESP32-C3 e o ESP32-S3. Levam dentro as
mesmas partes do Arduino core e do ESP-IDF, com as licenças de
`data/biblioteca-basica/placa-esp32/exemplos/LICENCAS-esp32.txt`.

`tests/data/fala-esp32.bin`, `fala-esp32c3.bin` e `fala-esp32s3.bin`: o programa de teste
`fala.ino` compilado para cada chip, com as mesmas partes e as mesmas licenças.

`tests/data/esp-idf-blink/`: programa de teste nosso (CC0) compilado com o **ESP-IDF** 5.5
(Apache-2.0; leva também FreeRTOS MIT e newlib BSD). Só os testes usam; não vai no pacote.
O texto das licenças é o mesmo `LICENCAS-esp32.txt`.

Os mapas de pinos dos microcontroladores (`src/core/src/BoxPart.cpp` e as
pastas dos chips na biblioteca básica) são fatos das páginas "Pin
Configurations" dos datasheets da Microchip, conferidos número a número com
a biblioteca de símbolos do KiCad. Nenhum arquivo do KiCad foi copiado: o
desenho dos símbolos é gerado pelo próprio app. Os `pisca-led.hex` de cada
chip foram compilados com avr-gcc a partir do `pisca-led.c` ao lado (CC0).

Os encapsulamentos da placa (`src/pcb/src/Footprint.cpp`) são calculados pelo
próprio app a partir de medidas publicadas (distância entre pinos, largura da
peça, diâmetro do terminal). As medidas foram comparadas com as da biblioteca
de footprints do KiCad; nenhum arquivo dela foi copiado. O autorouter, o
formato Gerber/Excellon e a letra das peças também são código nosso.
