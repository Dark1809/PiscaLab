# Arquitetura

O PiscaLab é dividido em módulos com fronteiras claras. O núcleo não
depende de Qt, para poder ser testado sem interface.

```
            ┌──────────────── ui (Qt Widgets) ─────────────────┐
            │ MainWindow · WaveformView · DiagnosticText        │
            └───────┬───────────────────────────┬───────────────┘
                    │ sinais Qt (enfileirados)  │
        ┌───────────▼──────────┐                │
        │ sim-analog-qt        │                │
        │ SimulationRunner     │  thread própria│
        └───────────┬──────────┘                │
        ┌───────────▼──────────┐       ┌────────▼────────┐
        │ sim-analog           │       │ core            │
        │ NgspiceEngine        │──────▶│ Circuit, NetMap │
        │ SimulationResult     │       │ Netlist, Units  │
        └───────────┬──────────┘       └─────────────────┘
                    │ API compartilhada
               libngspice
```

## core

- `Component`: classe base de todo elemento. Cada componente tem os pinos na
  **ordem do símbolo** e um `modelPinOrder()` que diz qual pino do símbolo
  vai em cada nó do modelo. A netlist sempre usa esse mapeamento, então um
  modelo de fabricante com os nós em outra ordem não inverte o componente.
- `Resistor`, `Capacitor`, `Inductor`, `Ground`, `VoltageSource`,
  `CurrentSource` (formas de onda DC, PULSE e SIN, e amplitude AC).
- `Circuit`: dono dos componentes, das ligações (pino a pino) e dos rótulos
  de nó. `resolveNets()` agrupa os pinos em nós (union-find): o terra vira o
  nó `0`, rótulos dão nome ao nó (nome igual liga, e um nó pode ter vários nomes: vale para
  todos, com um aviso), os outros ganham `n1`, `n2`… na ordem em que
  os componentes foram colocados.
- `Diagnostics`: problemas de montagem (pino sem ligação, circuito sem terra,
  referência repetida, rótulos em conflito, valor inválido) são **avisos**.
  O núcleo devolve um código; a interface traduz para um texto que diz o que
  está errado e como corrigir. Nada disso impede de simular.
- `NetlistGenerator`: gera o texto SPICE a partir do circuito. Não existe
  edição direta de SPICE no fluxo normal (a aba "Netlist gerada" é só
  leitura, para conferência).
- `Units`: `parseValue("4,7 kΩ")`. Prefixos seguem o SI (`M` = mega,
  `m` = mili; `meg` também é mega). Aceita ainda `1E-3`, `2x10^-3` e `4k7`,
  e tudo o que `formatValue` escreve volta igual por `parseValue`. Na
  interface, use `ValueEdit` (valor físico) ou `CountEdit` (número inteiro)
  em todo campo de número novo. A netlist sempre recebe números puros
  (`toSpiceNumber`), porque no SPICE `M` quer dizer mili. A formatação não
  depende do locale do sistema (Qt chama `setlocale` e um `printf` poderia
  escrever `3,3` na netlist).

- `Schematic`: o desenho (componentes com posição/rotação/espelho, fios
  como linhas poligonais, rótulos e pontas de prova), em coordenadas
  inteiras de grade. `connectivity()` descobre as ligações pela geometria
  (ponta de fio em pino, em ponta de fio ou no meio de outro fio; fios que só
  se cruzam não ligam) e `buildCircuit()` gera o `Circuit` para a netlist.
  É copiável, o que o editor usa para desfazer.
- `ComponentFactory` e `Component::parameters()`: tipos de componente
  embutidos e parâmetros editáveis (o painel de propriedades e o arquivo
  `.simc` são genéricos sobre eles).

## sim-analog

- `NgspiceEngine`: usa a libngspice pela API compartilhada
  (`ngSpice_Init`, `ngSpice_Circ`, `bg_run`). A libngspice tem estado global,
  então existe um só motor por processo e as simulações são serializadas.
  `run()` bloqueia quem chama até a análise acabar e devolve um
  `SimulationResult` com todos os vetores (`time`, `v(out)`, `v1#branch`…).
  Erros do ngspice viram diagnóstico `SimulatorError` com o texto original;
  o motor continua utilizável depois.
- `requestStop()` manda `bg_halt`. O resultado parcial vem com o aviso
  `SimulatorStopped`.
- `SimulationRunner` (biblioteca `simc_sim_analog_qt`): roda o motor numa
  `QThread` e emite `started`, `progress(%)` e `finished(resultado)`. Conecte
  esses sinais a um objeto da thread da interface (ou passe um objeto de
  contexto) para recebê-los enfileirados. A interface nunca bloqueia.

## pcb

Sem Qt. `Board` guarda a placa em micrômetros inteiros. `syncBoard` traz peças e
ligações do esquema, `arrangeParts` arruma, `autoRoute` faz as trilhas,
`computeFill` faz o plano de terra (Clipper), `findLinks` diz o que está ligado
pelo cobre e `checkBoard` dá os avisos. `fabricationFiles` escreve Gerber e
furos. Na `ui`: `BoardView` (desenho e mouse), `BoardPage` (tela, com o trabalho
automático em outra thread), `BoardFile` (JSON) e `BoardExport`. A vista 3D é
`boardModel` (formas, sem Qt), `Renderer3D` e `Board3DWindow`. A placa vive no
`EditorDocument`, com histórico próprio. Detalhes em [pcb.md](pcb.md).

