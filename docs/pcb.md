# Placa de circuito impresso (PCB)

Como usar, passo a passo: [guia-das-fases.md](guia-das-fases.md), seção "Placa
de circuito impresso". Aqui fica o que é preciso para mexer no arquivo ou no
código.

## O que entra na placa

| No esquema | Na placa |
|---|---|
| Resistor, capacitor, LED, transistor, chip, módulo, botão… | A peça, com um encapsulamento que dá para trocar |
| Fonte DC e bateria | Um conector de 2 pinos: a energia de verdade vem de fora |
| Conector (grupo Conectores) | A peça. Jack P4 e USB-C ligados contam como entrada de energia |
| Terminal de +5 V e gerador DC | Nenhuma peça. Eles dão nome à ligação, que precisa chegar a um conector |
| Terra, voltímetro, pontas de prova, relógio | Nada |
| Porta, flip-flop e contador **ideais** | Ficam fora, com aviso: não dizem qual chip de verdade usar |

**Fontes de mesma tensão são uma ligação só.** No simulador cada terminal de
+5 V é uma fonte ideal separada. Na placa todos eles, e uma fonte de 5 V com o
"−" no terra, viram a mesma ligação. Para manter duas separadas (VCC e AVCC),
ponha um rótulo de nó em cada uma.

## Encapsulamentos

São calculados pelo nome (`src/pcb/src/Footprint.cpp`). O campo `footprint` da
biblioteca aceita os mesmos nomes:

- Fixos: `R-AXIAL`, `R-0805`, `R-1206`, `C-DISC`, `CP-5`, `CP-6.3`, `CP-8`, `CP-10`,
  `L-RADIAL`, `DO-35`, `DO-41`, `SOD-123`, `LED-5`, `LED-3`, `LED-0805`, `TO-92`,
  `TO-220`, `SOT-23`, `SOT-223`, `KBP`, `BUTTON-6`, `BUTTON-12`, `SLIDE`,
  `TOGGLE` (alavanca, tipo MTS-102), `C-FILM`, `POT-16` (redondo, eixo para cima), `POT-16H` (em pé, eixo
  para fora da placa), `POT-9` (tipo RK09), `POT-SLIDE` (45 mm), `POT-3296`, `TRIM-3386`, `TRIM-6` (tipo RM-065),
  `SEG7`, `SEG7X4`, `TQFP-100`, `LQFP-48`, `WROOM-32`, `WROOM-S3`, `WROOM-C3`, `HOLE-3.2`,
  `JACK-DC` (P4, tipo DC-005), `JACK-P2` (tipo SJ1-3523N), `USB-C` (6 contatos, só energia)
- Fixos, variantes da galeria em 3D:
  - resistor: `R-AXIAL-S` (1/8 W), `R-AXIAL-L` (1 W), `R-POWER` (cerâmica, 5 W), `R-0603`, `R-2512`
  - capacitor: `C-DISC-L`, `C-MLCC`, `CP-13`, `CP-16`, `CP-SMD-6.3`, `CP-SMD-10`, `TANT-5`, `TANT-A`, `TANT-B`
  - cristal: `HC49-S` (baixo), `HC49` (alto)
  - indutor e transformador: `L-TOROID`, `L-SMD-7`, `L-SMD-12`, `TRAFO-EI30`
  - diodo, LED e ponte: `DO-201`, `SMA`, `SMB`, `MINIMELF`, `LED-8`, `LED-10`, `LED-RECT`, `LED-1206`, `LED-3020`,
    `GBU`, `BR-ROUND`, `BR-DIP`
  - transistor e regulador: `TO-126`, `TO-247`, `TO-220-H` (deitado), `TO-3`, `TO-252`, `TO-263`, `SOT-89`, `SOT-23-5`
  - botão, chave, bateria e chip: `BUTTON-6L`, `BUTTON-SMD`, `SWITCH-DIP`, `BAT-2032`, `BAT-AAA`, `BAT-18650`,
    `TQFP-32`, `TQFP-44`
- Com número: `DIP-28` (`DIP-40W` = largo), `SOIC-14`, `HEADER-6` (barra de pinos), `SOCKET-6` (barra fêmea),
  `HEADER2-10` e `SOCKET2-10` (duplas, com o total de pinos), `JST-XH-3` (2,5 mm), `JST-PH-2` (2,0 mm),
  `TERMINAL-2` (borne), `TERMINAL35-2` (borne pequeno, 3,5 mm), `HEADERA-6` (barra deitada, para a borda),
  `DIP-8S` (com soquete), `SOIC-20W` (SMD largo), `MODULE-30-25.4` (placa pronta: pinos e distância entre as fileiras, em mm)

