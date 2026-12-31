# Guia das fases: como cada parte funciona

Uma seção por fase pronta. Cada seção tem duas partes: **como usar**, passo a
passo, e **o que acontece por dentro**. Este arquivo é atualizado sempre que
uma fase fica pronta.

Para compilar e abrir: `make all` (sempre que o código mudar; ele instala, compila
e testa só o que falta) e depois `make run`, ou o ícone do PiscaLab.

---

## Fase 0: esqueleto

**Como usar.**
- `make all` faz tudo: instala os pacotes que faltam, compila o simulador do
  ESP32 e o app, e roda os testes. O que não mudou ele pula.
- `make` compila só o app.
- `make test` roda os testes.
- `make ci` compila do zero numa pasta separada e roda todos os testes, como
  uma máquina limpa faria. Rode antes de mandar código para alguém.

**Por dentro.**
- O `Makefile` só chama o CMake.
- O código é dividido em módulos: `core`, `sim-analog`, `sim-digital`,
  `instruments`, `library`, `ui` e outros.
- O `core` não usa Qt, por isso dá para testar sem abrir janela.
- A pasta `tests/` tem um programa de teste por módulo (Catch2).
- O build nunca baixa nada da internet: tudo vem do `apt`.

---

## Fase 1: núcleo do circuito e ngspice

**Como usar.**
1. Monte um circuito.
2. Escolha a análise no topo:
   - **Ponto de operação:** tensões em DC.
   - **Transitório:** sinal ao longo do tempo. Você define o tempo total e o
     número de amostras.
   - **AC:** resposta em frequência.
   - **Varredura DC:** varia uma fonte.
3. Aperte **F5**.

**Por dentro.**
- O circuito da tela vira um modelo (componentes, pinos, nós).
- Desse modelo sai uma netlist SPICE em texto. Você nunca precisa escrever
  SPICE.
- A netlist vai para a biblioteca do ngspice (libngspice), que calcula tudo
  numa thread separada. Por isso a janela não trava.
- O resultado volta como vetores de números: tempo, tensões e correntes.
- O teste de aceite da fase: o RC de 1 kΩ e 10 µF dá 3,161 V em 10 ms.

---

## Fase 2: editor de esquema

**Como usar.**
- **A:** procura um componente. Clique nele e depois na tela; cada clique
  coloca uma cópia; **Esc** termina.
- **W:** fio. Cada clique dobra o canto; **Espaço** troca a direção do
  canto; **Enter** ou duplo clique termina.
- **R** gira, **X** espelha, **M** move, **Del** apaga.
- **Ctrl+Z** desfaz e **Ctrl+Shift+Z** refaz. O histórico fica no painel da
  direita.
- **P** põe uma ponta de tensão e **I** uma ponta de corrente.
- **Ctrl+1**, **Ctrl+2** e **Ctrl+3** escondem ou mostram os painéis. **F1**
  mostra todos os atalhos.
