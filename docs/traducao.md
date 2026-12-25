# Idiomas e temas

## Idiomas

Os textos do código estão em português. As traduções ficam em
`data/idiomas/`, um arquivo por idioma, no formato do Qt Linguist:

- `piscalab_en.ts`: inglês
- `piscalab_zh_TW.ts`: mandarim tradicional (termos usados em Taiwan)

Na compilação eles viram arquivos `.qm`, que vão dentro do executável.

### Quando um texto novo entra no código

1. Escreva em português e passe por `tr("…")`. Nos módulos sem Qt, use
   `simc::translate("Core", "…")` (`simc/core/Text.h`).
2. Rode `make textos`. Ele junta os textos do código e os nomes,
   descrições e pinos da biblioteca básica, e põe os novos nos `.ts`,
   marcados como não traduzidos.
3. Traduza com o Qt Linguist (`linguist data/idiomas/piscalab_en.ts`) ou
   num editor de texto. Mantenha `%1`, `%n`, `<b>` e as quebras de linha.
4. `make test` falha se faltar uma tradução, se uma marca sumir ou se uma
   tela mostrar texto em português em outro idioma.

### Acrescentar um idioma

Copie um `.ts`, troque o `language`, traduza, e acrescente uma linha em
`Language::all()` (`src/ui/Language.cpp`).

As traduções para inglês e mandarim foram feitas junto com o programa e
ainda não passaram por um falante nativo. Correções são bem-vindas.

## Temas

`src/ui/Theme.cpp` tem os cinco temas. No código, toda cor é escrita como
ela é no tema escuro e passa por `themed(0xRRGGBB)` ou, em folhas de
estilo, por `themedCss(…)`:

- cinzas (fundos, bordas, textos) são trocados pela escala do tema;
- as outras cores mantêm o tom e ficam mais claras ou escuras até dar para
  ler sobre o fundo.

Não guarde o resultado numa variável `static`: o tema pode mudar. Visores
(multímetro) e marcas sobre a página do PDF não mudam com o tema.
Para criar um tema, acrescente uma linha em `kThemes` com as 13 cores da
escala, e uma paleta para o logo em `Brand::colors()`.
