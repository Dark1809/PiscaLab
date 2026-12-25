# Componentes digitais

Na janela **Escolher componente** (tecla `A`), a busca acha pelo nome, pela
descrição ou pela categoria, sem ligar para acentos nem para a ordem das
palavras: "memoria ram" ou "segmentos decodificador".

## Regras que valem para todos

- **0 é o bit de menor peso**: em `A3 A2 A1 A0`, o `A0` vale 1 e o `A3` vale 8.
- **Toda entrada precisa de um fio.** Entrada solta não é 0 nem 1, como num chip
  de verdade: a bolinha fica cinza, o que depende dela não funciona e o app diz
  em cima do desenho qual pino falta (`U1.CLR`). Não usa o pino? Ligue no `GND`
  para 0 ou no `+5 V` para 1. É só um aviso: a simulação roda assim mesmo.
- **Saída pode ficar solta.** Também não há aviso nos pinos de entrada e saída
  de um microcontrolador que você não usa: dele só `VCC` e um `GND` são
  obrigatórios.
- Os controles (`CLR`, `PR`, `LD`, `DN`, `CI`) agem em 1: em `GND`, não
  atrapalham.
- **Traço em cima do nome** (E̅, S̅, R̅) quer dizer que o pino age em 0.
- **Triângulo** é clock: muda na subida. Com **bolinha**, muda na descida.
- Todos funcionam nos modos **Rápido** e **Preciso**. Para acender um LED ou um
  display de verdade (com resistor), use **Digital: Preciso**. Os exemplos já
  abrem no modo certo.
- São ideais e genéricos: não são um 74xx de um fabricante, e os controles podem
  ter o sentido contrário ao do chip da sua apostila.

## Lista

### Portas lógicas

Já existiam: AND, OR, NAND, NOR, XOR e XNOR de 2 entradas, inversor (NOT) e buffer.

| Componente | O que faz | `base` |
|---|---|---|
| Porta AND de 3 entradas | Saída 1 só quando as três entradas são 1. | `and3` |
| Porta AND de 4 entradas | Saída 1 só quando as quatro entradas são 1. | `and4` |
| Porta OR de 3 entradas | Saída 1 quando pelo menos uma entrada é 1. | `or3` |
| Porta OR de 4 entradas | Saída 1 quando pelo menos uma entrada é 1. | `or4` |
| Porta NAND de 3 entradas | Saída 0 só quando as três entradas são 1. | `nand3` |
| Porta NAND de 4 entradas | Saída 0 só quando as quatro entradas são 1. | `nand4` |
| Porta NOR de 3 entradas | Saída 1 só quando as três entradas são 0. | `nor3` |
| Porta NOR de 4 entradas | Saída 1 só quando as quatro entradas são 0. | `nor4` |
| Buffer tri-state | Com EN=1 copia A para Y. Com EN=0 solta a saída (alta impedância, Z), para vários dividirem o mesmo fio (barramento). | `tribuf` |

### Codificadores e decodificadores

Já existiam: Decodificador 2:4; Codificador 4:2.

| Componente | O que faz | `base` |
|---|---|---|
| Decodificador 3:8 | Liga a saída Yn do número em A2 A1 A0. E̅=1 desliga todas as saídas; para usar sempre ligado, ponha no GND. | `dec3to8` |
| Decodificador 4:16 | Liga a saída Yn do número em A3 A2 A1 A0. E̅=1 desliga todas as saídas; para usar sempre ligado, ponha no GND. | `dec4to16` |
| Decodificador BCD para decimal | Liga uma de dez saídas (Y0 a Y9) pelo número BCD em A3 A2 A1 A0. De 10 a 15 nenhuma liga. | `decbcd` |
| Decodificador BCD para 7 segmentos | Acende os segmentos a até g do número em A3 A2 A1 A0. Saída 1 acende: use display de catodo comum, com um resistor em cada segmento e o modo Digital: Preciso. De 10 a 15 fica apagado. | `bcd7seg` |
| Decodificador hexadecimal para 7 segmentos | Como o BCD para 7 segmentos, mas mostra também as letras A, b, C, d, E e F de 10 a 15. | `hex7seg` |
| Codificador 8:3 | Dá em A2 A1 A0 o número da entrada ativa. Ligue só uma entrada por vez; para mais de uma, use o de prioridade. | `enc8to3` |
| Codificador de prioridade 4:2 | Dá em A1 A0 o número da maior entrada ativa. V=1 quando há alguma entrada ativa. | `prienc4` |
| Codificador de prioridade 8:3 | Dá em A2 A1 A0 o número da maior entrada ativa. V=1 quando há alguma entrada ativa. | `prienc8` |
| Codificador decimal para BCD | Teclado de dez teclas (D0 a D9) para BCD em A3 A2 A1 A0. A maior tecla ganha e V=1 quando há alguma apertada. | `encbcd` |
| Conversor binário para Gray | Converte 4 bits para código Gray, em que só um bit muda de um número para o próximo. | `bin2gray` |
| Conversor Gray para binário | Converte 4 bits de código Gray para binário. | `gray2bin` |
| Conversor binário para BCD | Separa um número de 0 a 15 em unidades (U3 a U0) e dezena (T). | `bin2bcd` |

