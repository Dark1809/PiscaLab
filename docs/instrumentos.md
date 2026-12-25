# Instrumentos

Os instrumentos se comportam como os reais (telas/Imagens 1 e 2). Ligados
errado, continuam simulando, mas avisam o que está errado e como corrigir.

## Voltímetro e amperímetro no circuito

Ficam no grupo **Instrumentos** da Biblioteca e são ligados com fio, como
qualquer componente. Cada um tem pinos **+** e **−**.

| Instrumento | Modelo no SPICE | Observação |
|---|---|---|
| Voltímetro (VM) | resistor de 10 MΩ entre + e − | lê V(+) − V(−); acima de 1000 V mostra OL |
| Amperímetro (AM) | fonte de 0 V (para medir) em série com 0,05 Ω | lê a corrente que entra no +; fusível de 500 mA |

A leitura aparece num display abaixo do instrumento (à direita, se ele estiver
na vertical), com a moldura na cor do resultado e um título curto. Passe o
mouse sobre o instrumento para ler a mensagem completa; a mais grave também
vai para a barra de status.

A leitura é a de corrente contínua (DC): no **Ponto de operação** é o valor
calculado; no **Transitório** é o valor no fim do tempo simulado; na
**Varredura DC** é o último ponto. Na análise **AC** o multímetro não mostra
leitura e avisa.

## O que o simulador confere (Imagem 2)

| Situação | Como é detectado | No simulador |
|---|---|---|
| Ligação correta | — | Moldura verde, "Correto" |
| Amperímetro em paralelo com uma carga | outro componente liga nos mesmos dois nós do amperímetro | Aviso amarelo; a carga fica em curto; a mensagem traz a corrente que a carga tinha sem o amperímetro (o circuito é simulado de novo sem ele) e a leitura fica marcada como suspeita |
| Amperímetro direto nos terminais da fonte | uma fonte de tensão liga nos mesmos dois nós | Erro vermelho de curto; o fusível (500 mA) abre, a leitura vira **OL** e o circuito é simulado de novo com o amperímetro aberto |
| Mais de 500 mA no amperímetro | corrente medida | Mesmo comportamento do fusível acima |
| Voltímetro em série | num dos terminais do voltímetro, o único outro pino é de uma peça que não chega ao outro terminal | Erro vermelho; lê a tensão da fonte; a mensagem lista as peças que ficaram sem queda e a corrente do circuito (≈ V / 10 MΩ) |
| Polaridade invertida | leitura negativa | Informação azul, sem erro; o circuito segue normal |
| Fundo de escala excedido | voltímetro acima de 1000 V | Mostra OL (a faixa é sempre automática) |

### Decisões onde a imagem não define

- O cartão "Aviso" da Imagem 2 termina com "O medidor fica amarelo", que
  descreve o desenho; no app essa frase virou "Leitura marcada como suspeita"
  (texto da tabela) e foi acrescentado como corrigir, seguindo a regra de que
  toda mensagem diz o que está errado e como resolver.
- O cartão "Correto" da imagem explica a lei de Ohm daquele circuito. No app a
  mensagem é geral: "o amperímetro está em série" / "o voltímetro está em
  paralelo".
- **Sem terra de referência:** o SPICE precisa de um nó de referência, então
  um circuito sem Terra já recebe o aviso "sem terra" ao montar. O
  osciloscópio (pontas CH1, CH2) mede sempre em relação ao terra, como um
  osciloscópio de bancada.
- **Ohmímetro em circuito energizado** (última linha da tabela) entra junto
  com o ohmímetro, que ainda não existe.

## Osciloscópio (Imagem 1)

As pontas de tensão (**P**) e de corrente (**I**) viram os canais CH1, CH2…
No **Transitório**, a aba **Formas de onda** funciona como um osciloscópio:

- **Tela de 10 × 8 divisões.** Cada canal tem a sua escala (**V/div** ou
  **A/div**, em passos 1-2-5), a sua **posição** (em que altura fica o 0,
  marcada por `1▸` à esquerda; canais com o mesmo 0 dividem a marca, `1·2▸`)
  e o **acoplamento** DC (sinal inteiro) ou AC (sem o valor médio).
- **Base de tempo:** tempo/div, igual para todos os canais.
- **Disparo (trigger):** canal, borda (↑ subida, ↓ descida) e nível. O ponto
  de disparo fica a 1 divisão da borda esquerda (marca ▼ em cima) e o nível
  aparece como `◂T` à direita. "Livre" mostra a simulação desde o início.
- **Auto:** mostra a última varredura que dispara e ainda cabe na tela, como
  um osciloscópio rodando. Sem nenhum cruzamento, mostra a última largura de
  tela.
- **Único:** mostra o primeiro disparo depois do início (modo Single). Se o
  sinal nunca cruza o nível, a tela diz que está esperando o disparo.
- **Ajustar:** escolhe tudo a partir dos sinais: cada canal ocupa umas 6
  divisões, centralizado; o tempo/div mostra cerca de 3 períodos do CH1 (ou a
  simulação inteira, se o sinal não for periódico); disparo no CH1, subida,
  no meio do sinal. O app faz isso sozinho quando os canais ou o tempo total
  mudam; senão mantém o que você ajustou.
