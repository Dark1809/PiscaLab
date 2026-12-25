# Marca: nome, frase e logo

- **Nome:** PiscaLab. **Frase:** "Simulador de circuitos eletrônicos e embarcados".
- Tudo o que a interface mostra da marca sai de `src/ui/Brand.cpp`.

## Os dois desenhos

| Desenho | O que tem | Onde aparece |
|---|---|---|
| Chip (principal) | frasco com um chip e um raio; "Lab" dentro de um chip | tela inicial e ícone da janela |
| Trilhas | frasco com raio e trilhas; o "L" termina em um resistor | Ajuda → Sobre |

As perninhas são os terminais de um componente. Abaixo de 40 pixels o frasco
mostra só o raio, para continuar legível.

## Cores por tema

`Brand::colors(tema)` devolve as cores de cada tema: `escuro`, `claro`,
`papel`, `violeta` e `contraste`. Um tema desconhecido usa as do escuro. O
ícone da janela não muda: fica sempre sobre o fundo escuro dele.

## Arquivos prontos

`data/marca/` tem o ícone e o logo em SVG, para atalho, site ou pacote.