### Mux e demux

Já existiam: Mux 2:1 e 4:1; Demux 1:2 e 1:4.

| Componente | O que faz | `base` |
|---|---|---|
| Mux 8:1 | Escolhe uma de oito entradas por S2 S1 S0. | `mux8` |
| Mux 16:1 | Escolhe uma de dezesseis entradas por S3 S2 S1 S0. | `mux16` |
| Mux 2:1 de 4 bits | Escolhe o número A (S=0) ou o número B (S=1), de 4 bits cada. | `mux2x4` |
| Demux 1:8 | Leva D para uma de oito saídas, escolhida por S2 S1 S0. | `demux8` |
| Demux 1:16 | Leva D para uma de dezesseis saídas, escolhida por S3 S2 S1 S0. | `demux16` |

### Aritmética

| Componente | O que faz | `base` |
|---|---|---|
| Meio somador | Soma dois bits: S é a soma e CO é o vai-um. | `halfadd` |
| Somador completo | Soma dois bits e o vem-um (CI): S é a soma e CO é o vai-um. | `fulladd` |
| Somador de 4 bits | Soma os números A e B. CI é o vem-um (sem uso, ligue no GND) e CO é o vai-um: ligue no CI do próximo para somar mais bits. | `add4` |
| Somador BCD | Soma dois dígitos decimais (0 a 9). S é o dígito do resultado e CO=1 quando passa de 9. | `addbcd` |
| Meio subtrator | Faz A − B com dois bits: D é a diferença e BO é o empréstimo. | `halfsub` |
| Subtrator completo | Faz A − B − BI com três bits: D é a diferença e BO é o empréstimo. | `fullsub` |
| Somador e subtrator de 4 bits | SUB=0 faz A + B e SUB=1 faz A − B em complemento de 2. Na subtração, CO=1 quer dizer que não houve empréstimo. V=1 avisa que o resultado com sinal não coube. | `addsub4` |
| Comparador de 1 bit | Diz se A é maior, igual ou menor que B. | `comp1` |
| Comparador de 4 bits | Compara os números A e B, sem sinal, e diz se A é maior, igual ou menor. | `comp4` |
| Multiplicador de 4 bits | Multiplica A por B e dá o resultado de 8 bits em P7 a P0. | `mul4` |
| ULA de 4 bits (ALU) | Unidade lógica e aritmética. S2 S1 S0 escolhe a operação: 0 A+B, 1 A−B, 2 A AND B, 3 A OR B, 4 A XOR B, 5 NOT A, 6 A vezes 2, 7 copia B. Z=1 quando o resultado é zero. | `alu4` |
| Gerador de paridade de 8 bits | P=1 quando a quantidade de entradas em 1 é ímpar (bit de paridade par). P̅ é o contrário (bit de paridade ímpar). | `parity8` |

### Memória

Já existiam: Latch SR; Flip-flop D, JK e T.

| Componente | O que faz | `base` |
|---|---|---|
| Latch S̅R̅ (com NAND) | O latch de portas NAND: as entradas agem em 0. S̅=0 liga, R̅=0 desliga, as duas em 1 guardam. | `srnand` |
| Latch SR com habilitação | S liga e R desliga, mas só enquanto EN=1. Com EN=0 guarda o valor. | `srgate` |
| Latch D | Com EN=1 a saída acompanha D. Com EN=0 guarda o último valor. | `dlatch` |
| Flip-flop D com preset e clear | Copia D na borda de subida do clock. PR=1 liga e CLR=1 desliga na hora, sem esperar o clock. | `dffpc` |
| Flip-flop JK com preset e clear | J liga, K desliga, os dois invertem, na borda de subida. PR=1 liga e CLR=1 desliga na hora. | `jkffpc` |
| Flip-flop JK de borda de descida | Como o JK, mas muda quando o clock desce (a bolinha no clock). É o que os livros usam no contador assíncrono. | `jkffn` |
| Flip-flop T com preset e clear | Inverte a saída na borda de subida quando T=1. PR=1 liga e CLR=1 desliga na hora. | `tffpc` |
| Memória RAM 16x4 | 16 endereços de 4 bits. A3 a A0 escolhe o endereço, WE=1 grava D, e Q mostra o que está guardado. Começa toda em zero. | `ram16x4` |

