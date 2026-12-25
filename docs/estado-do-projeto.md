# Estado do projeto: o que está pronto e o que falta

Uma página só, atualizada a cada entrega. Três tipos de "falta":

- **Pendente da fase:** algo que a especificação pede naquela fase e ainda
  não está feito. Hoje: **nenhum** nas fases prontas.
- **Melhoria conhecida:** a fase cumpre o aceite, mas dá para ir além.
- **Fora da especificação:** ideias e pedidos novos, que não estavam no
  pacote original. Entram numa lista própria, em ordem combinada.

## Fases da especificação

| Fase | O que a especificação pede | Aceite | Estado |
|---|---|---|---|
| 0 | Esqueleto, testes, licença, CI | build e testes do zero | **pronta** |
| 1 | Núcleo, netlist, ngspice, OP/transitório/AC/DC | RC dá 3,161 V em 10 ms | **pronta** |
| 2 | Editor de esquema (Imagens 1 e 9) | montar o RC só com mouse e teclado, desfazer, simular | **pronta** |
| 3 | Instrumentos (Imagens 1 e 2) | 4 casos da Imagem 2 com avisos | **pronta** |
| 4 | Bibliotecas em camadas (Imagem 7) | Minha biblioteca sobrevive e nada muda sem ação do usuário | **pronta** |
| 5 | Semicondutores, níveis, variantes (Imagem 3) | trocar a variante muda parâmetros e curva | **pronta** |
| 6 | Gerar do datasheet e importar (Imagens 5 e 6) | N 1,746 / Is 2,42 nA / Rs 0,58 Ω; .subckt no pino certo | **pronta** |
| 7 | Digital (Imagem 4) | contador 0 a F e LED certo nos dois modos | **pronta** |
| 8 | Criar componente e ATmega328P (Imagem 8) | blink.hex pisca um LED no circuito | **pronta** |
| 9 | PCB e outros microcontroladores | — | futuro (a especificação diz para não fazer agora) |

## Melhorias conhecidas (as fases cumprem o aceite sem elas)

- Fase 5: temperatura da junção (Tj máx.) é guardada, mas não calculada.
- Fase 6: gerador só para diodo (transistor ainda não); teste automático de
  polaridade só para diodo e transistor bipolar (MOSFET/JFET: conferir com
  o datasheet).
- Leitura de PDF: um PDF escaneado (imagem) não tem texto, então os valores
  das tabelas têm de ser digitados (os pontos do gráfico funcionam); o
  gráfico gera modelo só de diodo; tabelas de formato incomum podem ficar
  sem sugestão.
- ESP32: o clássico, o C3 e o S3 (S2, C6, H2, C5 e P4 não); Wi-Fi sem rede (no
  S3, sem rádio), sem Bluetooth, I²C só para os displays, SPI não chega aos pinos; o que o programa grava na flash some ao parar; `loop()` sem
  pausa fica mais lento que o relógio ([esp32-qemu.md](esp32-qemu.md)).
- Fase 8: a serial do chip vai para o log (não há monitor serial para
  digitar enquanto roda, e o pino TX não mostra a onda); chave lógica e
  chave comutadora reiniciam a simulação quando mudam com o chip rodando
  (botão, chave e potenciômetro não reiniciam); o modo interativo com chip
  roda até 60 s de simulação; o símbolo é sempre uma caixa (desenho livre do
  símbolo fica para depois); "Digital" usa o circuito do editor (não há
  tabela-verdade própria).

## Fora da especificação (pedidos novos, na ordem combinada)

1. **O usuário poder criar o próprio AVR ou componente**, de forma genérica
   (próximo).
2. Simulador do ESP32 feito do zero, com ajuda da comunidade.
3. STM32, também do zero (não é urgente).
4. Motor AC e o resto da simulação.
5. PCB, só quando o usuário disser que a simulação está boa.

Já feitos além da especificação: **cinco temas e três idiomas**
(português, inglês e mandarim tradicional), joystick para posicionar servos,
**tela inicial de projetos** (novo projeto,
recentes com miniatura e exemplos), **ESP32, ESP32-C3 e ESP32-S3 com o QEMU** (três módulos e cinco placas),
leitura de datasheet em PDF (valores das
tabelas e pontos do gráfico), modo SPICE igual ao LTspice, osciloscópio
com botões, Monte Carlo nos dois modos, motores DC/servo/passo, biblioteca
básica com 163 componentes (60 digitais novos, docs/componentes-digitais.md), limites do datasheet com a peça "queimando",
botão e potenciômetro mudando com o microcontrolador rodando (sem
reiniciar), exemplos de botão e de ADC para o ATmega328P, símbolo dos
chips igual ao encapsulamento, lote de AVR da Microchip (ATmega8/88P/168P/
16/32/644P/1284P/2560, ATtiny85/84/2313, parte da Fase 9 adiantada) e
terminal de alimentação (+5V) sem fio até a fonte.