- Para mudar valores, selecione o componente e use o painel de
  propriedades. Não precisa contar zeros: veja
  [Valores curtos](#valores-curtos-k-m-u-e-3).

**Ajustar um fio que ficou torto ou comprido (como no Proteus).**
- Com a ferramenta **Selecionar**, pare o mouse em cima do fio. O cursor
  vira uma seta dupla.
- **Arrastar o meio de um trecho** move só aquele trecho, de lado (um trecho
  em pé anda para a esquerda ou direita; um deitado anda para cima ou baixo).
  Os trechos vizinhos esticam ou encolhem para acompanhar, e nenhum
  componente sai do lugar.
- **Arrastar a ponta do fio** leva a ponta para outro lugar. Solte em cima
  de um pino e o fio liga nele, sempre com cantos retos.
- Se a ponta do fio já estava ligada num pino, ela continua ligada: o app
  cria um canto novo em vez de soltar a ligação.
- Cada ajuste é um passo do histórico ("Ajustar fio" ou "Mover ponta do
  fio"), então **Ctrl+Z** desfaz.

**Por dentro.**
- As ligações são calculadas pela posição: um fio que termina num pino ou em
  outro fio liga os dois.
- O ajuste de fio fica no núcleo (`Schematic::dragWireSegment` e
  `dragWirePoint`): ele move os pontos do trecho, mantém as pontas ligadas,
  junta pontos repetidos e trechos em linha reta.
- Avisos de montagem (pino solto, falta de terra) aparecem na tela e na barra
  de status, mas não impedem de simular.
- O esquema é salvo em `.simc`, um arquivo JSON (ver `formato-esquema.md`).

---

### Em qualquer tela

**Como usar.** O app abre maximizado: ocupa o monitor todo e mantém a barra do
sistema e os botões da janela. Não há nada para configurar.
- **Tela pequena** (a partir de 1024×600): **Rodar** e **Parar** ficam sempre à
  vista. Se faltar largura, some primeiro o "passo de…", depois o tempo da
  simulação, e por último a análise desce para uma segunda linha. A caixa de
  ferramentas usa duas colunas quando a tela é baixa.
- **Tela grande:** os cartões da tela inicial crescem e o circuito aberto
  enche o espaço.
- **Tela de alta densidade (4K):** o app segue a escala escolhida no sistema
  (125%, 200%…).
- Uma janela que não cabe na tela ganha barra de rolagem.

**Por dentro.**
- `main.cpp` abre com `showMaximized()`. `ScreenFit` mede o monitor em que a
  janela está, não o principal.
- `MainWindow::fitTopBar()` decide o que cabe na barra de cima.
- O desenho é reajustado quando a janela muda de tamanho, a menos que você já
  tenha mexido no zoom ou na posição.

---

## Fase 3: instrumentos

**Como usar.**
1. Coloque um **Voltímetro** ou um **Amperímetro**, que ficam no grupo
   Instrumentos.
2. Ligue-o com fio, como num circuito de verdade: o voltímetro em paralelo e
   o amperímetro em série.
3. Rode a simulação. O display mostra a leitura.
4. Se o instrumento estiver ligado errado, a moldura muda de cor e a mensagem
   explica como corrigir. Passe o mouse sobre ele para ler a mensagem
   inteira.

**Por dentro.**
- O voltímetro é um resistor de 10 MΩ.
- O amperímetro é uma fonte de 0 V mais 0,05 Ω, com fusível de 500 mA.
- O programa confere a ligação pelos nós:
  - amperímetro em paralelo com uma carga;
  - amperímetro direto na fonte (curto);
  - voltímetro em série;
  - polaridade invertida.
- Quando precisa, o programa simula de novo, sem o amperímetro ou com o
  fusível aberto, para mostrar o que aconteceria.
- Detalhes em `instrumentos.md`.

### Osciloscópio (o painel da Imagem 1)

**Como usar.**
1. Coloque pontas de tensão (**P**) ou de corrente (**I**). Cada uma vira um
   canal: CH1, CH2…
2. Escolha **Transitório** e rode (F5). Abra os resultados com **Ctrl+3**.
3. Na aba **Formas de onda**, à direita, fica o painel **Osciloscópio**:
   - **V/div** de cada canal: quanto vale cada quadradinho na vertical;
   - **posição** (div): sobe ou desce o traço (o `1▸` à esquerda marca o 0);
   - **DC/AC**: AC tira o valor médio, para ver só a variação;
   - **tempo/div**: quanto tempo vale cada quadradinho na horizontal;
   - **Disparo**: canal, borda ↑/↓ e nível. É o que deixa a onda parada na
     tela, começando sempre no mesmo ponto;
   - **Auto** mostra a última onda; **Único** mostra só a primeira;
   - **Ajustar** escolhe tudo sozinho.
4. **Cursores:** clique no gráfico para fixar o cursor A; Shift+clique (ou
   botão direito) fixa o B e mostra Δt, a frequência 1/Δt e a diferença de
   cada canal. Duplo clique apaga.
5. A tabela embaixo mostra máximo, mínimo, média, RMS, pico a pico e
   frequência de cada canal.

**Por dentro.**
- O ngspice entrega a simulação inteira; o osciloscópio escolhe que pedaço
  mostrar. O disparo procura onde o sinal cruza o nível na borda escolhida
  e coloca esse ponto a 1 divisão da esquerda.
- O "Ajustar" calcula a escala para o sinal ocupar umas 6 divisões e o
  tempo para mostrar uns 3 períodos. Ele roda sozinho quando os canais ou o
  tempo total mudam; fora isso o app mantém o que você ajustou.

### Multímetro com pontas (Imagem 1)

**Como usar.**
1. Abra o painel **Multímetro** com **Ctrl+4** (ou Ver → Multímetro). Ele
   também abre sozinho quando há uma ponta dele no desenho.
2. Clique em **Ponta +** e depois no ponto que quer medir (ponta vermelha,
   "DMM +"). Clique em **Ponta −** e depois no terra (ponta preta, "DMM −").
   Colocar de novo só muda a ponta de lugar.
3. Escolha o modo e rode (F5):
   - **V DC**: a tensão entre as pontas no instante do cursor do
     osciloscópio (ou no fim da simulação);
   - **V AC**: o valor eficaz (true RMS) da parte que varia;
   - **Ω**: a resistência entre as pontas, medida com as fontes desligadas,
     como se faz na bancada;
   - **Diodo**: cerca de 0,6 V num diodo de silício com a vermelha no
     anodo; OL se estiver aberto ou invertido;
   - **A DC / A AC**: a corrente da **pinça** (Ponta I). Pontas num ponto
     não medem corrente; para medir em série, use o amperímetro.
4. **Auto-faixa** escolhe a faixa sozinha. Numa faixa fixa, um valor acima
   dela mostra **OL**, como no aparelho real.
5. Faltou uma ponta: o display fica em `----` e a nota diz qual falta.

**Por dentro.**
- As pontas não mudam o circuito: o app só faz a conta V(+) − V(−) com o
  resultado da simulação.
- Para Ω e diodo, o app simula de novo uma cópia do circuito com todas as
  fontes zeradas e uma fonte de 1 mA entre as pontas. R = V / 1 mA.
- O display imita um medidor de 3½ dígitos (até 1999): a faixa define as
  casas decimais. Por isso 3,3 V aparece como "3,30" (faixa de 20 V).

---

## Fase 7: circuitos digitais (adiantada)

**Como usar.**
1. Monte com portas, flip-flops, contador, **gerador de clock**, **chave
   lógica** (clique para trocar 0/1) e **LED lógico**.
2. Ao lado das amostras aparece a escolha **Digital: Rápido / Preciso**.
3. Aperte F5. O **analisador lógico** mostra os sinais, e os barramentos
   aparecem em hexadecimal (Q[3:0]).
4. Durante a simulação o desenho trava. Só as entradas mudam: chaves, botão,
   potenciômetro e chave comutadora. **Parar** libera a edição.

**Por dentro.**
- **Rápido:** um simulador de eventos próprio, só com lógica (níveis 1, 0, Z
  e X). Bom para circuitos grandes.
- **Preciso:** tudo vai para o ngspice, com os modelos digitais do XSPICE e
  pontes entre o lado analógico e o digital.
- Exemplo pronto: **Arquivo → Abrir exemplo → Contador de 4 bits**.

**Mais componentes (dezembro de 2026).** A pedido do usuário entraram 60 peças
comuns em apostilas: portas de 3 e 4 entradas, decodificadores, codificadores,
somadores, comparadores, ULA, registradores, contadores, RAM e display
hexadecimal. A lista, as regras dos pinos e quatro exemplos estão em
[componentes-digitais.md](componentes-digitais.md).

**Ao vivo, com bolinhas (dezembro de 2026).** No **Modo interativo** o circuito
digital agora roda em tempo real até **Parar**.
- *Como usar:* abra o exemplo **Contador de 0 a 99**, aperte **Rodar** e veja a
  contagem. Clicar numa chave vale na hora, sem recomeçar. Cada terminal mostra
  uma bolinha: **vermelha = 0**, **verde = 1**, cinza = solto ou em conflito. A
  legenda fica no canto de baixo do desenho.
- *Por dentro:* o modo Rápido calcula só os eventos até a hora do relógio de
  verdade e avisa a tela 25 vezes por segundo. O Preciso usa o motor dos
  microcontroladores, sem chip nenhum. A chave entra como uma mudança no meio da
  simulação, por isso flip-flops e contadores guardam o que tinham.
- O **gerador de clock** novo vem em 1 Hz, para dar para ver. O **Modo SPICE**
  continua rodando um tempo fixo e mostrando o gráfico inteiro.

**Ligação como na realidade (dezembro de 2026).** Antes, uma entrada sem fio
valia 0 e o contador funcionava com o `CLR` solto. Agora, sem fio não funciona.
- *Como usar:* abra **Contador de 4 bits** e aperte **Rodar**. Clique no botão
  **RESET** e segure: o `CLR` fica verde e a contagem vai a 0. Solte e ela
  recomeça. Para ver o que faz um fio, pare, apague o fio do `CLR` e rode de
  novo: as saídas ficam cinza e o app diz "Falta fio em: U1.CLR".
- *Entrada que você não usa:* ligue no `GND` (0) ou no `+5 V` (1).
- *O que pode ficar solto:* saídas, pinos que você não usa num microcontrolador,
  pinos NC e os que você marcar como "Solto" ao criar um componente.
- *Por dentro:* entrada sem fio leva o nível X, nem 0 nem 1, nos dois modos.
  Peça com clock, clear, set ou enable solto fica com todas as saídas em X.
- O botão real só existe no modo **Preciso**. Se estiver no Rápido, o app troca
  sozinho e avisa embaixo.
- Nos exemplos com ATmega328P entraram as ligações que a placa real pede: os
  dois `GND`, `AVCC` no +5 V e `RESET` com resistor de 10 kΩ.

---

## Fase 4: bibliotecas de componentes

### A ideia

Biblioteca é uma **pasta de componentes**. Cada componente é uma subpasta com
um arquivo de texto `componente.toml`. Esse arquivo diz:
- o que o componente é (por exemplo, "simula como um diodo");
- os valores dele;
- a pinagem;
- de onde os dados vieram.

O programa junta várias bibliotecas numa lista. A lista da esquerda mostra os
componentes de todas as bibliotecas ativas.

| Biblioteca | O que é | Pode mudar? |
|---|---|---|
| **Básica (comunidade)** | vem com o programa: 73 componentes ideais ou genéricos, sem nada de fabricante | não, é somente leitura |
| **Minha biblioteca** | os componentes que você salvou | sim, é sua |
| Outras | pastas que você criou, adicionou ou importou de um `.zip` | sim |

### Como usar: criar um componente seu (hoje)

1. Coloque no circuito o componente mais parecido. Por exemplo, para um
   1N4148, use o **Diodo genérico**.
2. Clique nele e troque os valores no painel da direita (Is, N, Rs…).
3. Clique em **Salvar na minha biblioteca…** e dê um nome, por exemplo
   "1N4148".
4. Pronto: ele aparece em azul no topo do grupo, na lista da esquerda, e pode
   ser usado em qualquer circuito.

Os números do datasheet entram de três formas: à mão, no painel de
propriedades; pela tela que calcula o modelo a partir de pontos do gráfico
(**Fase 6**); ou lidos do **PDF** (veja "Ler o datasheet em PDF", no fim
deste guia).

Criar um componente do zero, com desenho e pinos próprios, é a **Fase 8**.

### Como usar: a tela "Bibliotecas"

Abra pelo botão **Bibliotecas…**, embaixo da lista, ou em **Arquivo →
Bibliotecas de componentes…**.
- **Número 1, 2, 3…** é a prioridade. Se o mesmo componente existe em duas
  bibliotecas, vale a de número menor. Use **▲ Subir** e **▼ Descer**.
- **Ativa:** desligada, os componentes dela somem da lista. Os arquivos
  continuam lá.
- **+ Nova biblioteca:** cria uma pasta vazia onde você escolher, por exemplo
  para um projeto da faculdade.
- **+ Adicionar pasta existente:** usa uma pasta de biblioteca que você já
  tem, por exemplo uma que um colega mandou.
- **Exportar .zip…:** gera um `.zip` da biblioteca selecionada, para levar
  para outro computador.
- **Importar .zip…:** traz o `.zip` de volta.
  - Se for uma biblioteca inteira, ela vira uma biblioteca nova na lista.
  - Se forem componentes soltos, eles entram na Minha biblioteca.
- **Tirar da lista:** só tira da lista. Não apaga nada.

### Por dentro

- A Minha biblioteca fica em `~/.local/share/simcircuito/minha-biblioteca`.
- A ordem e o "Ativa" de cada biblioteca ficam em
  `~/.config/simcircuito/bibliotecas.toml`.
- A básica fica em `/usr/share/simcircuito/biblioteca-basica`. Enquanto você
  roda pelo `make run`, ela é lida da pasta `data/` do código.
- Regras que nunca são quebradas (há testes automáticos para elas):
  - abrir, listar, buscar e colocar componentes só **leem** os arquivos;
  - salvar nunca sobrescreve: se o nome já existe, vira `nome-2`;
  - importar nunca sobrescreve: se algo já existe, nada é importado;
  - desinstalar ou atualizar o programa não toca na sua biblioteca.
- Cada componente pode ter **variantes** (fabricante, encapsulamento,
  revisão), cada uma com seus valores e sua pinagem. A tela para escolher a
  variante vem na Fase 5.
- O formato completo do arquivo está em `formato-biblioteca.md`.

### Componentes da biblioteca básica (73)

| Grupo | Componentes |
|---|---|
| Passivos | resistor, capacitor, capacitor eletrolítico, indutor, potenciômetro, transformador, lâmpada |
| Fontes e terra | tensão DC, tensão AC, pulso, gerador de funções (seno, quadrada, triangular, dente de serra), bateria, corrente DC, corrente AC, pulso de corrente, 4 fontes controladas, terra |
| Semicondutores genéricos | diodo, zener, Schottky, LED (vermelho, verde, azul, amarelo, branco), ponte retificadora, NPN, PNP, MOSFET N e P, JFET N e P, SCR, TRIAC, DIAC |
| Circuitos integrados (ideais) | amplificador operacional, reguladores de 3,3 V, 5 V e 12 V |
| Portas lógicas | AND, OR, NOT, NAND, NOR, XOR, XNOR, buffer |
| Codificadores e decodificadores, Mux e demux, Aritmética, Memória, Contadores e registradores | ver [componentes-digitais.md](componentes-digitais.md) |
| Memória | latch SR, flip-flop D, JK e T |
| Blocos digitais | contador de 4 bits |
| Chaves | chave, botão, chave comutadora (3 pinos) |
| Chaves (novo) | joystick de 2 eixos com botão, teclado 4x4 |
| Sensores | HC-SR04 (distância), DHT11 (temperatura e umidade) |
| Motores | motor DC 12 V e 5 V (ideais), motor DC com parâmetros, servo 180°, motor de passo bipolar e unipolar |
| Entradas e saídas digitais | gerador de clock, chave lógica, LED lógico |

Como alguns deles funcionam:
- **LED:** escolha a cor numa lista. Cada cor tem a tensão direta típica
  (vermelho cerca de 2 V, azul e branco cerca de 3 V). Depois de simular, o
  LED **acende no desenho** se passar mais de 1 mA por ele.
- **Lâmpada:** você informa a tensão e a potência nominais e ela vira a
  resistência equivalente. Acende no desenho quando recebe mais de 1/3 da
  tensão nominal.
- **Zener:** ligue ao contrário (catodo no positivo). A "tensão de ruptura" é
  a tensão de regulação.
- **SCR, TRIAC e DIAC:** são modelos aproximados, montados com dois
  transistores.
  - O SCR dispara com um pulso no gate e fica conduzindo.
  - O TRIAC dispara com gate positivo ou negativo e conduz nos dois sentidos.
  - O DIAC dispara sozinho acima da tensão de disparo (32 V).
  - Use a análise **Transitório**: um tiristor depende do que aconteceu
    antes, e o ponto de operação sempre começa com ele desligado.
- **Amplificador operacional:** é ideal, com ganho de 100 000 e banda de
  1 MHz. A saída fica limitada às tensões ligadas em V+ e V−, então **ligue
  as alimentações**.
- **Gerador de funções:** escolha a forma de onda numa lista; amplitude é o
  valor de pico.
- **Chave comutadora:** liga o comum C em A ou em B. Clique para trocar,
  também durante a simulação.

### Motores

Para cada tipo de motor há uma versão **ideal**, que só pede os dados de
placa, e uma **com parâmetros**, em que você digita os números do datasheet.

| Componente | O que você informa | O que aparece ao simular |
|---|---|---|
| Motor DC 12 V e 5 V (ideal) | tensão e rotação nominais | a rotação em rpm, em cima do motor |
| Motor DC (com parâmetros) | R, L, Ke, inércia J, atrito B, torque da carga | a rotação em rpm |
| Servo motor 180° | ângulo máximo, pulso de 0° e do ângulo máximo, tempo para 60° | o ângulo em graus e um ponteiro |
| Motor de passo bipolar (4 fios) | polos do rotor, redução, R, L, Km, J, B | o ângulo do eixo e um ponteiro |
| Motor de passo unipolar (5 fios) | os mesmos, com o fio comum | o ângulo do eixo e um ponteiro |

Como usar:
- **Motor DC:** ligue numa fonte e rode o **Transitório**. Ele gira
  proporcional à tensão: com 6 V num motor de 12 V e 3000 rpm dá cerca de
  1500 rpm. Inverta a polaridade e ele gira ao contrário (rpm negativo).
- **Servo:** ligue V+ e GND na alimentação e mande no SIG um **gerador de
  pulso** de 50 Hz (20 ms). Um pulso de 1 ms leva a 0°, 1,5 ms a 90° e 2 ms a
  180°. Dê tempo de transitório para ele chegar (uns 0,5 s ou mais).
- **Motor de passo:** energize as bobinas em sequência (A, B, −A, −B) com
  fontes de pulso ou com chaves. Cada troca anda um passo (1,8° no bipolar
  de 200 passos). No unipolar, ligue o COM no + e acione A, B, C, D para o
  terra.
- **Polos do motor de passo:** no painel de propriedades, **Polos do rotor**
  aceita qualquer número (de 2 a 10 000) e **Redução** é a engrenagem até o
  eixo (1 = sem engrenagem). Passos por volta = 2 × polos × redução. Exemplos:
  100 polos e redução 1 = 200 passos (1,8°); 12 polos = 24 passos (15°);
  16 polos e redução 64 = 2048 passos (o 28BYJ-48). O texto embaixo do motor
  mostra os polos e os passos por volta.

Por dentro:
- **Motor DC:** o lado elétrico é R + L + uma força contraeletromotriz
  `Ke·ω`. O lado mecânico é o "circuito" análogo: o torque `Ke·i` carrega um
  capacitor que faz o papel da inércia, e um resistor faz o papel do atrito.
  A tensão nesse capacitor é a velocidade em rad/s. Na versão ideal o app
  calcula `Ke = V / (rpm·2π/60)` e usa R = 1 Ω, L = 1 mH.
- **Servo:** mede a largura do pulso no SIG (a média do pulso em 20 ms),
  transforma em ângulo e chega lá com o atraso definido pelo "tempo para
  60°".
- **Motor de passo:** cada bobina dá um torque que depende do seno do
  ângulo; a soma puxa o rotor para o próximo passo. O ângulo é a integral da
  velocidade.
- Os números da versão com parâmetros são só um começo. Troque pelos do seu
  datasheet e use **Salvar na minha biblioteca…** para guardar o seu motor.
- Ainda não tem motor AC (de indução). Ele pode entrar depois.

### Joystick para posicionar servos

O **Joystick (2 eixos e botão)** fica no grupo **Chaves** da biblioteca. Tem os
cinco pinos do módulo comum:

| Pino | Onde ligar |
|---|---|
| GND | terra |
| +5V | a alimentação do chip (5 V no ATmega, **3,3 V no ESP32**) |
| VRx | uma entrada analógica: esquerda = 0 V, centro = metade, direita = tensão do +5V |
| VRy | outra entrada analógica: baixo = 0 V, cima = tensão do +5V |
| SW | uma entrada digital com pull-up: apertado liga no GND |

O joystick **não vai direto no servo**: ele dá uma tensão, e o servo espera
um pulso. Quem converte é o programa do microcontrolador, como na vida real.

Passo a passo com o exemplo pronto:
1. Abra o exemplo **Joystick e dois servos** (tela inicial ou menu Arquivo →
   Abrir exemplo) e aperte **F5**.
2. Arraste a alavanca (o círculo). O eixo X move o servo M1 e o eixo Y o M2.
   O ângulo e o ponteiro de cada servo mudam ao vivo.
3. Segure **botão**: neste programa, ele leva os dois servos a 90°.
4. **Parar** devolve a alavanca à posição de antes de Rodar.

No painel de propriedades, **Ao soltar** escolhe entre *volta ao centro
(mola)*, como o joystick de verdade, e *fica onde soltar*, que é o do
exemplo e serve para deixar o servo parado numa posição. Os **Eixos X e Y**
definem a posição inicial. Direita e cima aumentam sempre, mesmo com a peça
girada ou espelhada.

Com a IDE do Arduino (placa Uno), o mesmo circuito funciona com este
programa. Use **Rascunho → Exportar binário compilado** e escolha o `.hex` em
**Programa…** no chip:

```cpp
#include <Servo.h>
Servo servoX, servoY;
void setup() {
  servoX.attach(9, 1000, 2000);
  servoY.attach(10, 1000, 2000);
  pinMode(2, INPUT_PULLUP);
}
void loop() {
  int x = map(analogRead(A0), 0, 1023, 0, 180);
  int y = map(analogRead(A1), 0, 1023, 0, 180);
  if (digitalRead(2) == LOW) x = y = 90;
  servoX.write(x);
  servoY.write(y);
  delay(20);
}
```

O `1000, 2000` no `attach` é importante: é a faixa de pulso do servo da
biblioteca (1 ms = 0°, 2 ms = 180°). O padrão do Arduino é 544 a 2400 µs.

Por dentro:
- Cada eixo é um potenciômetro de 10 kΩ entre +5V e GND, e o botão é uma
  chave ideal. A posição entra no ngspice por fontes externas, então mexer
  não reinicia o programa.
- O programa (`atmega328p/exemplos/joystick-servos.c`) lê PC0 e PC1 no ADC,
  transforma 0 a 1023 em 1 a 2 ms e o Timer1 gera os pulsos em PB1 (D9) e PB2
  (D10) a cada 20 ms.
- O app guarda o instante exato em que o pino do AVR mudou, e não só o passo
  de 50 µs. Sem isso o servo andaria de 9 em 9 graus.
- Nos ESP32 é igual: o simulador também diz o instante em que o pino mudou.

### Durante a simulação
- A barra lateral (Biblioteca e No circuito) continua aberta para você
  consultar, mas colocar componente só depois de **Parar**.
- As entradas (chave, botão, chave comutadora, potenciômetro, joystick) mudam com
  clique enquanto roda.
- Ao clicar em **Parar**, tudo o que você mexeu durante a simulação **volta
  ao estado de antes de Rodar**. Essas mudanças nem entram no histórico de
  desfazer.

---

## Tela nova: caixa de ferramentas, biblioteca, janelas e dois modos

Pedido do usuário para deixar a tela menos poluída.

**Caixa de ferramentas flutuante (como no EasyEDA).**
- Fica em cima do desenho, com ícones: Selecionar, Fio, Rótulo, Mover,
  Girar, Espelhar, Apagar, Desfazer, Refazer, Ponta V, Ponta I, Ímã,
  Biblioteca, Formas de onda e Multímetro.
- Arraste pela borda ou pelos pontinhos do topo para levá-la a qualquer
  lugar. O botão de baixo deixa a caixa em pé ou deitada.
- O app lembra a posição. Passe o mouse num ícone para ver o nome e a tecla.

**Biblioteca (como no Proteus).**
- O botão **Biblioteca (A)** na barra lateral, o ícone de livros na caixa
  ou a tecla **A** abrem a janela **Escolher componente**: busca em cima,
  categorias à esquerda, a lista no meio e o desenho do símbolo à direita.
- Duplo clique, Enter ou **Colocar** fecha a janela e o componente segue o
  mouse. **Bibliotecas…** abre o gerenciador da Imagem 7.

**Barra lateral.**
- **No circuito:** os componentes usados, agrupados por tipo. Clique no
  nome do tipo (por exemplo "Resistor (3)") para colocar outro igual, com os
  mesmos valores. Clique num item (R1) para selecioná-lo.
- **Histórico (desfazer):** a lista de passos. Clique num passo para voltar
  até ele.
- **Ctrl+1** esconde ou mostra a barra lateral.

**Resultados em janela própria.**
- Formas de onda, analisador lógico, ponto de operação, netlist e log ficam
  numa janela separada, que pode ir para o lado ou para outro monitor.
- Abre com **Ctrl+3**, com o ícone do osciloscópio na caixa ou com **duplo
  clique** numa ponta de prova (CH1, CH2…). Duplo clique numa ponta do
  multímetro abre o multímetro; num componente digital, o analisador lógico.
- **Girar um rótulo:** clique nele e aperte **R** (ou **Girar 90°** nas
  propriedades). Cada R muda o lado: direita, para cima, esquerda, para baixo.
  Com a ferramenta Rótulo ligada, R escolhe o lado antes de colocar. Num pino
  sem fio, o rótulo já sai para fora da peça, e os nomes de pinos vizinhos não
  se cobrem. Clicar no pino ao lado sempre cria um rótulo novo.
- **Mudar o nome de um rótulo:** duplo clique nele (com a simulação parada),
  ou clique nele e mude o **Nome** no painel de propriedades. Só esse rótulo
  muda: os outros com o nome antigo continuam como estão. Durante a simulação,
  o duplo clique abre o analisador lógico.

**Dois modos de simular** (escolha na barra de cima):
- **Modo interativo** (como o Proteus): F5 roda e o desenho trava; as
  entradas (chaves, potenciômetro) mudam ao vivo; os instrumentos e as
  pontas mostram as medidas. **Parar** libera a edição.
- **Modo SPICE** (como o LTspice): F5 roda uma vez e o desenho continua
  livre. A janela de resultados abre com a lista de **sinais**: todas as
  tensões de nó e as correntes de cada componente. Marque o que quer ver.
  Também dá para **clicar no desenho**: num fio, aparece a tensão dele;
  num componente, a corrente. Clicar de novo tira a curva. **Esc** volta a
  editar normalmente; qualquer mudança no desenho também encerra (os
  resultados antigos não valem mais).

**Por dentro.**
- A caixa é um painel filho do desenho (`ToolBox`); os botões usam as mesmas
  ações das teclas, então tudo continua com desfazer.
- No modo SPICE a netlist salva as correntes de todos os componentes
  (`.options savecurrents`). Clicar num fio faz a mesma conta de uma ponta
  de tensão para achar o nó.
- A escolha do modo fica guardada nas configurações do app.

---

## Osciloscópio com botões, linhas de medida e pontas durante a simulação

Pedido do usuário: osciloscópio como o de bancada (Proteus), linhas para
medir tempo, tensão e corrente, cursores como no LTspice no modo SPICE,
janela da biblioteca mais folgada, motor de passo com polos à vontade e
pontas de prova liberadas enquanto a simulação roda.

**Pontas de prova durante a simulação (os dois modos).**
- No **modo interativo**, com a simulação rodando, aperte **P** (tensão) ou
  **I** (corrente), ou use os ícones da caixa de ferramentas, e clique no
  circuito. O canal novo aparece no osciloscópio na hora, sem parar a
  simulação. **Esc** volta a mexer nas entradas.
- As pontas do multímetro (DMM+ e DMM−) também podem ser postas assim.
- O resto do desenho continua travado. Ao clicar em **Parar**, as entradas
  voltam ao estado de antes de Rodar, mas **as pontas novas ficam**.
- No **modo SPICE**, colocar uma ponta depois de simular roda a análise de
  novo sozinho e a curva aparece.

**Osciloscópio com botões giratórios (modo interativo).**
- Cada canal tem dois botões: **V/div** (ou A/div na ponta de corrente) e
  **Posição**, mais o botão **DC/AC**.
- Embaixo: **Tempo/div**, **Nível** do disparo, o canal do disparo e a
  borda (↑ subida ou ↓ descida).
- Para girar um botão: arraste para cima (ou para a direita) para aumentar e
  para baixo para diminuir; ou use a **roda do mouse**; ou clique na metade
  esquerda (−1) ou direita (+1); ou clique nele e use as setas do teclado.
  O valor aparece embaixo de cada botão.
- **Ajustar**, **Auto** e **Único** continuam como antes.

**Linhas de medida no osciloscópio.**
- **Linhas: Tempo** põe duas linhas verticais, A e B. A caixa mostra o tempo
  de cada uma, **Δt**, a frequência **1/Δt** e, para cada canal, o valor em A
  e a diferença entre B e A.
- **Linhas: Tensão/corrente** põe duas linhas horizontais, **Y1** e **Y2**,
  no canal escolhido ao lado (CH1, CH2…). A caixa mostra Y1, Y2 e **ΔY**, na
  unidade do canal (V ou A).
- **Arraste** qualquer linha com o mouse (o cursor muda para ↔ ou ↕ em cima
  dela). Clique no gráfico põe a linha A ali; Shift+clique põe a B. **Duplo
  clique** apaga as linhas de tempo.

**Gráfico do modo SPICE, como no LTspice.**
- No modo SPICE não tem osciloscópio: o gráfico mostra a simulação inteira.
  Os **nomes das curvas** ficam em cima, cada um na sua cor.
- **Dois eixos Y:** tensões na escala da esquerda (V) e correntes na da
  direita (A), cada uma com a sua faixa, como no LTspice.
- **Cursores:** clique no **nome de uma curva** para pôr o cursor 1 nela
  (botão direito no nome: cursor 2). Também dá para clicar no gráfico: se
  passar uma curva perto, o cursor gruda nela; senão fica **livre** no
  ponto clicado. Shift+clique é o cursor 2.
- Cada cursor é uma cruz com **duas linhas independentes**: arraste a linha
  **vertical** para mudar o tempo (se o cursor estiver numa curva, a altura
  acompanha a curva); arraste a linha **horizontal** para pôr o nível onde
  quiser (aí o cursor fica livre); arraste o cruzamento para mover as duas.
- A caixa de leitura mostra, para cada cursor, **Horz** (x) e **Vert** (y), e
  a **Diferença**: Horz (Δx), Vert (Δy), **Freq** (1/Δx, quando x é tempo) e
  **Inclinação** (Δy/Δx).
- **Zoom:** arraste uma caixa com o botão esquerdo; a roda do mouse aproxima
  e afasta em volta do mouse (Ctrl+roda só no tempo, Shift+roda só no Y);
  botão do meio arrasta a vista. **Home** (ou F) mostra tudo, **Backspace**
  volta o zoom anterior, **G** liga e desliga a grade, **Del** apaga os
  cursores, duplo clique também apaga.
- **Botão direito** no gráfico abre o menu: ver tudo, voltar o zoom, pôr o
  cursor 1 ou 2 numa curva, apagar cursores, digitar o início e o fim do
  **eixo X** ou de cada **eixo Y**, e a grade.
- Embaixo à direita aparece a posição do mouse (x e o y de cada eixo).

**Mover e dar zoom na tela do osciloscópio (modo interativo).**
- **Arraste a tela** com o botão esquerdo (ou com o do meio): para os lados
  anda no tempo, como o botão **Posição H**; para cima e para baixo sobe ou
  desce o canal que estiver mais perto do mouse (com Ctrl, todos os canais).
  Um clique sem arrastar continua pondo a linha A.
- **Roda do mouse:** muda o **tempo/div** (zoom no tempo) e mantém no lugar o
  instante que está embaixo do mouse. **Shift+roda** muda o V/div (ou A/div)
  do canal mais perto do mouse.
- **Home** volta a tela para o ponto do disparo (Posição H = 0). **Ajustar**
  também volta.
- Os botões do painel giram sozinhos para mostrar o que você fez na tela.

**Eixos do osciloscópio (modo interativo).** Os eixos do centro (X e Y)
agora são grossos e claros, com marcas maiores em cada divisão, e a borda
da tela também é mais grossa: são a referência para ler os valores.

**Janela da biblioteca.** Maior (980 × 600, cabe na tela de 1366 × 768), com
três colunas que você pode alargar arrastando a divisa: categorias, lista e
desenho do símbolo com a descrição.

**Por dentro.**
- Os botões giratórios são um componente próprio (`Knob`): cada um tem um
  número fixo de posições. V/div e tempo/div andam na escala 1-2-5; a
  posição anda de 0,1 em 0,1 divisão (−4 a +4); o nível do disparo anda de
  0,1 divisão do canal do disparo.
- As linhas de nível guardam o valor (em V ou A), não a altura na tela: se
  você mudar a escala, a linha acompanha o mesmo valor.
- Os cursores do modo SPICE guardam o x e, quando estão livres, o y (com o
  eixo em que foi medido). Presos numa curva, o y vem da curva, por
  interpolação entre os pontos da simulação.
- O zoom guarda uma pilha de vistas (até 50) para o Backspace. Ao marcar
  outro sinal ou rodar de novo com o mesmo tempo total, o zoom fica.
- Ponta posta durante a simulação é uma mudança "ao vivo" (sem passo no
  histórico). A janela compara a lista de pontas a cada mudança: no modo
  interativo roda de novo com a ponta nova; no modo SPICE roda a análise de
  novo.
- O ngspice sempre recebe os números com ponto decimal, mesmo com o sistema
  em português (antes isso quebrava o motor em máquinas em pt-BR).

---

## Fase 5: semicondutores, níveis de precisão e variantes (Imagem 3)

### A ideia

O mesmo diodo (ou transistor) muda conforme o fabricante, o encapsulamento
e a revisão do datasheet. Por isso um componente é uma **família** com
**variantes**, e cada variante tem os próprios números. Além disso, cada
componente do circuito pode ser simulado em um de três **níveis de
precisão**, e o app avisa quando a simulação passa dos **limites** do
datasheet, como se a peça queimasse.

### Como usar: os níveis de precisão

1. Clique num componente. No painel de propriedades, em **Precisão**,
   escolha **Básico**, **Intermediário** ou **Avançado**.
   - **Básico:** ideal ou valores padrão do SPICE. Simula rápido.
   - **Intermediário:** os parâmetros principais do datasheet (no diodo:
     Rs, Cjo, M, Tt, Bv...). É o padrão dos semicondutores.
   - **Avançado:** a temperatura da peça (parâmetro *Temperatura do
     componente*), os parâmetros térmicos (XTI, EG) e o **Monte Carlo**.
2. O painel só mostra os parâmetros do nível escolhido (os outros continuam
   guardados e aparecem em **Editar modelo…**).
3. Se o componente não tem o nível escolhido (o botão fica apagado), o app
   avisa no painel e na barra de status e simula no nível mais próximo. Os
   semicondutores da biblioteca básica têm Básico e Intermediário; para ter
   o Avançado, marque-o em **Editar modelo…** e salve como seu componente.

### Como usar: a tela "Editar modelo de semicondutor"

1. Clique num diodo, transistor, MOSFET ou JFET e, no painel, em **Editar
   modelo…** (ou menu **Arquivo → Editar modelo de semicondutor…**).
2. À esquerda, a lista dos semicondutores das bibliotecas, com busca e os
   filtros Todos / Diodo / BJT / MOSFET / JFET. O primeiro da lista é o do
   circuito ("no circuito").
3. No meio, a aba **Parâmetros SPICE**: nome em português, nome SPICE,
   valor típico, mín., máx., condição de ensaio e o que o número muda.
   Apague um valor para marcar **não informado** (o modelo usa o padrão do
   SPICE e aparece um aviso amarelo embaixo).
4. Abas **Datasheet** (fabricante, código, encapsulamento, revisão, link),
   **Térmico** (limites) e **Símbolo e pinos** (em qual nó do modelo entra
   cada pino).
5. À direita, a **curva**: corrente × tensão no diodo; Ic × Vce (uma curva
   por corrente de base) no BJT; Id × Vds (uma por tensão de gate) no MOSFET
   e no JFET. Ela muda na hora a cada número. Passe o mouse para ler os
   valores; mude a **Temperatura** para ver a curva andar (≈ −2 mV/°C no
   diodo de silício). Embaixo, o `.model` que o app gera (você não precisa
   escrever nada disso) e os **Limites do datasheet**.
6. **Variante:** escolha na caixa. **Nova variante** copia a atual para
   você digitar o outro datasheet. **Comparar variantes** mostra duas lado
   a lado e destaca o que muda.
7. **Restaurar valores do datasheet** desfaz o que você mudou na variante.
   **Salvar como meu componente** guarda tudo (com as variantes) na Minha
   biblioteca. **Usar no circuito** troca o modelo do componente que você
   abriu (Ctrl+Z desfaz).
8. **Gerar a partir do datasheet** fica apagado: chega na Fase 6.

Passo a passo completo para criar um componente: `docs/criar-componente.md`.

### Como usar: trocar a variante no circuito

Um componente com mais de uma variante mostra **Variante** no painel de
propriedades. Trocar ali muda os parâmetros e a curva (é o critério de
aceite da fase) e entra no histórico (Ctrl+Z volta).

### Como usar: limites do datasheet

Se a variante tem limites (tensão, corrente média, potência), rode a
simulação normalmente. Quem passar de um limite fica **vermelho**, com um
contorno tracejado e a etiqueta **passou do limite**; a barra de status diz
o que passou e quanto (ex.: "LED1 passou a corrente média máxima do
datasheet: 29 mA (limite 20 mA)"). Passe o mouse na peça para ler de novo.
É um aviso: a simulação não para. Ao mudar o circuito, a marca some.

### Como usar: Monte Carlo

1. Coloque os componentes que vão variar no nível **Avançado** (resistor,
   capacitor e indutor variam dentro da **Tolerância**, em %; os
   semicondutores variam entre o **mín.** e o **máx.** do datasheet).
2. Menu **Simulação → Monte Carlo…**: escolha quantas rodadas (1 =
   desligado). Funciona nos dois modos.
3. Rode (F5). No **modo SPICE**, a curva normal aparece forte no gráfico e
   as rodadas aparecem atrás, mais fracas, na mesma cor. No **modo
   interativo**, as rodadas aparecem do mesmo jeito na tela do osciloscópio,
   em cada canal, e seguem os botões (V/div, posição, tempo/div, disparo).
   Dá para ver de uma vez quanto o circuito muda com as tolerâncias.
4. As medidas e os cursores usam sempre a curva normal (a forte).

### Por dentro

- Cada parâmetro de semicondutor tem um nível. O gerador de netlist escreve
  no `.model` só os parâmetros até o nível efetivo da peça; os outros ficam
  no padrão do SPICE. No Avançado, a linha da peça ganha `temp=<°C>`.
  Parâmetros como `bv`, `vaf` e `ikf` não entram quando valem 0 (no SPICE, 0
  quer dizer "infinito").
- O componente guarda quais níveis oferece. Nível pedido que ele não tem →
  usa o mais próximo e a netlist leva o aviso `PrecisionNotAvailable`.
- A curva da tela é calculada pelas equações do modelo, sem rodar o
  ngspice: diodo pela equação de Shockley com Rs e temperatura (com a
  ruptura só no zener); BJT por Ic = Bf·Ib·(1 + Vce/Vaf) com o joelho da
  saturação; MOSFET e JFET pelo modelo nível 1 (região linear e saturação,
  com lambda).
- Limites: com algum limite no circuito, a netlist pede `.options
  savecurrents`. Depois da simulação o app calcula, para cada peça
  limitada, a maior tensão reversa (ou |Vce|, |Vds|), a corrente média e a
  potência média, e compara com os limites da variante.
- Monte Carlo: a primeira rodada é a nominal. Para cada uma das outras, o
  app monta o circuito de novo, sorteia (distribuição uniforme) os valores
  das peças no Avançado dentro da faixa e gera uma netlist. Todas rodam em
  sequência na thread do simulador; os resultados das rodadas são postos no
  mesmo eixo de tempo da nominal (interpolação) e desenhados atrás.
- Arquivos: o `componente.toml` ganhou `nao_informados`,
  `[variantes.limites]` e `[variantes.detalhes.<parâmetro>]` (mín., máx.,
  condição, origem); o `.simc` passou para a versão 2 (`niveis`, `limites`,
  `faixas`). Arquivos antigos continuam abrindo.
- Testes novos: `test_semiconductors` (níveis, curvas, aceite da variante,
  arquivo, limites com ngspice, Monte Carlo) e três testes de tela no
  `test_editor` (editor e troca de variante, peça vermelha, Monte Carlo).

---

## Fase 6: gerar o modelo a partir do datasheet e importar o do fabricante (Imagens 5 e 6)

### A ideia

Há dois caminhos para ter um modelo de verdade, sem escrever SPICE:
1. **Gerar:** você lê alguns pontos da curva do datasheet e o app calcula
   os parâmetros do diodo.
2. **Importar:** você usa o arquivo SPICE que o fabricante oferece no site.
   O arquivo fica só no seu computador.

### Como usar: gerar o modelo (Imagem 6)

1. Abra **Editar modelo…** num diodo e clique em **Gerar a partir do
   datasheet** (ou menu **Arquivo → Gerar modelo de diodo a partir do
   datasheet…**).
2. Em **1 · Dados do datasheet**, escreva de onde vieram os números
   (fabricante, código, revisão, figura) e a temperatura da curva.
3. Na tabela, digite os pontos lidos no gráfico Vf × If: a corrente em mA e
   a tensão em V. São precisos pelo menos 3 (2 de corrente baixa e 1 de
   corrente alta); **+ Adicionar ponto** põe mais, que servem de
   conferência. A coluna "Usado para" mostra o papel de cada ponto.
4. Se o datasheet trouxer, digite também a capacitância a 0 V, o trr e o Vr
   máximo. Vazio = não informado.
5. Em **2 · Curva ajustada** aparece a curva do modelo (verde) sobre os
   seus pontos (brancos), com a corrente em escala log. A caixa amarela diz
   em que faixa o modelo vale.
6. Em **3 · Resultado**: Is, N, Rs (e Cjo, Tt, Bv), de onde veio cada um, o
   erro do modelo em cada ponto e o `.model`. **Usar no editor** põe os
   valores na variante aberta; **Salvar como modelo genérico** cria um
   componente na Minha biblioteca com a licença escolhida (CC0 ou
   CC-BY-SA).

Exemplo (o teste de aceite): 0,1 mA/0,480 V, 1 mA/0,584 V, 10 mA/0,694 V e
100 mA/0,850 V dão N = 1,746, Is = 2,42 nA e Rs = 0,58 Ω, com erro máximo
de 0,6 mV.

### Como usar: importar o modelo do fabricante (Imagem 5)

1. Menu **Arquivo → Importar modelo do fabricante…** (ou o botão
   **Importar .lib / .model do fabricante** em Editar modelo…).
2. **1 · Arquivo:** clique em **Escolher arquivo…**. O app lista os `.model`
   e `.subckt` do arquivo e mostra a prévia do que vai para a simulação.
   Embaixo, as conferências: o ngspice entende, quantos pinos, se está
   criptografado (aí não dá para usar), se depende de outro arquivo.
3. **2 · Ligar os pinos:** escolha o tipo (diodo, NPN, MOSFET...) e, para
   cada pino do símbolo, o **nó do modelo**. Se o arquivo avisar que a ordem
   dos nós não é a do encapsulamento, aparece a caixa amarela. O **teste de
   polaridade** roda a cada mudança: põe +1 V no anodo (ou na base) e
   confere se conduz no sentido certo. Verde = certo; vermelho = pinos
   trocados.
4. **3 · Fonte e licença:** fabricante, nome do componente, link de origem e
   a licença que o fabricante declara. Com licença de fabricante ou
   desconhecida, o modelo fica **só no seu computador** (não dá para
   desmarcar).
5. **Importar modelo.** Ele aparece na lista de componentes como
   "do fabricante" e entra no circuito já no nível **Avançado**.

### Por dentro

- **Ajuste do diodo** (módulo `modelgen`, sem Qt): os pontos são postos em
  ordem de corrente. N e Is saem dos dois de menor corrente
  (N = (V2 − V1)/(Vt·ln(I2/I1)), Is = I1·exp(−V1/(N·Vt))), com
  Vt = k·T/q (25,865 mV a 27 °C). Rs sai do ponto de maior corrente:
  Rs = (V − N·Vt·ln(I/Is + 1))/I. Os outros pontos só conferem. O app avisa
  se faltam pontos, se a tensão não sobe com a corrente, se Rs deu negativo
  e se os pontos vieram de variantes diferentes. Tt é estimado como igual
  ao trr (aproximação).
- **Importador** (módulo `importer`, sem Qt): lê o arquivo juntando as
  linhas de continuação (`+`), acha cada `.model` e cada `.subckt ... .ends`
  (com os nós), procura comentários que falam da ordem dos pinos, marcas de
  criptografia e `.include`. Para a netlist vai o bloco escolhido mais os
  `.model`/`.subckt` que ele usa.
- **No circuito:** o modelo importado é o nível Avançado de um diodo ou
  transistor. Nesse nível a netlist leva o texto do fabricante e a linha
  `X<nome> <nós> <subckt>` (ou a linha normal com o nome do `.model`); nos
  outros níveis, os parâmetros. A ordem dos nós vem da tabela de pinos
  (`[variantes.pinos]`).
- **Teste de polaridade:** um circuito de teste (fonte de 1 V, 1 kΩ, a peça)
  roda no ngspice duas vezes, nos dois sentidos. Conduz certo = corrente
  direta acima de 10 µA e 100 vezes maior que a reversa. Ainda não há teste
  automático para MOSFET e JFET (o app diz para conferir com o datasheet).
- **Arquivos:** o `componente.toml` ganhou `modelo_nome` e `modelo_tipo`, e
  a pasta ganha o `modelo.cir`. O `.simc` guarda o modelo importado do
  componente (`modelo_externo`).
- **Testes novos:** `test_phase6` (aceite numérico do gerador, pontos em
  qualquer quantidade e ordem, erros explicados, leitura do arquivo, aceite
  da importação com pinos trocados e corrigidos, biblioteca) e dois testes
  de tela no `test_editor`. O arquivo de teste `tests/data/diodo-teste.lib`
  foi escrito por nós (CC0): imita o formato dos fabricantes, mas não é de
  nenhum.

Ainda não faz: gerar modelo de transistor a partir de pontos. A leitura do
PDF veio depois: veja "Ler o datasheet em PDF", no fim deste guia.

## Fase 8: criar componente e o ATmega328P (Imagem 8)

### A ideia

Duas coisas juntas:
1. **O microcontrolador no circuito.** O ATmega328P roda o seu programa
   (`.hex` ou `.elf`, o mesmo que você grava no chip) e os pinos dele
   ligam no circuito de verdade: o D13 acende um LED com resistor, um botão
   no D2 é lido pelo programa, um potenciômetro no A0 vai para o ADC.
2. **Criar componente.** Uma tela para montar qualquer peça sua: um chip,
   uma placa inteira (como a sua Uno), um `.subckt` que você tem, ou um
   pedaço de circuito que vira uma peça só.

### Como usar: o ATmega328P no circuito

1. **A** (biblioteca) → grupo **Microcontroladores** → **ATmega328P**.
   Coloque no desenho. O símbolo é **igual ao chip de verdade** (PDIP-28
   visto de cima): o chanfro em cima, os pinos 1 a 14 descendo pela
   esquerda e 28 a 15 descendo pela direita, com o número ao lado de cada
   pino. Assim o que você monta aqui é o que você liga na protoboard. O PB5
   (pino 19) é o "D13" das placas; VCC é o pino 7 e GND o 8 (o outro GND, 22,
   é opcional no simulador).
2. Ligue **VCC** numa fonte de 5 V e **GND** no terra. Sem isso o chip não
   roda (e o app avisa).
3. Ligue o que quiser nos pinos: PB5 → resistor de 220 Ω → LED → terra,
   por exemplo. Pinos soltos não dão aviso.
4. Clique no chip. No painel **Propriedades**: **Programa…** escolhe o
   `.hex` ou `.elf`; **Clock** (16 MHz) tem de ser o mesmo para o qual o
   programa foi compilado; **Passo de sincronização** (50 µs) é de quanto
   em quanto tempo o chip e o circuito conversam.
5. **Rodar (F5)** no modo **Interativo**: o chip roda em tempo real e os
   LEDs piscam ao vivo. Clique no botão ou gire o potenciômetro enquanto
   roda: o programa vê a mudança na hora, sem recomeçar. **Parar** encerra.
6. No modo **SPICE**, roda o tempo total escolhido e mostra as curvas
   (clique no fio do D13 para ver a onda quadrada). O que o programa
   escreveu na serial aparece no log.

Prontos no menu **Arquivo**: "ATmega328P piscando um LED" (o aceite da
fase) e "ATmega328P com botão". Os programas de exemplo ficam na
biblioteca básica, em `atmega328p/exemplos/`: `pisca-led.hex` (pisca o PB5),
`botao-led.hex` (botão no PD2 acende o LED) e `pot-pisca.hex` (o
potenciômetro no PC0 muda a velocidade do pisca), com o código-fonte `.c`
de cada um.

### Como usar: a tela "Criar componente" (Imagem 8)

Menu **Arquivo → Criar componente…** (ou **Editar componente…** no painel
de uma peça em caixa já colocada).

1. **Identificação:** nome, autor, versão e a licença do pacote (CC-BY-SA
   4.0, CC0, CC-BY 4.0 ou "só no meu computador"). Se o nome tiver uma
   marca registrada (Arduino, Raspberry, ESP32...), aparece a caixa amarela
   lembrando de usar o nome só para identificar. Embaixo, o **símbolo** como
   vai ficar no circuito. **Desenhar o símbolo…** troca a caixa por um desenho seu.
2. **Pinos:** a tabela Nº / Pino / Função / Liga no chip / Lado / Solto. "Nº" é o
   número no encapsulamento: com todos numerados e só à esquerda e à
   direita, o símbolo vira um chip DIP como o do ATmega328P. **+ Adicionar
   pino** põe uma linha; **Preencher…** começa pronta "com os pinos do chip"
   ou "como placa" (D0–D13, A0–A5, 5V, 3V3, VIN, GND, RESET, AREF). "Liga no
   chip" diz para onde o pino vai por dentro (D13 → PB5). "Lado" escolhe em
   que lado da caixa ele aparece. Marque "Solto" nos pinos que podem ficar sem
   fio, como a base (pino 6) de um optoacoplador 4N25: aí o app não avisa. Pino
   que não liga em nada (NC) já não avisa, e num microcontrolador a coluna nem
   aparece, porque só a alimentação é obrigatória.
3. **Comportamento:** quatro jeitos.
   - **Microcontrolador:** o chip (AVR da Microchip, ESP32, ESP32-C3 ou ESP32-S3, os que o app
     tem), clock, programa inicial (vai junto no pacote) e o que a placa
     também tem: **LED L** num pino (com resistor de 1 kΩ, acende no
     desenho; pode acender em 1, em 0 ou, no C3 e no S3, ser RGB), **regulador** (VIN → 5 V e saída de 3,3 V) e o **ADC**.
   - **Modelo SPICE:** escolha um arquivo `.lib`/`.cir` com um `.subckt`. Cada
     nó vira um pino; renomeie à vontade. Marque "é do fabricante" para ele
     ficar só no seu computador.
   - **Circuito de outros componentes:** o circuito que está no editor vira
     a peça. Cada **rótulo de nó** vira um pino.
   - **Digital:** monte a lógica com portas e flip-flops no editor, ponha
     rótulos nas entradas e saídas e use o mesmo botão do item acima.
4. **Placa (PCB):** escolha o encapsulamento na lista, ou **Criar ou importar…** para
   fazer os pads com as medidas do datasheet. O **Nº** do pino na tabela é o número
   do pad. Pode ficar para depois, na tela da placa (F6).
5. **Verificar:** a lista ✓/! (todos os pinos têm nome, nenhum pino do chip
   ligado em dois lugares, o app reconhece o chip, a alimentação chega,
   o modelo tem um pino para cada nó, sem encapsulamento). **Nada bloqueia**:
   o componente é seu. **Rodar o teste do D13** carrega o programa que
   pisca, liga 5 V no pino de VCC (ou 9 V no VIN com regulador) e confere
   se o pino do PB5 alterna. Para um `.subckt`, o teste liga cada pino num
   resistor e confere se simula.
6. Embaixo: **Salvar em** (a Minha biblioteca ou outra sua), **Exportar
   pacote (.zip)** e **Salvar componente**. Depois de salvo, ele aparece na
   lista de componentes (tecla A).

#### Exemplo completo: um motor DC, do desenho aos pads

1. No editor, monte o que existe dentro do motor: um resistor de 20 Ω em série com um
   indutor de 2 mH. Ponha o rótulo `A` numa ponta e `B` na outra.
2. **Arquivo → Criar componente…**. Nome: `Motor DC 5 V`.
3. Em **3 · Comportamento**, escolha **Circuito de outros componentes** e clique em
   **Usar o circuito do editor**. Os rótulos viram os pinos A e B. Na coluna **Nº**, ponha 1 e 2.
4. Clique em **Desenhar o símbolo…** e, em **Começar de um modelo…**, escolha
   **Círculo**. Mude o que quiser:
   - **Linha:** clique em cada canto e termine com dois cliques.
   - **Retângulo, Círculo e Arco:** arraste. No arco, puxe o ponto do meio para curvar.
   - **Texto:** clique no lugar e escreva ao lado.
   - **Pino:** clique onde o fio vai encostar. **Aponta** muda o lado.
   - **Mover:** arraste a parte ou os quadradinhos dela. **Del** apaga e **Ctrl+Z** desfaz.
5. Clique em **Usar este símbolo**.
6. Em **4 · Placa (PCB)**, escolha **Borne de parafuso, 2 vias**, ou **Criar ou importar…**.
7. **Salvar componente.** Ele já aparece na tecla **A**, com o desenho, e vai para a
   placa com os pads certos.

É um motor simples: tem a resistência e a indutância da bobina, mas não a rotação.

Lembrete da especificação: "Arduino" é marca registrada, então a biblioteca
da comunidade **não** traz a Uno. Você monta a sua, como acima.

### Por dentro

- **Peça em caixa** (`BoxPart`, núcleo sem Qt): uma lista de pinos (nome,
  função, onde liga, lado) e o comportamento. O símbolo é calculado: pinos
  de 2 em 2 unidades de grade nos lados, de 4 em 4 em cima e embaixo, a
  caixa larga o bastante para o título.
- **Símbolo desenhado:** uma lista de linhas, retângulos, elipses, arcos e textos, em
  quadrados da grade a partir do meio. O pino fica sempre num ponto inteiro da grade, senão o
  fio não encosta. Pino sem lugar ganha um lugar livre do lado dele.
- **Co-simulação** (`McuCoSim`, detalhes em
  [co-simulacao.md](co-simulacao.md)): passo fixo Δt. Em cada k·Δt o app lê
  as tensões do circuito, roda o chip até (k+1)·Δt e aplica as saídas a
  partir daí, com rampa de Δt/10. Os pinos são fontes `external` da
  libngspice: o ngspice pergunta o valor ao app a cada passo, e o app não
  deixa ele pular um instante em que um pino muda.
- **Pino no SPICE:** duas fontes de corrente comportamentais (para VCC e
  para GND) com condutância de 25 Ω na saída, 35 kΩ no pull-up e 1 nS na
  entrada. A corrente de um LED no pino sai mesmo do VCC do chip.
- **Placa:** o LED L é um resistor de 1 kΩ e um LED dentro da peça; o
  regulador é uma fonte que só fornece corrente de VIN para o 5 V
  (queda de 1,2 V) e outra que faz 3,3 V a partir do 5 V.
- **Pacote:** a pasta do componente tem `componente.toml` com a seção
  `[caixa]` (e `[[caixa.pinos]]`), o programa inicial copiado para dentro e,
  num `.subckt`, o `modelo.cir`. O `.zip` é essa pasta
  ([formato-biblioteca.md](formato-biblioteca.md)).
- **Testes:** `test_phase8` (os 13 AVR, layout da caixa,
  verificações, `.subckt` simulando, aceite do blink com o período de
  ~513 ms do chip real, chip sem alimentação, botão ao vivo, ADC com
  potenciômetro) e os casos `[phase8]` de `test_editor` (montar o circuito
  com mouse e teclado e ver o LED piscar ao vivo, botão sem reiniciar,
  modo SPICE, criar placa com teste do D13, salvar, exportar, peça a partir
  do circuito, painel do chip).

### Depois da Fase 8: outros AVR da Microchip e o terminal de alimentação

**Mais chips.** No grupo **Microcontroladores** agora há, além do
ATmega328P: ATmega328, ATmega168P, ATmega88P, ATmega8 (28 pinos), ATmega16,
ATmega32, ATmega644P, ATmega1284P (40 pinos), ATmega2560 (100 pinos),
ATtiny85 (8 pinos), ATtiny84 (14) e ATtiny2313 (20). Cada um é desenhado
como o chip de verdade: os DIP com o chanfro e os números, o ATmega2560
como o TQFP-100 (pinos nos quatro lados, bolinha no pino 1). Usa igual ao
ATmega328P: alimente VCC e GND, ligue o que quiser nos pinos, escolha o
programa compilado **para aquele chip** e o clock certo (os ATtiny vêm com
8 MHz). Cada chip tem `exemplos/pisca-led.hex` na pasta dele da biblioteca
básica. Em **Criar componente**, o combo **Chip** troca a lista de pinos, o
pino do LED L e o teste. A tabela dos chips está em
[co-simulacao.md](co-simulacao.md).

**Terminal de alimentação.** Em **Fontes e terra**, "Terminal de
alimentação (+5V)": uma bandeirinha com a tensão escrita (+5V, +12V, −5V).
Ligue no pino e pronto, sem puxar fio até a fonte: cada terminal já é uma
fonte daquela tensão em relação ao terra. Pode pôr quantos quiser; mude a
tensão no painel Propriedades. Por dentro, é uma fonte de tensão para o
terra com 1 mΩ em série (por isso vários terminais iguais no mesmo fio não
brigam). Exemplo no menu Arquivo: "ATtiny85 com terminal de alimentação".

---

## Ler o datasheet em PDF

### A ideia

Quase todo mundo só tem o datasheet em PDF (do site do fabricante, do
alldatasheet...). O app abre o PDF, **sugere** os números que achou nas
tabelas e deixa você **clicar nos pontos do gráfico** para fazer a curva do
diodo. Você sempre confere antes de usar: nenhum número entra sozinho.

O PDF não é alterado nem copiado. O componente guarda só o caminho dele, a
página e a condição de cada número.

### Como usar: fazer um componente a partir do PDF

1. Menu **Arquivo → Ler datasheet em PDF…** e depois **Abrir PDF…**.
2. O PDF aparece à esquerda. ‹ e › mudam de página; **Ctrl + roda** do mouse
   aumenta; arraste a página para andar nela.
3. Na aba **1 · Valores das tabelas**, confira o **Tipo** (diodo, NPN,
   MOSFET...), o **Código**, o fabricante e a revisão. O app tenta descobrir
   pelo texto. Se o PDF cobre vários códigos (1N4001 a 1N4007, BC546 a
   BC548), escolha o seu: a tabela passa a mostrar só os números dele.
4. Clique numa linha: o app vai até a página e marca em laranja de onde o
   número saiu. Deixe marcadas as linhas que quer usar. Você pode corrigir a
   coluna **Valor**.
   - **Valor** é o típico. Se o datasheet não dá o típico, é o único limite
     que ele traz (a dica do mouse diz qual).
   - **Valor amarelo e vazio:** o datasheet só dá a faixa (ex.: hFE de 110 a
     800). O app não inventa um valor do meio: digite o que quer usar, ou
     deixe vazio para guardar só o mínimo e o máximo.
   - **Linha cinza:** só para conferir (ex.: tensão direta).
5. Se for diodo, faça a curva na aba 2 (abaixo).
6. **Salvar na Minha biblioteca…**, dê um nome, e o componente aparece na
   lista de componentes.

### Como usar: pontos do gráfico (diodo)

1. Aba **2 · Pontos do gráfico**. Ache no PDF o gráfico de tensão direta ×
   corrente (*forward voltage × forward current*).
2. A caixa azul diz o que clicar. São duas marcas no eixo X e duas no eixo
   Y, sempre em cima de um valor escrito, bem longe uma da outra. Uma lupa
   acompanha o mouse para você acertar o ponto. O app tenta ler o número do
   eixo; confira nas caixinhas.
3. Marque **escala log** no eixo que vai de 10 em 10 vezes (quase sempre o
   da corrente) e escolha a unidade da corrente (mA, A ou µA). Se o gráfico
   tem uma curva por temperatura, use só uma e diga qual.
4. Clique em cima da curva em 3 pontos ou mais: 2 de corrente baixa e 1 de
   corrente alta. Arraste uma marca para acertar; botão direito apaga.
5. A **linha verde** é o modelo desenhado por cima do gráfico do datasheet.
   Se ela cobre a curva, o modelo está bom.

### Exemplo completo: 1N4148 da Vishay

PDF: https://ee6131b.mit.edu/document/1n4148.pdf

1. **Arquivo → Ler datasheet em PDF… → Abrir PDF…** e escolha o arquivo.
2. Aba **1 · Valores das tabelas**: Tipo = Diodo, Código = 1N4148. Já vêm
   marcados Vr 100 V, If médio 150 mA, 440 mW, 200 °C, 4 pF e trr 8 ns.
3. Aba **2 · Pontos do gráfico**, página 3, **Figure 2** (Forward Current vs.
   Forward Voltage). Aumente com Ctrl + roda.
4. Eixo X: clique no eixo, em cima do **0.4** e depois do **2.0**. Eixo Y:
   em cima do **0.1** e depois do **1000**. Corrente em mA, escala log só no Y.
5. Na curva **preta** (a cinza é o limite de dispersão entre peças), clique
   onde ela cruza as linhas de 0.1, 1, 10 e 100 mA. Dá perto de 0,51 V,
   0,62 V, 0,75 V e 0,93 V.
6. A linha verde cobre a curva: Is ≈ 3,3 nA, N ≈ 1,9 e Rs ≈ 0,9 Ω (varia um
   pouco conforme o clique).
7. **Salvar na Minha biblioteca…**, nome "1N4148". No esquema, aperte **A**,
   procure 1N4148 e coloque.

### Como usar: num componente que já existe

- Em **Editar modelo…**, o botão **Ler datasheet em PDF…** põe os valores na
  variante aberta. Se o PDF é de outro fabricante ou de outro código, o app
  avisa e já marca **Guardar numa variante nova**, para não misturar os
  números. Se você clicou nos pontos do gráfico, a tela do gerador abre em
  seguida para você conferir a curva.
- Na tela **Gerar modelo a partir do datasheet**, o botão **Pegar do PDF…**
  traz só os pontos do gráfico.

### Por dentro

- **Abrir o PDF:** biblioteca Poppler (`ui/PdfView`), que desenha a página e
  devolve cada palavra com a posição.
- **Tabelas** (`modelgen/DatasheetText`, sem Qt): as palavras viram linhas
  pela altura na página, e o subscrito é colado na letra ("V" + "RRM" =
  "VRRM"). O cabeçalho (Min, Typ, Max, Value, Unit, ou um código por coluna)
  diz o que é cada número, pela posição da coluna. O dado é reconhecido pelo
  símbolo (VRRM, IF(AV), Ptot, Tj, Cd, trr, VCEO, hFE, VGS(th), RDS(on)...)
  ou pelo nome em inglês. O que aparece em "VR = 20 V" é condição de
  ensaio, não valor. Números fora de uma faixa possível são descartados.
- **Para onde vai cada valor:** Vr/Vce/Vds, corrente, potência e junção vão
  para os limites; capacitância → `Cjo`; trr → `Tt` (estimado igual); hFE →
  `Bf`; Vth → `Vto` (negativo no PMOS e no JFET, como o SPICE escreve);
  RDS(on) → `Kp`, estimado por Kp = 1/(RDS(on)·(VGS − Vth)), com o VGS da
  condição. O que não foi achado fica "não informado".
- **Gráfico:** duas marcas por eixo dão a escala, linear ou log; cada clique
  vira (corrente, tensão) e o ajuste é o mesmo da Fase 6.
- **Testes novos:** `test_datasheet` desenha PDFs em cinco formatos de tabela
  usados pelos fabricantes (texto nosso, nenhum datasheet de verdade vai no
  repositório) e confere cada valor. O app também foi conferido com nove
  datasheets reais (onsemi, Vishay e Texas), que não entram no projeto. Os
  testes cobrem ainda os cliques no gráfico, o componente
  salvo, PDF escaneado, arquivo que não é PDF, e que o PDF não muda.

### O que ainda não faz

- **PDF escaneado** (a página é uma foto): não há texto para ler. O app
  avisa; os valores são digitados, e os pontos do gráfico funcionam.
- Curva de transistor a partir do gráfico: por enquanto só diodo.
- Em PDFs antigos o µ do texto vem trocado por "m" (a página mostra 250 µA e
  o texto diz 250 mA). O app corrige isso no Vth; nas outras condições de
  ensaio, vale o que você vê na página.
- O alldatasheet não deixa programas baixarem o PDF: baixe você, no
  navegador, e abra o arquivo no app.
- Tabelas de formato incomum podem ficar sem sugestão, ou com um número na
  coluna errada. Por isso confira cada linha com a marca laranja no PDF.

## ESP32 com o QEMU

### A ideia

O ESP32 roda dentro do circuito como o ATmega328P: você compila o programa
na IDE do Arduino, escolhe o arquivo no app e os pinos acendem LEDs, leem
botões e medem tensões do circuito desenhado. Quem faz o papel do chip é o
QEMU, um programa separado que você compila uma vez só.

São três chips e oito peças em **Microcontroladores**. Os módulos precisam
de **3,3 V**; as placas recebem **5 V** (têm regulador) e já vêm com um LED,
que acende no desenho.

| Peça | Chip | LED da placa |
|---|---|---|
| **ESP32-WROOM-32** (módulo, 38 pinos) | ESP32 clássico | |
| **Placa ESP32 (38 pinos)** | ESP32 clássico | GPIO2 |
| **Placa ESP32 (30 pinos)** | ESP32 clássico | GPIO2 |
| **ESP32-C3-WROOM-02** (módulo, 18 pinos) | ESP32-C3 | |
| **Placa ESP32-C3 (30 pinos, LED RGB)** | ESP32-C3 | RGB no GPIO8 |
| **Placa ESP32-C3 mini (16 pinos)**, a "Super Mini" | ESP32-C3 | GPIO8, acende em 0 |
| **ESP32-S3-WROOM-1** (módulo, 40 pinos) | ESP32-S3 | |
| **Placa ESP32-S3 (44 pinos, LED RGB)** | ESP32-S3 | RGB no GPIO48 |

O que cada chip já faz no circuito:

| | ESP32 | ESP32-C3 | ESP32-S3 |
|---|---|---|---|
| Pinos, botão, interrupção, timers | sim | sim | sim |
| PWM (LED, servo) | sim | sim | sim |
| Leitura analógica | sim | GPIO0 a GPIO4 | GPIO1 a GPIO20 |
| Serial | sim | sim, e pela USB | sim, e pela USB |
| LED RGB da placa (`rgbLedWrite`) | não | sim | sim |
| Wi-Fi | liga, mas não acha rede | liga, mas não acha rede | **não: o programa para, e o app avisa** |
| Displays em I²C | sim | sim | sim |
| Bluetooth, SPI | não | não | não |
| Sensor de toque | não | o chip não tem | não |

No C3 o GPIO5 não lê tensão porque no chip real o ADC2 também não é
confiável. Os outros da família (S2, C6, H2, C5, P4) ainda não têm simulador.

### Como usar: preparar (uma vez só)

No terminal, na pasta do projeto:

    make all      # pacotes, simulador dos ESP32 (alguns minutos), app e testes
    make run      # abre o app

O simulador precisa de internet para ser baixado. Quando ele muda, como na
chegada do C3 e do S3, o `make all` percebe e compila de novo sozinho.

### Como usar: programa feito na Espressif-IDE (ESP-IDF)

1. Na IDE, escolha o alvo igual ao chip da peça (esp32, esp32c3 ou esp32s3)
   e compile.
2. No PiscaLab, clique na placa e, em **Propriedades**, escolha o programa
   `build/<nome do projeto>.bin`. Deixe o arquivo dentro da pasta `build`: o
   app lê também `bootloader/` e `partition_table/`, que ficam ao lado.
3. **Ligue a alimentação.** Na placa, um **Terminal de alimentação (+5V)** no
   pino **5V** e o terra no **GND**. No módulo, 3,3 V no pino 3V3. Sem isso o
   chip não liga; o app marca o pino solto e, ao rodar, diz no desenho qual
   pino falta.
4. LED e resistor no pino do programa (por exemplo, o 17) e **Rodar**, no
   **Modo interativo**.

### Como usar: ver funcionando

1. **Arquivo → Abrir exemplo → ESP32 piscando um LED.**
2. Aperte **Rodar (F5)**. O LED pisca duas vezes por segundo.
3. **Parar** encerra.

**O LED ficou apagado?** Se aparece uma faixa laranja no alto do desenho, ela
diz o que falta. O mais comum é ainda não ter rodado `make esp32`.

**O LED ficou parado, aceso ou apagado, sem faixa laranja?** Veja o seletor na barra de cima. No
**Modo SPICE** a simulação roda só o tempo total escolhido (100 ms) e o
desenho mostra o último instante. Para ver piscar, escolha **Modo
interativo**. Os exemplos com microcontrolador já abrem nele, e uma faixa no
alto do desenho avisa quando a simulação terminou.

O outro exemplo, **placa ESP32 com potenciômetro e brilho do LED**, mostra
entrada analógica e PWM: com a simulação rodando, mude o potenciômetro e o
nível do pino 2 acompanha. Para ver os pulsos, ponha uma ponta P no fio do
GPIO2 e abra o osciloscópio (Ctrl+3).

Com o C3 e o S3 há mais três exemplos:

- **ESP32-C3 mini piscando:** só a placa e a alimentação. O LED dela pisca.
- **ESP32-C3 com botão e LED RGB:** com a simulação rodando, cada clique no
  botão troca a cor do LED da placa: vermelho, verde, azul, amarelo, roxo.
- **ESP32-S3 com LED RGB:** mude o potenciômetro e a cor passa
  do vermelho para o verde, o azul e de volta ao vermelho.

### Como usar: o seu programa

1. Na IDE do Arduino, escolha a placa do seu chip: **ESP32 Dev Module**,
   **ESP32C3 Dev Module** ou **ESP32S3 Dev Module**.
2. Menu **Rascunho → Exportar binário compilado**. A IDE cria uma pasta
   `build` dentro da pasta do rascunho.
3. No app, tecla **A**, procure "ESP32" e coloque a peça.
4. Ligue a alimentação: módulo com o terminal de alimentação em 3,3 V, ou
   placa com 5 V no pino 5V. Ligue um GND no terra.
5. Clique na peça e, em **Propriedades → Programa…**, escolha o arquivo que
   termina em **`.merged.bin`**. (No PlatformIO, o
   `.pio/build/<placa>/firmware.bin`.)
6. **Rodar.** O que o programa manda com `Serial.println` aparece no Monitor
   serial (Ctrl+6).

Mudou o programa? Exporte de novo na IDE e rode de novo no app.

### Avisos que podem aparecer

- **Simulador não compilado:** falta o `make esp32`.
- **Compilado para outro chip:** cada peça só aceita o programa do chip dela.
  Troque a placa na IDE ou a peça no desenho; o aviso diz qual é qual.
- **O programa liga o Wi-Fi ou o Bluetooth:** no ESP32-S3 ele para nesse
  ponto, porque o rádio não é simulado. Tire essa parte para testar o resto.
- **Sem alimentação:** o chip recebeu menos de uns 2,5 V.
- **Tensão demais:** mais de 3,6 V na alimentação ou 5 V num pino. O chip
  real queimaria; aqui é só aviso, e a simulação continua. Ele aparece quando
  a simulação termina ou quando você aperta Parar.

### Por dentro

- Ao rodar, o app monta a memória do chip a partir do seu arquivo, abre o
  QEMU e conversa com ele por um canal de texto.
- A cada **50 µs** de circuito: o app lê as tensões no ngspice, manda para o
  QEMU o nível das entradas e os milivolts dos pinos analógicos, o QEMU roda
  50 µs do programa e devolve o estado dos pinos, que volta para o ngspice.
- O tempo do chip só anda quando o app manda. Por isso um `delay(250)` dura
  250 ms no circuito, mesmo se o computador estiver ocupado.
- O módulo é o mesmo por dentro da placa; a placa só acrescenta o regulador e
  o LED. Em **Criar componente** você pode fazer a sua, escolhendo o chip
  e **Preencher → como placa**.
- O LED RGB (um WS2812) recebe a cor por pulsos no pino. O simulador do C3 e
  do S3 entende esses pulsos e diz a cor ao app; o tamanho do brilho no
  desenho acompanha a intensidade.
- Detalhes, protocolo e licença: [esp32-qemu.md](esp32-qemu.md).

### O que ainda não faz

Veja a tabela do começo. Fitas NeoPixel (vários LEDs em fila) ainda não
existem como peça, e o `ledcFade` pula direto para o valor final. A serial
aparece no Monitor serial. Um `loop()` sem nenhuma pausa anda mais devagar que o
relógio.

---

## Displays

As peças: 7 segmentos de 1 e de 4 dígitos,
LCD de texto 16x2 e 20x4 (com muitos fios ou com I²C) e OLED 128x64 com I²C.

### Como usar: ver funcionando

1. Rode `make` e depois `make run`. **Se você usa ESP32, rode também
   `make esp32` de novo**, uma vez: o simulador dele mudou.
2. **Arquivo → Abrir exemplo** e escolha um:

   | Exemplo | O que aparece |
   |---|---|
   | Contador em 7 segmentos | os 4 dígitos contando |
   | LCD 16x2 com 4 fios de dados | um texto e o tempo em segundos |
   | LCD 16x2 com os 16 pinos | 8 fios de dados, e o que o programa leu de volta do LCD |
   | LCD 16x2 em I²C | o mesmo LCD com só dois fios |
   | OLED 128x64 em I²C | uma bola quicando |
   | ESP32 com display OLED | um contador grande |

3. Clique em **Rodar (F5)**. A tela do display acende no próprio desenho.
4. No exemplo do LCD com 4 fios, gire o potenciômetro enquanto roda: o texto
   some e volta. É o contraste.

### Como usar: no seu circuito

1. **Biblioteca (A) → Displays** e clique para colocar.
2. Ligue a alimentação e o GND do display.
3. Ligue os sinais:

   | Display | ATmega328P | Placa ESP32 |
   |---|---|---|
   | Com I²C: SDA | PC4 (A4 do Uno) | 21 |
   | Com I²C: SCL | PC5 (A5 do Uno) | 22 |
   | LCD sem I²C | os pinos que o seu programa usa | os pinos que o seu programa usa |
   | 7 segmentos | um resistor em cada segmento | um resistor em cada segmento |

   No ESP32, alimente o display pelo **3V3**.
4. **D0 a D3 do LCD** só trabalham quando o programa usa 8 fios de dados. No
   Arduino, com 8 fios: `LiquidCrystal lcd(RS, E, D0, D1, D2, D3, D4, D5, D6, D7)`.
   Com 4 fios (`LiquidCrystal lcd(RS, E, D4, D5, D6, D7)`) eles ficam soltos,
   e é assim também na bancada.
5. No LCD sem I²C, ligue **RW** no GND (ou num pino, se o programa lê o LCD), **V0** no meio de um potenciômetro de
   10 kΩ, **A** no 5 V e **K** no GND.
6. Abra o seu `.hex` (AVR) ou `.bin` (ESP32) no chip e rode.

Se a tela ficar apagada, leia o aviso no alto: ele diz se falta alimentação,
contraste, se o endereço é outro ou se SDA e SCL estão trocados. O endereço se
muda nas propriedades do display.

### O que acontece por dentro

- **7 segmentos:** cada segmento é um LED no circuito. O app calcula a
  corrente dele e pinta o segmento com esse brilho. No de 4 dígitos o programa
  acende um por vez, e o app faz a média de uns 40 ms, como o seu olho.
- **LCD:** o programa põe a letra nos fios de dados e dá um pulso no fio **E**.
  Em cada descida do E, o LCD do app lê os fios, guarda a letra e desenha.
- **I²C:** o chip chama um endereço pelos dois fios. Só o display que tem esse
  endereço responde. No LCD, um adaptador transforma cada byte recebido nos
  fios RS, E e D4 a D7 do mesmo LCD de cima. No OLED, os bytes são os pontos.
- **Por que há um caminho separado para esses sinais:** o circuito é calculado
  a cada 50 µs, e o I²C muda muito mais rápido. O simulador do chip anota cada
  mudança em ordem e o app entrega ao display. A
  alimentação, o contraste e a luz de fundo vêm do circuito normal.

### O que ainda não faz

Telas SPI (como as TFT coloridas) ainda não existem. Os bits do I²C não
aparecem no osciloscópio. Um resistor em série no SDA ou no SCL corta a
comunicação no simulador. Detalhes: [displays.md](displays.md).

---

## Tela inicial: projetos, recentes e exemplos

### A ideia

O app não entra mais direto no circuito. Primeiro aparece uma tela para criar
um projeto, abrir um que já existe ou começar por um exemplo.

Um **projeto é uma pasta sua** com o circuito dentro:

    Documentos/Circuitos/Fonte ajustável/Fonte ajustável.simc

Você pode guardar na mesma pasta o programa do microcontrolador, datasheets e
anotações. O app não mexe neles.

### Como usar: criar um projeto

1. Clique em **Novo projeto** (ou Ctrl+N).
2. Escreva o **nome**. Em **Salvar em**, fique com a pasta sugerida ou use
   **Escolher…**. A linha de baixo mostra o arquivo que vai ser criado.
3. Em **Começar com**, escolha **Em branco** ou um exemplo para modificar.
4. **Criar projeto**. O editor abre, e Ctrl+S salva no projeto.

Se já existe algo com esse nome na pasta, o app avisa e não sobrescreve.

### Como usar: o resto da tela

- **Projetos recentes:** cada cartão mostra o desenho do circuito e quando
  foi aberto. Clique para abrir. O **×** no canto tira da lista e **não apaga
  o arquivo**. O botão direito também abre a pasta do projeto.
- **Abrir projeto…** (Ctrl+O): abre qualquer arquivo `.simc`.
- **Circuito rápido:** editor vazio, sem criar pasta. Ao salvar, você escolhe
  o lugar.
- **Exemplos prontos:** abrem uma cópia sem nome; o exemplo original não muda.
- **Voltar para a tela inicial:** a aba **Início**, a primeira no alto da
  janela. Os circuitos continuam abertos nas outras abas.

Abrir um arquivo pelo terminal (`simcircuito circuito.simc`) vai direto para o
editor.

### Por dentro

- A janela tem duas páginas, a tela inicial e o editor. Na inicial, os menus
  Editar, Ver e Simulação somem e o F5 fica desligado.
- As miniaturas são desenhadas na hora, a partir do arquivo, pelo mesmo código
  do editor. Nenhuma imagem é gravada nas suas pastas.
- A lista de recentes guarda até 12 caminhos em
  `~/.config/simcircuito/inicio.ini`. Um arquivo que sumiu aparece como "não
  encontrado".
- Voltar para a tela inicial encerra a simulação e descarta o resultado dela.
- O nome e o logo ficam em `src/ui/Brand.cpp`; os exemplos, em
  `src/ui/ExampleCatalog.cpp`.

## Temas e idiomas

### Como usar

1. Na tela inicial, embaixo à esquerda, há duas listas: **Tema** e
   **Idioma (Language)**. Escolha e a tela muda na hora.
2. Com um circuito aberto, use o menu **Preferências → Tema** ou
   **Preferências → Idioma (Language)**.
3. A escolha fica guardada para a próxima vez.

Temas: Escuro, Claro, Papel (tons de bege), Violeta e Alto contraste.
Idiomas: português, inglês e mandarim tradicional. Na primeira vez, o app
usa o idioma do computador; se não for nenhum dos três, usa inglês.

O circuito, o que não foi salvo e o desfazer continuam iguais depois da
troca. Se a simulação estiver rodando, ela para. Em inglês e mandarim o
decimal aparece com ponto (4.7 k); em português, com vírgula. Os nomes que
você deu a projetos e componentes não são traduzidos, e os itens que já
estavam no histórico de desfazer ficam no idioma em que foram feitos.

### Por dentro

- Cada cor do programa é escrita uma vez, como no tema escuro. Uma função
  traduz essa cor para o tema em uso e confere se dá para ler sobre o
  fundo. Por isso fios, curvas, ícones e logo mudam juntos.
- As traduções ficam em `data/idiomas/` e vão dentro do executável.
- Ao trocar, o app monta a janela de novo com o mesmo circuito e fecha a
  antiga.
- A escolha fica em `~/.config/simcircuito/inicio.ini`.
- Para corrigir uma tradução ou criar um tema: [traducao.md](traducao.md).

## Valores curtos: k, M, u, E-3

**Como usar.** Em qualquer campo de valor (propriedades, tempo e amostras da
simulação, eixos do gráfico, modelo de semicondutor, gerador, leitura de PDF e
clock do chip) digite do jeito mais curto:

| Letra | Quer dizer | Exemplo |
|---|---|---|
| `T`, `G` | trilhão, bilhão | `1G` = `1E9` |
| `M` | mega, milhão | `2,2M` = `2,2E6` |
| `k` | mil | `10k` = `10E3` |
| `m` | mili, milésimo | `100m` = `100E-3` |
| `u` ou `µ` | micro | `10u` = `10E-6` |
| `n`, `p`, `f` | nano, pico, femto | `100n` = `100E-9` |

- Também valem `E1`, `1E10`, `2x10^-3` e a forma das lojas, `4k7` (4,7 k).
- **Maiúscula importa só no M:** `M` é mega e `m` é mili. (No SPICE puro `M`
  é mili; aqui não.)
- A unidade é opcional: `10u`, `10uF` e `10 µF` são a mesma coisa. Vírgula e
  ponto servem de decimal, então `10.000` num resistor é **10**; para dez mil
  escreva `10k`.
- Ao sair do campo, o app reescreve na forma curta: `10000` vira `10 kΩ`.
  Assim dá para conferir se ele entendeu o que você quis.
- Texto que ele não entende fica com borda vermelha e o valor antigo continua.
- Num campo que já tem unidade no nome, como **If (mA)**, o número sozinho
  está nessa unidade (`10` = 10 mA) e com letra vale o que está escrito
  (`100u` = 100 µA).
- A tabela também está no **F1**.

**O que acontece por dentro.** Tudo passa por `parseValue`, no `core`. A
potência de dez entra no texto do número antes da conversão, então `10u` e
`10E-6` dão exatamente o mesmo valor. A netlist do ngspice recebe só o número
puro, sem letra, para não haver confusão com o `M` do SPICE.

## Caixa de componentes básicos e gerador DC

**Como usar.** Uma caixa solta sobre o desenho tem seis botões:
Tensão, Gerador, Terra, Resistor, Capacitor e Indutor. Clique num deles e
depois clique no desenho; cada clique põe uma cópia. Clicar em outro botão
troca de peça na hora, **R** gira e **Esc** termina.

A caixa é móvel: arraste pelos pontinhos. O último botão a deixa em pé ou
deitada, e **Ctrl+5** esconde e mostra. O app guarda onde você a deixou. Ao
simular ela some, porque não dá para colocar peça, e volta no Parar.

O **Gerador DC** é uma etiqueta com o "+" e a tensão dentro, no alto de uma
haste. Ela fica sempre de pé, mesmo girada, e com tensão negativa mostra "−". O desenho é próprio do PiscaLab. Encoste a ponta da haste num fio e aquele ponto fica com essa tensão.
Não precisa de fio de volta, mas o circuito precisa de um **Terra**. Para mudar
os 12 V, clique na etiqueta e troque a tensão no painel Propriedades. O **Terminal
de alimentação** (+5V) faz a mesma coisa com outro desenho.

**Correção do indutor.** Os pinos do indutor ficavam acima e abaixo do desenho,
longe das pontas. Agora ficam nas pontas, como no resistor. Em circuitos salvos
antes disso, ligue de novo os fios do indutor.

**O que acontece por dentro.** Os botões pegam a peça da biblioteca, igual à
janela "Escolher componente", e a entregam ao editor já no modo de colocar. O
gerador vira na netlist uma fonte DC entre o ponto e o terra, com 1 mΩ em série
para que dois geradores iguais no mesmo fio não deem erro no ngspice.

## Gerador de sinal: DC, seno, PWM, serra e outros

**Como usar.**

1. Coloque o **Gerador** (caixa de componentes básicos) e aperte **Esc**.
2. Clique nele. Em Propriedades, abra a lista **Forma de onda** e escolha.
3. Preencha os campos. Só aparecem os que o sinal escolhido usa, e o gráfico
   logo abaixo já mostra como ele fica, antes de simular.
4. Ponha uma ponta de tensão (**P**) e rode (**F5**) para ver no osciloscópio.

| Sinal | O que faz | Campos |
|---|---|---|
| DC | tensão que não muda | tensão |
| Seno, cosseno | a onda da tomada; o cosseno começa no pico | amplitude, frequência, offset, fase |
| Quadrada | vai de −A a +A | amplitude, frequência, offset, ciclo de trabalho |
| PWM | liga e desliga entre dois níveis (0 e 5 V) | níveis, frequência, ciclo de trabalho |
| Triangular, dente de serra, serra invertida | sobe e desce em linha reta | amplitude, frequência, offset |
| Pulso | PWM com cada tempo escrito à mão | níveis, frequência, atraso, largura, subida, descida |
| Degrau | muda de nível uma vez só | níveis, atraso, tempo de subida |
| Exponencial | sobe e desce como um capacitor, uma vez | níveis, atraso, largura, as duas constantes τ |
| AM, FM | portadora modulada | amplitude, frequência, frequência que modula, profundidade ou índice |
| Ruído | sinal aleatório | amplitude (RMS), offset, frequência máxima |

O **Gerador de funções**, de dois pinos, tem os mesmos sinais (menos DC) e
serve quando nenhum dos lados está no terra.

**O que ainda não tem:** sinal lido de arquivo ou de áudio e onda desenhada
ponto a ponto.

**O que acontece por dentro.** Cada sinal vira a fonte equivalente do ngspice
(`SIN`, `PULSE`, `PWL`, `EXP`, `AM`, `SFFM`, `TRNOISE`). O gráfico do painel usa
a mesma fórmula (`src/core/src/SignalWave.cpp`), e um teste compara os dois,
ponto a ponto. No digital, um gerador que não seja DC só funciona no modo
**Preciso**; no modo interativo o app troca sozinho.

## Vários projetos em abas e copiar entre eles

### Como usar

1. Abra um projeto. Ele aparece numa **aba** no alto da janela.
2. Clique no **+** ao lado das abas para abrir mais um: novo projeto, circuito
   rápido, um projeto salvo ou um exemplo. Em **Abrir projeto…** dá para marcar
   vários arquivos de uma vez.
3. Para levar um circuito para outro projeto, selecione o que quer (arraste uma
   caixa em volta, ou **Ctrl+A** para tudo), aperte **Ctrl+C**, clique na outra
   aba e aperte **Ctrl+V**. O que foi colado já vem selecionado: arraste para
   colocar no lugar.

- **Ctrl+Tab** vai para o próximo circuito aberto e **Ctrl+W** fecha a aba (ou
  o **×** dela). Uma bolinha **●** no nome avisa que falta salvar.
- Cada aba tem o seu histórico de desfazer, o seu zoom e a sua análise (tempo
  total, amostras, modo digital).
- Trocar de aba **para a simulação**. Uma simulação roda por vez.

### O que vai junto na cópia

- Componentes com todos os valores, modelo importado e definição de chip, fios,
  rótulos e pontas de prova. As pontas do multímetro não vão, porque só existe
  um par por circuito.
- O programa do microcontrolador vai como o **caminho do arquivo**: o `.hex`
  não é copiado para a pasta do outro projeto.
- O nome da peça fica igual se estiver livre no outro projeto. Se já houver um
  R1 lá, o que chega ganha o próximo número.
- **Rótulos com o mesmo nome ficam ligados**, mesmo sem fio. Se o projeto já
  tinha um rótulo igual ao que chegou, a barra de baixo avisa.

### Por dentro

- `MainWindow` guarda uma lista de circuitos abertos (`OpenCircuit`), cada um
  com o seu `EditorDocument`. Existe um editor só: trocar de aba aponta o
  desenho e os painéis para outro documento.
- Copiar põe na área de transferência do sistema o mesmo texto de um arquivo
  `.simc`. Por isso também funciona entre duas janelas do PiscaLab.
- Colar em outro projeto põe o circuito no meio da tela ou, se for cair em cima
  de alguma coisa, à direita do desenho, para nada se ligar sem querer.

## Simulador de AVR próprio

**O que mudou.** O ATmega328P e os outros 12 AVR rodam num simulador
escrito para o PiscaLab, sem depender de outro programa. Na tela nada
muda: os mesmos circuitos, programas e botões.

**Como funciona, em ordem.**

1. O app lê o seu `.hex` ou `.elf` e põe na memória do chip simulado.
2. O processador executa uma instrução por vez e conta os ciclos de clock que ela
   gasta no chip de verdade. Essa contagem é o relógio da simulação.
3. Timers, serial, ADC e os outros periféricos marcam a hora do próximo evento
   (por exemplo, "trocar o pino daqui a 250 ciclos") e só trabalham nessa hora.
4. A cada 50 µs o app troca informação com o circuito: as tensões entram nos
   pinos do chip e as saídas do chip entram no ngspice.

**O que você ganha.**

- O `_delay_ms`, o PWM e a serial têm o tempo do datasheet.
- A serial aparece no pino TX. Ponha uma ponta de tensão no PD1 e veja os bits no
  osciloscópio.
- O comparador analógico lê as tensões do circuito.
- Um pacote a menos para instalar.

**Como conferir.** Abra o exemplo do ATmega328P e rode. Depois rode os seus
programas. Se algum se comportar diferente do chip real, guarde o `.hex` e o
circuito: com eles dá para achar o erro.

O que é simulado, o que falta e como foi testado: [avr.md](avr.md).

## STM32: a placa Blue Pill

### A ideia

O **STM32F103C8** roda dentro do circuito como o ATmega328P e o ESP32: você
compila o programa, escolhe o arquivo no app e os pinos mexem no circuito
desenhado. O simulador é nosso, escrito do zero, e já vem no app. Não precisa de
`make esp32` nem de internet.

São duas peças em **Microcontroladores**:

| Peça | Alimentação | Observação |
|---|---|---|
| **Placa Blue Pill (STM32F103C8)** | 5 V no pino 5V | LED no PC13, que acende em **0** |
| **STM32F103C8** (só o chip, 48 pinos) | 3,3 V nos pinos VDD e VDDA | para desenhar a sua placa |

### Como usar: ver funcionando

1. **Arquivo → Abrir exemplo → STM32 Blue Pill piscando.**
2. Aperte **Rodar (F5)**. O círculo **L** no alto da placa pisca uma vez por segundo.
3. **Parar** encerra.

Outros dois exemplos: **STM32 com potenciômetro** (arraste o potenciômetro e o LED
muda de brilho) e **STM32 com display OLED** (uma bola quicando na tela).

### Como usar: o seu programa

1. No **STM32CubeIDE**, faça um projeto para o STM32F103C8 e compile. O arquivo é o
   `Debug/<projeto>.elf`. Na **IDE do Arduino**, escolha a placa "BluePill F103C8" e
   use **Rascunho → Exportar binário compilado**.
2. No PiscaLab, coloque a **Placa Blue Pill** e escolha esse arquivo em
   **Propriedades**.
3. Ligue um **Terminal de alimentação (+5V)** no pino **5V** e um terra no **GND**.
4. Ligue as suas peças e aperte **Rodar**, no **Modo interativo**.

Compilou de novo? O arquivo é o mesmo: basta **Parar** e **Rodar**.

### O que acontece por dentro

1. O arquivo vira uma cópia da memória do chip, e o app confere se ele é mesmo
   para esse STM32.
2. O processador executa uma instrução por vez e soma o tempo que cada uma gasta,
   na frequência que o programa escolheu (até 72 MHz).
3. A cada 50 µs o chip e o circuito trocam informação: as tensões entram nos pinos
   de entrada, e os pinos de saída empurram o circuito.
4. Quando o programa só está esperando, o simulador pula direto para o próximo
   acontecimento. É o que deixa um chip de 72 MHz caber no tempo real.

### O que ainda não faz

USB, CAN e os outros STM32 (como o G474RE). A lista completa, os pinos que aguentam
5 V e como tudo foi conferido estão em [stm32.md](stm32.md).

## Placa de circuito impresso (PCB)

### A ideia

O circuito que você desenhou vira uma placa de verdade, no mesmo arquivo. Você
escolhe o que faz à mão e o que deixa no automático, e pode misturar os dois.

### Como usar: exemplo completo com o ATmega328P

1. Na tela inicial, abra o exemplo **ATmega328P piscando um LED**.
2. Clique em **Placa (PCB)** na barra de cima, ou aperte **F6**. As peças aparecem
   na placa, no tamanho real. As **linhas amarelas** são as ligações que faltam.
3. Clique em **Fazer a placa**. O app arruma as peças, desenha as trilhas e ajusta
   o tamanho. Embaixo aparece "9 de 9 ligações feitas".
4. Olhe a aba **Avisos**. Sem número, está tudo certo.
5. Em **Exportar**, escolha **Para a fábrica** (um `.zip` para mandar no site da
   fábrica) ou **Para fazer em casa** (um PDF para imprimir).
6. **F6** volta para o circuito. **Ctrl+S** no esquema ou na placa salva os dois.

### Como usar: à mão

- **Mover:** arraste a peça. **R** gira e **F** passa para o outro lado da placa.
- **Trilha:** aperte **W**, clique num pino, clique nos cantos e termine no outro
  pino. **Espaço** troca o jeito do canto, **Backspace** volta um canto, **Esc**
  cancela. Se ficar **vermelha**, está encostando em outra ligação.
- **Trocar de face:** aperte **V** no meio da trilha. Entra uma via, e a trilha
  continua do outro lado. Azul é embaixo e vermelho é em cima.
- **Editar uma trilha:** um clique pega um pedaço, dois cliques pegam a trilha
  inteira. Dá para arrastar, mudar a largura e apagar com **Del**.
- **Tamanho da placa:** arraste a borda amarela, ou digite na aba **Regras**.
- **Encapsulamento:** clique na peça e escolha na lista. A tabela embaixo diz em
  que furo entra cada pino, e você pode trocar.
- **Desfazer** na placa não mexe no esquema: cada um tem o seu histórico.

### Quando a sua peça não está na lista: acertar os pads

O desenho da peça na placa (o **encapsulamento**) tem de bater com a peça que você
tem na mão. Quem diz as medidas é o **datasheet**, na página "Package outline" ou
"Mechanical data". Existem três caminhos:

1. **Está na lista:** clique na peça e escolha. "Outro…" mostra todos.
2. **O fabricante ou um site dá o arquivo do KiCad:** na lista, escolha **Criar ou
   importar…** e depois **Importar do KiCad (.kicad_mod)…**.
3. **Só tem o datasheet:** o mesmo botão **Criar ou importar…**, digitando as medidas.

**Exemplo real:** um capacitor de poliéster de 100 nF, com o corpo de 7,2 × 2,5 mm,
pernas de 0,6 mm e 5 mm entre elas.

1. Clique no capacitor na placa. Na lista de encapsulamentos, escolha **Criar ou importar…**.
2. **Nome:** `Capacitor de poliéster, 5 mm`. **Formato:** uma fileira com furos.
3. **Entre uma perna e outra:** 5. **Grossura da perna:** 0,6. **Corpo:** 7,2 e 2,5.
4. O desenho muda na hora. O app calculou furo de 0,9 mm e pad de 1,7 mm.
5. Clique em **Folha de teste (PDF)…**, imprima em 100 % e espete o capacitor no
   papel. As pernas têm de cair no meio dos furos, e a régua tem de medir 50 mm.
6. **Usar nesta peça.** Pronto: as ligações continuam nos pinos certos.
7. Para usar em outros circuitos, clique em **Guardar a peça…**. O componente vai
   para a sua biblioteca com o encapsulamento e a ordem dos pinos.

| No datasheet | No app |
|---|---|
| e, pitch | Entre uma perna e outra |
| E ou HE (SMD, de ponta a ponta) | Entre as fileiras |
| b (use o máximo) | Grossura da perna |
| L | Ponta que apoia na placa |
| Exposed pad, thermal pad | Metal embaixo |

Peça com pernas fora de fileira (relé, jack): escolha **Livre** e mude cada pad na
tabela. Furo comprido se escreve `1 x 3`. O app avisa se dois pads encostam, se
sobra pouco cobre ou se faltam pads, mas deixa usar.

**Por dentro:** o furo é a perna mais 0,3 mm, para ela entrar e o estanho subir. O pad
com furo tem 0,8 mm ou mais além do furo. No SMD, o pad passa 0,35 mm da ponta e do
calcanhar da perna. O desenho vai junto no arquivo `.simc`, então abre em outro
computador. Marcado "Guardar nos meus encapsulamentos", ele também vira um arquivo
`.kicad_mod` na sua biblioteca, que o KiCad abre. Um arquivo seu nunca é trocado:
se o nome já existe, o novo ganha "(2)".

### Como usar: o automático

| Botão | O que faz |
|---|---|
| **Fazer a placa** | Tudo: põe o conector de energia se faltar, arruma, roteia e ajusta o tamanho |
| **Organizar** | Só arruma as peças. As que você **travou** ficam no lugar. As trilhas saem |
| **Rotear → o que falta** | Mantém as trilhas que você desenhou e faz o resto |
| **Rotear → tudo de novo** | Apaga e refaz, menos as trilhas travadas |
| Botão direito numa ligação | Roteia só aquela |

Qualquer um deles tem o botão **Parar** e pode ser desfeito com **Ctrl+Z**.

### Restrições do automático

**A ideia.** Você diz o que a placa pode e o que não pode ter, e o **Fazer a placa** e o
**Organizar** trabalham dentro disso. Fica na aba **Regras**, em **Restrições do automático**.

| Restrição | O que faz |
|---|---|
| **Lado das trilhas** | Nas duas faces, só embaixo ou só em cima. Com uma face, nada de cobre vai para o outro lado |
| **Pode cruzar com fio por cima** | Aparece quando a placa tem uma face. Marcado, a trilha que não tem por onde passar vira um fio (jumper). Desmarcado, não usa nenhum fio |
| **Largura máxima** e **Altura máxima** | O tamanho que a placa não deve passar. Zero é **livre** |
| **Arrumar como um projetista** | Põe o capacitor de filtro perto do pino do chip que ele alimenta, e o regulador ou transistor que esquenta (TO-220) perto da borda |

**Como usar:**

1. Abra a placa e clique na aba **Regras**.
2. Em **Restrições do automático**, escolha **Trilhas só embaixo (bottom)**.
3. Não quer soldar nenhum fio? Desmarque **Pode cruzar com fio por cima**.
4. Tem uma chapa pequena? Escreva a largura e a altura dela.
5. Clique em **Fazer a placa**. A barra de baixo diz se tudo foi ligado e quantos fios sobraram.

**Arrumar só algumas peças.** Selecione duas ou mais (arraste uma caixa em volta ou use Shift
e clique) e clique em **Organizar só estas**, na aba **Seleção**. As outras peças ficam onde
estão. Depois use **Rotear → Rotear o que falta**.

**O que acontece por dentro:**

1. O app espalha as peças e troca os lugares milhares de vezes. Cada arrumação recebe uma nota: fio
   curto e pouco cruzamento melhoram a nota, e capacitor longe do chip piora.
2. Com uma face, ele faz as trilhas de dois jeitos: cruzando com fio onde precisa, e primeiro
   tudo o que dá sem fio. Fica com o que tem menos fios.
3. Ele repete com outras arrumações, até 10 vezes. Vale primeiro a placa com tudo ligado,
   depois a que cabe no tamanho, depois a que tem menos fios.

**Quando não dá.** Em uma face sem fios, um circuito grande pode não fechar, porque trilha não
passa por cima de trilha. O app faz o que consegue e mostra as ligações que faltam. Se a
placa passar do tamanho, aparece um aviso. Nada disso impede de salvar ou exportar.

**O que ainda não faz.** Não há regra própria para o cristal: confira se ele ficou perto do chip e, se preciso, arraste.
Na placa redonda ou livre vale o tamanho que você desenhou.

### A largura da trilha pela corrente

**A ideia.** Uma trilha é um fio bem fino. Se passa corrente demais, ela esquenta e pode
queimar. A aba **Corrente**, à direita, calcula a largura de cada ligação.

**Como usar:**

1. Abra o exemplo **Placa de alimentação**, aperte **F6** e abra a aba **Corrente**.
2. Clique em **Medir na simulação**. O app simula o circuito e anota a corrente de cada
   ligação na coluna **Medida**.
3. Confira o **Fator de cagaço**. Ele começa em **× 2**: a coluna **Total** é a medida
   vezes dois. É a sua folga para o que a simulação não pegou, como um motor travado.
4. **Já sabe a corrente?** Dê dois cliques em **Total** e digite, como `1,5` ou `800m`. O
   que você digita vale do jeito que está, sem o fator, e aparece em negrito. No exemplo,
   ponha `1,5` em **vout**, porque a barra e o borne vão alimentar outras coisas. Ponha
   o mesmo em **vin** e em **GND**: a corrente que sai pelo borne entra pelo jack e volta
   pelo terra. Apague para voltar à medida.
5. A coluna **Trilha** mostra a largura em milímetros. Clique em **Refazer as trilhas**.
6. Trilha desenhada à mão também usa essa largura, enquanto a lista de larguras estiver em
   **Largura automática**. Clique numa trilha pronta para ver quanta corrente ela aguenta.

| Total, com o resto no padrão | Largura |
|---|---|
| 0,5 A | 0,15 mm (fica a das regras: 0,25 mm) |
| 1 A | 0,35 mm |
| 2 A | 0,80 mm |
| 3 A | 1,40 mm |
| 5 A | 2,80 mm |

Precisa de menos largura? Aceite que esquente mais (**Pode esquentar**) ou peça cobre mais
grosso à fábrica (**Cobre**), e marque a mesma espessura no pedido.

**Cuidados:**
- A medição usa o circuito **como está agora**: chave desligada não puxa corrente. Mudou o
  circuito ou a posição de uma chave? Meça de novo.
- O que você vai ligar **fora** da placa não está na simulação. Digite o total nesses casos.
- Porta lógica, amplificador e chip simulados puxam menos do que os reais.
- A conta vale para a trilha. **Via** e **furo** também têm limite: em corrente alta, ponha
  mais de uma via ou aumente a via na aba Regras.

**Por dentro:**
1. O app põe um amperímetro sem resistência em **cada pino** e simula pelo tempo escolhido
   na tela do esquema. Com microcontrolador, simula 2 segundos ou mais, para o programa agir.
2. A cada instante, soma o que entra na ligação. Todo pedaço da trilha é calculado para essa
   soma, então sobra largura nos pedaços que levam só uma parte.
3. O que esquenta é o valor eficaz (RMS). O app usa o pior segundo da simulação.
4. A largura sai da fórmula da norma **IPC-2221** para trilha por fora da placa:
   `I = 0,048 × ΔT^0,44 × A^0,725`, com a área `A` em mil². Depois arredonda para cima. A
   largura nunca fica menor que a da aba Regras.
5. Perto de um pino, a trilha larga pode afinar até a largura do pino para não encostar no
   vizinho. Trilha comprida e fina demais aparece na aba **Avisos**, mas nada é proibido.

### Escolher a face das trilhas

Em **Rotear**, ou na aba **Regras**, escolha onde fica o cobre:

| Opção | O que acontece |
|---|---|
| **Trilhas nas duas faces (both)** | O autorouter usa em cima e embaixo, e passa de uma para a outra por vias |
| **Trilhas só embaixo (bottom)** | Todo o cobre fica embaixo. É o mais comum para fazer em casa |
| **Trilhas só em cima (top)** | Todo o cobre fica em cima |

Se a placa já tem trilhas, elas são refeitas na hora, menos as travadas. **Ctrl+Z**
volta tudo de uma vez.

Com uma face só, às vezes duas trilhas precisam se cruzar. Aí uma delas vira um
**fio** (jumper) pelo outro lado, desenhado em cinza, e a barra de baixo diz quantos são.
Peça SMD vai sozinha para o lado do cobre, porque ela é soldada na própria face. Peça
de furo fica onde está: com o cobre só em cima, ela é soldada em cima, junto do corpo.
Se preferir soldar por trás, selecione as peças e aperte **F**.

**Por dentro:** a escolha vale para o autorouter, o desenho à mão, o plano de terra, os
avisos, o PDF para fazer em casa e a vista 3D.

### Placa redonda, em L ou de qualquer forma

**A ideia.** A placa não precisa ser um retângulo. Ela pode ter a forma da caixa onde vai entrar.

**Como usar:**

1. Na aba **Regras**, em **Forma e tamanho da placa**, escolha a **Forma**:
   - **Retângulo**: o de sempre.
   - **Cantos redondos**: o retângulo com o **Raio dos cantos** que você quiser.
   - **Redonda**: largura e altura iguais dão um círculo. Diferentes, dão uma placa comprida com as pontas
     redondas.
   - **Livre**: você desenha.
2. Na **Livre**, aparecem quadradinhos nos cantos:
   - Arraste um canto para mover. Ele se alinha sozinho com os vizinhos quando chega perto.
   - Arraste a borda para criar um canto novo.
   - Arraste a **bolinha amarela** no meio de um lado para fazer uma curva, para fora ou para dentro.
   - Clique com o botão direito num canto para apagar, ou na bolinha para o lado voltar a ser reto.
   - Dê dois cliques num canto para digitar a posição exata e o raio, ou na bolinha para digitar a curva.
   - **Esc** termina. Para voltar, aperte **C** ou clique em **Mexer no contorno**.
3. Clique em **Fazer a placa**. As peças e as trilhas ficam dentro da forma.

**Desenhar do zero.** Clique em **Desenhar do zero** na aba **Regras**, e o contorno de antes some, para você
começar numa tela vazia (**Ctrl+Z** traz de volta). A tecla **P** começa uma figura sem apagar nada.

- **Clique** para pôr cada canto. O comprimento do lado aparece junto do mouse.
- **Segure o botão e risque** para desenhar à mão livre. O app tira o tremor e faz a curva. Dá
  para misturar cliques e riscos no mesmo desenho.
- Segure **Shift** para o lado sair reto, na horizontal, na vertical ou a 45°.
- **Backspace** tira o último canto ou o último risco. **Esc** desiste do desenho.
- Para fechar, clique no primeiro ponto (o verde), digite **C** ou dê dois cliques.
- **Enter** ou o botão direito termina com a linha aberta, para você juntar com outra depois.

Depois de fechar, os quadradinhos e as bolinhas aparecem e você acerta o que quiser.

**Várias figuras: cortar e estender.** Uma figura nova não apaga a de antes. Desenhe quantas quiser, fechadas ou
em linhas soltas, uma por cima da outra, e depois tire o que sobra:

- **Cortar** (`TR`): passe o mouse e o pedaço que vai sair fica vermelho. Clique e ele sai, até onde outra
  linha cruza. Se nada cruza, sai o lado inteiro.
- **Estender** (`EX`): clique perto da ponta de uma linha. Ela segue reto, ou na mesma curva se for um arco, até
  encontrar a próxima linha. O pedaço que vai entrar aparece em azul antes do clique.
- **Apagar** (`E`): tira só a figura em que você clicar.

**Qual figura é a placa.** É sempre a **maior figura fechada**, em amarelo e com o fundo verde. As outras ficam em
lilás, e as pontas soltas têm uma bolinha vermelha. Quando duas pontas se encontram, as linhas viram uma só, e
quando a volta fecha ela passa a ser uma figura fechada. O que ficar lilás não vai para a fábrica, e a aba **Avisos** lembra.

**O mouse gruda** nas pontas, nos cantos, no meio dos lados, nos cruzamentos e nas linhas que já existem. A
bolinha fica verde quando grudou.

**Exemplo: placa com a ponta redonda.** Clique em **Desenhar do zero** e depois em **Retângulo**, e faça um de 60 × 40 mm. Clique em
**Círculo**, ponha o centro no meio do lado direito e digite `12`. Clique em **Cortar** e tire o pedaço do círculo que
ficou dentro do retângulo, e depois o pedaço do lado que ficou dentro do círculo. Sobra uma linha só, e ela é a placa.

**Desenhar por comandos, como nos programas de desenho técnico.** Enquanto o contorno é desenhado, aparece uma
barra de botões em cima da placa e uma **linha de comando** embaixo. Para abrir, clique no botão
**Contorno**, ao lado do botão da trilha, ou aperte **C**.

- **Desenhar**: Linha, Arco, Retângulo e Círculo.
- **Modificar**: Cortar, Estender, Mover, Girar, Escala, Espelhar, Arredondar, Chanfrar, Apagar, Apagar tudo,
  e as setas de voltar e refazer.
- **Terminar**: **Fechar figura** liga o último ponto ao primeiro. Sem desenho aberto, ele vira
  **Pronto** e volta para as peças.

O botão e a letra fazem a mesma coisa, então dá para clicar em **Linha** e digitar as medidas. Pela letra, digite e
aperte **Enter** (ou espaço). A linha de comando pede o que falta, e tudo pode ser clicado ou digitado.

| Comando | O que faz |
|---|---|
| **L** | Linhas, uma depois da outra |
| **A** | Arco, que continua na direção do lado de antes. **L** volta para a linha |
| **REC** | Retângulo por dois cantos |
| **C** | Círculo por centro e raio. `D50` é o diâmetro. No meio das linhas, **C** fecha a figura |
| **F** | Arredonda cantos: digite o raio e clique em cada canto. **Enter** termina |
| **CHA** | Chanfra cantos, do mesmo jeito |
| **TR** | Corta o pedaço em que você clicar, até o cruzamento. **Enter** termina |
| **EX** | Estende a ponta mais perto do clique até a próxima linha. **Enter** termina |
| **E** | Apaga a figura em que você clicar. Um canto só sai com o botão direito em cima dele |
| **DEL** | Apaga tudo. A tecla **Delete** e o botão **Apagar tudo** fazem o mesmo |
| **MI** | Espelha uma figura. Você dá dois pontos da linha que serve de espelho |
| **M**, **RO**, **SC** | Move, gira e muda a escala. Com mais de uma figura, o app pergunta qual (`T` = todas). As peças ficam onde estão |
| **U** | Volta o último ponto, ou desfaz o último comando |
| **Z**, **?** | Mostra a placa inteira, mostra a lista |

As medidas são em milímetros:

| Digite | O que é |
|---|---|
| `50` | 50 mm na direção em que o mouse está |
| `@50,20` | 50 para a direita e 20 para cima, a partir do último ponto. Negativo vai para a esquerda e para baixo |
| `50<90` | 50 mm no ângulo de 90°. 0° é para a direita, e o ângulo cresce ao contrário do relógio |
| `30,20` | O ponto a 30 e 20 mm das setinhas verdes, que marcam o canto de baixo à esquerda da placa quando você abriu o contorno |

A vírgula separa os dois números, então o decimal é com ponto: `@12.5,20`. Se preferir a vírgula no
decimal, separe com ponto e vírgula: `@12,5;20`. **F8** trava as linhas na horizontal e na vertical.
**Enter** sem nada termina o que está na mão, ou repete o último comando.

**Apagar o contorno inicial.** A placa nasce com um retângulo em volta das peças. Clique em **Apagar
tudo** e ele some, para você desenhar o seu numa tela vazia. As peças e as trilhas ficam. Enquanto não
houver outro, a aba **Avisos** lembra, o Gerber sai sem o arquivo da borda e a fresa não corta a placa.
**Fazer a placa** cria um retângulo novo do tamanho das peças. **Ctrl+Z** traz o antigo de volta.

**Exemplo: placa em L de 60 × 45 mm.** Aperte **C** e digite, com **Enter** depois de cada um: `DEL`, `L`,
`0,0`, `@60,0`, `@0,20`, `@-30,0`, `@0,25`, `@-30,0` e `C`. Para arredondar, digite `F`, `4` e clique
nos cantos.

**De quem é o tamanho.** No retângulo e nos cantos redondos, **Fazer a placa** acerta o tamanho às peças.
Na redonda e na livre, o tamanho é seu e o app não muda. Se faltar espaço, as peças ficam para fora
e a aba **Avisos** diz quais. O botão **Ajustar às peças** aumenta ou diminui a placa sem
mudar a forma.

**O que acontece por dentro.** O app guarda os cantos, o raio de cada um e quanto cada lado curva. O
lado curvo é um pedaço de círculo. No risco à mão, ele guarda só os pontos que fazem falta para a
forma: virada leve vira curva, e virada forte continua um canto. As trilhas automáticas só
podem passar na área de dentro, já descontado o **Espaço até a borda**. O plano de terra, o
Gerber, o PDF, a vista 3D e o G-code seguem a mesma linha. Jacks e bornes procuram a borda e
encostam nela. Para cortar, o app acha todos os pontos onde a linha clicada cruza as outras e ela mesma, e tira
o trecho entre os dois cruzamentos vizinhos do clique. Pontas a menos de 0,03 mm contam como juntas.

**O que ainda não faz.** Recorte no meio da placa (uma janela), e abrir um desenho pronto em DXF ou
SVG. O raio do canto não vale quando um dos lados dele é curvo. Uma figura
fechada dentro da placa não vira furo nem recorte: ela fica lilás e não é cortada. Os quadradinhos de arrastar só
aparecem na figura que é a placa; as outras se mudam pelos comandos.

**Na fresa.** A fresa é redonda, então um canto para dentro sai com o raio dela. Se um recorte for mais
estreito que a fresa, a janela do G-code avisa que ele não vai ser cortado.

**O que ainda não faz.** Não faz janela no meio da placa e não lê desenho DXF.

### Ver a placa em 3D

Clique em **3D** na barra da placa, ou aperte **F7**. Abre uma janela com a placa
montada, e ela acompanha o que você muda na placa e no esquema.

| Para | Faça |
|---|---|
| Escolher a vista | Clique no **cubo** do canto: numa face, numa aresta ou num canto dele |
| Girar | Arraste o cubo, arraste a placa com o botão esquerdo, ou **Shift** + botão do meio |
| Aproximar | Roda do mouse, ou **+** e **−**. O ponto debaixo do mouse fica parado |
| Mover | Arraste com o botão do meio (a roda apertada), com o direito, ou **Shift** + esquerdo |
| Ver a placa inteira | Dois cliques no botão do meio, ou **Z** |
| Voltar para a vista inicial | A casinha ao lado do cubo, ou **Home** |
| Voltar para uma vista pronta | **1** inclinada, **2** por cima, **3** por baixo, **4** de frente |
| Ver só a placa vazia | **P**, ou o botão **Peças** |
| Saber que peça é aquela | Passe o mouse: o nome aparece embaixo. Um clique seleciona a peça na placa |
| Trocar a cor da placa | Lista de cores. É só para ver: na fábrica, você escolhe a cor no pedido |
| Guardar uma foto | **Salvar imagem…** |

**O cubo de vistas** é o mesmo recurso dos programas de desenho técnico. Ele gira junto
com a placa e mostra de que lado você está olhando: SUPERIOR, INFERIOR, FRONTAL,
POSTERIOR, DIREITA e ESQUERDA. O pedaço debaixo do mouse fica azul. São 26 vistas:
6 faces, 12 arestas e 8 cantos (os cantos dão a vista isométrica). Quando você olha
uma face de frente, aparecem setas para ir à face vizinha. De cima e de baixo há também
duas setas curvas, que giram a placa 90°. O cubo não sai na foto de **Salvar imagem…**.

**Para que serve:** ver se uma peça alta atrapalha outra, se o borne ficou virado para
fora, se o potenciômetro alcança a tampa da caixa. Embaixo, à direita, está o tamanho
da placa e a altura total. O resistor mostra as faixas de cor do valor dele, então
serve também para conferir na hora de montar.

**Por dentro:** o app monta cada peça com formas simples (cilindros, caixas, fios) nas
medidas do encapsulamento. A face da placa é um desenho com verniz, cobre, pads e
letras, com os furos recortados. Quem pinta a tela é o processador, sem placa de vídeo,
então funciona em qualquer computador. Enquanto você gira, o desenho é mais simples.
Quando para, ele é refeito com as bordas lisas.

**A altura é aproximada.** O encapsulamento diz a largura e o comprimento da peça, mas
não a altura. As peças conhecidas usam a altura comum. As que você criou ou importou
viram uma caixa simples. Confira no datasheet antes de comprar a caixa do projeto.

### Escolher em 3D a peça que você tem na mão

O símbolo no esquema é um só, mas na loja a mesma peça existe em vários formatos. Você olha as figuras e
escolhe a que se parece com a sua. Exemplo com o LED:

1. Abra o exemplo **Monitor serial com o ATmega328P**.
2. Clique no LED (D1). Nas propriedades, à direita, clique em **Escolher em 3D…**. O programa abre a placa e a galeria.
   Se você já está na placa (**F6**), o mesmo botão fica na aba **Seleção**.
3. Clique numa figura. À direita ela aparece grande: arraste para girar. Embaixo estão o tamanho, a altura
   aproximada, exemplos de peças vendidas assim e a ordem das pernas, quando ela importa.
4. Clique em **Usar esta** (ou dê dois cliques na figura).
5. Clique em **Fazer a placa** de novo, porque os furos mudaram de lugar.
6. Aperte **F7** para ver a placa em 3D com a peça nova.

Errou? **Ctrl+Z** na placa volta a peça de antes. A simulação não muda: o formato só vale para a placa.

| Peça | Formatos na galeria |
|---|---|
| Resistor | Com pernas de 1/8 W, 1/4 W e 1 W, cerâmica de 5 W, SMD 0603, 0805, 1206 e 2512 |
| Capacitor | Disco, disco azul de alta tensão, poliéster, multicamada amarelo, SMD |
| Capacitor eletrolítico | Redondo de 5 a 16 mm, eletrolítico SMD, tântalo de gota e SMD |
| Indutor e transformador | Bobina, com pernas, toroide, SMD blindado; transformador EI30 de placa |
| Diodo, zener, Schottky | DO-41, DO-35, DO-201, SMA, SMB, SOD-123, MiniMELF, conforme a peça |
| LED | 3, 5, 8 e 10 mm, retangular, SMD 0805, 1206 e 3020 |
| Transistor, SCR, TRIAC | TO-92, TO-126, TO-220 em pé ou deitado, TO-247, TO-3 e os SMD, conforme a peça |
| Regulador | TO-220, TO-92, SOT-223, SOT-89, DPAK, D2PAK |
| Ponte de diodos | KBP, GBU, redonda, DIP |
| Potenciômetro | Os da tabela mais abaixo |
| Botão e chave | 6 mm baixo, alto e SMD, 12 mm com tampa; deslizante, alavanca, DIP |
| Bateria | Moeda CR2032, 1 pilha AAA, 1 bateria 18650, ou um conector |
| Conectores | Barra em pé, deitada ou fêmea, JST, borne comum e pequeno |
| Chips | DIP, DIP com soquete e SMD (o ATmega328P em TQFP-32, o ATmega32 em TQFP-44) |

**Cuidado com a ordem das pernas.** Dois transistores de aparência igual podem ter as pernas trocadas: o 2N3904 é
E-B-C e o BC547 é C-B-E. Por isso a galeria repete a mesma figura com nomes diferentes. Escolha a que cita a
sua peça, e confira no datasheet.

**Por dentro:** cada figura é uma placa pequena com uma peça só, desenhada na hora pelo mesmo programa da vista 3D.
Ao clicar em **Usar esta**, o programa troca os furos da peça e liga cada pino do símbolo ao furo certo
daquele formato. As trilhas antigas ficam onde estavam, por isso o passo 5.

**O que fica de fora:** o display de 7 segmentos (outros tamanhos têm outra ordem de pinos, que não foi
conferida), as portas lógicas ideais (não são um chip de verdade) e os módulos ESP32, o STM32 e o
ATmega2560, que têm um formato só. As peças que você criou usam o formato que você deu.

### Os tipos de potenciômetro

| Na lista | Como é | Quando usar |
|---|---|---|
| Redondo de 16 mm, eixo para cima | O comum, de lata, três terminais a 5 mm | O botão sai pela tampa de cima. É o que vem escolhido |
| Redondo de 16 mm, em pé | O mesmo, com o eixo deitado | O botão sai pela lateral da caixa. A placa automática põe na borda, com o eixo para fora |
| Pequeno de 9 mm (RK09) | Feito para placa, com duas abas que seguram | Pouco espaço |
| Deslizante de 45 mm | O de mesa de som | Volume, equalizador |
| Trimpot 3296, 3386P e RM-065 | Ajuste com chave de fenda | Regular uma vez e não mexer mais |

Nos três terminais do redondo, o do meio (2) é o cursor. No 3D, o corpo mostra o valor:
**B10K** é 10 kΩ linear, e **103** também é 10 kΩ (10 e mais três zeros).

**Por dentro:** cada nome da lista tem os furos (`Footprint.cpp`) e a forma em 3D (`Model3D.cpp`),
desenhada por nós. As distâncias entre furos foram conferidas com a biblioteca do KiCad, menos a
da chave de alavanca, que usa a medida comum do MTS-102. **Meça a sua peça**
antes de mandar fazer, ou imprima o PDF da placa em tamanho real e encoste a peça nos furos:
marcas diferentes mudam um pouco.

**O que ainda não faz:** o eixo no 3D não gira quando você mexe no potenciômetro na simulação, e as
peças que você criou continuam como caixa.

### Fazer em casa

Na aba **Regras**, troque para **Em casa**. As trilhas ficam largas e o cobre fica
só embaixo. O que cruzaria vira um **fio por cima** (jumper), desenhado em
cinza. Depois clique em **Fazer a placa** e exporte o PDF. Imprima em tamanho
real (100 %) e meça a régua: ela tem de dar 50 mm.

### Fazer numa fresa CNC (G-code)

**A ideia.** A fresa risca o cobre em volta de cada trilha e a separa do resto. Depois a
máquina troca de ferramenta, fura e corta a placa da chapa. **G-code** é a lista de
movimentos que a máquina segue. O app escreve para o **GRBL**, o controle das CNC pequenas.

**Como usar:**

1. Na aba **Regras**, escolha **Em casa** e clique em **Fazer a placa**. As trilhas ficam
   largas e longe umas das outras, e a fresa passa entre elas.
2. Clique em **Exportar** e depois em **Para fresar numa CNC (G-code)…**
3. À esquerda, ponha as medidas das suas ferramentas. Em **Brocas que você tem**, escreva
   por exemplo `0,8; 1; 1,3`. O app escolhe a mais próxima para cada furo. Com menos brocas,
   você troca menos.
4. Olhe a prévia. A cor de areia é onde o cobre saiu, o preto atravessa a placa e a linha azul é o
   caminho do passo escolhido na lista. A roda do mouse aproxima.
5. **Apareceu um aviso em vermelho?** A fresa não cabe naquele lugar e as duas ligações ficam em
   curto. Clique no aviso para ver onde é. Use uma ponta mais fina, corte mais raso ou afaste
   as trilhas. O app avisa e deixa salvar.
6. Clique em **Salvar os arquivos…** e escolha onde. Ele cria uma pasta com um arquivo para cada
   ferramenta, na ordem (`1-isolar-baixo.nc`, `2-furar-0.8mm.nc`…), e um `LEIA-ME.txt`
   com os passos.

**Na máquina:**

1. Prenda a chapa bem plana, com uma madeira embaixo e com o cobre para cima. O desenho já sai
   espelhado: não espelhe de novo.
2. Marque **X0 Y0** no canto de baixo, à esquerda, e deixe pelo menos 10 mm de chapa em cada lado.
   Não mude esse ponto até o fim.
3. Marque **Z0** com a ponta encostando no cobre. Refaça isso a cada troca de ferramenta.
4. Rode o primeiro arquivo no ar, com a fresa bem acima da placa, para ver se o caminho cabe.
5. Rode os arquivos na ordem. No fim, corte as **pontes** com alicate e lixe.

**Placa de duas faces.** O primeiro arquivo faz dois furos fora da placa. Ponha um pino em cada
um. Depois de isolar embaixo e furar, vire a chapa da esquerda para a direita e encaixe nos
mesmos pinos. Os furos feitos em casa não têm metal por dentro: passe um fio em cada via e
solde dos dois lados.

**Cuidados.** As velocidades são só um começo: compare com o que diz quem fez a sua fresa. O pó da
placa faz mal, então use máscara, óculos e aspirador.

**O que acontece por dentro.** O app engorda cada trilha com metade da largura da fresa, e a
borda disso é o caminho. A fresa V corta mais largo quando desce mais, e por isso a largura
muda com a **Profundidade**. A segunda volta passa um pouco mais longe e alarga o vão. No corte
do contorno a fresa desce aos poucos e pula as pontes no fundo.

**O que ainda não faz.** Não corrige chapa torta: se um lado estiver mais alto, a fresa não
alcança o cobre no outro. Também não limpa todo o cobre em volta, nem faz as letras. Os
arquivos foram conferidos por um programa que simula a fresa, mas **nenhuma placa foi fresada de verdade
ainda**.

### Plano de terra

Na aba **Regras**, em "Plano de terra", escolha **GND**. O cobre que sobra vira
terra, e cada pino de GND se liga nele por quatro pontes finas, para dar para
soldar.

### Se você mudar o circuito depois

Volte para o esquema, mude e abra a placa de novo. O app avisa o que entrou e o
que saiu. O que já estava no lugar não se mexe.

### O que acontece por dentro

1. Do esquema saem as peças e as ligações, as mesmas que a simulação usa.
2. **Organizar** troca, gira e move peças milhares de vezes, e guarda o que deixa as
   ligações mais curtas.
3. O **autorouter** deixa as trilhas se cruzarem no começo e encarece cada
   cruzamento, até todas acharem um caminho livre.
4. A cada mudança o app confere curtos, distâncias, borda, furos e o que falta
   ligar. São avisos: nada impede de exportar.

Formato, regras e limites: [pcb.md](pcb.md).

## Conectores: barras de pinos, borne, JST, jack e USB-C

### A ideia

Uma placa de verdade precisa de um lugar para entrar energia e para encaixar fios,
módulos e sensores. Esses conectores agora estão na biblioteca: você põe no esquema,
liga como qualquer peça, e eles vão para a placa com os furos certos.

| Na biblioteca (grupo **Conectores**) | Para que serve |
|---|---|
| Barra de pinos macho, simples ou dupla | Encaixar jumper fêmea |
| Barra de pinos fêmea, simples ou dupla | Encaixar jumper macho, ou um módulo como o ESP32 |
| Borne de parafuso | Prender fio de fonte, motor ou relé |
| Conector JST | Bateria e sensores, com encaixe que só entra de um lado |
| Conector de gravação ICSP | Os 6 pinos para gravar um AVR na placa |
| Jack P4 (energia) | Fonte de tomada. **Alimenta a simulação** |
| USB-C (só energia) | Cabo de celular, 5 V. **Alimenta a simulação** |
| Jack P2 (áudio) | Fone de ouvido ou entrada de som, estéreo |

### Como usar: ver funcionando

1. Na tela inicial, abra o exemplo **Placa de alimentação**.
2. Aperte **F5**. O CH1 mostra os 9 V que entram pelo jack e o CH2 mostra os 5 V que
   saem do regulador para a barra e para o borne. O LED acende. Clique em **Parar**.
3. Clique no jack **J1**. À direita, em **Fonte no conector**, escolha **desligada** e
   rode de novo: tudo vai a zero, como ao tirar o plugue. Volte para **ligada**.
4. Aperte **F6** e clique em **Fazer a placa**. O jack e o borne ficam na borda, com a
   boca virada para fora.
5. Aperte **F7** para ver em 3D.

### Como usar: no seu circuito

1. Aperte **A** e procure por "barra", "borne", "jack" ou "usb". Clique no esquema para
   colocar.
2. Com a peça selecionada, escolha o **Número de pinos** (ou **Pinos por fileira**) à direita. Os pinos novos
   entram embaixo, então o que já estava ligado continua ligado.
3. No jack, escolha também a **tensão** da sua fonte. O USB-C é sempre 5 V.
4. Ligue o − do jack (ou o GND do USB-C) no **terra**, como faria com uma bateria.
5. Pino que sobrou pode ficar solto: não gera aviso. Só o + e o − do jack e do USB avisam.
6. Na placa, clique no conector para trocar o encapsulamento. A barra macho, por
   exemplo, pode virar fêmea, JST ou borne sem mexer no esquema.

**Cuidados na placa de verdade:**
- **USB-C:** ponha um resistor de **5,1 kΩ de CC1 para o GND e outro de CC2 para o GND**.
  Sem eles, muitos carregadores não ligam os 5 V. A simulação não confere isso.
- **Jack P4:** o desenho é o do jack comum, com o positivo no meio. Confira na etiqueta
  da fonte. O pino **SW** encosta no − quando não há plugue.
- **Conectores mudam de um fabricante para outro.** Antes de mandar fazer, use **Testar no
  papel…** (com o conector selecionado) e encaixe a sua peça na folha.

### O que acontece por dentro

- Barra, borne, JST, ICSP e P2 são só passagem: não mudam o circuito. Por dentro cada
  pino tem um resistor de 1 TΩ para o terra, fraco demais para fazer diferença, só para
  a simulação conseguir mostrar a tensão de um fio que termina no conector.
- O jack e o USB-C ligados são uma fonte de tensão entre + e −. Desligados, a fonte some.
- No USB-C, cada CC tem 56 kΩ até os 5 V, como um carregador comum. Com o seu resistor de
  5,1 kΩ, aparecem cerca de 0,4 V ali.
- Na placa, cada conector que tem boca guarda para que lado ela aponta. **Organizar**
  gira a peça para fora e encosta na borda, e a borda não passa da boca.
- Se já existe um conector que alimenta, **Fazer a placa** não põe outro borne.

### O que ainda não faz

- USB para dados (só energia), cartão SD, RJ45 e antena.
- O jack P2 não toca som. Ele só leva o sinal para a placa.

---

## Monitor serial: ler, digitar e ver o gráfico

**A ideia.** É o monitor serial da IDE do Arduino, dentro do simulador. Você lê o
que o programa escreve, manda texto para ele enquanto roda e vê os números num
gráfico. Serve para os AVR com serial, os ESP32 e o STM32.

### Como usar: ver funcionando

1. Na tela inicial, abra o exemplo **Monitor serial com o ATmega328P** ou
   **Monitor serial com o ESP32**.
2. Aperte **Rodar (F5)**. A barra de baixo avisa que o programa está escrevendo.
3. Aperte **Ctrl+6**, ou dê dois cliques no chip. O monitor abre embaixo do
   desenho.
4. Clique em **Gráfico**. Aparecem duas curvas, `pot` e `limite`.
5. Gire o potenciômetro no desenho. A curva `pot` acompanha, e o LED acende
   quando ela passa do limite.
6. Digite `200` na linha de baixo e aperte **Enter**. A curva `limite` vai para 200.

### Como usar: no seu programa

- **Ler:** use `Serial.println(...)`, ou `ESP_LOGI` e `printf` no ESP-IDF.
- **Fim de linha:** a lista ao lado de Enviar escolhe o que vai depois do texto.
  `Serial.readStringUntil('\n')` precisa de **Nova linha**.
- **Repetir:** as setas para cima e para baixo trazem o que você já mandou.
- **Dois chips:** aparece uma lista para escolher de qual é o texto.
- **Pausar gráfico** deixa medir com o mouse enquanto o programa continua.

O gráfico entende estas linhas, cada uma terminada com `println` ou `\n`:

| O programa escreve | O gráfico mostra |
|---|---|
| `512` | uma curva, "Valor 1" |
| `512,300` ou `512 300` | duas curvas |
| `pot:512,limite:300` | duas curvas, com esses nomes |
| `Temperatura = 25.3 C` | uma curva, "Temperatura" |
| `LED ligado` | nada: é uma mensagem |

### O que acontece por dentro

1. O que você digita fica guardado até o próximo passo de sincronização (50 µs no
   AVR) e entra na serial do chip, na velocidade que o programa escolheu.
2. O que o programa escreve volta umas 25 vezes por segundo, com a hora de cada
   linha em tempo de simulação. Essa hora é o eixo do gráfico.
3. `instruments/SerialText` tira os códigos de cor do ESP-IDF e acha os números
   da linha. `ui/SerialPanel` é a tela.

### O que ainda não faz

- Não há velocidade (baud) para escolher: ela nunca fica errada, ao contrário da
  placa de verdade.
- No ESP32-C3 e no ESP32-S3, um programa compilado com a serial pela USB escreve
  no monitor, mas não recebe o que você digita. Pela serial comum (UART0),
  recebe. O ESP32 clássico não tem essa diferença.
- O ATtiny85 e o ATtiny84 não têm serial, então o monitor deles fica vazio.
- No modo SPICE dá para ler, e não para digitar.
- O log guarda só o fim do que o programa escreveu numa simulação longa.

## Programa que recarrega sozinho e memória que fica

**A ideia.** São duas coisas que a bancada tem e o simulador não tinha. Você
compila de novo e o chip já roda a versão nova. E o que o programa grava na
EEPROM, ou com `Preferences` no ESP32, continua lá depois de Parar e Rodar.

### Como usar: recarregar o programa

1. No chip do seu circuito, escolha em **Programa...** o arquivo que a sua IDE gera.
2. Aperte **Rodar (F5)** e deixe rodando.
3. Mude o código na IDE e compile.
4. Em cerca de 1 segundo a simulação recomeça com o programa novo. A barra de
   baixo diz de qual chip. Potenciômetros e chaves ficam onde você deixou.

Se a compilação der erro, o programa antigo continua rodando. Com a simulação
parada nada começa sozinho: o próximo Rodar já lê o arquivo novo.

A IDE do Arduino só atualiza o arquivo que você escolheu quando você usa
**Sketch → Exportar binário compilado**. A Espressif-IDE atualiza o
`build/<projeto>.bin` a cada compilação.

### Como usar: memória que fica

1. Na tela inicial, abra o exemplo **LED que lembra (EEPROM)**.
2. Aperte **Rodar** e clique no botão do desenho. O LED acende.
3. Aperte **Parar** e **Rodar** de novo. O LED já começa aceso.
4. Com a simulação parada, clique no chip. À direita aparece "O programa gravou
   dados no chip". O botão **Apagar dados** deixa a memória como a de um chip novo.

No ESP32, o exemplo **ESP32 que conta as vezes que ligou** pisca uma vez a mais
a cada Rodar e escreve a conta no Monitor serial (Ctrl+6).

**Para levar os dados junto, salve o projeto.** Eles vão no arquivo `.simc`. Se o
programa gravou algo depois do último salvar, o app pergunta ao fechar.

| Chip | O que fica guardado |
|---|---|
| AVR | a EEPROM inteira |
| ESP32, C3 e S3 | `Preferences`, `EEPROM` e arquivos (SPIFFS, LittleFS, FATFS) |
| STM32 | páginas da flash depois do programa |

### O que acontece por dentro

1. Durante a simulação, `ui/ProgramWatch` olha a data e o tamanho do arquivo a
   cada 0,4 s. Ele espera o arquivo ficar igual duas vezes seguidas, porque o
   compilador escreve aos pedaços, e então recomeça a simulação.
2. Quando a simulação termina, `McuCoSim::memories()` pega de cada chip o que
   ficou gravado. O circuito guarda isso por peça (`EditorDocument`), fora do
   desenho. Por isso **desfazer** não muda a memória e a **cópia** de um chip
   nasce vazia.
3. No próximo Rodar, o chip recebe o programa do arquivo e, por cima, a memória
   guardada.

### O que ainda não faz

- Se você salvar durante a simulação, o arquivo leva a memória do último Parar,
  não a do instante.
- Trocar o programa não apaga os dados, como na placa. Se o programa novo
  estranhar o que achou, use **Apagar dados**.
- Recarregar sozinho vale no modo interativo. O modo SPICE lê o arquivo a cada
  Rodar.
- O programa que um ESP32 recebe por OTA não é guardado.
- O ESP32 precisa do simulador novo: rode `make esp32` outra vez. Com o antigo o
  app avisa.

---

## Comunicação entre dois chips (AVR)

**A ideia.** Dois microcontroladores no mesmo desenho conversam pelos fios,
como na bancada. Se um fio sai do lugar, a conversa para.

### Como usar: serial (TX e RX)

1. Na tela inicial, abra o exemplo **Dois ATmega328P conversando**.
2. Aperte **Rodar (F5)**. Os dois LEDs acendem.
3. Pare o mouse no potenciômetro do U1 e gire a roda. O LED do U2 muda de brilho.
4. Aperte **Ctrl+6** para abrir o Monitor serial e escolha **U1** ou **U2** no
   alto dele. O U1 escreve `pot:512` e o U2 responde `brilho:50%`.
5. Aperte **Parar**, apague o fio TX2 e rode de novo. O LED do U1 fica apagado,
   porque a resposta não chega mais.

No seu circuito:

- Ligue o **TX de um no RX do outro** (no ATmega328P, PD1 com PD0), nos dois
  sentidos se os dois falam. TX com TX não funciona, como na placa.
- Ligue o **GND** dos dois no mesmo ponto.
- Use a **mesma velocidade** nos dois programas. Com velocidades diferentes
  chegam letras trocadas, como no chip de verdade.
- Um resistor de até 22 kΩ no meio do fio não atrapalha.

Cada chip carrega o próprio programa: clique nele e use **Programa...** à direita.

### Como usar: I²C (SDA e SCL)

1. Na tela inicial, abra **Dois ATmega328P no mesmo I²C** e aperte **Rodar (F5)**.
2. Pare o mouse no potenciômetro e gire a roda: o LED do U2 muda de brilho.
3. Clique no botão S1, que está no U2: o LED do U1 acende.
4. Aperte **Parar**, apague os resistores R1 e R2 e rode de novo. A conversa para,
   porque o I²C precisa dos dois resistores para o 5 V (pull-up).

No seu circuito:

- Ligue **SDA com SDA e SCL com SCL** (no ATmega328P, PC4 e PC5). Aqui os fios
  não se cruzam, ao contrário da serial.
- Ponha um resistor de 4,7 kΩ de cada fio para o 5 V. Se houver um módulo I²C no
  mesmo fio, ele já traz os resistores.
- Um chip é o mestre (chama) e o outro é o escravo (responde num endereço). Com o
  Arduino: `Wire.begin()` no mestre e `Wire.begin(0x10)` no escravo.

### Como usar: SPI (MOSI, MISO, SCK e SS)

1. Abra **Dois ATmega328P no SPI** e aperte **Rodar (F5)**.
2. Gire a roda no potenciômetro: o LED do U2 muda de brilho.
3. Clique no botão S1, do U2: o LED do U1 acende.

No seu circuito, ligue cada fio com o de mesmo nome: MOSI com MOSI (PB3), MISO com
MISO (PB4), SCK com SCK (PB5). O SS (PB2) do escravo vai em qualquer saída do
mestre. No escravo, o programa precisa pôr o MISO como saída
(`pinMode(MISO, OUTPUT)`), senão a resposta não sai, como na placa.

### Como usar: mais de dois chips

- **Serial, um fala e vários ouvem:** o TX de um vai no RX de todos os outros.
- **Serial em anel:** o TX de cada um vai no RX do próximo, e cada um repassa.
- **I²C:** todos nos mesmos dois fios, cada escravo com o seu endereço.
- **SPI:** todos nos mesmos MOSI, MISO e SCK, e um fio de SS para cada escravo.

Não ligue dois TX no mesmo fio: um atrapalha o outro, como na bancada. Testei com
até seis ATmega328P. Com mais de quatro, a simulação pode ficar mais lenta que o
relógio, conforme o computador.

### O que acontece por dentro

1. O circuito analógico anda em passos de 50 µs, e um bit de serial pode durar
   menos de 1 µs. Pela tensão do circuito, os bits rápidos se perderiam.
2. Por isso o simulador descobre quais pinos de chips diferentes estão no mesmo
   fio (`McuCoSim::connectLinks`) e faz os dois chips andarem lado a lado, em
   fatias de 2 µs. Cada subida ou descida do pino vai direto de um para o outro,
   com o instante exato e um atraso fixo de 2 µs.
3. O circuito continua recebendo a tensão do fio, para o osciloscópio e os LEDs.
4. Dentro do AVR, a USART que recebe espera o fio descer (o bit de início) e olha
   o nível no meio de cada bit, na velocidade que o programa escolheu. Erro de
   parada (FE), de paridade (UPE) e byte perdido (DOR) aparecem nos registradores.
5. O teclado do Monitor serial continua entregando os bytes prontos ao chip.
6. No I²C, os dois chips passam os bytes de um TWI para o outro no tempo que eles
   levariam no fio. O escravo passa pelos mesmos estados do datasheet, chama a
   interrupção dele e, se demora, segura o mestre esperando.
7. No SPI um byte vai enquanto outro volta. O simulador para o mestre no começo do
   byte, põe o escravo no mesmo instante, pega a resposta que ele já tinha pronta e
   entrega o byte no fim.

### O que ainda não faz

- Vale entre AVR e ESP32 (veja "Comunicações no ESP32"). O STM32 ainda não lê o
  fio do RX.
- Se o sinal passa por uma porta lógica, um transistor ou um conversor de nível,
  ele vai pela tensão do circuito. Medido assim: 19200 bits por segundo chegam
  certos, 38400 não.
- No I²C, os bits não aparecem no osciloscópio. Dois mestres que começam no mesmo
  instante, o ATtiny como escravo e um mestre feito por programa ("software I²C")
  falando com outro AVR ainda não funcionam.
- No SPI, a resposta do escravo não aparece como onda no fio MISO.

## Módulos I²C: BMP280, MPU6050, BH1750, DS3231 e 24C32

**A ideia.** São as plaquinhas de quatro fios (VCC, GND, SCL, SDA). O programa é o
mesmo da placa de verdade, inclusive com as bibliotecas do Arduino.

### Como usar

| Exemplo na tela inicial | O que fazer |
|---|---|
| **Relógio e estação do tempo** | o LCD mostra a hora do computador; arraste a temperatura e a pressão no BMP280 |
| **Nível de bolha com MPU6050** | arraste X e Y no sensor: a bolha anda no OLED, e o Ctrl+6 mostra os ângulos |

No seu circuito:

1. Abra a **Biblioteca (A)**. Os sensores e o relógio ficam em **Sensores**, e a
   memória 24C32 fica em **Memória**.
2. Ligue VCC em 5 V, GND no terra, **SDA no PC4 (A4)** e **SCL no PC5 (A5)**. Não
   precisa de resistor: o módulo já traz.
3. Vários módulos podem usar os mesmos dois fios, cada um com o seu endereço. Clique
   no módulo para ver ou mudar o endereço nas propriedades.
4. Rode e arraste o valor no desenho do sensor. A roda do mouse também serve.

Se o endereço estiver errado, SDA e SCL trocados, ou faltar energia, a simulação
roda e o app diz o que está errado.

### O que acontece por dentro

1. O simulador do chip entrega cada byte do I²C ao módulo na hora em que ele passaria
   pelo fio (`BusModule`).
2. O módulo guarda registradores iguais aos do datasheet. O BMP280, por exemplo, faz
   a conta ao contrário: parte da temperatura que você arrastou e calcula o número
   bruto que o sensor real daria. O programa faz a conta dele e volta ao valor.
3. O relógio parte da hora do computador e anda com o tempo da simulação. A 24C32 e
   o acerto do relógio ficam guardados no projeto quando você salva.

### O que ainda não faz

- No ESP32 estes módulos pedem o simulador novo (`make esp32`), e o app avisa.
- MPU6050 sem DMP, FIFO e pino INT; DS3231 sem os pinos SQW e 32K.

Mais detalhes em [modulos.md](modulos.md).

## Cartão SD

**A ideia.** O programa grava arquivos num cartão, e você abre os arquivos no
computador depois. Também dá para pôr um arquivo seu para o programa ler.

### Como usar: ver funcionando

1. Abra o exemplo **Registrador no cartão SD** e aperte **Rodar (F5)**. O LED pisca
   a cada linha gravada. Se ele ficar aceso direto, o cartão falhou.
2. Mexa no potenciômetro por alguns segundos e aperte **Parar**.
3. Clique no cartão. À direita aparece **DADOS.CSV**.
4. Clique em **Ver** para ler ali mesmo, ou em **Salvar como…** para abrir na
   planilha. As colunas são o tempo em segundos e a tensão.
5. Rode de novo: o programa continua no fim do mesmo arquivo.

### Como usar: no seu circuito

1. Na **Biblioteca (A)**, em **Memória**, pegue o **Cartão SD**.
2. Ligue VCC em 5 V, GND no terra, **MOSI no PB3 (D11)**, **MISO no PB4 (D12)**,
   **SCK no PB5 (D13)** e **CS no PB2 (D10)**, ou em outra saída.
3. No Arduino, use a biblioteca **SD** com `SD.begin(10)`.
4. Para pôr um arquivo no cartão, clique em **Pôr arquivo…**. O nome fica com até
   8 letras e 3 de extensão, em maiúsculas, que é o que a biblioteca SD lê.
5. **Formatar o cartão** apaga tudo. Salve o projeto para guardar os arquivos.

### O que acontece por dentro

1. O cartão recebe os mesmos comandos de um de verdade e responde byte a byte
   (`SdCard`), com tempo para começar, achar um bloco e gravar.
2. Dentro dele há 64 MB em blocos de 512 bytes, com uma partição FAT16
   (`CardDisk`). Só os blocos que mudaram ocupam memória e vão para o projeto.
3. As propriedades leem o mesmo FAT16 para mostrar os arquivos.

### O que ainda não faz

- Funciona nos AVR que têm SPI, como o ATmega328P. No ESP32, no STM32 e nos ATtiny
  ainda não, e o app avisa.
- Os arquivos aparecem na tela só depois de **Parar**.

## Módulos: teclado 4x4, HC-SR04 e DHT11

**A ideia.** São as peças que mais aparecem nos projetos com Arduino e ESP32. O
programa é o mesmo que você usaria na placa de verdade, e os valores mudam com o
mouse enquanto ele roda.

### Como usar: ver funcionando

| Exemplo na tela inicial | O que fazer |
|---|---|
| **Sensor de distância HC-SR04** | arraste a bolinha do sensor para a esquerda: abaixo de 10 cm o LED acende |
| **Termômetro com DHT11 e LCD** | arraste a temperatura e a umidade: o LCD acompanha em cerca de 1 segundo |
| **Teclado 4x4 com senha** | aperte 1, 2, 3, 4 e #, segurando um instante cada tecla: o LED acende |
| **ESP32 com HC-SR04 e DHT11** | aperte Ctrl+6 e veja os três números; no gráfico, arraste os valores |

Em todos, abra o exemplo e aperte **Rodar (F5)**. Os programas estão em
`atmega328p/exemplos` (`distancia.c`, `dht11-lcd.c`, `teclado-senha.c`) e em
`placa-esp32/exemplos` (`sensores.ino`).

### Como usar: no seu circuito

1. Abra a **Biblioteca (A)**. O teclado fica em **Chaves** e os sensores ficam em
   **Sensores**.
2. **HC-SR04:** VCC em 5 V, GND no terra, TRIG e ECHO em dois pinos do chip. No
   ESP32, ponha dois resistores no ECHO: 1 kΩ do ECHO até o pino e 2 kΩ do pino
   até o GND.
3. **DHT11:** VCC em 5 V (no ESP32, 3,3 V), GND no terra e DATA direto num pino.
   Não precisa de resistor.
4. **Teclado:** os oito fios direto em oito pinos do chip.
5. Escolha o seu programa no chip e aperte **Rodar (F5)**.
6. Arraste o valor no desenho do sensor, ou gire a roda do mouse em cima dele
   para mudar de 1 em 1. No teclado, segure a tecla com o mouse.

**Se você usa o ESP32 com o teclado, rode `make esp32` mais uma vez.** O simulador
do ESP32 mudou por causa dele, e o app avisa quando falta fazer isso.

### O que acontece por dentro

1. O HC-SR04 espera o pulso do TRIG e deixa o ECHO em 1 por 58 µs para cada
   centímetro. O programa mede esse tempo.
2. O DHT11 espera o programa puxar o fio por 18 ms e responde com 40 bits, em
   pulsos curtos (0) e compridos (1).
3. O teclado é só um conjunto de contatos entre linhas e colunas.
4. O chip e o circuito conversam a cada 50 µs, pouco para esses pulsos. Por isso o
   chip agora roda o passo em pedaços quando um sinal muda no meio dele. A largura
   de qualquer pulso que chega num pino ficou certa, não só a dos sensores.

Os tempos e a origem de cada número estão em [modulos.md](modulos.md).

### O que ainda não faz

- Aperta uma tecla de cada vez, e o contato não treme como o real.
- O DATA do DHT11, o TRIG e os fios do teclado têm de ir direto no chip, sem
  resistor em série.
- No modo SPICE os sensores respondem, mas o valor não muda durante a simulação.

## Peças em SPI: telas coloridas e matriz de LED

**A ideia.** SPI é a ligação rápida que as telas coloridas e os letreiros de LED
usam. Agora elas funcionam com os AVR, o STM32, o ESP32, o ESP32-C3 e o
ESP32-S3, com o mesmo programa da placa de verdade.

### Como usar: ver funcionando

| Exemplo na tela inicial | O que aparece |
|---|---|
| **Letreiro com matriz de LED** | "PiscaLab" e um coração correndo em 32x8 LEDs |
| **Tela colorida com o ATmega328P** | uma bola quicando sobre faixas de cor |
| **ESP32 com tela colorida** | gire o potenciômetro: a barra e o número acompanham |

Abra o exemplo e aperte **Rodar (F5)**. Os programas são `matriz-texto.c` e
`tft-bola.c` em `atmega328p/exemplos`, e `tft-medidor.ino` em
`placa-esp32/exemplos`.

**Antes de usar com o ESP32, rode `make esp32` mais uma vez.** O simulador dele
mudou, e o app avisa quando falta fazer isso.

### Como usar: no seu circuito

1. Abra a **Biblioteca (A)**, categoria **Displays**, e escolha a tela com o mesmo
   controlador da sua: ILI9341, ST7735, ST7789 ou MAX7219.
2. Ligue a alimentação: **3,3 V** nas telas coloridas e **5 V** na matriz.
3. Ligue o clock e os dados nos pinos de SPI do chip. No ATmega328P são PB5 e
   PB3; no ESP32, 18 e 23. A tabela dos outros está em
   [displays.md](displays.md), seção "Peças em SPI".
4. Ligue CS, DC (ou A0) e RST nos pinos que o seu programa usa.
5. Ligue o pino **LED** da tela no 3,3 V: é a luz de fundo.
6. Escolha o seu programa no chip e aperte **Rodar (F5)**.

Clique na matriz para escolher a cor dos LEDs no painel Propriedades.

### Se não aparecer nada

| O que você vê | O que olhar |
|---|---|
| Tela toda preta | falta tensão no pino LED (luz de fundo) |
| Tela toda branca | o programa não chegou à tela: CS, DC, RST, clock ou dados no pino errado |
| Pontos coloridos ao acaso | o programa ligou a tela, mas ainda não desenhou |
| Aviso de 5 V nos sinais | o chip está em 5 V e a tela é de 3,3 V |
| Vermelho e azul trocados | o programa foi feito para outro controlador ou outra versão da tela |

### O que acontece por dentro

1. O app vê quais pinos do chip estão no mesmo fio que os pinos da tela.
2. Nos AVR e no STM32, cada bit mexe nos pinos de verdade, e a tela lê um bit a
   cada subida do clock. Nos ESP32, o QEMU junta os bits de cada envio e os
   entrega de uma vez, depois do tempo que o clock levaria.
3. A tela faz o que o controlador faz: guarda a janela, recebe os pontos e
   mostra a memória dela. A luz de fundo vem da tensão do circuito.
4. O desenho é refeito umas 25 vezes por segundo.

### O que ainda não faz

- Nada é lido por SPI: cartão SD, tela de toque e leitor RFID ficam para depois.
- O osciloscópio não mostra os bits do SPI.
- Um conversor de nível entre o chip e a tela não funciona; um divisor com dois
  resistores funciona.
- A velocidade máxima e o modo do SPI não são conferidos.

## Simulação sem limite de tempo

**A ideia.** Antes, a simulação com microcontrolador parava sozinha em 60
segundos, porque guardava todas as tensões desde o começo. Agora ela roda até
você apertar **Parar**. O app guarda só o trecho mais recente e joga fora o antigo.

### Como usar

1. Aperte **Rodar (F5)** e deixe rodando o tempo que quiser. Em cima aparece o
   tempo, como `t = 2 min 05 s`.
2. Aperte **Parar** logo depois do que você quer ver.
3. O gráfico mostra o último minuto. Em cima aparece, por exemplo,
   `t = 2 min 05 s · gráfico: últimos 1 min 00 s`.

Num circuito só digital, no modo Preciso, o trecho é de uma hora.

### O que acontece por dentro

1. A cada ponto calculado, o app anota as tensões num bloco de memória.
2. Quando um bloco fica mais velho que um minuto, ele é usado de novo para os
   pontos novos. Por isso a memória para de crescer.
3. O programa do chip, os LEDs, os displays e o Monitor serial não dependem desse
   trecho: eles continuam desde o começo.
4. Se o computador engasga, a simulação segue de onde estava, sem correr para
   alcançar o relógio.

### O que ainda não faz

- O começo de uma simulação longa não fica no gráfico. Para ver o começo, aperte
  Parar antes de um minuto ou use o modo SPICE, que guarda tudo.
- Com um sinal muito rápido, o trecho guardado pode ser menor que um minuto.
- Depois de 24 horas de simulação ela termina, com um aviso.
- No Mint 21 (ngspice 36), um circuito com chip e portas lógicas juntos ainda
  pode terminar sozinho.

## Folha do esquema para imprimir

**A ideia.** O esquema pode ficar dentro de uma página, com moldura e legenda, como
no EasyEDA. O que você vê na tela é o que sai no papel.

### Como usar

1. Abra o circuito e escolha **Arquivo → Folha do esquema…**. Num projeto novo, dá
   para marcar **Desenhar numa folha para imprimir** já na tela **Novo projeto**.
2. Escolha o **papel** (A4, A3, A2, A1 ou A0) e a **posição** (deitada ou em pé). O
   app já sugere o menor papel em que o desenho cabe.
3. Preencha **título**, **empresa**, **desenhado por**, **data**, **número** e
   **revisão**. Em **Logo**, clique em **Escolher…** e pegue um PNG ou JPG. A
   prévia ao lado muda na hora.
4. Clique em **Usar esta folha**. Para mudar depois, dê **dois cliques na legenda**.
5. Para imprimir, aperte **Ctrl+P** (**Arquivo → Exportar esquema em PDF…**), escolha
   o papel e se sai **colorido** ou em **preto e branco**, e salve.
6. Na impressora, escolha o mesmo papel e o tamanho real (100 %).

Se uma peça ficar fora da moldura ou em cima da legenda, um aviso laranja acima da
página diz qual é. Ele não impede nada: mova a peça, ou escolha um papel maior ou o
**Desenho** pequeno.

### O que acontece por dentro

1. A página fica presa à grade. Cada passo da grade vale 1,5, 2 ou 2,5 mm de papel,
   conforme o tamanho do desenho escolhido.
2. A folha é guardada no arquivo do circuito, com o logo dentro. Ela não entra na
   simulação, e pôr, mudar ou tirar a folha são passos que o **Ctrl+Z** desfaz.
3. O PDF é feito de linhas e letras, não de uma foto. Por isso fica nítido até no A0.
4. Os papéis da série A têm todos a mesma forma. Se você exportar uma folha A4 em
   papel A1, a página inteira é ampliada, com moldura e legenda.
5. Empresa, logo e autor ficam lembrados neste computador para o próximo circuito.

### O que ainda não faz

- O modelo da legenda é fixo: dá para mudar os textos e o logo, não o desenho dela.
- As pontas de prova, os avisos e os resultados da simulação não saem no PDF.
- O app grava o PDF; quem manda para a impressora é o leitor de PDF.

## Retângulos e textos no esquema

**A ideia.** Você cerca cada parte do circuito com um retângulo ("Alimentação",
"Display") e escreve explicações em qualquer lugar. É só desenho: não liga nada e não
muda a simulação.

### Como usar

1. **Retângulo:** aperte **Q** (ou o botão do quadrado tracejado) e arraste de um
   canto ao outro. O tamanho aparece ao lado do mouse enquanto você arrasta.
2. **Texto:** aperte **T**, clique no lugar e escreva. Enter faz outra linha.
3. **Mover:** arraste o texto. O retângulo se arrasta pela borda ou pelo título;
   depois de selecionado, também por dentro.
4. **Mudar o tamanho do retângulo:** selecione e puxe um dos oito quadradinhos, ou
   digite **Largura** e **Altura** no painel da direita. Com a folha ligada, o painel
   também mostra a medida em milímetros no papel.
5. **Aparência:** no painel da direita ficam a cor, a linha (cheia, tracejada ou
   pontilhada), a espessura, o fundo colorido, o tamanho da letra e o negrito.
6. **Mudar o que está escrito:** dê dois cliques no texto ou na borda do retângulo.
7. Copiar, colar, girar (R), apagar (Del) e desfazer (Ctrl+Z) funcionam como nas peças.

### O que acontece por dentro

1. Os retângulos e textos ficam numa lista separada das peças e dos fios. O programa
   que monta as ligações para a simulação nem olha para essa lista.
2. Eles são pintados primeiro, e o circuito por cima. Por isso um clique dentro do
   retângulo continua pegando a peça que está ali.
3. Colocar ou mudar um deles não apaga os resultados da última simulação, porque o
   circuito continua o mesmo.
4. A posição e o tamanho seguem a grade, sem grudar em pinos nem em fios.
5. Eles saem no PDF e contam no aviso de desenho fora da moldura.

### O que ainda não faz

- Durante a simulação não dá para desenhar: aperte **Parar** antes.
- Mover o retângulo não leva junto as peças de dentro. Para mover tudo, selecione tudo
  com a caixa de seleção.
- Não há linha, seta nem círculo.

## Várias folhas no mesmo projeto

**A ideia.** Um projeto pode ter quantas folhas você quiser, como páginas de um
caderno. Cada uma começa separada. Quando duas fazem parte do mesmo circuito, você
liga uma na outra e elas passam a funcionar como uma só.

### Como usar

1. As folhas são as **abas embaixo do desenho**. Clique no **+** para criar outra. Ela
   vem com o mesmo papel, empresa e logo da folha em que você estava.
2. **Ligar:** clique em **Ligar folhas**, no canto direito embaixo, e marque a folha
   que faz parte do mesmo circuito. A aba dela ganha uma corrente. Desmarque para
   separar.
3. Nas folhas ligadas, ponha um **rótulo (L) com o mesmo nome** em cada ponta que
   passa de uma folha para a outra, por exemplo "SDA" nas duas.
4. Dê **dois cliques na aba** para abrir as **propriedades da folha**: nome, com quais
   ela está ligada, papel e legenda.
5. Com o **botão direito na aba** você renomeia, muda a ordem ou apaga a folha.
6. Para levar um pedaço do circuito a outra folha, copie (Ctrl+C), troque de aba e
   cole (Ctrl+V).
7. **Rodar (F5)** simula a folha que está na frente e as ligadas a ela.
8. **Ctrl+P** exporta todas as folhas num PDF só, numeradas 1/3, 2/3, 3/3, cada uma no
   papel dela. Também dá para exportar só a folha aberta.

### O que acontece por dentro

1. Todas as folhas ficam no mesmo desenho, lado a lado e muito longe umas das outras.
   A aba só leva a tela até a área daquela folha.
2. O fio liga o que ele toca, então nunca passa de uma folha para outra. Quem junta as
   folhas é o rótulo, e só quando elas estão ligadas. Em folhas separadas, dois
   rótulos "SDA" são dois nós diferentes.
3. Ligar é em grupo: se a 1 está ligada na 2 e a 2 na 3, as três são um circuito só.
4. Ao rodar, o app monta o circuito só com as folhas do grupo. Durante a simulação
   dá para trocar de aba e olhar as outras.
5. Os nomes das peças não se repetem no projeto: se a folha 1 tem R1, a 2 começa no R2.
6. Criar, ligar, renomear e apagar são passos que o **Ctrl+Z** desfaz. Ele leva você
   para a folha onde a mudança aconteceu.

### O que ainda não faz

- A placa (PCB) é uma só e recebe as peças de todas as folhas, mesmo as separadas. Lá,
  o terra e as alimentações de mesma tensão são os mesmos para todas.
- Durante a simulação não dá para criar, ligar nem apagar folhas.
- Folhas vazias e sem moldura não saem no PDF.

## Cristal e oscilador interno nos AVR

Um AVR de verdade pode tirar o clock de vários lugares, e quem escolhe são os
**fuses**, gravados junto com o programa. Agora o simulador faz igual.

### Como usar

1. Clique no chip. Em **Propriedades**, abra **Fonte do clock** e escolha:
   - **Ideal**: o chip roda no valor do campo Clock, sem cristal. É como sempre foi, e
     os circuitos que você já tem continuam assim.
   - **Oscilador interno**: não precisa de nenhuma peça. No ATmega328P, os pinos 9 e
     10 viram PB6 e PB7, pinos comuns.
   - **Cristal**: para um teste rápido, não precisa ligar nada, e vale o campo **Clock**.
     Se você ligar a peça Cristal, vale a frequência dela.
   - **Sinal externo**: um gerador de onda quadrada no pino XTAL1. Sem nada ligado, vale
     o campo Clock.
2. Se quiser o cristal no desenho (para a placa, por exemplo), pegue a peça **Cristal** na Biblioteca (A), em Passivos. Ligue uma
   perna em XTAL1 e a outra em XTAL2, e um capacitor de 22 pF de cada perna até o GND.
   Clique nela para mudar a frequência (`16M`, `12M`, `32,768k`).
3. **Dividir por 8 (CKDIV8)** vem ligado no chip novo: por isso um ATmega328P saído da
   caixa roda a 1 MHz, e não a 8.
4. **Fuse baixo (lfuse)** é o mesmo número que você grava no chip real. Dá para digitar
   um que você já conhece: 0xFF (cristal), 0xE2 (interno, 8 MHz), 0x62 (de fábrica).

### Pelo código

- **Divisor:** `clock_prescale_set(clock_div_8);` (de `<avr/power.h>`) ou as duas
  escritas em `CLKPR` mudam a velocidade com o programa rodando.
- **Fuses no código:** com `FUSES = { .low = 0xFF, .high = HFUSE_DEFAULT, .extended = EFUSE_DEFAULT };`
  e o programa carregado como **.elf**, o app lê os fuses dele, e eles valem mais que o
  painel. O `.hex` não leva os fuses.
- **F_CPU** não muda o clock: só diz ao compilador qual ele é. Se o programa foi feito
  para 16 MHz e o chip roda a 1 MHz, tudo sai 16 vezes mais lento, e a serial sai
  embaralhada. No simulador acontece o mesmo.

### Um exemplo pronto

Na tela inicial, abra **ATmega328P com cristal** e clique em **Rodar (F5)**. O LED pisca
duas vezes por segundo. Cada clique no botão divide o clock (2, 4, 8 e volta), e o LED
fica mais lento. Troque o cristal por um de 8 MHz e ele pisca na metade da velocidade.

### Os avisos

Nenhum impede de rodar o circuito. O chip só fica parado quando o real também ficaria:

| Situação | O chip | Aviso |
|---|---|---|
| Sem a peça Cristal, ou sem sinal em XTAL1 | roda no campo Clock | nenhum |
| Cristal ligado em um pino só | não roda | liga os dois pinos ou apaga o cristal |
| Cristal de 32 kHz onde se pede um de MHz, ou o contrário | não roda | diz qual ele pede |
| Cristal fora da faixa dos fuses | roda | o real pode não ligar |
| Cristal sem os capacitores, ou fora de 12 a 22 pF | roda | o real pode não ligar |
| Clock acima do máximo do chip | roda | o real pode falhar |

### O que acontece por dentro

1. Ao rodar, o app lê o fuse baixo e procura o que está ligado em XTAL1 e XTAL2.
2. A frequência do cristal vira a velocidade do processador. A onda do cristal em si
   **não é desenhada**: o ngspice teria de seguir milhões de ciclos por segundo. No
   osciloscópio, XTAL1 e XTAL2 ficam parados.
3. Pelo mesmo motivo, um gerador rápido (acima de 10 kHz) ligado só em XTAL1 fica parado
   no desenho, e o chip roda na frequência dele.
4. Quando o programa muda o divisor, o app refaz a conta de ciclos por segundo na hora. O
   tempo do circuito continua certo.

### O que ainda não faz

- O erro do oscilador interno (até 10% no real) e o ajuste dele (OSCCAL).
- O tempo de partida do cristal, a saída de clock (CKOUT) e o oscilador com resistor e
  capacitor dos ATmega8, 16 e 32.
- Conferir os outros fuses (alto e estendido), como o CKOPT.
- ESP32 e STM32: neles o cristal continua embutido.

## Comunicações no ESP32

**A ideia.** O ESP32, o ESP32-C3 e o ESP32-S3 agora conversam pelos fios como os AVR:
os sensores respondem, o cartão SD grava, e um chip fala com o outro.

**Antes de usar:** feche o PiscaLab e rode `make esp32` na pasta do código. A parte
que roda o ESP32 mudou, e com a antiga o app avisa que falta esse passo.

### Os exemplos prontos

**Dois ESP32 conversando**

1. Abra o exemplo na tela inicial e aperte **Rodar (F5)**.
2. Clique no botão S1: o LED da outra placa acende. O S2 faz o contrário.
3. Aperte **Ctrl+6** para ver o que chega em cada placa.

**ESP32 com BMP280 e cartão SD**

1. Abra, aperte **Rodar (F5)** e arraste a temperatura do sensor.
2. Depois de alguns segundos aperte **Parar** e clique no cartão.
3. Em Propriedades, o arquivo `DADOS.CSV` tem uma linha por segundo.

### No seu circuito

| Fio | ESP32 (o normal) | Como ligar |
|---|---|---|
| Serial | `Serial2`: RX no 16, TX no 17 | TX de um no RX do outro, e o mesmo GND |
| I²C | SDA no 21, SCL no 22 | mesmo nome com mesmo nome; o módulo já traz os resistores |
| SPI | SCK 18, MISO 19, MOSI 23, CS 5 | mesmo nome com mesmo nome |

No ESP32 quase todo pino serve: vale o que o seu programa escolher em
`Serial2.begin(...)`, `Wire.begin(SDA, SCL)` e `SPI.begin(...)`.

O ESP32 trabalha em 3,3 V. O TX de um Arduino sai com 5 V: na placa, use dois
resistores (1 kΩ e 2 kΩ) para baixar a tensão. O app avisa, mas roda.

### O que acontece por dentro

1. O QEMU roda o ESP32 em passos de 50 µs, sem parar no meio.
2. **Serial:** cada byte que sai leva o tempo real no pino TX, bit por bit. As
   bordas vão ao outro chip com a distância exata entre elas, um passo depois. O
   outro mede os bits como na placa, então velocidade errada dá letra trocada.
3. **I²C:** quando o programa chama um endereço, o QEMU para e pergunta ao app quem
   responde. O módulo ou o AVR responde, e o ESP32 continua do mesmo instante. Se
   ninguém responde, o programa recebe erro.
4. **SPI:** igual, com um byte indo enquanto outro volta. O cartão recebe blocos
   inteiros, e por isso continua rápido.
5. Um pino solto com `INPUT_PULLUP` agora lê 1, como na placa.

### O que ainda não faz

- O ESP32 é sempre o mestre no I²C e no SPI. Um AVR pode ser o escravo dele, mas
  o contrário não. Dois ESP32 conversam só pela serial.
- I²C feito por programa ("software I²C") não funciona no ESP32.
- O toque das telas TFT e o cartão SD no STM32.
