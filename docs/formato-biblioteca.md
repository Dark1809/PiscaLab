# Formato das bibliotecas de componentes

Tudo em texto aberto (TOML), uma pasta por componente, para que qualquer
pessoa leia, edite à mão, guarde no git e compartilhe. O app lê com a
biblioteca [toml++](https://github.com/marzer/tomlplusplus) (MIT).

## Camadas (Imagem 7)

O app mostra uma lista de bibliotecas em ordem de prioridade. Quando o mesmo
componente (mesma pasta, ou seja, o mesmo `id`) existe em duas bibliotecas
ativas, **vale a de número menor**. A outra fica escondida e a tela
"Bibliotecas" avisa quantos componentes estão escondidos.

| Biblioteca | Onde fica | Quem escreve |
|---|---|---|
| Minha biblioteca | `~/.local/share/simcircuito/minha-biblioteca` (ou `$XDG_DATA_HOME/simcircuito/...`) | só você, pelo botão "Salvar na minha biblioteca…" ou à mão |
| Bibliotecas importadas | `~/.local/share/simcircuito/bibliotecas/<nome>` | o botão "Importar .zip…" |
| Qualquer pasta sua | onde você quiser ("+ Adicionar pasta existente") | você |
| Básica (comunidade) | `/usr/share/simcircuito/biblioteca-basica` | o pacote do app, somente leitura |

A ordem e o "Ativa" de cada uma ficam em
`~/.config/simcircuito/bibliotecas.toml`:

```toml
# Lista de bibliotecas do PiscaLab, em ordem de prioridade (1 = primeira).
formato = 1

[[biblioteca]]
caminho = "/home/voce/.local/share/simcircuito/minha-biblioteca"
ativa = true

[[biblioteca]]
caminho = "/home/voce/Documentos/pacotes-de-placas"
ativa = true

[[biblioteca]]
caminho = "basica"   # a biblioteca que vem com o app, onde quer que esteja instalada
ativa = true
```

### Regras que o app segue

- **Nada nas suas pastas muda sem uma ação sua.** Abrir o app, listar,
  buscar, colocar componentes, exportar e mudar a ordem só leem as pastas.
  Há um teste automatizado que compara os hashes de todos os arquivos antes
  e depois (`tests/test_library.cpp`).
- A pasta da Minha biblioteca só é criada no primeiro "Salvar".
- Salvar nunca sobrescreve: se já existe `meu-diodo`, o novo vira `meu-diodo-2`.
- Importar nunca sobrescreve: se alguma pasta do `.zip` já existe, nada é
  importado e o app diz qual pasta atrapalha.
- "Tirar da lista" só tira da lista; os arquivos continuam onde estão.
- Atualizar ou desinstalar o app só mexe em `/usr/share/simcircuito`. A Minha
  biblioteca e a configuração ficam (também há teste para isso).
- Arquivo com erro não derruba o app: a biblioteca mostra "N arquivos com
  erro" e o motivo (arquivo e linha).

## Uma biblioteca

```
minha-biblioteca/
  biblioteca.toml          # opcional: nome, descrição, licença padrão
  diodo-1n4148-meu/
    componente.toml
  resistor-4k7-1/
    componente.toml
```

`biblioteca.toml`:

```toml
formato = 1
nome = "Placas e módulos"
descricao = "Peças que eu uso nos projetos da faculdade."
licenca = "CC-BY-SA-4.0"   # licença padrão do conteúdo (aparece como "licença livre")
```

## Um componente: `componente.toml`

O nome da pasta é o `id` do componente (letras minúsculas, números e `-`).

```toml
# Componente do PiscaLab. Formato: docs/formato-biblioteca.md
formato = 1
nome = "Diodo 1N4148 (meu)"
categoria = "Semicondutores genéricos"   # o grupo na lista de componentes
descricao = "Parâmetros que eu tirei do datasheet."
autor = "Estevão"
licenca = "CC0-1.0"
base = "diode"                 # o tipo que o simulador usa (tabela abaixo)
niveis = ["basico", "intermediario", "avancado"]   # níveis de precisão que ele tem
# modelo = "modelo.cir"        # arquivo SPICE do usuário, relativo à pasta (Fase 6)
# modelo_nome = "1N4148"       # nome do .model ou .subckt dentro dele
# modelo_tipo = "subckt"       # "subckt" ou "model"
# versao = "1.0"              # versão do pacote, escrita pelo autor (Fase 8)

[origem]
tipo = "usuario"               # "generico", "fabricante" ou "usuario"
fabricante = ""
url = ""
licenca_informada = ""         # a licença que o fabricante declara, quando houver

[[variantes]]
id = "1n4148w"
padrao = true                  # a variante usada quando você não escolhe outra
fabricante = "Fabricante X"
part_number = "1N4148W"
encapsulamento = "SOD-123"
revisao_datasheet = "rev. 7"
datasheet = "https://exemplo.com/1n4148w.pdf"   # link ou arquivo seu
footprint = ""                 # encapsulamento na placa: nome de docs/pcb.md, ou "footprint.kicad_mod" nesta pasta; vazio = o mais comum

nao_informados = ["cjo"]       # o datasheet não traz: usa o padrão do SPICE e avisa

[variantes.parametros]         # nomes da tabela abaixo; ausentes = padrão do SPICE
is = 2.52e-9
n = 1.752
rs = 0.568

[variantes.footprint_pinos]    # opcional: pino do símbolo = pad da placa; sem isto, em ordem
"1" = "2"
"2" = "1"

[variantes.limites]            # limites absolutos do datasheet (todos opcionais)
vmax = 100.0                   # V: tensão reversa (diodo), Vce (BJT), Vds (MOSFET/JFET)
imax = 0.2                     # A: corrente média máxima
pmax = 0.5                     # W: potência média máxima
tjmax = 175.0                  # °C: temperatura máxima da junção

[variantes.detalhes.is]        # de onde veio o número (opcional, por parâmetro)
min = 1.0e-9
max = 5.0e-9
condicao = "25 °C"
origem = "pág. 2, tabela 3"

[variantes.pinos] # pino do símbolo = pino do modelo
"A" = "1"
"K" = "2"

[[variantes]]
id = "1n4148-do35"
padrao = false
part_number = "1N4148"
encapsulamento = "DO-35"

[variantes.parametros]
is = 4.0e-9
n = 1.9
```

### Família e variante

Um componente é uma **família** (ex.: "1N4148") com uma ou mais
**variantes** (fabricante, part number, encapsulamento, revisão do
datasheet). Parâmetros, pinagem e footprint pertencem à variante, porque
mudam com o encapsulamento. A variante escolhida fica gravada no esquema
(`.simc`, campo `"biblioteca": {"componente": "...", "variante": "..."}`).

### Números do datasheet: típico, mín., máx., condição (Fase 5)

- O valor em `[variantes.parametros]` é sempre o **típico**.
- `[variantes.detalhes.<parâmetro>]` guarda, quando o datasheet traz, o
  **mín.** e o **máx.**, a **condição** de ensaio (temperatura, corrente,
  tensão) e a **origem** (página, figura). No nível Avançado, o Monte Carlo
  sorteia valores entre o mín. e o máx. (se só um existir, o outro lado é o
  típico).
- `nao_informados` lista os parâmetros que o datasheet **não traz**. O app
  não inventa número: o modelo usa o padrão do SPICE e mostra
  "não informado" com um aviso.
- `[variantes.limites]` são os limites absolutos. Se a simulação passar de
  um deles, a peça fica vermelha no esquema com a mensagem do que passou.
  `vmax` e `imax`/`pmax` são conferidos assim: diodo, tensão reversa, corrente
  direta média e potência média; BJT, |Vce|, |Ic| e potência; MOSFET/JFET,
  |Vds|, |Id| e potência. `tjmax` fica guardado (o app ainda não calcula a
  temperatura da junção).

### Níveis de precisão (Fase 5)

`niveis` diz quais níveis o componente oferece. Cada parâmetro dos
semicondutores pertence a um nível (tabela a seguir): no
nível Básico o modelo só leva os do básico, e os outros ficam no padrão do
SPICE. Se o usuário escolher no circuito um nível que o componente não
tem, o app avisa e usa o mais próximo (o mais baixo, em caso de empate).

| nível | o que entra |
|---|---|
| básico | o mínimo: diodo `is`, `n`; BJT `bf`, `is`; MOSFET `vto`, `kp`; JFET `vto`, `beta` |
| intermediário | os principais do datasheet: `rs`, `cjo`, `m`, `tt`, `bv`, `ibv`; BJT `br`, `vaf`, `ikf`, `rb`, `rc`, `re`, `cje`, `cjc`, `tf`; MOSFET/JFET `lambda`, `rd`, `rs`, capacitâncias |
| avançado | temperatura (`temp`, em °C, vira `temp=` na linha do componente), `xti`, `eg`, e o Monte Carlo |

### Modelo importado (Fase 6)

Quando o componente vem de um arquivo do fabricante (tela **Importar
modelo**), a pasta tem também o `modelo.cir`, com o bloco escolhido e os
`.model`/`.subckt` que ele usa, copiados do arquivo do usuário sem mudar
nada. Esse modelo é o **nível Avançado**: nesse nível a netlist usa o texto
do arquivo (linha `X...` para `.subckt`); nos outros níveis, os parâmetros
da variante. `[origem]` guarda `tipo = "fabricante"`, o fabricante, o link
e a licença que ele declara. Com licença de fabricante, a pasta fica só no
computador do usuário: não entra no app nem no repositório.

### Peça em caixa: microcontrolador, placa ou `.subckt` (Fase 8)

Com `base = "mcu"` (microcontrolador ou placa) ou `base = "subckt"`
(subcircuito do usuário), o símbolo é uma caixa e os pinos são livres. A
seção `[caixa]` diz tudo (é o que a tela **Criar componente** grava):

```toml
base = "mcu"

[caixa]
titulo = "Minha Uno"          # texto grande na caixa
subtitulo = "ATmega328P"      # texto pequeno
chip = "atmega328p"           # "atmega328p", "attiny85"... (os AVR de `docs/avr.md`) ou "esp32", "esp32c3", "esp32s3", "stm32f103c8"
clock = 16000000.0            # Hz
fuse_baixo = 255              # só nos AVR, opcional: de onde vem o clock (lfuse)
programa = "pisca-led.hex"    # programa inicial, dentro da pasta; vazio = o usuário escolhe
passo = 5e-05                 # passo de sincronização com o circuito (s)
led_placa = "PB5"             # LED L com 1 kΩ neste pino do chip; vazio = sem LED
led_tipo = "gnd"              # "gnd" acende em 1 (padrão), "vcc" acende em 0, "rgb" LED WS2812 (só esp32c3 e esp32s3)
regulador = true              # VIN -> regulador de 5 V e saída de 3,3 V (ESP32 e STM32: de 3,3 V)
adc = true                    # A0–A5 lidos pelo ADC

[[caixa.pinos]]
nome = "D13"                  # o que o símbolo mostra
funcao = "SCK · LED L"        # texto livre
liga = "PB5"                  # onde liga por dentro
lado = "R"                    # "L" esquerda, "R" direita, "T" em cima, "B" embaixo
numero = 19                   # opcional: número do pino no encapsulamento
pode_ficar_solto = true       # opcional: sem fio, o app não avisa (ex.: base de um optoacoplador)
```

**Símbolo desenhado** (opcional, no lugar da caixa). As medidas são em quadrados da
grade, a partir do meio, com x para a direita e y para baixo:

```toml
[caixa]
simbolo_desenhado = true
mostra_nomes = true           # nomes dos pinos (padrão: sim)
mostra_numeros = false        # números dos pinos (padrão: sim)

[[caixa.desenho]]
tipo = "elipse"               # "linha", "retangulo", "elipse", "arco" ou "texto"
pontos = [[-3.0, -3.0], [3.0, 3.0]]  # dois cantos; linha: todos os pontos; arco: começo, meio e fim
preenchido = false            # opcional

[[caixa.desenho]]
tipo = "texto"
pontos = [[0.0, 0.0]]         # o meio do texto
texto = "M"
tamanho = 1.6                 # altura da letra

[[caixa.pinos]]
nome = "+"
lado = "L"                    # para onde o pino aponta
posicao = [-5, 0]             # onde o fio encosta (números inteiros); sem isto, um lugar livre do lado
```

O `[caixa]` aparece uma vez só no arquivo: estes campos se juntam aos de cima.

`pode_ficar_solto` serve para peças com modelo SPICE. Pino sem `liga` (NC, não
conectado) já pode ficar solto. Num microcontrolador só a alimentação é
obrigatória, e o campo não faz falta.

Quando **todos** os pinos têm `numero` e ficam só à esquerda e à direita, o
símbolo é desenhado como o chip visto de cima (chanfro em cima, números ao
lado de cada pino). É assim que vem o ATmega328P da biblioteca básica:
PDIP-28, pinos 1–14 descendo pela esquerda e 28–15 descendo pela direita,
como no datasheet. Dois pinos com o mesmo nome e o mesmo `liga` (os dois
`GND`) não dão aviso, e basta ligar um deles.

`liga`, num microcontrolador, é um pino do chip (`PB0`–`PB5`, `PC0`–`PC5`,
`PD0`–`PD7`, `VCC`, `GND`, `AVCC`, `AREF`, `RESET`) ou um extra da placa
(`VIN`, `3V3`). Dois pinos podem ir no mesmo lugar (dois `GND`). Num
`.subckt`, `liga` é o nome de um nó do `.subckt` e o texto fica em
`modelo.cir` (`modelo_nome` diz qual). Detalhes da simulação em
[co-simulacao.md](co-simulacao.md).

### Pinagem (símbolo → modelo)

`[variantes.pinos]` diz em qual nó do modelo SPICE cada pino do desenho
entra. Exemplo do transistor: o desenho tem B, C, E, mas o SPICE espera a
ordem C, B, E, então:

```toml
[variantes.pinos]
"C" = "1"
"B" = "2"
"E" = "3"
```

Sem essa tabela, vale a ordem padrão do tipo. É aqui que se evita o erro
clássico do diodo ao contrário quando um arquivo de fabricante lista os nós
em outra ordem (a tela de importação da Fase 6 sempre pede para conferir).

## Tipos (`base`) e parâmetros

| `base` | O que é | Pinos | Parâmetros |
|---|---|---|---|
| `resistor` | resistor | 1, 2 | `value` (Ω), `tolerance` (%) |
| `capacitor` | capacitor | 1, 2 | `value` (F) |
| `inductor` | indutor | 1, 2 | `value` (H) |
| `potentiometer` | potenciômetro | 1, W, 3 | `value` (Ω), `position` (%) |
| `joystick` | joystick de 2 eixos com botão | GND, +5V, VRx, VRy, SW | `value` (Ω de cada eixo), `x`, `y` (%), `release` (0 volta ao centro, 1 fica), `state` (1 apertado) |
| `keypad4x4` | teclado de 16 teclas | R1 a R4, C1 a C4 | `keys` (um bit por tecla apertada; normalmente 0) |
| `hcsr04` | sensor de distância | VCC, TRIG, ECHO, GND | `distance` (cm, 2 a 410; acima de 400, nada na frente) |
| `dht11` | sensor de temperatura e umidade | VCC, DATA, GND | `celsius` (0 a 50), `humidity` (%, 20 a 90) |
| `bmp280` | pressão e temperatura | VCC, GND, SCL, SDA | `address` (0 = 0x76, 1 = 0x77), `ambient` (°C, -40 a 85), `pressure` (hPa, 300 a 1100) |
| `mpu6050` | acelerômetro e giroscópio | VCC, GND, SCL, SDA | `address` (0 = 0x68, 1 = 0x69), `roll` e `pitch` (graus, -90 a 90), `ambient` |
| `bh1750` | sensor de luz | VCC, GND, SCL, SDA | `address` (0 = 0x23, 1 = 0x5C), `lux` (0 a 50000) |
| `ds3231` | relógio | VCC, GND, SCL, SDA | `ambient` (°C) |
| `eeprom24c32` | memória de 4 KB | VCC, GND, SCL, SDA | `address` (0 a 7 = 0x50 a 0x57) |
| `sdcard` | cartão SD | GND, VCC, MISO, MOSI, SCK, CS | nenhum |
| `oled12864spi` | OLED 128x64 em SPI | GND, VCC, D0, D1, RES, DC, CS | `screen` (cor) |
| `tft240x320` | tela colorida (ILI9341) | VCC, GND, CS, RST, DC, MOSI, SCK, LED, MISO | nenhum |
| `tft128x160` | tela colorida (ST7735) | LED, SCK, SDA, A0, RST, CS, GND, VCC | nenhum |
| `tft240x240` | tela colorida IPS (ST7789) | GND, VCC, SCL, SDA, RES, DC, BLK | nenhum |
| `matrix8x8` / `matrix32x8` | matriz de LED (MAX7219) | VCC, GND, DIN, CS, CLK | `color` (0 vermelho, 1 verde, 2 azul, 3 amarelo, 4 branco) |
| `vdc` / `idc` | fonte DC de tensão / corrente | +, − | `dc` |
| `vac` | fonte senoidal | +, − | `amplitude`, `frequency`, `offset` |
| `vpulse` | fonte de pulso | +, − | `low`, `high`, `frequency`, `duty`, `delay` |
| `ground` | terra | GND | — |
| `and2` `or2` `nand2` `nor2` `xor2` `xnor2` | portas de 2 entradas | A, B, Y | `tpd` (s) |
| `and3` `and4` `or3` `or4` `nand3` `nand4` `nor3` `nor4` | portas de 3 e 4 entradas | A, B, C, (D), Y | `tpd` |
| `not` `buffer` | inversor, buffer | A, Y | `tpd` |
| `mux2` `mux4` `demux2` `demux4` `decoder` `encoder` | blocos feitos com portas | ver o desenho | `tpd` |
| `srlatch` `dff` `jkff` `tff` | memória | ver o desenho | `tpd` |
| `counter4` | contador binário 4 bits | CLK, CLR, Q0..Q3 | `tpd` |
| outros blocos digitais (`dec3to8`, `add4`, `cntbcd`…) | ver [componentes-digitais.md](componentes-digitais.md) | ver o desenho | `tpd` |
| `lhex` | display hexadecimal lógico | Q0..Q3 | — |
| `clock` | gerador de clock lógico | CLK | `frequency` |
| `lswitch` / `lled` | chave lógica / LED lógico | Y / A | `state` (0 ou 1) / — |
| `switch` / `button` | chave / botão ideais | 1, 2 | `state` (0 aberta, 1 fechada) |
| `diode` | diodo | A, K | `is` (A), `n`, `rs` (Ω), `cjo` (F), `tt` (s) |
| `npn` | transistor NPN | B, C, E | `bf` (hFE), `is` (A), `br` |
| `nmos` / `pmos` | MOSFET canal N / P (nível 1) | G, D, S | `vto` (V), `kp` (A/V²), `lambda` (1/V) |
| `pnp` | transistor PNP | B, C, E | `bf`, `is`, `br` |
| `njf` / `pjf` | JFET canal N / P | G, D, S | `vto` (V), `beta` (A/V²), `lambda` (1/V) |
| `zener` | diodo zener | A, K | `bv` (V), `ibv` (A), `is`, `n`, `rs` |
| `schottky` | diodo Schottky | A, K | `is`, `n`, `rs`, `cjo`, `bv` |
| `led` | LED | A, K | `color` (0 vermelho, 1 verde, 2 azul, 3 amarelo, 4 branco), `is`, `n`, `rs` |
| `scr` | SCR (aproximado, 2 transistores) | A, K, G | `rgk` (Ω) |
| `triac` | TRIAC (aproximado) | MT1, MT2, G | `rgk` (Ω) |
| `diac` | DIAC (aproximado) | 1, 2 | `vbo` (V) |
| `bridge` | ponte retificadora | AC1, AC2, +, - | `is`, `n`, `rs` |
| `opamp` | amp-op ideal, saída limitada a V+ e V- | +, -, OUT, V+, V- | `gain`, `gbw` (Hz), `rout` (Ω) |
| `regulator` | regulador linear ideal | IN, GND, OUT | `vout` (V), `dropout` (V) |
| `transformer` | transformador | P1, P2, S1, S2 | `lp` (H), `ratio` (prim./sec.), `k`, `rw` (Ω) |
| `ecap` | capacitor eletrolítico | +, - | `value` (F) |
| `lamp` | lâmpada | 1, 2 | `vnom` (V), `pnom` (W) |
| `crystal` | cristal de quartzo (clock de um AVR) | 1, 2 | `frequency` (Hz) |
| `spdt` | chave comutadora | C, A, B | `state` (0 = C–A, 1 = C–B) |
| `motor-dc` | motor DC ideal | +, - | `vnom`, `rpm` |
| `motor-dcp` | motor DC com parâmetros | +, - | `r`, `l`, `ke`, `j`, `b`, `tload` |
| `servo` | servo motor | V+, GND, SIG | `anglemax`, `pmin`, `pmax`, `t60` |
| `stepper` | motor de passo bipolar | A+, A-, B+, B- | `poles`, `gear`, `r`, `l`, `km`, `j`, `b` |
| `stepper-uni` | motor de passo unipolar | COM, A, B, C, D | `poles`, `gear`, `r`, `l`, `km`, `j`, `b` |
| `funcgen` | gerador de sinal de dois pinos | +, - | `wave` (0 seno, 1 quadrada, 2 triangular, 3 dente de serra, 4 cosseno, 5 PWM, 6 serra invertida, 7 pulso, 8 degrau, 9 exponencial, 10 AM, 11 FM, 12 ruído) e os parâmetros da onda (abaixo) |
| `battery` | bateria | +, - | `voltage` (V), `rint` (Ω) |
| `vgen` | gerador de sinal de um pino, em relação ao terra | + | `wave` (0 DC, 1 seno, 2 cosseno, 3 quadrada, 4 PWM, 5 triangular, 6 dente de serra, 7 serra invertida, 8 pulso, 9 degrau, 10 exponencial, 11 AM, 12 FM, 13 ruído), `voltage` (V, só no DC) e os parâmetros da onda (abaixo) |
| `conn-header` / `conn-socket` | barra de pinos macho / fêmea | 1, 2, 3… | `pins` (1 a 40) |
| `conn-header2` / `conn-socket2` | as mesmas, duplas (ímpares à esquerda, pares à direita) | 1, 2, 3… | `pinsPerRow` (2 a 20) |
| `conn-screw` / `conn-jst` | borne de parafuso / conector JST | 1, 2… | `pins` (2 a 12) |
| `conn-icsp` | conector de gravação do AVR | MISO, VCC, SCK, MOSI, RST, GND | nenhum |
| `conn-dc` | jack P4; o SW encosta no − com `plug` = 1 | +, -, SW | `plug` (0 = fonte ligada, 1 = desligada), `voltage` (V) |
| `conn-usbc` | USB-C só de energia, 5 V | VBUS, GND, CC1, CC2 | `plug` |
| `conn-audio` | jack P2 (ponta, anel, corpo) | T, R, S | nenhum |
| `iac` / `ipulse` | corrente AC / pulso de corrente | +, - | como `vac` / `vpulse` |
| `vcvs` `vccs` | fontes controladas por tensão | +, -, C+, C- | `gain` |
| `cccs` `ccvs` | fontes controladas por corrente | +, -, I+, I- | `gain` |

Parâmetros da onda dos geradores; cada onda usa só alguns, os outros ficam
guardados: `amplitude` (V de pico), `offset` (V), `frequency` (Hz), `phase` (°),
`duty` (%), `low` e `high` (V), `delay`, `width`, `rise`, `fall`, `tau1` e
`tau2` (s), `fmod` (Hz), `depth` (%) e `modindex`.

Os números são sempre puros, em unidades SI (`4.7e3`, não `4k7`). Os
instrumentos (voltímetro, amperímetro, pontas) são ferramentas do app e não
entram nas bibliotecas.

## Pacotes `.zip`

"Exportar .zip…" gera um `.zip` com a pasta escolhida dentro
(`placas/biblioteca.toml`, `placas/diodo-x/componente.toml`...).
"Importar .zip…":

- se o `.zip` tem `<pasta>/biblioteca.toml`, vira uma biblioteca nova em
  `~/.local/share/simcircuito/bibliotecas/<pasta>`, logo abaixo da Minha
  biblioteca;
- senão, cada pasta de componente entra na Minha biblioteca.

Caminhos que tentam sair da pasta (`../`, `/abs`) fazem o `.zip` inteiro ser
recusado.

## Biblioteca básica

`data/biblioteca-basica/`, licença CC0-1.0, só componentes ideais e
genéricos, sem nada de fabricante: 73 componentes (lista em
`guia-das-fases.md`, Fase 4). Os modelos aproximados (LED por cor, SCR,
TRIAC, DIAC, amp-op, regulador) foram escritos para este projeto, sem copiar
nada de outro programa. O ATmega328P entra junto com a Fase 8.
