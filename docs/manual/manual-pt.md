# Manual de uso

Versão 0.2.1 · Linux

## Instalar e abrir

O PiscaLab funciona nas distribuições Linux de 2022 em diante, de 64 bits: Ubuntu, Linux Mint, Debian, Fedora, Arch, openSUSE e outras. Na página **Releases** do projeto há dois arquivos. Baixe só um.

### Em qualquer Linux: PiscaLab.AppImage

1. Baixe o `PiscaLab.AppImage`. É um arquivo só, com tudo dentro, e não precisa instalar.
2. Clique nele com o botão direito, abra **Propriedades → Permissões** e marque a opção de permitir executar como programa.
3. Dê dois cliques nele.

Para atualizar, baixe o arquivo novo no lugar do antigo. Para remover, apague o arquivo.

### No Linux Mint 22 e no Ubuntu 24.04: PiscaLab.deb

1. Baixe o `PiscaLab.deb`, dê dois cliques nele, clique em **Instalar** e digite a sua senha.
2. Abra pelo ícone do **PiscaLab**, no menu do sistema ou na área de trabalho.

Para atualizar, repita os passos com o arquivo novo. Para remover, abra **Desinstalar PiscaLab** no menu do sistema.

Nos dois casos, os seus circuitos continuam no lugar ao atualizar ou remover.

Este manual vem junto. No PiscaLab, abra **Ajuda → Manual de uso (PDF)**: ele aparece no idioma do app.

Quem prefere compilar o código encontra os comandos no arquivo `README.md`.

## Veja funcionando em um minuto

1. Na tela inicial, em **Exemplos prontos**, clique em **ATmega328P com botão**.
2. Aperte **F5** ou clique em **Rodar (F5)**.
3. Segure o botão do desenho com o mouse: o LED acende. Solte e ele apaga. Quem decide isso é o programa do chip.
4. Clique em **Parar** para voltar a editar.

![A tela inicial: projetos à esquerda e exemplos prontos à direita](imagens/pt/tela-inicial.png)

Os exemplos abrem como uma cópia. Você pode mudar tudo sem estragar o original.

## A tela do editor

![O editor com o Circuito RC aberto e o resistor selecionado](imagens/pt/editor.png)

| Onde | O que tem |
|---|---|
| Em cima, abas | **Início** e um circuito em cada aba. O **+** abre mais um |
| Barra de cima | modo de simulação, análise, tempo total, **Rodar**, **Parar** e **Placa (PCB)** |
| À esquerda | botão **Biblioteca (A)**, a lista do que está no circuito e o **Histórico** |
| Caixa em pé, sobre o desenho | ferramentas: selecionar, fio, rótulo, mover, girar, espelhar, apagar, desfazer, pontas de prova, ímã, biblioteca, formas de onda e multímetro |
| Caixa deitada, sobre o desenho | componentes básicos, para colocar com um clique |
| À direita | **Propriedades** do componente selecionado |
| Embaixo do desenho | as folhas do projeto, em abas |
| Barra de baixo | avisos do circuito |