### Contadores e registradores

Já existiam: Contador binário 4 bits.

| Componente | O que faz | `base` |
|---|---|---|
| Registrador de 4 bits | Guarda D3 a D0 na borda de subida do clock. CLR=1 zera. | `reg4` |
| Registrador de 8 bits | Guarda D7 a D0 na borda de subida do clock. CLR=1 zera. | `reg8` |
| Registrador de deslocamento de 4 bits | Entrada serial e saída paralela: a cada clock, D entra em Q0 e os outros andam uma posição. CLR=1 zera. | `sipo4` |
| Registrador de deslocamento de 8 bits | Entrada serial e saída paralela: a cada clock, D entra em Q0 e os outros andam uma posição. CLR=1 zera. | `sipo8` |
| Registrador paralelo para serial de 8 bits | LD=1 carrega D7 a D0 no clock. LD=0 manda um bit por clock em Q, começando por D7. SI é a entrada serial, para ligar vários em fila. | `piso8` |
| Registrador universal de 4 bits | S1 S0 escolhe o que fazer no clock: 0 guarda, 1 desloca de Q0 para Q3 (entra SR), 2 desloca de Q3 para Q0 (entra SL), 3 carrega D. | `shift4` |
| Contador de década (0 a 9) | Conta de 0 a 9 na borda de subida do clock; CLR=1 zera. Para mais dígitos, ligue CO no CLK do próximo contador. | `cntbcd` |
| Contador crescente e decrescente de 4 bits | Conta para cima com DN=0 e para baixo com DN=1. TC=1 no último número da contagem. CLR=1 zera. | `cntud4` |
| Contador de década crescente e decrescente | Conta de 0 a 9 com DN=0 e de 9 a 0 com DN=1. TC=1 no último número da contagem. CLR=1 zera. | `cntudbcd` |
| Contador de 4 bits com carga | Conta de 0 a 15. Com LD=1, o próximo clock carrega o número D3 a D0. TC=1 no 15. CLR=1 zera. | `cntload4` |
| Contador binário 8 bits | Conta de 0 a 255 na borda de subida do clock; CLR=1 zera. | `cnt8` |
| Contador em anel de 4 bits | Um único 1 dá voltas em Q0 a Q3, um passo por clock. CLR=1 zera e ele recomeça sozinho. | `ring4` |
| Contador Johnson de 4 bits | Enche de 1 e depois de 0, com 8 estados. É o anel com a última saída invertida na entrada. | `johnson4` |

### Entradas e saídas digitais

Já existiam: Gerador de clock; Chave lógica (0/1); LED lógico.

| Componente | O que faz | `base` |
|---|---|---|
| Display hexadecimal (4 bits) | Mostra o número de Q3 Q2 Q1 Q0 como um dígito, de 0 a F. Já tem o decodificador dentro: não precisa de resistor nem de alimentação. | `lhex` |

## Exemplos prontos

Na tela inicial ou em **Arquivo → Abrir exemplo**:

1. **Somador de 4 bits**: oito chaves (A e B) e o resultado num display. Aperte
   F5 e clique nas chaves.
2. **Decodificador 3:8**: três chaves escolhem qual de oito LEDs acende; a
   quarta desliga todos.
3. **BCD para 7 segmentos**: decodificador, sete resistores e o display real.
4. **Contador de 0 a 99**: dois contadores de década. O `CO` das unidades é o
   clock das dezenas. Segure o botão **RESET** e os dois voltam a 0.
5. **Contador de 4 bits**: conta de 0 a 15, com botão **RESET**, porta AND e um
   LED com resistor.

### Como ligar um botão de reset

O pino `CLR` zera quando recebe 1. O circuito é o mesmo da bancada:

1. Um lado do **botão** vai no **+5 V**; o outro vai no `CLR`.
2. Do `CLR` sai também um **resistor de 10 kΩ** para o **GND**. Com o botão
   solto, é ele que segura o `CLR` em 0. Sem ele, a contagem fica presa em 0.