**Conector com boca** (borne, HEADERA, JACK-DC, JACK-P2, USB-C, e o eixo do POT-16H): `Footprint::opening` diz para que
lado a boca aponta. `Placement.cpp` vira a peça para fora e encosta na borda, e
`fitOutline()` termina a placa na boca.

### Os seus

Lista de encapsulamentos da peça → **Criar ou importar…**. As medidas do datasheet
viram pads em `src/pcb/src/FootprintPlan.cpp`:

| | Furo | Pad |
|---|---|---|
| Com perna | perna + 0,3 mm | furo + 0,8 mm (ou 1,6 × o furo, se for maior) |
| SMD | — | ponta que apoia + 0,7 mm de comprimento, perna + 0,2 mm de largura |

O pad diminui para sobrar 0,2 mm até o vizinho, e nunca fica mais estreito que a
perna (SMD) ou que o furo + 0,4 mm.

O formato é o `.kicad_mod` (`src/pcb/src/KicadFootprint.cpp`, código nosso): lê os do
KiCad 4 em diante e grava os seus. Ao importar:

- pad de forma livre ou inclinado vira o retângulo em volta, com aviso
- pad só na face de baixo ou só de pasta fica de fora
- vem a linha da serigrafia, o corpo (`F.Fab`), a área ocupada (`F.CrtYd`) e a área sem cobre

Onde ficam:

- `minha-biblioteca/encapsulamentos/<nome>.kicad_mod`: os que você mandou guardar
- na pasta do componente, como `footprint.kicad_mod`: com **Guardar a peça…**
- no `.simc`, na chave `encapsulamentos` da placa: só os usados nela. O id (`@` e um
  código) sai do conteúdo, então o mesmo desenho tem sempre o mesmo id

O app não traz nenhum arquivo do KiCad nem de fabricante. O que você importa fica só
no seu computador e nos seus projetos. Veja a licença antes de publicar.

### Ordem dos pinos

A ordem dos pinos muda de uma peça para outra (um TO-92 pode ser E-B-C ou
C-B-E). O app sugere a mais comum. **Confira no datasheet da peça que você
comprou** e corrija na tabela de pinos.

## Regras

| | Fábrica | Em casa |
|---|---|---|
| Faces de cobre | 2 | 1, e o que cruza vira um fio por cima |
| Trilha / alimentação | 0,25 / 0,6 mm | 0,8 / 1,2 mm |
| Espaço entre cobres | 0,2 mm | 0,4 mm |
| Até a borda | 0,3 mm | 0,8 mm |
| Via / furo | 0,8 / 0,4 mm | 2,0 / 0,8 mm |

São valores de partida meus, folgados para as fábricas comuns. Compare com a
página de capacidades da sua fábrica.

## Largura pela corrente

- `src/pcb/src/CurrentWidth.cpp`: a fórmula da IPC-2221 (camada de fora) nos dois sentidos.
- `Board::currents` guarda, por ligação, a corrente medida e a digitada. `Board::widthFor()`
  é a maior entre a das regras e a que a corrente pede.
- `src/ui/BoardCurrents.cpp` mede: a netlist sai com uma fonte de 0 V em série com cada pino
  (`NetlistGenerator::generate(…, meterPins)`), e a corrente da ligação é a maior entre a soma
  do que entra e a soma do que sai. O valor eficaz é o do pior segundo.
- No autorouter, cada largura pedida vira uma classe a mais (até 8). Perto de um pad menor
  que a trilha, ela afina até a largura do pad.
- As ligações do esquema mudam de nome sozinhas (`n7`). Ao trazer o esquema, a corrente
  acompanha os pads em que estava.

Limites: não calcula via, furo, plano de terra nem o calor de uma trilha ao lado da outra.

## Autorouter

`src/pcb/src/AutoRouter.cpp`, código nosso. Usa a ideia do PathFinder, criada
para ligar os blocos dentro de FPGAs:

1. A placa vira uma grade de 0,254 mm (0,1 mm quando há pinos muito juntos).
2. Para cada ligação procura o caminho mais barato (A*): andar custa pouco, virar
   custa um pouco mais, trocar de face (via) custa bem mais.
3. Na primeira rodada as trilhas podem se cruzar. Cada cruzamento encarece aquele
   lugar, e na rodada seguinte as trilhas desviam. Repete até ninguém se cruzar.
4. As trilhas que já existem ficam e são contornadas, menos em "Rotear tudo de
   novo", que só respeita as travadas.