## Digital (core + sim-digital)

- `Logic.h`: lógica de 4 níveis (0, 1, Z, X). Duas saídas diferentes no mesmo
  nó dão X (conflito).
- `Digital.h` (core): `DigitalComponent` e os componentes lógicos: portas
  (AND, OR, NAND, NOR, XOR, XNOR, NOT, buffer), flip-flops D, JK, T e latch SR,
  contador de 4 bits, mux 2:1, clock, chave lógica e LED lógico. Cada um sabe
  se avaliar (modo Rápido) e escrever a sua linha XSPICE (modo Preciso).
- `LogicBlocks.cpp` (core): os outros blocos (decodificadores, somadores,
  registradores, contadores, RAM…), cada um descrito como uma lista de portas,
  flip-flops e latches que serve aos dois modos.
- `EventSimulator` (sim-digital), modo **Rápido**: simulação por eventos, só
  da lógica. Nó ligado ao terra lê 0; nó ligado a fonte DC acima de 2,5 V lê 1;
  as outras peças analógicas são ignoradas com o aviso
  `AnalogIgnoredInFastMode`. Entrada solta fica Z e é lida como X. `run()` vai até um tempo
  fixo (Modo SPICE); `runLive()` segue o relógio da parede até Parar.
- Modo **Preciso**: a netlist leva modelos digitais do XSPICE (`d_and`,
  `d_dff`…). Nó que mistura pinos digitais e analógicos ganha uma ponte:
  `dac_bridge` (saída lógica → 0/5 V) ou `adc_bridge` (entrada lógica, limiares
  1,5 V e 3,5 V). Nó digital sem quem o acione fica em X
  (`simc_float`); peça com pino de controle solto põe X em todas as saídas. Os nós de
  evento voltam no `SimulationResult::digital`.
- O clock começa em 0 e sobe em T/2 + kT (igual nos dois modos).

## instruments

- `Meters.h` (core): `Voltmeter` (10 MΩ) e `Ammeter` (0 V + 0,05 Ω, fusível de
  500 mA) como componentes do circuito, e `MeterReading` (valor, OL, estado,
  problema).
- `InstrumentEngine` (instruments): roda a análise com os medidores, aplica as
  regras de ligação da Imagem 2 (pode simular mais de uma vez: com o fusível
  aberto, ou sem o amperímetro para saber a corrente original) e preenche
  `SimulationResult::meters`. Detalhes em `instrumentos.md`.
- `measure()`: medidas do osciloscópio (máx, mín, média, RMS, frequência).

## ui

- `Theme` (cores) e `Language` (textos) valem para todas as telas; ao
  trocar, `MainWindow::rebuild()` refaz a janela com o mesmo documento
  ([traducao.md](traducao.md)).
- `MainWindow` tem duas páginas: `StartPage` (tela inicial) e o editor.
  `Project` cria a pasta do projeto e `RecentProjects` guarda a lista de
  recentes (só os caminhos, em `~/.config/<app>/inicio.ini`).
- Cada circuito aberto é um `OpenCircuit` (documento, zoom, análise) e uma aba.
  Há um editor só: `useDocument()` o aponta para outro documento, e
  `leaveCircuit()` antes encerra a simulação e guarda o que é da aba.
- `ExampleCatalog`: a lista única dos exemplos. A tela inicial, a janela
  Novo projeto e o menu Arquivo leem dela.
- `Brand`: o nome, a frase e o logo do app, num lugar só.
- `EditorDocument`: o esquema aberto e o histórico (`QUndoStack`). Cada
  edição guarda uma cópia antes/depois (snapshot), então todo passo é
  desfeito exatamente.
- `SchematicView`: a tela do editor (desenho, ferramentas, atalhos da
  Imagem 9, ímã de pinos, avisos na tela, pontas de prova).
- `LibraryPanel` (No circuito / Biblioteca), `PropertiesPanel`
  (propriedades, histórico, atalhos), `AnalysisPanel` (análise, tempo e
  amostras, modo digital Rápido/Preciso), `WaveformView` (gráfico),
  `LogicAnalyzerView` (analisador lógico com barramentos: Q0..Q3 viram
  Q[3:0] em hexadecimal), `SchematicFile` (`.simc`).
- `PdfView` e `DatasheetDialog`: mostram o datasheet em PDF (Poppler), com
  as sugestões das tabelas e os cliques no gráfico. O que entende o texto é
  `modelgen/DatasheetText`, sem Qt nem Poppler: recebe as palavras com a
  posição.

## mcu