- **Botões giratórios:** V/div (ou A/div), Posição, Tempo/div e Nível do
  disparo são botões que giram arrastando, com a roda do mouse, com as setas
  ou com clique na metade esquerda (−1) ou direita (+1).
- **Linhas de tempo (A e B):** botão "Tempo" ou clique no gráfico (A) e
  Shift+clique ou clique direito (B). Mostram t, o valor de cada canal, Δt,
  1/Δt e a diferença de cada canal. Arraste as linhas; duplo clique apaga.
  Sem linha fixa, a leitura segue o mouse.
- **Linhas de nível (Y1 e Y2):** botão "Tensão/corrente", no canal
  escolhido. Mostram Y1, Y2 e ΔY na unidade do canal; arraste para mover.
- Ao lado, a tabela de medidas de cada canal em toda a simulação: máximo,
  mínimo, média (no tempo), RMS, pico a pico e frequência (pelas subidas que
  cruzam o nível do meio, com 10% de histerese).

Em AC e DC sweep, e no **modo SPICE**, a aba é um gráfico como o do
LTspice: nomes das curvas em cima, eixo Y de tensão à esquerda e de corrente
à direita, zoom por caixa e pela roda, botão do meio para arrastar, Home
para ver tudo, Backspace para voltar o zoom e menu no botão direito (eixos
digitados, grade, cursores). Os cursores são cruzes com as linhas vertical e
horizontal independentes: presos numa curva (clique no nome dela) ou livres.
A caixa mostra Horz e Vert de cada cursor e a diferença (Δx, Δy, frequência
e inclinação).

No osciloscópio interativo, os eixos do centro são grossos, com marcas em
cada divisão.

A tela do osciloscópio também se move com o mouse: arrastar para os lados
muda a **Posição H** (deslocamento a partir do disparo), arrastar para cima
ou para baixo muda a posição do canal mais perto (Ctrl: todos); a roda muda o
tempo/div em volta do mouse e Shift+roda o V/div do canal mais perto; Home
volta ao disparo.

As pontas de prova (tensão, corrente e multímetro) podem ser postas com a
simulação rodando; no modo SPICE, a análise roda de novo sozinha.

## Multímetro com pontas (Imagem 1)

O painel **Multímetro** (Ctrl+4, ou menu Ver) tem display, faixa e seis
modos. Ele aparece sozinho quando há uma ponta do multímetro no desenho.

- **Pontas:** o botão **Ponta +** (vermelha) e depois um clique no ponto a
  medir; **Ponta −** (preta) e um clique na referência, normalmente o terra.
  Há uma ponta de cada cor: colocar de novo muda a ponta de lugar. As pontas
  não mudam o circuito (são ideais, como as do osciloscópio).
- **Faltou uma ponta:** o display fica em `----` e a nota diz qual falta,
  como num multímetro real sem a ponta preta. Não se usa o terra no lugar
  dela sem avisar.
- **V DC:** a diferença V(+) − V(−) **no instante do cursor A do
  osciloscópio**, ou no fim da simulação se não houver cursor. No ponto de
  operação, o valor dele. (O multímetro real faz uma média curta; aqui a
  leitura "congela" no instante escolhido, como a Imagem 1 em pausa.)
- **V AC:** true RMS da parte AC (sem o valor médio), em toda a simulação.
  No ponto de operação é zero.
- **A DC / A AC:** pontas num nó não medem corrente. O multímetro lê a
  primeira **pinça de corrente** (Ponta I) do circuito; sem pinça, `----` e a
  nota explica como fazer. Para medir em série como na bancada, use o
  amperímetro no circuito (Imagem 2).
- **Ω:** como na bancada, medido **com o circuito desligado**: todas as
  fontes independentes vão a zero (fonte de tensão vira curto, fonte de
  corrente vira circuito aberto, gerador de funções e bateria a 0 V) e o
  medidor manda 1 mA da ponta vermelha para a preta. R = V / 1 mA, corrigido
  pela resistência interna do medidor (1 GΩ). Acima da faixa: `OL`.
- **Diodo:** o mesmo 1 mA; o display mostra a tensão. Um diodo de silício
  com a ponta vermelha no anodo mostra cerca de 0,6 V; acima de 2 V (aberto
  ou invertido) mostra `OL`.
- **Faixas:** em **Auto-faixa** o medidor escolhe a menor faixa que cabe
  (até 1999 contagens, 3½ dígitos): 200 mV, 2 V, 20 V, 200 V, 1000 V;
  2 mA, 20 mA, 200 mA, 10 A; 200 Ω, 2 kΩ, 20 kΩ, 200 kΩ, 2 MΩ, 20 MΩ. A
  faixa define as casas decimais (3,30 V na faixa de 20 V). Numa faixa fixa,
  valores acima dela mostram `OL`.
- No modo digital rápido não há tensões analógicas: o painel avisa e pede o
  modo Preciso.

Por dentro: `instruments/Multimeter.h` (faixas, display, RMS, teste do
ohmímetro) e `instruments/Scope.h` (passos 1-2-5, ajuste automático,
disparo). O teste do ohmímetro é um ponto de operação extra, numa cópia do
circuito, rodado junto com a simulação quando as duas pontas estão
colocadas.

## Durante a simulação

Ver `editor.md`: o desenho fica travado, só as entradas (chave lógica,
potenciômetro) mudam, e cada mudança simula de novo.
