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
| Chaves (novo) | joystick de 2 eixos com botão |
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
   vai ficar no circuito, e o texto que aparece nele.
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
4. **PCB:** fica para depois (o campo do footprint já existe no formato).
5. **Verificar:** a lista ✓/! (todos os pinos têm nome, nenhum pino do chip
   ligado em dois lugares, o app reconhece o chip, a alimentação chega,
   o modelo tem um pino para cada nó, PCB não definido). **Nada bloqueia**:
   o componente é seu. **Rodar o teste do D13** carrega o programa que
   pisca, liga 5 V no pino de VCC (ou 9 V no VIN com regulador) e confere
   se o pino do PB5 alterna. Para um `.subckt`, o teste liga cada pino num
   resistor e confere se simula.
6. Embaixo: **Salvar em** (a Minha biblioteca ou outra sua), **Exportar
   pacote (.zip)** e **Salvar componente**. Depois de salvo, ele aparece na
   lista de componentes (tecla A).

Lembrete da especificação: "Arduino" é marca registrada, então a biblioteca
da comunidade **não** traz a Uno. Você monta a sua, como acima.

### Por dentro

- **Peça em caixa** (`BoxPart`, núcleo sem Qt): uma lista de pinos (nome,
  função, onde liga, lado) e o comportamento. O símbolo é calculado: pinos
  de 2 em 2 unidades de grade nos lados, de 4 em 4 em cima e embaixo, a
  caixa larga o bastante para o título.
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
- **Testes:** `test_phase8` (núcleos do simavr, layout da caixa,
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
6. **Rodar.** O que o programa manda com `Serial.println` aparece no log.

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
aparece no log, sem digitar de volta. O que o programa grava na flash some
quando você para. Um `loop()` sem nenhuma pausa anda mais devagar que o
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