"Fazer a placa" (`buildBoard`) arruma as peças, roteia e, se faltar ligação,
tenta de novo com mais espaço, até 10 vezes. Fica a melhor tentativa: primeiro a que
liga tudo, depois a que cabe no tamanho máximo, depois a que tem menos fios por cima. Com
tudo ligado e no tamanho, faz só mais uma tentativa para tirar fios.

Com uma face e fios permitidos, `autoRoute` roteia de dois jeitos (direto; ou primeiro
sem fio e depois o resto com fio) e fica com o que tem menos fios.

## Restrições do automático

`Board::limits` (`AutoLimits`), gravado em `"automatico": { "largura", "altura",
"boas_praticas" }`, em micrômetros. Zero é sem limite. As faces e os fios continuam em
`Rules` (`copper`, `jumpers`).

- `arrangeParts` limita a área das peças ao tamanho pedido, já com a margem.
- `steadyingCapacitors` acha os pares capacitor e chip: capacitor entre o terra e uma ligação
  que também chega a um chip de três pinos ou mais que usa o terra. A distância entre os dois
  pinos entra na nota da arrumação. Peças TO-220 pagam pela distância até a borda.
- `ArrangeOptions::only` arruma só as peças dadas. As outras ficam travadas durante a conta, e
  a placa não muda de tamanho.
- Passou do tamanho: aviso `TooLarge`, que não é grave.

## Contorno livre

`Board::corners` guarda os cantos (vazio = retângulo) e `Board::outline` é sempre a caixa em
volta. Mude os cantos só pelas funções de `BoardShape.h`, que acertam a caixa:

- `boardEdge()`: a borda em pedaços retos, com os arcos já feitos (erro de até 0,01 mm). É a linha
  que vai para o Gerber, o PDF, a vista 3D e a fresa.
- `boardInset()`: a borda encolhida ou engordada. O autorouter e o plano de terra usam a encolhida
  com a distância da regra **Espaço até a borda**, e a fresa usa a engordada com o raio dela.
- `BoardEdge`: se um ponto está na placa, quanto falta até a borda, e onde a borda fica numa direção
  (para encostar os jacks).

- `splitSide()`, `moveCornerTo()`, `bendTowards()`: mexem num lado curvo sem perder a curva.
- `handDrawn()`: transforma o risco da mão em cantos (Douglas-Peucker). Virada de menos de 60° ganha
  raio, as outras ficam vivas.
- `OutlineCommands` (na `ui`): a linha de comando. Comando novo é uma linha em `commandOf()`, um `Step` com
  a pergunta em `prompt()` e o que fazer com o ponto em `take()`. Quem digita usa y para cima, a partir do canto de
  baixo à esquerda; por dentro o y continua para baixo. A barra de botões (`BoardPage::buildOutlineBar`) chama
  `begin()` com as mesmas letras.
- `turnClockwise()`: a ordem dos cantos em que positivo é para fora.

`Board::bare` (`"sem_contorno": true` no arquivo) é a placa cujo contorno a pessoa apagou. `outline` vira só uma
caixa em volta das peças, para as contas, e `followParts()` a atualiza a cada mudança. Ela não é desenhada nem exportada.

`Board::figures` guarda o que foi desenhado além da borda: figuras fechadas e linhas abertas. As contas estão em
`Sketch.h`, sem interface:

- `figuresOf()` dá a borda e as outras numa lista só, e `setFigures()` guarda a lista de volta: une as linhas cujas pontas
  se encontram (duas pontas, até 0,03 mm), fecha as voltas e escolhe a **maior figura fechada** como borda. Sem nenhuma fechada, a
  placa fica `bare`. `EditorDocument::editBoard` chama isso depois de cada mudança.
- `trimFigure()` e `extendFigure()`: cortar e estender. Os raios dos cantos viram arcos de verdade antes da conta, então reta
  e círculo são os dois únicos casos. As duas devolvem o pedaço que saiu ou entrou, que a tela pinta antes do clique.
- `holdOn()`: onde o mouse gruda.

O que está em `figures` nunca é exportado; o aviso `LooseFigures` diz que existe.

**Organizar** e **Fazer a placa** mudam o tamanho do retângulo e da placa de cantos redondos. Na
redonda e na livre o tamanho é da pessoa, e as peças se arrumam dentro. O que não couber fica fora,
com aviso. `tests/test_outline.cpp` faz placas de cinco formas, com as regras de fábrica e de casa,
e exige tudo ligado e nada para fora da borda.

