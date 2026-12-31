# Como montar um circuito

O app abre na **tela inicial**: crie um projeto, abra um recente ou escolha
um exemplo, e o editor aparece. Cada circuito abre na sua **aba**, no alto da
janela, e a primeira aba (**Início**, com a casinha) é a tela inicial. Para
levar um circuito de um projeto para outro: **Ctrl+A**, **Ctrl+C**, troque de
aba, **Ctrl+V**. Detalhes em `guia-das-fases.md`.

As ferramentas ficam na **caixa flutuante** sobre o desenho (arraste pela
borda para mudar de lugar). A **biblioteca** abre numa janela própria
(botão Biblioteca, ícone de livros ou tecla A). A barra lateral mostra só os
componentes usados e o histórico. Resultados abrem em outra janela (Ctrl+3).
Há dois modos: **interativo** (instrumentos ao vivo) e **SPICE** (clicar nos
fios e componentes para ver as curvas). Detalhes em `guia-das-fases.md`.

1. **Adicionar componente:** clique no componente na aba **Biblioteca** (ou
   aperte **A**, digite parte do nome e Enter). O componente "fantasma" segue
   o mouse. Cada clique coloca uma cópia; **R** gira e **X** espelha antes de
   colocar; **Esc** termina.
2. **Ligar com fio (W):** clique num pino para começar. Cada clique dobra o
   canto; **Espaço** troca a direção do canto. Perto de um pino o fio "gruda"
   e mostra o nome dele. Uma cruz tracejada atravessa a tela toda junto com o
   cursor, para alinhar com o pino ou fio aonde o fio tem de chegar. Clicar num pino ou em outro fio termina o fio e faz
   a ligação; **Enter** ou duplo clique termina onde está; **Esc** cancela.
3. **Configurar:** clique no componente. No painel da direita mude o valor
   (aceita `4,7k`, `4k7`, `10u`, `100m`, `2,2M`, `1E-3`), a tolerância, a precisão, girar e
   espelhar. O gerador de pulso é configurado por nível baixo, nível alto,
   frequência e ciclo de trabalho.
4. **Escolher o que ver:** **P** e clique num fio coloca uma ponta de tensão
   (CH1, CH2…); **I** e clique num componente mede a corrente dele. Sem
   pontas, o gráfico mostra os nós que têm nome (**L** dá nome a um nó).
5. **Simular:** escolha a análise na barra de cima (para o transitório,
   o tempo total e o número de amostras) e aperte **F5**.

## Ajustar um fio

Com **Selecionar**, arraste o meio de um trecho de fio para movê-lo de lado
(só ele anda, os vizinhos acompanham) ou arraste a ponta para levá-la a outro
pino. Nada mais sai do lugar, e **Ctrl+Z** desfaz.

## Durante a simulação

Depois de **Rodar (F5)** o desenho fica travado: não dá para mover, apagar
nem ligar fios. Só as **entradas** respondem ao mouse, e cada mudança roda a
simulação de novo na hora:

- **Chave lógica:** um clique troca 0 ↔ 1.
- **Potenciômetro:** clique na metade esquerda (−10%) ou direita (+10%), ou
  use a roda do mouse sobre ele (±5%).
- **Pontas de prova:** **P** (tensão), **I** (corrente) e as pontas do
  multímetro continuam funcionando: clique no circuito e o canal aparece na
  hora. **Esc** volta para as entradas. As pontas ficam depois de Parar.

Para mudar o circuito, clique em **Parar**: as entradas voltam ao estado de antes de Rodar. Fora da simulação, um clique na
chave também troca 0/1, e o painel de propriedades tem um botão para a chave
e uma barra deslizante para o potenciômetro (nada de digitar).

## Folha para imprimir

