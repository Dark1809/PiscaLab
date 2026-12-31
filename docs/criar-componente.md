# Como criar um componente seu

Este guia é para quem nunca escreveu SPICE. Tudo é feito com cliques e
digitando números do datasheet. O que você cria fica só no seu computador,
na **Minha biblioteca** (`~/.local/share/simcircuito/minha-biblioteca`), e o
app nunca mexe nessa pasta sem você mandar.

## Jeito 1: ajustar um componente do circuito

1. Coloque o componente básico parecido (tecla **A**, procure "diodo",
   "transistor NPN", "MOSFET"...).
2. Clique nele e mude os valores no painel de propriedades.
3. Clique em **Salvar na minha biblioteca…** e dê um nome. Pronto: ele
   aparece na lista de componentes, no grupo dele, marcado "minha".

## Jeito 2: semicondutor com dados do datasheet (Fase 5)

Para diodos, transistores, MOSFETs e JFETs existe a tela **Editar modelo de
semicondutor** (como a Imagem 3). Ela abre de dois jeitos:

- clique no componente do circuito e, no painel, em **Editar modelo…**;
- ou pelo menu **Arquivo → Editar modelo de semicondutor…** (sem nada
  selecionado, você navega pela biblioteca).

Passo a passo:

1. **Escolha na lista da esquerda** o semicondutor de partida. Os botões
   Todos / Diodo / BJT / MOSFET / JFET filtram a lista; a caixa de busca
   procura pelo nome e pelo código.
2. **Aba Parâmetros SPICE.** Cada linha tem o nome em português, o nome
   SPICE, o **valor típico**, o **mín.**, o **máx.**, a **condição** de
   ensaio e o que aquele número muda no circuito. Digite os números do
   datasheet (pode usar vírgula e prefixos: `2,52n`, `568m`, `4p`).
   - Se o datasheet não traz um número, **apague** o valor: fica
     "não informado", o modelo usa o padrão do SPICE e o app avisa.
     Nunca invente valor.
   - Linhas apagadas (cinza) são de um nível de precisão que não está
     marcado.
3. **Aba Datasheet.** Fabricante, código completo (part number),
   encapsulamento, revisão e o link ou arquivo do datasheet.
4. **Aba Térmico.** Os limites absolutos: tensão máxima, corrente média
   máxima, potência máxima e temperatura da junção.
5. **Aba Símbolo e pinos.** Em qual nó do modelo entra cada pino do
   desenho. Só mude se o datasheet ou o arquivo do fabricante disser outra
   ordem.
6. **Níveis.** Marque Básico, Intermediário e/ou Avançado conforme os dados
   que você tem.
7. **Confira a curva** à direita: ela muda na hora, a cada número. Passe o
   mouse em cima para ler tensão e corrente; mude a temperatura para ver a
   curva andar. Embaixo aparece o texto `.model` que o app gera sozinho.
8. **Variantes.** Se o mesmo componente tem outro datasheet (outro
   fabricante, outro encapsulamento), clique em **Nova variante**, digite o
   código e mude só os números que diferem. **Comparar variantes** mostra
   as duas lado a lado, com o que muda em destaque.
9. Clique em **Salvar como meu componente** e dê um nome. Com um componente
   do circuito aberto, **Usar no circuito** troca o modelo dele (Ctrl+Z
   desfaz).

No circuito, se o componente tem mais de uma variante, o painel de
propriedades mostra **Variante**: trocar ali muda os parâmetros e a curva.

## Jeito 3: escrever o arquivo à mão

Cada componente é uma pasta com um `componente.toml` (texto). O formato
completo, com exemplo de duas variantes, mín./máx., condição, "não
informado" e limites, está em [formato-biblioteca.md](formato-biblioteca.md).

## Jeito 4: gerar o diodo a partir da curva do datasheet (Fase 6)

1. Em **Editar modelo…**, com um diodo aberto, clique em **Gerar a partir
   do datasheet** (ou menu **Arquivo → Gerar modelo de diodo a partir do
   datasheet…**).
2. No gráfico "Vf × If" do datasheet, leia pelo menos 3 pontos: 2 de
   corrente baixa (ex.: 0,1 mA e 1 mA) e 1 de corrente alta (ex.: 100 mA).
   Digite a corrente em mA e a tensão em V. Mais pontos servem de
   conferência.
3. Se tiver, digite também a capacitância a 0 V, o trr e a tensão reversa
   máxima.
4. O app calcula Is, N e Rs, desenha a curva por cima dos pontos e mostra o
   erro em cada ponto. **Usar no editor** põe os valores na variante;
   **Salvar como modelo genérico** cria um componente novo, com licença
   livre (o modelo é seu: foi feito de números, que são fatos).

## Jeito 5: importar o arquivo do fabricante (Fase 6)

1. Menu **Arquivo → Importar modelo do fabricante…** (ou o botão no pé da
   lista em **Editar modelo…**).
2. **Escolher arquivo…**: o `.lib`, `.model`, `.cir` ou `.txt` baixado do
   site do fabricante. O app lista os modelos do arquivo; escolha um.
3. Escolha o **tipo do componente** e confira em qual **nó do modelo**
   entra cada pino do símbolo. O **teste de polaridade** roda sozinho: se
   disser que os pinos estão trocados, troque os nós na tabela até ficar
   verde.
4. Preencha fabricante, nome, link e a licença que o fabricante declara, e
   clique em **Importar modelo**. Ele aparece na lista com a etiqueta
   "do fabricante" e simula no nível **Avançado**.

## Jeito 6: a tela "Criar componente" (Fase 8)

Menu **Arquivo → Criar componente…** (Imagem 8). Serve para qualquer peça
com pinos livres:

- **um microcontrolador ou uma placa inteira** (por exemplo a sua Uno):
  tabela de pinos D0–D13/A0–A5 ligados nos pinos do ATmega328P, LED L,
  regulador, programa inicial;
- **um `.subckt` que você tem** (Modelo SPICE): cada nó vira um pino;
- **um pedaço de circuito** (Circuito de outros componentes ou Digital): o
  que está no editor vira a peça, e cada rótulo de nó vira um pino.

Na mesma tela você completa a peça:

- **Desenhar o símbolo…**: linhas, retângulos, círculos, arcos e textos, com cada pino
  onde você quiser. Sem isso, o símbolo é uma caixa.
- **4 · Placa (PCB)**: os pads, escolhidos na lista, feitos com as medidas do datasheet
  ou importados do KiCad.

As verificações só avisam; **Rodar o teste do D13** confere se o chip roda e
o pino liga. **Salvar componente** grava na biblioteca escolhida e
**Exportar pacote (.zip)** gera o arquivo para compartilhar. Passo a passo
em [guia-das-fases.md](guia-das-fases.md#fase-8-criar-componente-e-o-atmega328p-imagem-8).

## O que ainda não faz

- Comportamento escrito em código: a peça usa um modelo SPICE, um circuito seu ou um microcontrolador.
- Símbolo que muda durante a simulação (ex.: o contato do relé se mexendo).


## Licença dos seus dados

Números de datasheet são fatos e você pode usá-los. Não copie arquivos
SPICE de fabricante para bibliotecas que você vai distribuir: muitos
proíbem. Para compartilhar, prefira os números que você mesmo tirou do
datasheet, com uma licença livre (CC0 ou CC-BY-SA 4.0).