## No arquivo `.simc`

A chave `placa` só existe depois que a tela da placa foi aberta. Medidas em
**micrômetros**, `x` para a direita e `y` para baixo, vista de cima.

```json
"placa": {
  "contorno": [0, 0, 43000, 33000],
  "regras": { "modelo": "fabrica", "trilha": 250, "alimentacao": 600, "distancia": 200, "borda": 300,
              "via": 800, "furo_via": 400, "faces": 2, "fios_por_cima": false },
  "pecas": [ { "referencia": "R1", "tipo": "resistor", "valor": "220 Ω", "footprint": "R-AXIAL",
               "pinos": { "1": "1", "2": "2" }, "nos": { "1": "d13", "2": "n26" },
               "posicao": [5080, 24130], "rotacao": 90, "lado": "cima" } ],
  "trilhas": [ { "de": [5080, 19050], "ate": [13970, 19050], "lado": "cima", "largura": 250, "no": "d13" } ],
  "vias": [ { "posicao": [10160, 5080], "tamanho": 800, "furo": 400, "no": "0" } ],
  "textos": [], "preenchimento": { "cima": "", "baixo": "0" },
  "nos_alimentacao": ["0", "n7"], "nomes_nos": { "0": "GND", "n7": "+5V" }
}
```

Placa que não é um retângulo ganha `"forma": [[x, y, raio, curva], …]`, um item para cada canto, na
ordem. `contorno` continua lá: é a caixa em volta. Raio maior do que cabe vira o maior possível,
e quatro cantos assim fazem a placa redonda. A `curva` só aparece quando existe: é quanto o meio do
lado até o próximo canto sai da linha reta, em micrômetros, positivo para fora. O lado vira um arco de círculo.

Figuras e linhas soltas ao lado da borda ficam em `"figuras": [{ "fechada": false, "cantos": [[x, y, raio, curva], …] }]`.

Com corrente medida ou digitada, a placa ganha `"correntes": { "fator": 2, "aquecimento": 10,
"cobre": 35, "nos": { "vout": { "simulada": 0.0093, "total": 1.5 } } }`, em ampères, °C e µm.

Com encapsulamento seu, a placa ganha `"encapsulamentos": { "@…": "(footprint …)" }`.

Em `regras`, `"faces": 1` é cobre num lado só: embaixo, ou em cima se houver
`"face": "cima"`. Os `fios_por_cima` passam pelo lado sem cobre.

Opcionais: `travada`, `so_na_placa` (conector ou furo posto na placa),
`esconde_referencia`, `posicao_referencia`. Um app antigo ignora a chave `placa`,
e a perde se salvar o arquivo.

## Exportar

- **Fábrica:** um `.zip` com Gerber X2 (cobre, máscara e letras das duas faces,
  e contorno) e furos Excellon, separados em metalizados (PTH) e não (NPTH).
- **Em casa:** PDF em tamanho real. O cobre de baixo já sai no sentido certo para
  transferência térmica, e o de cima sai espelhado. Com uma face só, sai só a dela. Uma régua de 50 mm confere a impressão.
- **Folha de teste:** uma peça só em tamanho real, para pôr a peça em cima do papel.
- **Fresar numa CNC:** G-code, um arquivo para cada ferramenta (veja abaixo).
- **Lista de peças:** CSV com ponto e vírgula, abre no LibreOffice.

## G-code para a fresa

- `src/pcb/src/Milling.cpp` (sem Qt): `planMilling()` faz os caminhos e `millFile()` escreve
  o arquivo. A janela é `src/ui/MillDialog.cpp` e a prévia é `src/ui/MillView.cpp`, que pinta
  os mesmos movimentos que vão para o arquivo.
- **Isolar:** o cobre de cada ligação é engordado com metade da largura do corte (biblioteca
  Clipper) e a fresa segue essa linha. Onde a linha de uma ligação comeria o cobre da
  vizinha, o caminho é cortado fora e o lugar vira um aviso (`MillPlan::tight`).
- Largura do corte da fresa V: ponta + 2 × profundidade × tan(ângulo ÷ 2).
- **Furar:** a broca mais próxima entre as que a pessoa tem. Uma até 0,1 mm menor que o furo
  serve, porque os furos têm folga. Diferença maior que 0,2 mm vira aviso. Furo comprido é uma
  fila de furos. Furo de 1,5 mm para cima, que a fresa reta alcança, é aberto por ela.