**Arquivo → Folha do esquema…** põe uma página em volta do desenho, com
moldura e legenda (logo, empresa, título, data, autor, número e revisão).
**Arquivo → Exportar esquema em PDF… (Ctrl+P)** grava a página no papel que
você escolher, de A4 a A0. O passo a passo está em
[guia-das-fases.md](guia-das-fases.md#folha-do-esquema-para-imprimir).

## Várias folhas

As abas embaixo do desenho são as folhas do projeto; **+** cria outra. Cada folha é
um circuito separado, até você usar **Ligar folhas**: aí elas rodam juntas e os
rótulos com o mesmo nome se conectam. O passo a passo está em
[guia-das-fases.md](guia-das-fases.md#várias-folhas-no-mesmo-projeto).

## Retângulos e textos

**Retângulo (Q)** cerca uma parte do circuito e pode ter título; **Texto (T)**
escreve em qualquer lugar. São só desenho: não ligam nada e não entram na
simulação. O passo a passo está em
[guia-das-fases.md](guia-das-fases.md#retângulos-e-textos-no-esquema).

## Caixa de componentes básicos

Uma caixa solta sobre o desenho tem as peças que todo circuito usa: **Tensão**
(fonte DC de dois pinos), **Gerador** (gerador DC de um pino), **Terra**,
**Resistor**, **Capacitor** e **Indutor**.

1. Clique na peça. O botão fica aceso e ela segue o mouse.
2. Cada clique no desenho põe uma cópia. **R** gira antes de colocar.
3. Clique em outra peça para trocar, ou **Esc** (ou o mesmo botão) para parar.

Arraste a caixa pelos pontinhos para onde quiser; ela volta no mesmo lugar na
próxima vez. O último botão deixa a caixa em pé ou deitada. **Ctrl+5** (ou menu
Ver) esconde e mostra. Ao simular ela some, e volta no Parar.

O **gerador** começa em DC e é uma etiqueta com o "+" e a tensão dentro, no alto de uma
haste. Com tensão negativa o "+" vira "−". A ponta da haste é o único pino: encoste num fio, até no meio dele, e aquele ponto passa a ter a
tensão escrita, em relação ao terra. O circuito precisa ter um **Terra**.

Para trocar o sinal, clique no gerador e escolha a **Forma de onda** em
Propriedades: seno, cosseno, quadrada, PWM, triangular, dente de serra (e
invertida), pulso, degrau, exponencial, AM, FM ou ruído. Só aparecem os campos
que aquele sinal usa, e um gráfico pequeno mostra como ele fica.

## Bibliotecas (Fase 4)

A aba **Biblioteca** lista os componentes das bibliotecas ativas; os seus
aparecem em azul, no topo de cada grupo. O botão **Bibliotecas…** (ou
**Arquivo > Bibliotecas de componentes…**) abre a tela da Imagem 7: ordem de
prioridade (vale a de número menor), Ativa, nova biblioteca, adicionar pasta
existente, tirar da lista, exportar e importar `.zip`.

Para guardar um componente ajustado: selecione-o, mude os valores no painel
de propriedades e clique em **Salvar na minha biblioteca…**. Ele vai para
`~/.local/share/simcircuito/minha-biblioteca` e fica só no seu computador.
Formato dos arquivos: `docs/formato-biblioteca.md`.

## Circuitos digitais

Os grupos **Portas lógicas**, **Mux e demux**, **Memória**, **Blocos digitais** e
**Entradas e saídas digitais** (clock, chave 0/1 e LED) ficam na Biblioteca.
Com uma peça digital no circuito aparece, ao lado das amostras, a escolha
**Digital: Rápido / Preciso**:

- **Rápido:** simula só a lógica (0, 1, Z, X). Bom para circuitos grandes.
  Fontes DC e terra viram nível 1 e 0; o resto do analógico é ignorado (com
  aviso).
- **Preciso:** tudo vai para o SPICE, com tensões reais, e dá para misturar
  com resistores, capacitores e fontes.

O resultado aparece na aba **Analisador lógico**: um sinal por linha e os
barramentos juntos (rótulos Q0, Q1, Q2, Q3 viram `Q[3:0]` em hexadecimal).
Passe o mouse para ver o tempo e o valor de cada sinal. O LED lógico acende
enquanto a entrada dele está em 1. No Modo interativo o circuito roda em tempo
real e cada terminal mostra uma bolinha: vermelha em 0, verde em 1
(`docs/componentes-digitais.md`). Entrada solta não é 0 nem 1 (X). Circuito só
digital não precisa de terra.

Exemplo pronto: **Arquivo → Abrir exemplo → Contador de 4 bits** (também em
`examples/digital/contador-4bits.simc`; abra com
`./build/bin/simcircuito examples/digital/contador-4bits.simc`).

Os avisos de montagem (pino sem ligação, circuito sem terra) aparecem no
desenho e na barra de status, mas **não impedem** de simular.

## Tela em notebook

A barra de cima junta o arquivo, a análise e Rodar/Parar numa linha só. Os
painéis podem ser escondidos para o desenho ocupar a janela toda, pelos
botões à direita da barra do desenho ou pelo menu **Ver**:

| Painel | Atalho |
|---|---|
| Barra lateral (esquerda) | Ctrl+1 |
| Propriedades e histórico (direita) | Ctrl+2 |
| Resultados (janela própria) | Ctrl+3 |
| Multímetro (direita, em cima) | Ctrl+4 |
| Componentes básicos (caixa solta) | Ctrl+5 |
| Monitor serial | Ctrl+6 ou dois cliques no chip |

O painel de resultados abre sozinho só quando você pediu um gráfico ou
tabela: há uma ponta de prova (P ou I) no circuito, ou a análise é Ponto de
operação, AC ou Varredura DC. No transitório sem pontas (tensões constantes,
instrumentos, LEDs, chaves) as leituras aparecem no próprio desenho e o painel
fica fechado; **Ctrl+3** ou o botão **Resultados** abre quando quiser. Em telas com menos de
1500 pixels de largura o painel de propriedades começa escondido e volta
sozinho quando você seleciona um componente. A tabela de atalhos fica em
**Ajuda → Atalhos do teclado (F1)**.

## Atalhos

| Ação | Tecla |
|---|---|
| Adicionar componente | A |
| Fio | W |
| Mover | M ou arrastar |
| Girar · espelhar | R · X |
| Copiar · colar | Ctrl+C · Ctrl+V |
| Apagar | Del |
| Desfazer · refazer | Ctrl+Z · Ctrl+Shift+Z |
| Selecionar tudo | Ctrl+A |
| Cancelar · voltar a selecionar | Esc |
| Mover a tela | botão do meio |
| Zoom · ajustar à tela | roda do mouse · F |
| Pontas de prova | P · I |
| Rótulo de nó | L |
| Retângulo · texto (só desenho) | Q · T |
| Mudar o nome do rótulo | duplo clique nele |
| Girar o rótulo | selecione e R; ou R antes de colocar |
| Simular | F5 |
| Exportar o esquema em PDF | Ctrl+P |

O **Ímã da grade** liga e desliga o ímã de pinos e fios. Com ele ligado, o
cursor gruda em pinos e fios próximos; desligado, segue só a grade.

Todo passo entra no **Histórico** à direita e pode ser desfeito.