- Passe o mouse sobre um ícone para ver o nome e a tecla dele.
- As duas caixas podem ser arrastadas pelos pontinhos. O último botão de cada uma a deixa em pé ou deitada.
- Para ganhar espaço, esconda os painéis com **Ctrl+1** a **Ctrl+6** (veja [Atalhos](#atalhos)).

## Projetos e abas

![A janela Novo projeto](imagens/pt/novo-projeto.png)

Um projeto é uma **pasta sua** com o circuito dentro, num arquivo `.simc`. Você pode guardar na mesma pasta o programa do chip, datasheets e anotações.

1. Clique em **Novo projeto** (ou **Ctrl+N**).
2. Escreva o **Nome** e confira a pasta em **Salvar em**.
3. Em **Começar com**, escolha **Em branco** ou um exemplo.
4. Clique em **Criar projeto**. Depois, **Ctrl+S** salva.

- **Circuito rápido** abre um editor vazio, sem criar pasta. O lugar é escolhido ao salvar.
- Em **Projetos recentes**, o **×** do cartão tira o projeto da lista, mas não apaga o arquivo.
- **Ctrl+Tab** passa para o próximo circuito e **Ctrl+W** fecha a aba.
- Para levar peças de um projeto para outro: selecione, **Ctrl+C**, troque de aba, **Ctrl+V**.

## Montar um circuito

### Colocar componentes

Os mais usados estão na caixa de componentes básicos: tensão, gerador, terra, resistor, capacitor e indutor. Clique na peça e depois no desenho.

Os outros estão na biblioteca. Aperte **A**, digite parte do nome e dê **Enter**.

![A biblioteca, com a busca por "diodo"](imagens/pt/biblioteca.png)

O componente segue o mouse. Cada clique põe uma cópia, **R** gira, **X** espelha e **Esc** termina.

### Ligar com fios

1. Aperte **W** e clique num pino.
2. Cada clique dobra o fio. A tecla **Espaço** troca a direção da dobra.
3. Clique em outro pino, ou em outro fio, para terminar. **Esc** cancela.

Perto de um pino o fio gruda e mostra o nome dele. Para ajustar um fio pronto, arraste o meio de um trecho ou a ponta.

### Ligar sem fio, com rótulos

Aperte **L**, clique num fio ou pino e dê um nome. Pontos com o **mesmo nome** ficam ligados, mesmo longe um do outro. Dê dois cliques no rótulo para mudar o nome.

### Mudar os valores

Clique no componente e mude os campos em **Propriedades**. Dá para escrever do jeito curto:

| Letra | Quer dizer | Exemplo |
|---|---|---|
| `M` | milhão (mega) | `2,2M` |
| `k` | mil | `10k` ou `4k7` |
| `m` | milésimo (mili) | `100m` |
| `u` | milionésimo (micro) | `10u` |
| `n`, `p` | nano, pico | `100n`, `22p` |

> **Atenção:** `M` é mega e `m` é mili. O ponto e a vírgula são o separador decimal, então `10.000` quer dizer 10. Para dez mil, escreva `10k`.

### Exercício: seu primeiro circuito

Um capacitor carregando e descarregando.

1. Crie um projeto em branco.
2. Na caixa de componentes básicos, coloque um **Gerador**, um **Resistor**, um **Capacitor** (aperte **R** antes, para ficar em pé) e um **Terra**.
3. Com **W**, ligue o gerador ao resistor, o resistor ao capacitor e o capacitor ao terra.
4. Clique no gerador. Em **Forma de onda** escolha **PWM**, com nível baixo `0`, nível alto `5`, frequência `20` e ciclo de trabalho `50`.
5. Ponha `1k` no resistor e `10u` no capacitor.
6. Aperte **P** e clique no fio de cada lado do resistor. São os canais CH1 e CH2.
7. Aperte **F5**. A janela do osciloscópio abre com as duas ondas.

![O circuito do exercício, com as pontas CH1 e CH2](imagens/pt/primeiro-circuito.png)

O CH1 é a onda quadrada do gerador. O CH2 é a tensão do capacitor, que sobe até uns 4,6 V e desce de novo.

## Folhas, textos e impressão

![Um circuito dentro da folha, com moldura e legenda](imagens/pt/folha.png)

- **Folha:** em **Arquivo → Folha do esquema…** escolha o papel (A4 a A0) e preencha título, empresa, autor e logo. Dois cliques na legenda mudam os dados.
- **Retângulo (Q)** e **texto (T)** servem para separar as partes e escrever explicações. Eles não mudam a simulação.
- **Várias folhas:** o **+** embaixo do desenho cria outra. Cada folha é um circuito separado. Para duas funcionarem como um só, clique em **Ligar folhas** e ponha rótulos (**L**) com o mesmo nome nas pontas que passam de uma para a outra.
- **Imprimir:** **Ctrl+P** faz um PDF com todas as folhas, no tamanho do papel, colorido ou em preto e branco. Na impressora, escolha 100 %.

## Simular

### Os dois modos

Escolha na barra de cima, à esquerda.

| | **Modo interativo** | **Modo SPICE** |
|---|---|---|
| Para quê | mexer e ver na hora | analisar as curvas |
| Ao apertar F5 | o desenho trava e o circuito funciona | roda uma vez, pelo **Tempo total** |
| Botões, chaves, potenciômetros | respondem ao mouse | ficam parados |
| Para ver um sinal | ponta de prova (**P** ou **I**) | clique num fio (tensão) ou componente (corrente) |
| Para voltar a editar | **Parar** | é só editar |

No modo interativo:

- **Chave:** um clique liga ou desliga.
- **Potenciômetro:** clique na metade esquerda ou direita, ou use a roda do mouse.
- **Joystick:** arraste a alavanca.

### As análises

| Análise | O que mostra |
|---|---|
| **Transitório** | os sinais ao longo do tempo. É a mais usada |
| **Ponto de operação** | as tensões e correntes paradas (DC) |
| **Resposta em frequência (AC)** | como o circuito responde a cada frequência |
| **Varredura DC** | o que acontece quando o valor de uma fonte varia |

### Avisos

O PiscaLab avisa quando um pino está solto ou falta o terra. O aviso aparece no desenho e na barra de baixo, e **nunca impede** de simular. Circuitos analógicos precisam de um **Terra**.

### Quanto tempo a simulação roda

No modo interativo ela roda até você apertar **Parar**. O gráfico guarda o último minuto. Para ver o começo, pare antes disso ou use o modo SPICE.

## Instrumentos

### Osciloscópio

Aperte **P** e clique num fio para medir tensão, ou **I** e clique num componente para medir corrente. Cada ponta vira um canal. A janela abre com **Ctrl+3** ou com dois cliques na ponta.

![O osciloscópio, no modo interativo](imagens/pt/osciloscopio.png)

- **Ajustar** escolhe sozinho as escalas. É o primeiro botão a tentar.
- **V/div**, **Posição**, **Tempo/div** e **Nível** são botões giratórios: arraste ou use a roda do mouse.
- **Auto** mostra a última varredura e **Único** mostra o primeiro disparo.
- **Linhas:** com **Tempo** ligado, clique no gráfico para pôr a linha A e **Shift+clique** para a B. O app mostra a diferença entre elas.
- A tabela traz máximo, mínimo, média, RMS, pico a pico e frequência.

No modo SPICE a mesma janela vira um gráfico comum, com a lista de sinais ao lado.

![O gráfico no modo SPICE](imagens/pt/osciloscopio-rc.png)

### Voltímetro e amperímetro

Estão no grupo **Instrumentos** da biblioteca e são ligados com fio, como na bancada: o voltímetro em **paralelo** e o amperímetro em **série**.

![Voltímetro e amperímetro ligados do jeito certo](imagens/pt/voltimetro-amperimetro.png)

Ligados errado, eles avisam:

| Aviso | O que fazer |
|---|---|
| Amperímetro em paralelo | abra o circuito e ponha o amperímetro no caminho da corrente |
| Curto na fonte, fusível aberto | tire o amperímetro dos terminais da fonte |
| Fusível de 500 mA aberto | a corrente passou do limite do medidor; diminua a corrente |
| Voltímetro em série | ligue uma ponta em cada lado da peça |
| Polaridade invertida | não é erro; troque as pontas se quiser a leitura positiva |

### Multímetro

Abra com **Ctrl+4**. Clique em **Ponta +** e no ponto a medir, depois em **Ponta −** e na referência, que costuma ser o terra.

![O multímetro medindo a tensão do capacitor](imagens/pt/multimetro.png)

- **V DC** e **V AC** medem tensão. O **V DC** mostra o valor no instante da linha A do osciloscópio, ou no fim da simulação.
- **A DC** e **A AC** precisam de uma ponta de corrente (**I**) no circuito.
- **Ω** e **Diodo** medem com as fontes desligadas, como na bancada.

## Circuitos digitais

A biblioteca tem portas, flip-flops, contadores, registradores, decodificadores, somadores e memórias. Para as entradas, use a **Chave lógica (0/1)** e o **Gerador de clock**. Para as saídas, o **LED lógico** e os displays.

![Contador de 0 a 99 rodando no modo interativo](imagens/pt/contador-0-99.png)

No modo interativo cada pino mostra uma bolinha: **vermelha** em 0, **verde** em 1 e **cinza** se estiver solto ou em conflito.

Na barra de cima aparece a escolha **Digital**:

- **Rápido** simula só a lógica. É bom para circuitos grandes.
- **Preciso** usa tensões reais e permite misturar com resistores, LEDs e transistores.

### Analisador lógico

Use o **Modo SPICE**, aperte **F5** e abra a aba **Analisador lógico**. Os sinais com rótulos numerados, como Q0, Q1, Q2 e Q3, aparecem também juntos, em hexadecimal.

![O analisador lógico com o Contador de 4 bits, com o clock em 200 Hz](imagens/pt/analisador-logico.png)

> **Dica:** o clock do exemplo é lento. Para caber na tela, aumente a frequência do clock ou o **Tempo total**.

## Gerador de sinal

O **Gerador** tem um pino só: encoste num fio e aquele ponto recebe o sinal, em relação ao terra. Ele começa como tensão contínua. Clique nele e escolha a **Forma de onda**: seno, cosseno, quadrada, PWM, triangular, dente de serra, pulso, degrau, exponencial, AM, FM ou ruído.

![O gerador com sinal PWM. O gráfico pequeno mostra como o sinal fica](imagens/pt/gerador.png)

## Microcontroladores

O chip roda **o seu programa**, o mesmo que você gravaria na placa. Você compila na ferramenta de sempre e escolhe o arquivo no PiscaLab.

### ATmega328P e outros AVR

1. Coloque o **ATmega328P**, do grupo **Microcontroladores**. Os pinos ficam na mesma posição do chip real.
2. Ligue **VCC** em 5 V e **GND** no terra. Sem alimentação o chip não roda.
3. Clique no chip e, em **Propriedades**, clique em **Programa…** e escolha o arquivo `.hex` ou `.elf`.
4. Confira o **Clock**. Ele tem de ser o mesmo para o qual o programa foi compilado (16 MHz no Arduino Uno). O cristal não precisa estar no desenho.
5. Escolha **Modo interativo** e aperte **F5**.

![O chip selecionado, com o programa em Propriedades](imagens/pt/atmega328p-programa.png)

**De onde vem o `.hex`?** Na IDE do Arduino 2, use **Rascunho → Exportar Binário Compilado**. O arquivo aparece numa pasta `build`, dentro da pasta do seu rascunho. Use o que **não** tem `with_bootloader` no nome.

| Pino do Arduino Uno | Pino do ATmega328P |
|---|---|
| D0 a D7 | PD0 a PD7 |
| D8 a D13 | PB0 a PB5 |
| A0 a A5 | PC0 a PC5 |

Também estão prontos: ATmega328, 168P, 88P, 8, 16, 32, 644P, 1284P e 2560; ATtiny85, 84 e 2313.

O simulador de AVR é nosso, escrito do zero a partir dos datasheets, e já vem no app.

**Quer simular também o clock?** Em **Propriedades → Fonte do clock**, escolha o oscilador interno, o cristal ou um sinal externo, ou digite o fuse baixo que você grava no chip. Um ATmega328P novo, com o fuse `0x62`, roda a 1 MHz, e aqui também. Veja o exemplo **ATmega328P com cristal**.

### ESP32

Há módulos (alimentados com **3,3 V**) e placas (com **5 V** no pino 5V) do ESP32, do ESP32-C3 e do ESP32-S3. O arquivo do programa é o `.bin`: na IDE do Arduino, o mesmo **Exportar Binário Compilado**; no ESP-IDF, `build/<nome do projeto>.bin`, sem tirar da pasta `build`.

> Quem instalou pelo `PiscaLab.deb` já tem o simulador do ESP32. Quem compilou o código precisa rodar `make esp32` uma vez.

| | ESP32 | ESP32-C3 | ESP32-S3 |
|---|---|---|---|
| Pinos, PWM, leitura analógica, serial | sim | sim | sim |
| Displays em I²C e telas em SPI | sim | sim | sim |
| HC-SR04, DHT11 e teclado 4x4 | sim | sim | sim |
| LED RGB da placa | não | sim | sim |
| Wi-Fi | liga, mas não acha rede | liga, mas não acha rede | o programa para |
| Módulos I²C e cartão SD | sim | sim | sim |
| Conversa com outro ESP32 ou com um AVR | sim | sim | sim |
| Bluetooth | não | não | não |

### STM32 (Blue Pill)

A **Placa Blue Pill** é alimentada com **5 V** no pino 5V, e o chip **STM32F103C8** sozinho, com **3,3 V**. O programa pode ser `.elf`, `.hex` ou `.bin`, do STM32CubeIDE ou da IDE do Arduino. USB, CAN e os outros STM32 ainda não funcionam.

### Monitor serial

Aperte **Ctrl+6** ou dê dois cliques no chip. Você lê o que o programa escreve, digita para ele e, em **Gráfico**, vê os números em curvas.

![O Monitor serial com o gráfico](imagens/pt/monitor-serial.png)

Para dar nome às curvas, o programa escreve linhas como `pot:512,limite:300`. O exemplo **Monitor serial com o ATmega328P** mostra tudo funcionando.

### Compilou de novo?

Com a simulação rodando no modo interativo, o PiscaLab percebe o arquivo novo e recomeça com ele em cerca de 1 segundo. Na IDE do Arduino, use **Exportar Binário Compilado** a cada mudança.

O que o programa grava na EEPROM do AVR, ou com `Preferences` no ESP32, continua lá no próximo **Rodar**. Salve o projeto para guardar esses dados. **Apagar dados**, nas propriedades do chip, deixa a memória como nova.

### Dois chips conversando

Entre chips AVR funcionam as três ligações, como na bancada:

| Ligação | Como ligar no ATmega328P | Exemplo |
|---|---|---|
| Serial | TX de um no RX do outro (PD1 com PD0) | **Dois ATmega328P conversando** |
| I²C | SDA com SDA (PC4), SCL com SCL (PC5) e um resistor de 4,7 kΩ de cada fio para o 5 V | **Dois ATmega328P no mesmo I²C** |
| SPI | MOSI, MISO e SCK com os de mesmo nome, e SS numa saída do mestre | **Dois ATmega328P no SPI** |

Ligue também o **GND** dos dois no mesmo ponto. Dá para usar mais de dois chips.

O **ESP32** também conversa pelos fios:

- **Com outro ESP32:** pela serial. O exemplo **Dois ESP32 conversando** mostra como, com a `Serial2` (RX no 16 e TX no 17).
- **Com um AVR:** por serial, I²C ou SPI. No I²C e no SPI o ESP32 é sempre o mestre.
- **Tensão:** o ESP32 trabalha em 3,3 V. Na placa de verdade, baixe o TX de 5 V do Arduino com dois resistores, de 1 kΩ e 2 kΩ. O app avisa, mas roda.

## Displays, joystick e motores

Os exemplos prontos mostram as ligações. O jeito mais rápido é abrir um deles e trocar o programa.

![LCD 16x2 ligado num ATmega328P](imagens/pt/atmega328p-lcd.png)

- **LCD 16x2 e 20x4:** com fios ou I²C. No LCD com fios, ligue o **RW** no terra e use um potenciômetro no **V0** para o contraste.
- **OLED 128x64:** I²C ou SPI, em 3,3 V ou 5 V.
- **Telas coloridas (TFT):** ILI9341, ST7735 e ST7789, em SPI e **3,3 V**. Ligue também o pino **LED**, que é a luz de fundo.
- **Matriz de LED:** 8x8 e 32x8, com o MAX7219, em 5 V.
- **7 segmentos:** de 1 e de 4 dígitos. Use resistores, como na bancada.
- **Endereço I²C:** tem de ser igual no programa e nas propriedades do display. Se não for, o app avisa.

![Joystick movendo dois servos](imagens/pt/joystick-servos.png)

Arraste a alavanca do joystick com a simulação rodando. Em **Propriedades → Ao soltar** você escolhe se ela volta ao centro.

![ESP32 com tela colorida](imagens/pt/tela-colorida.png)

## Sensores, teclado e cartão SD

O programa é o mesmo da placa de verdade, inclusive com as bibliotecas do Arduino. Rode e **arraste o valor no desenho** do sensor.

![Relógio e estação do tempo: dois módulos e o LCD nos mesmos dois fios](imagens/pt/estacao-do-tempo.png)

| Peça | O que faz | Funciona com |
|---|---|---|
| HC-SR04 | distância | AVR e ESP32 |
| DHT11 | temperatura e umidade | AVR e ESP32 |
| Teclado 4x4 | segure a tecla com o mouse | AVR e ESP32 |
| BMP280, MPU6050, BH1750 | pressão, inclinação e luz, em I²C | AVR, STM32 e ESP32 |
| DS3231, 24C32 | relógio e memória, em I²C | AVR, STM32 e ESP32 |
| Cartão SD | o programa grava e lê arquivos, em SPI | AVR com SPI e ESP32 |

- Os módulos I²C já trazem os resistores. Ligue SDA e SCL direto.
- No ESP32, o pino ECHO do HC-SR04 precisa de um divisor: 1 kΩ em série e 2 kΩ para o terra.
- **Cartão SD:** depois de **Parar**, clique no cartão para ver os arquivos, salvar no computador ou pôr um seu. O exemplo **ESP32 com BMP280 e cartão SD** grava a temperatura num arquivo.

## Placa de circuito impresso (PCB)

O circuito vira uma placa, no mesmo arquivo do projeto.

![A placa do Pisca LED, pronta](imagens/pt/placa.png)

### Fazer a primeira placa

1. Abra o exemplo **ATmega328P piscando um LED** e aperte **F6** (ou clique em **Placa (PCB)**). As linhas amarelas são as ligações que faltam.
2. Clique em **Fazer a placa**. O app arruma as peças, desenha as trilhas e ajusta o tamanho.
3. Confira a aba **Avisos**. Os avisos não impedem de salvar nem de exportar.
4. Aperte **F7** para ver em 3D. **F6** volta ao circuito.

Mudou o circuito? Abra a placa de novo: o app diz o que entrou e o que saiu.

### Fazer à mão

| Ação | Como |
|---|---|
| Mover, girar, passar para o outro lado | arraste, **R**, **F** |
| Desenhar trilha | **W**, clique num pino, nos cantos e no outro pino |
| Trocar de face no meio da trilha | **V** |
| Completar o resto no automático | **Rotear → Rotear o que falta** |

Na aba **Regras** você escolhe trilhas numa face ou nas duas, o tamanho máximo, a forma da placa e o plano de terra. O botão **Contorno** desenha a borda com linhas, arcos e círculos, com o mouse ou digitando as medidas.

### Acertar com a peça de verdade

O desenho dos furos tem de bater com a peça que você comprou.

- **Escolher em 3D…**, nas propriedades, mostra os formatos vendidos daquela peça.
- Se a sua não estiver lá, abra a lista de encapsulamentos e use **Criar ou importar…**, com as medidas do datasheet ou um arquivo `.kicad_mod` do KiCad.
- Antes de fabricar, imprima a placa em tamanho real e encoste as peças no papel.

![A mesma placa em 3D](imagens/pt/placa-3d.png)

### Largura da trilha

Na aba **Corrente**, **Medir na simulação** calcula a largura de cada ligação pela norma IPC-2221, com uma folga que você escolhe. Se for ligar um motor ou outra carga fora da placa, digite a corrente dela.

### Exportar

| Em **Exportar** | Para quê |
|---|---|
| **Para a fábrica (Gerber, .zip)…** | mandar no site de uma fábrica de placas |
| **Para fazer em casa (PDF em tamanho real)…** | transferir para a chapa e corroer |
| **Para fresar numa CNC (G-code)…** | máquinas com controle GRBL, um arquivo por ferramenta |
| **Lista de peças (.csv)…** | comprar os componentes |

Para fazer em casa ou fresar, escolha antes **Em casa** na aba **Regras**: as trilhas ficam mais largas.

> **Atenção:** esta é a primeira versão com placa. Os arquivos foram conferidos por programas, mas ainda não em uma placa fabricada ou fresada. Confira o desenho no site da fábrica antes de pagar e faça um teste antes de pedir muitas.

### Conectores

A biblioteca tem barras de pinos, borne, JST, ICSP, jack P4, USB-C (só energia) e jack P2. O jack P4 e o USB-C também **alimentam a simulação**. Num USB-C de verdade, ponha um resistor de 5,1 kΩ de cada pino CC para o terra. O exemplo **Placa de alimentação** mostra como usar.

## Criar os seus componentes

O que você cria fica em **Minha biblioteca**, só no seu computador. Atualizar ou remover o PiscaLab não mexe nela.

### Guardar uma peça ajustada

Mude os valores de um componente do circuito e clique em **Salvar na minha biblioteca…** no painel.

### Diodo ou transistor com os números do datasheet

Abra **Arquivo → Editar modelo de semicondutor…** e escolha uma peça parecida. Digite os valores do datasheet e veja a curva mudar na hora. Se o datasheet não traz um número, deixe o campo vazio: o app usa o padrão e avisa.

![O editor de semicondutores](imagens/pt/semicondutor.png)

Termine com **Salvar como meu componente**. Se a mesma peça tem outro fabricante ou encapsulamento, use **Nova variante**.

### A partir do PDF do datasheet

1. Abra **Arquivo → Ler datasheet em PDF…** e clique em **Abrir PDF…** para escolher o arquivo.
2. Na aba **1 · Valores das tabelas**, confira o tipo e o código, e marque as linhas que quer usar. Clicar numa linha mostra de onde o número saiu.
3. Se for diodo, na aba **2 · Pontos do gráfico**, marque os eixos e clique em 3 pontos ou mais da curva.
4. Clique em **Salvar na Minha biblioteca…** e dê um nome.

O app só sugere: confira os números antes de usar.

### Modelo do fabricante

**Arquivo → Importar modelo do fabricante…** abre arquivos `.lib`, `.model`, `.cir` e `.txt` baixados do site dele. Confira em qual nó entra cada pino. O teste de polaridade avisa se um diodo ou transistor bipolar estiver com os pinos trocados.

### Um chip ou uma placa inteira

**Arquivo → Criar componente…** monta uma peça com os pinos que você quiser.

![A tela Criar componente, com uma placa de ATmega328P](imagens/pt/criar-componente.png)

1. Dê um nome.
2. Monte a tabela de pinos. **Preencher…** já traz os pinos do chip ou de uma placa.
3. Escolha como a peça funciona: **Microcontrolador**, **Modelo SPICE**, **Digital** ou **Circuito de outros componentes**.
4. Confira a lista **Verificar**. Ela só avisa, nunca bloqueia.
5. Clique em **Salvar componente**. **Exportar pacote (.zip)** gera um arquivo para mandar a outra pessoa.

### Organizar as bibliotecas

**Arquivo → Bibliotecas de componentes…** cria, importa, exporta e liga ou desliga bibliotecas. Quando a mesma peça existe em duas, vale a que está mais acima na lista.

## Tema e idioma

Escolha embaixo, à esquerda, na tela inicial, ou no menu **Preferências**. Há cinco temas (Escuro, Claro, Papel, Violeta e Alto contraste) e três idiomas (português, inglês e mandarim tradicional). A troca é na hora e o circuito não muda.

## Versão nova

No canto de cima, à direita, ficam o botão **Relatar um defeito** e a versão que você está usando. Quando sai uma versão nova, aparece ali o botão **Atualizar para…**. Ele abre a página com o que mudou e o instalador. Nada é instalado sozinho, e os seus circuitos e componentes continuam no lugar.

Para saber disso, o PiscaLab pergunta ao GitHub, uma vez por dia, qual é a última versão. Nenhum dado seu ou do circuito vai junto. Para desligar, desmarque **Ajuda → Avisar quando houver versão nova**.

## Quando algo não funciona

| O que acontece | O que conferir |
|---|---|
| O LED não pisca e fica parado | A barra de cima está em **Modo SPICE**. Troque para **Modo interativo** |
| O chip não roda | Falta VCC, GND ou o programa. O app diz qual, no desenho |
| O programa roda rápido ou devagar demais | O **Clock** é diferente do usado para compilar, ou o fuse divide por 8 |
| O LCD fica apagado ou sem letras | **RW** no terra, contraste no **V0** e os pinos do programa |
| O display I²C não mostra nada | Endereço diferente, ou SDA e SCL trocados |
| A tela colorida fica preta ou branca | Preta: falta tensão no pino **LED**. Branca: CS, DC, RST, clock ou dados no pino errado |
| O Monitor serial mostra letras trocadas | Os dois lados com velocidades diferentes, ou o clock errado |
| O ESP32 não liga | Módulo precisa de 3,3 V. Se compilou o código, rode `make esp32` |
| Não consigo mover nem apagar peças | A simulação está rodando. Clique em **Parar** |
| O resistor ficou com o valor errado | `M` é mega e `m` é mili; `10.000` vale 10 |
| A simulação está lenta | Diminua as **Amostras**, ou use **Digital: Rápido** se for só lógica |
| Os sinais aparecem como X | Entrada solta, ou flip-flop que ainda não recebeu reset |

## O que ainda não faz

- **Placa:** uma ou duas faces, sem recortes no meio e sem abrir desenho DXF.
- **Entre chips:** a conversa por serial, I²C e SPI funciona entre AVR e ESP32, não no STM32. Dois ESP32 conversam só pela serial.
- **ESP32:** sem Bluetooth, sem rede Wi-Fi. No I²C e no SPI ele é sempre o mestre.
- **STM32:** só o F103, sem USB nem CAN.
- **AVR:** o bootloader não roda. Use o `.hex` sem ele.
- A curva a partir do gráfico do datasheet funciona só para diodos.

O PiscaLab é um projeto novo. Confira os resultados antes de usar em algo importante.

## Atalhos

| Ação | Tecla |
|---|---|
| Rodar | F5 |
| Adicionar componente | A |
| Fio | W |
| Rótulo | L |
| Retângulo · texto | Q · T |
| Ponta de tensão · de corrente | P · I |
| Mover | M ou arrastar |
| Girar · espelhar | R · X |
| Apagar | Del |
| Copiar · colar | Ctrl+C · Ctrl+V |
| Desfazer · refazer | Ctrl+Z · Ctrl+Shift+Z |
| Selecionar tudo | Ctrl+A |
| Cancelar · voltar a selecionar | Esc |
| Zoom · mover a tela | roda do mouse · botão do meio |
| Ajustar à tela | F |
| Novo projeto · abrir · salvar | Ctrl+N · Ctrl+O · Ctrl+S |
| Exportar o esquema em PDF | Ctrl+P |
| Placa (PCB) · vista 3D | F6 · F7 |
| Próximo circuito · fechar a aba | Ctrl+Tab · Ctrl+W |
| Barra lateral | Ctrl+1 |
| Propriedades | Ctrl+2 |
| Resultados | Ctrl+3 |
| Multímetro | Ctrl+4 |
| Componentes básicos | Ctrl+5 |
| Monitor serial | Ctrl+6 |
| Lista de atalhos | F1 |

## Ajude a fazer o PiscaLab {.page}

O PiscaLab começou com uma pessoa só, e uma pessoa só não consegue fazer tudo. Se você gostou, venha fazer junto. Não precisa ser especialista.

### Sem programar

- **Use e conte o que aconteceu.** Um defeito bem descrito já ajuda muito.
- **Teste com a sua placa.** Monte o mesmo circuito na bancada e no PiscaLab, e avise se der diferente.
- **Melhore os textos.** Corrija a tradução, o manual ou comece um idioma novo.
- **Crie componentes e exemplos** e mande para os outros usarem.
- **Ensine.** Um vídeo ou uma aula com o PiscaLab traz mais gente.

### Programando

O código é em C++17 com Qt 6. Estas são as partes em que mais falta ajuda:

| O que falta | Para quem gosta de |
|---|---|
| Conversa entre chips no STM32, e ESP32 como escravo no I²C e no SPI | embarcados |
| Testar os Gerber e o G-code numa placa de verdade | fazer placas |
| Curva de transistores a partir do datasheet | eletrônica analógica |
| Mais chips, como outros STM32 e ESP32 | microcontroladores, emuladores |
| Recortes na placa e contorno vindo de DXF | algoritmos, interface |

### Como começar

1. Na página do projeto no GitHub, abra a aba **Issues** e conte o que você quer fazer. Assim duas pessoas não fazem a mesma coisa.
2. Copie o projeto para a sua conta com **Fork**, baixe e rode `make all`.
3. Comece por algo pequeno. Rode `make ci` e mande com **Pull request**.


## Licença e ajuda {.page}

O PiscaLab é software livre, com licença GPL-3.0 ou posterior.

### Achou um defeito?

1. Com o circuito aberto, vá em **Ajuda → Relatar um defeito…** e conte o que aconteceu e o que você esperava.
2. Desmarque o que você não quer mostrar e clique em **Salvar pacote**. O PiscaLab faz um `.zip` com o circuito, o programa do chip, o log e a versão.
3. Na página do projeto no GitHub, abra **Issues → New issue**, escolha o formulário no seu idioma e arraste o `.zip` para dentro dele. É preciso ter uma conta no GitHub, que é grátis.

O PiscaLab não envia nada sozinho. O que você anexar no GitHub fica público, então não mande um programa que precise ficar em segredo.

Arduino, AVR, ESP32, STM32 e os outros nomes citados são marcas de seus donos. O PiscaLab não tem ligação com eles.