- **Cortar:** por fora do contorno, em várias descidas, com as pontes no fundo.
- **Origem:** canto de baixo, à esquerda, da placa como ela está na mesa. A face de baixo sai
  espelhada. Na placa de duas faces, os dois furos de alinhar ficam fora dela, à mesma distância
  do meio, e por isso caem no mesmo lugar depois de virar.

**Outro controle:** acrescente uma linha em `millControllers()`, com nome, extensão do
arquivo, comentário, começo e fim. Ele aparece sozinho na lista da janela. Os comandos do
meio são só `G0` e `G1`, que todos entendem.

**Teste:** `tests/test_milling.cpp` lê o G-code como a máquina leria e fresa uma chapa de
quadradinhos de 0,05 mm. Depois confere que nenhuma ligação ficou grudada em outra, que o cobre
da placa ficou inteiro, que cada furo atravessa e que as pontes ficaram. **Nenhuma placa foi
fresada de verdade ainda.**

**Não faz:** medir a altura da chapa em vários pontos para corrigir a placa torta, limpar todo o
cobre em volta das trilhas, máscara de solda e letras.

## Vista 3D

Tudo é código nosso, sem modelo 3D de terceiros e sem biblioteca nova.

- `src/pcb/src/Solid.*`: formas simples (caixa, peça torneada, fio, perna chata, texto).
- `src/pcb/src/Model3D.cpp`: a forma de cada encapsulamento, a borda e os furos da
  placa, a solda e os fios por cima. Milímetros, com `z` para cima e 0 na face de baixo.
- `src/ui/Render3D.*`: desenha os triângulos com o processador, em várias threads.
- `src/ui/Board3DWindow.*`: a janela, o mouse e o desenho das duas faces.
- `src/ui/OrientationCube.*`: o cubo de vistas, com desenho nosso (pintura, onde se clica e para onde a câmera vai).

**Encapsulamento novo em `Footprint.cpp`:** ponha a forma dele em `PartMaker::build()`.
Sem isso ele vira uma caixa no contorno do corpo, como os do usuário (`@…`): chip com
pernas se os pads ficam dos dois lados do corpo, chip SMD se não tem furos, e um bloco
nos outros casos. A altura é uma estimativa, porque o formato do footprint não a guarda.

`tests/test_board3d.cpp` confere que toda peça cabe no seu lugar, que as pernas passam
nos furos nas quatro posições e nos dois lados, que os furos e as trilhas aparecem onde
estão na placa, e a janela com mouse e teclado. Capturas:
`SIMC_SHOTS=pasta build/bin/test_board3d "[.pictures]"`. Tempo por quadro: `"[.speed]"`.

### Galeria para escolher o formato

`src/ui/FootprintGallery.*` mostra as opções de `footprintChoices()` (`FootprintChoice.cpp`) da peça. Cada opção
vira uma placa pequena com uma peça só (`Board3DWindow::partScene()`), então a figura é a mesma que aparece na
vista 3D. Uma figura por vez, para a janela não travar. Abre pelo botão **Escolher em 3D…**, na aba Seleção da
placa ou nas propriedades do esquema. A escolha passa pelo mesmo `setFootprint()` da lista e entra no desfazer.
**Variante nova:** encapsulamento, nome e forma, como acima, mais uma linha em `FootprintChoice.cpp`, no fim da
lista da peça, para a opção padrão não mudar. Se a ordem das pernas muda, ela vai nessa linha.

## Como foi testado

`tests/test_pcb.cpp` faz a placa de todos os exemplos do app, com as regras de
fábrica e de casa, e exige nenhum curto e nenhuma ligação faltando. Também põe
erros de propósito e exige que o app ache. `tests/test_board.cpp` usa a tela com
mouse e teclado.

Conferência por fora: os Gerber de 20 exemplos (40 placas) foram desenhados com o
**gerbv**, outro programa. Um script separou as áreas de cobre da imagem, juntou
as duas faces pelos furos e comparou com as ligações do circuito: todas certas.

O leitor de `.kicad_mod` foi conferido com 10 arquivos da biblioteca do KiCad (jack,
relé, USB-C, QFN, TQFP, ESP32 e outros), que não entram no projeto.

**Nenhuma placa foi fabricada ainda.** Antes da primeira, imprima o PDF e ponha as
peças em cima do papel.

## O que ainda não faz

- Vista 3D com o modelo real da peça (arquivos STEP ou WRL do KiCad): as peças são formas simples.
- Janelas (recortes) no meio da placa, contorno importado de um desenho DXF, e mais de 2 faces.
- Máscara de pasta de solda para montagem SMD na fábrica.
- Peças lógicas ideais virarem um 74HC de verdade.
