# Instalar com dois cliques (PiscaLab.deb)

Para Linux Mint 22 e Ubuntu 24.04, de 64 bits (Intel ou AMD).

1. Dê **dois cliques** no arquivo `PiscaLab.deb`.
2. Clique em **Instalar** e digite a sua senha.
3. O ícone do **PiscaLab** aparece na área de trabalho e no menu do sistema.
   Clique nele para abrir.

Precisa de internet só na instalação: o sistema baixa sozinho o Qt, o ngspice
e as outras bibliotecas. O simulador do ESP32 já vai dentro do pacote.

- **Atualizar:** dois cliques no arquivo novo. Seus circuitos continuam lá.
- **Remover:** no menu do sistema, abra **Desinstalar PiscaLab**. Ele tira o
  programa e também os pacotes que vieram junto com ele e que nenhum outro
  programa usa. Seus circuitos e a sua biblioteca (`~/.local/share/simcircuito`)
  não são apagados. Se você remover pelo gerenciador de programas ou com
  `sudo apt remove piscalab`, os pacotes que vieram junto ficam; para tirá-los,
  `sudo apt autoremove`.
- O arquivo `PiscaLab.deb` é só o instalador: depois de instalar, pode apagar.
- Se o arquivo abrir como pasta compactada, clique nele com o botão direito e
  escolha abrir com o instalador de pacotes (ou "Central de Aplicativos").
- Se você já usava o instalador com Docker, remova aquele
  (`~/.local/bin/simcircuito --desinstalar`) para não ficar com dois ícones.

## Quem compila o código

O `make` põe o mesmo ícone no menu e na área de trabalho, apontando para o
programa que você compilou. A pasta do projeto pode ter espaços e acentos. Se
você apagar o ícone da área de trabalho, ele não volta sozinho. Se mudar a pasta
de lugar, rode `make` de novo. Para tirar os ícones: `make sem-atalho`.

## Testar o pacote num computador que já compilou

    make limpar-pc

Ele mostra uma lista e só apaga depois que você digitar `sim`:

- as pastas da compilação, o simulador do ESP32 e os ícones do programa compilado;
- os pacotes que entraram **por causa do PiscaLab**. Ele descobre isso no
  registro do apt (`/var/log/apt/history.log`). Um pacote que já existia antes, ou
  que outro programa usa, fica.

O código, os circuitos salvos, a sua biblioteca e as configurações não são
tocados. Depois instale o `PiscaLab.deb` com dois cliques. Para voltar a
compilar, `make all` baixa tudo de novo.

## Quem gera o pacote

    make deb

Precisa do Docker com o `docker-buildx`: a compilação e os testes rodam num
Ubuntu 24.04 limpo, seja qual for o seu sistema. O resultado fica em
`build-docker/`:

- `PiscaLab.deb`: o pacote, para entregar às pessoas;
- `PiscaLab-fontes.tar`: o código-fonte do app e do QEMU, que as licenças pedem
  para ficar disponível **junto** (`THIRD_PARTY.md`).

## Como funciona por dentro

- `docker/Dockerfile` compila e testa o app; `deb/montar.sh` arruma os arquivos
  no formato do sistema e descobre sozinho de quais pacotes o app depende.
- `deb/piscalab.desktop` é o ícone do menu.
- `deb/postinst` copia o ícone para a área de trabalho de quem está instalando,
  só na primeira instalação. `deb/prerm` tira esse ícone ao remover.
- `deb/desinstalar` é o **Desinstalar PiscaLab** do menu. Ele compara o que o apt
  considera sem uso antes e depois de tirar o PiscaLab, e remove só a diferença.
- `tools/atalho.sh` faz o ícone de quem compila com `make`.
- A versão do pacote leva a data do último commit, para o sistema saber qual é
  mais novo.