3. Rode no **Modo interativo**. Clique no botão e segure: `CLR` fica verde e a
   contagem vai a 0. Solte e ela recomeça.

## Ao vivo, com bolinhas nos terminais

No **Modo interativo**, o circuito digital roda em tempo real até você apertar
**Parar**. Um clock de 1 Hz dá um pulso por segundo de verdade.

1. Monte o circuito (ou abra o exemplo **Contador de 0 a 99**) e aperte **Rodar**.
2. Clique nas chaves enquanto roda. A mudança vale na hora e nada recomeça: um
   contador continua da contagem em que estava.
3. Olhe as bolinhas nos terminais:

| Bolinha | Quer dizer |
|---|---|
| vermelha | 0, desligado |
| verde | 1, ligado |
| cinza | nem 0 nem 1: falta um fio, saída solta (tri-state), duas saídas brigando ou tensão no meio do caminho |

A bolinha aparece em todo terminal ligado a um fio digital, também nos
resistores, LEDs e displays, e nos fios de um microcontrolador. Terminal que
fica só na parte analógica (o outro lado do resistor, por exemplo) não tem
bolinha, porque ali a tensão não é 0 nem 1. Pino solto de microcontrolador
também não tem: o app não simula pinos sem fio, para rodar mais rápido.

O **gerador de clock** novo vem em 1 Hz. Acima de 20 Hz o app avisa que o olho
não acompanha; a conta continua certa, e o Analisador lógico mostra os sinais.

No modo Rápido, com a janela de resultados aberta (Ctrl+3), o **Analisador
lógico** anda junto e mostra os últimos 10 s. No modo Preciso os gráficos
aparecem quando você aperta Parar.

Para rodar um tempo fixo e ver o gráfico inteiro, use o **Modo SPICE**.

## Limites

- No modo Preciso, a simulação ao vivo guarda os pontos do gráfico na memória e
  para quando chega ao limite (240 MB), com um aviso laranja em cima do desenho.
  O exemplo **Contador de 0 a 99** roda perto de meia hora. Com ponta de prova,
  pelo menos 1 minuto. Clock rápido encurta esse tempo. O máximo é 1 hora, ou
  60 s se houver um microcontrolador. O modo Rápido não tem fim.
- O modo Rápido só entende lógica. Se houver botão, resistor, LED ou outra peça
  real, o Modo interativo passa sozinho para o Preciso e avisa embaixo.
- Com voltímetro, amperímetro, pontas do multímetro ou Monte Carlo no circuito,
  o modo Preciso ainda roda de uma vez até o Tempo total, e clicar numa chave
  recomeça do zero.
- Clock de muitos kHz no modo Preciso (ou de muitos MHz no Rápido) roda mais
  devagar que o tempo real.
- Ligar a RAM com `WE=1` e trocar o endereço grava no endereço novo, como numa
  memória real.
- S e R ativos ao mesmo tempo dão X (indefinido).

## Por dentro

Cada bloco é descrito uma única vez, em `src/core/src/LogicBlocks.cpp`, como uma
lista de portas, flip-flops e latches. O modo Rápido calcula essa lista; o
Preciso escreve um modelo XSPICE para cada item dela. O teste
`tests/test_blocks.cpp` confere cada bloco com a conta que ele deve fazer, e
depois compara os dois modos com 120 mudanças sorteadas nas entradas.

Entrada solta é X (nem 0 nem 1) nos dois modos. Uma porta ainda responde quando
a outra entrada já decide: AND com um 0 dá 0. Se o pino solto for de controle
(clock, clear, set, enable: `controlPins()`), todas as saídas da peça ficam X.

Ao vivo, o modo Rápido usa `EventSimulator::runLive`: a cada poucos
milissegundos ele calcula os eventos até a hora do relógio da parede, aplica as
chaves que mudaram e, 25 vezes por segundo, manda à tela o nível de cada nó. O
Preciso usa o mesmo motor dos microcontroladores (`McuCoSim`), sem chip; a
netlist ganha um nó `level_<nó>` para cada nó só lógico, porque o ngspice só
conta tensões enquanto roda. O teste é `tests/test_live.cpp`.

Para criar um bloco novo: descreva-o em `buildSpecs()`, dê o nome em
`UiText::kindName`, crie a pasta em `data/biblioteca-basica/` e rode
`make textos`. O símbolo sai sozinho da lista de pinos.
