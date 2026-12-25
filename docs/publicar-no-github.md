# Publicar no GitHub

## Receber os defeitos

As pessoas contam os defeitos na aba **Issues** do repositório. Os formulários em
português, inglês e chinês já estão em `.github/ISSUE_TEMPLATE/` e aparecem sozinhos.

1. Em **Settings → General → Features**, confira se **Issues** está marcado.
2. O endereço do repositório fica no arquivo `CMakeLists.txt`, perto do começo:

   ```cmake
   set(SIMC_REPOSITORY "https://github.com/Dark1809/PiscaLab")
   ```

   Com ele, a janela **Ajuda → Relatar um defeito…** tem o botão **Abrir o formulário**, que
   abre a página certa já preenchida, e o app avisa das versões novas. Se o repositório
   mudar de nome ou de dono, troque a linha antes de gerar o instalador.
3. Para receber um e-mail a cada relato, clique em **Watch → All Activity** no repositório.

## A página do projeto (GitHub Pages)

A pasta `docs/` já tem a página pronta: `index.html` (português), `en.html` e
`zh-TW.html`. Para ligar, com o repositório público:

1. No repositório, abra **Settings → Pages**.
2. Em **Source**, escolha **Deploy from a branch**.
3. Escolha a branch **main** e a pasta **/docs**, e clique em **Save**.
4. Espere alguns minutos. O endereço aparece ali mesmo:
   `https://dark1809.github.io/PiscaLab/`.
5. Na página inicial do repositório, clique na engrenagem ao lado de **About** e
   cole o endereço em **Website**, para as pessoas acharem.

**Como o idioma é escolhido.** O endereço principal olha os idiomas do navegador, na
ordem de preferência da pessoa, e abre o primeiro que existe: português, inglês ou chinês.
Se nenhum existir, fica em português. Quem clica num idioma no alto da página fica com
ele nas próximas visitas, guardado só no navegador da pessoa.

Os botões de download, projeto e ajuda descobrem o endereço do repositório sozinhos.
Com um domínio próprio isso não funciona, e eles abrem o manual: escreva o endereço do
repositório em `docs/site/site.js`.

O `README.md` do repositório não muda de idioma sozinho: o GitHub não tem isso. Ele abre
em português e tem os links dos outros idiomas no topo.

## O instalador

O botão **Baixar o PiscaLab** abre a página **Releases**:

1. Rode `make deb` e `make appimage`. Eles criam `PiscaLab.deb`, `PiscaLab.AppImage` e
   `PiscaLab-fontes.tar` em `build-docker/`.
2. No repositório, abra **Releases → Draft a new release**.
3. Crie uma etiqueta, por exemplo `v0.1.0`, e anexe **os três** arquivos. As licenças
   pedem que as fontes fiquem junto dos instaladores.
4. Clique em **Publish release**.

## Lançar uma versão nova

O PiscaLab das pessoas pergunta ao GitHub, uma vez por dia, qual é a última versão em
**Releases**. Se for maior que a delas, aparece o botão **Atualizar para…** no alto da
janela. Para isso funcionar, a cada versão:

1. Aumente o número em `CMakeLists.txt`: `project(PiscaLab VERSION 0.2.0 …)`.
2. Rode `make deb` e `make appimage`.
3. Crie a release com a etiqueta do **mesmo número**, por exemplo `v0.2.0`, e escreva o que
   mudou. Etiquetas com texto, como `v0.2.0-beta`, e releases marcadas como *pre-release*
   não geram aviso.
