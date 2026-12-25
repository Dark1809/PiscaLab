# Formato do arquivo de esquema (`.simc`)

O esquema é salvo em JSON legível, para que qualquer pessoa possa abrir,
comparar versões (git diff) e escrever ferramentas em volta dele. O
programa só grava o arquivo quando o usuário manda (Salvar / Salvar como),
e a gravação é atômica (arquivo temporário + renomear).

## Coordenadas

Tudo fica numa grade de números inteiros. Um passo de grade é a distância
entre dois pontos da tela a 100 % de zoom. `x` cresce para a direita e `y`
para baixo.

## Exemplo

```json
{
  "formato": "simcircuito-esquema",
  "versao": 2,
  "componentes": [
    {
      "tipo": "vpulse",
      "referencia": "V1",
      "posicao": [0, 0],
      "rotacao": 0,
      "espelhado": false,
      "precisao": "basico",
      "parametros": { "low": 0, "high": 5, "frequency": 20, "duty": 50, "delay": 0 },
      "ordem_parametros": ["low", "high", "frequency", "duty", "delay"]
    },
    {
      "tipo": "resistor",
      "referencia": "R1",
      "posicao": [10, -10],
      "rotacao": 0,
      "espelhado": false,
      "precisao": "basico",
      "parametros": { "value": 1000, "tolerance": 5 },
      "ordem_parametros": ["value", "tolerance"]
    }
  ],
  "fios": [ [[0, -4], [0, -10], [7, -10]] ],
  "rotulos": [ { "posicao": [4, -10], "texto": "Vin" } ],
  "pontas": [ { "tipo": "tensao", "posicao": [0, -7] },
              { "tipo": "corrente", "posicao": [10, -10], "componente": "R1" } ]
}
```

## Campos

| Campo | Significado |
|---|---|
| `tipo` | `resistor`, `capacitor`, `inductor`, `vdc`, `vac`, `vpulse`, `idc`, `ground` |
| `posicao` | ponto de origem do símbolo |
| `rotacao` | 0, 90, 180 ou 270 graus, no sentido horário |
| `espelhado` | espelha esquerda–direita antes de girar |
| `precisao` | `basico`, `intermediario` ou `avancado` (os dois últimos entram na Fase 5) |
| `parametros` | valores em unidades SI puras (ohm, farad, hertz, volt, %) |
| `ordem_parametros` | ordem em que os parâmetros são aplicados ao abrir (a frequência do pulso vem antes do ciclo de trabalho) |
| `fios` | cada fio é uma linha poligonal; os pontos são os cantos |
| `rotulos` | dão nome ao nó; nós com o mesmo nome ficam ligados. `rotacao` (opcional): para que lado o nome vai a partir do ponto, 0 (direita), 90 (baixo), 180 (esquerda) ou 270 (cima) |
| `definicao` | só em peças em caixa (`mcu`, `subckt`, Fase 8): título, pinos (`nome`, `funcao`, `liga`, `lado`), comportamento (`microcontrolador` ou `subcircuito`), e `chip`, `clock`, `programa` (caminho do `.hex`/`.elf`), `passo`, `led_placa`, `led_tipo`, `regulador`, `adc` ou `modelo_nome`, `modelo_texto`. Mesmos campos da seção `[caixa]` de [formato-biblioteca.md](formato-biblioteca.md) |
| `pontas` | pontas de prova: `tensao` num ponto de um fio ou pino, `corrente` num componente, `multimetro+` e `multimetro-` (pontas vermelha e preta do painel do multímetro, no máximo uma de cada) |

## Regras de ligação

- A ponta de um fio ligada a um pino, a outra ponta de fio ou ao meio de
  outro fio forma uma ligação (junção, desenhada com um ponto).
- Fios que só se cruzam **não** se ligam.
- Dois pinos no mesmo ponto ficam ligados.

## Pinos dos símbolos (posição local, antes de girar)

| Tipo | Pinos |
|---|---|
| resistor, capacitor, indutor | `1` em (−3, 0), `2` em (3, 0) |
| fontes (`v*`, `i*`) | `+` em (0, −4), `−` em (0, 4) |
| terra | (0, 0) |

O campo `versao` aumenta quando o formato mudar de um jeito que versões
antigas não entendam. Versões novas do programa continuam abrindo
arquivos antigos.

**Versão 2 (Fase 5).** O nível de precisão (`precisao`) passou a mudar a
simulação. Cada componente pode ter também:

- `niveis`: os níveis que ele oferece (`["basico", "intermediario"]`), só
  quando não são os três;
- `limites`: os valores máximos do datasheet, por exemplo
  `{"vmax": 100, "imax": 0.2, "pmax": 0.5, "tjmax": 175}`;
- `faixas`: o mín. e o máx. do datasheet por parâmetro, usados pelo Monte
  Carlo, por exemplo `{"is": [1e-9, 5e-9]}`.

- `modelo_externo` (Fase 6): o modelo importado de um componente, para o
  desenho abrir igual neste computador:
  `{"nome": "1N4148", "subckt": true, "texto": ".SUBCKT 1N4148 1 2 ..."}`.
  É o arquivo do usuário: não compartilhe um `.simc` com modelo de
  fabricante cuja licença não permite.

Capacitor e indutor ganharam o parâmetro `tolerance` (%, padrão 10), como o
resistor (padrão 5): é a faixa do sorteio no Monte Carlo.

Ao abrir um arquivo da versão 1, os componentes marcados `basico` continuam
usando todos os parâmetros, como antes.