`McuBackend` é a interface comum dos microcontroladores; `AvrBackend`
implementa os AVR com o simulador do projeto, que fica no módulo `avr` (`src/avr`,
sem Qt e sem dependências; [avr.md](avr.md)). `Stm32Backend` faz o mesmo com o
STM32F103 (`src/stm32`, [stm32.md](stm32.md)), e o que os dois têm em comum está em
`PortBackend`.
Na Fase 8 ele foi ligado ao circuito: `BoxPart` (núcleo) é a peça em caixa
(microcontrolador, placa ou `.subckt`) e `McuCoSim` (sim-analog) roda o chip
junto com a libngspice por fontes `external`, com passo de sincronização fixo
([co-simulacao.md](co-simulacao.md)). A tela "Criar componente" é
`ComponentCreator` (ui).

A família ESP32 (`EspChip`: ESP32, C3 e S3) é o `QemuBackend`: abre o QEMU como processo separado e troca linhas
de texto por um socket ([esp32-qemu.md](esp32-qemu.md)). `Esp32Image` monta a
memória flash a partir do arquivo do usuário, e `createBackend()` escolhe o
simulador pelo chip. Os dados elétricos de cada chip (tensão, limiares,
pull-up) ficam em `ChipInfo` (core).

## library

Bibliotecas em camadas (Imagem 7), sem Qt. `ComponentDef` é um componente
lido de `componente.toml` (família com variantes, parâmetros e pinagem por
variante); `instantiate()` cria a peça do circuito a partir dele e grava no
componente de onde ele veio (`libraryId`/`variantId`). `LibraryManager`
guarda a lista ordenada (prioridade, ativa), resolve qual biblioteca vence,
salva na Minha biblioteca sem sobrescrever e exporta/importa `.zip`
(libzip). `Paths` segue o XDG (`~/.local/share`, `~/.config`). Na interface,
`LibraryPanel` lista os componentes e `LibraryDialog` é a tela "Bibliotecas".
Formato: `docs/formato-biblioteca.md`.

## Módulos ainda vazios

`modelgen` e `importer` já existem
como alvos do CMake, só com o cabeçalho que marca a fase em que entram.

## Testes

| Executável | Cobre |
|---|---|
| `test_core` | unidades, nós, rótulos, avisos, mapeamento de pinos, texto da netlist |
| `test_sim_analog` | aceite da Fase 1 (RC), OP, AC, DC, netlist com erro, parar simulação; cada peça nova da biblioteca básica (LED, zener, SCR, TRIAC, DIAC, amp-op, regulador, transformador, gerador de funções, fontes controladas) |
| `test_runner` | simulação em thread com sinais chegando na thread do Qt |
| `test_avr` | o simulador de AVR contra as fórmulas do datasheet: instruções, timers, serial, SPI, I²C, ADC, EEPROM, watchdog, dormir |
| `test_serial` | Monitor serial: os números de cada linha, os códigos que não vão para a tela, e digitar para um AVR e um ESP32 que estão rodando |
| `test_memory` | a memória que fica: EEPROM do AVR, página do STM32 e `Preferences` nos três ESP32, de uma simulação para a outra |
| `test_wires` | dois AVR ligados por fios: serial de 9600 a 2 milhões de bits por segundo, com resistor no fio, velocidades diferentes, paridade, nono bit e bytes perdidos; e I²C entre dois AVR, com e sem pull-up |
| `test_bus` | os módulos I²C (BMP280, MPU6050, BH1750, DS3231, 24C32) lidos por um AVR, e os avisos de ligação errada |
| `test_card` | o cartão SD (comandos, FAT16, arquivo gravado por um AVR) e de dois a seis chips no mesmo fio de serial, I²C e SPI |
| `test_mcu` | `blink.hex` faz o D13 alternar |
| `test_core` (esquema) | ligações por geometria, junções, mover/girar com fios, cópia |
| `test_editor` | aceite da Fase 2: monta o RC com mouse e teclado simulados, desfaz e refaz tudo, simula; aceite da Fase 7 pela tela (contador e LED nos dois modos) |
| `test_instruments` | aceite da Fase 3: os 4 casos da Imagem 2, fusível, medidas do osciloscópio |
| `test_library` | aceite da Fase 4: biblioteca básica, prioridade, TOML, `.zip` (sem sobrescrever, sem sair da pasta), sobrevive a reinstalar, hashes intactos |
| `test_stm32` | o simulador de STM32: instruções sorteadas, periféricos pela HAL, FreeRTOS, arquivos de programa, a Blue Pill no circuito |
| `test_phase8` | aceite da Fase 8: os 13 AVR, caixa, verificações, `.subckt`, blink pisca o LED, chip sem alimentação, passo de sincronização, botão e ADC ao vivo |
| `test_esp32` | arquivos de programa do ESP32; com o simulador compilado: pisca a cada 250 ms, LED no circuito, botão com pull-up, ADC e PWM na placa, avisos de tensão; C3 e S3: LED, cor do LED RGB, programa do chip errado |
| `test_blocks` | cada bloco digital contra a conta que ele faz, e os dois modos comparados com entradas sorteadas |
| `test_live` | digital ao vivo nos dois modos: ritmo do relógio, chave sem recomeçar, clock rápido demais |
| `test_digital` | tabelas-verdade, flip-flops, contador 0..F e Y = Q2·Q3 nos modos Rápido e Preciso, sinal misto, conflito X |
