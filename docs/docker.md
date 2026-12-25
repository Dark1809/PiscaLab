# Usar o simulador sem compilar (Docker)

No Linux Mint 22 e no Ubuntu 24.04 é mais fácil usar o `PiscaLab.deb`, que
instala com dois cliques: veja [instalar.md](instalar.md).

O `make docker` gera **um arquivo** com o simulador e tudo de que ele precisa:
Qt, ngspice, simavr (AVR) e o simulador do ESP32. Quem recebe não baixa
código, não instala dependências e não compila nada.

## Para quem vai usar

Precisa de Linux Mint ou Ubuntu de 64 bits (Intel ou AMD).

1. Guarde o arquivo `PiscaLab-docker.run` em qualquer pasta.
2. Clique com o botão direito num espaço vazio dessa pasta e escolha
   **Abrir no terminal**.
3. Digite:

        bash PiscaLab-docker.run

4. Responda **S** às perguntas e digite a sua senha se ele pedir. Se o Docker
   não estiver instalado, o instalador cuida disso (só aí usa a internet).
5. Abra o menu do sistema e procure por **PiscaLab**.

Para atualizar, rode o instalador novo do mesmo jeito. Para remover:

    ~/.local/bin/simcircuito --desinstalar

Atualizar ou remover não mexe nos seus circuitos nem na sua biblioteca
(`~/.local/share/simcircuito`).

### Se algo der errado

| Mensagem | O que fazer |
|---|---|
| "não tem permissão para usar o Docker" | Rode `sudo usermod -aG docker $USER`, saia da sessão e entre de novo |
| "o Docker não está rodando" | Rode `sudo systemctl enable --now docker` |
| "Não encontrei a tela" | Abra pelo menu, não por SSH |

Use o Docker do sistema (`docker.io` ou o pacote oficial). O Docker Desktop e
o Docker instalado por *snap* rodam isolados e podem não alcançar a tela.

O grupo `docker` dá, na prática, poder de administrador a quem está nele. O
instalador avisa e pergunta antes de colocar o usuário no grupo.

## Para quem gera o arquivo

    make docker

Precisa do Docker com o `docker-buildx`, da internet e de alguns GB livres. Na primeira vez compila
também o QEMU do ESP32, que demora; depois o Docker reaproveita essa parte. Os
testes rodam dentro da imagem: se um falhar, o arquivo não sai. O resultado
fica em `build-docker/`:

- `PiscaLab-docker.run`: o instalador, para entregar às pessoas;
- `PiscaLab-fontes.tar`: o código-fonte do app e do QEMU. As licenças pedem
  que ele fique disponível **junto** com o instalador (`THIRD_PARTY.md`).

O nome no menu fica em `docker/app.conf`; dentro do app, em `src/ui/Brand.cpp`.
Ao trocar o nome, mude os dois.

## Como funciona por dentro

- `docker/Dockerfile` tem três partes: compila o QEMU, compila e testa o app, e
  monta a imagem final só com os programas e as bibliotecas que eles usam.
- `docker/empacotar.sh` guarda a imagem no fim do instalador
  (`docker/instalador.sh`), por isso é um arquivo só.
- O instalador carrega a imagem no Docker e cria o atalho do menu e o comando
  `~/.local/bin/simcircuito` (`docker/abrir.sh`).
- Esse comando abre a janela na tela do usuário (X11, ou XWayland numa sessão
  Wayland). O programa roda com o usuário normal, sem internet e sem poderes de
  administrador. Ele enxerga a pasta pessoal e os discos em `/media`, `/mnt` e
  `/run/media`, nos mesmos caminhos de sempre, para abrir e salvar arquivos.

O usuário entra num `/etc/passwd` temporário da imagem, porque o ngspice fecha
sozinho quando não acha o nome de quem está rodando.

Limite conhecido: o botão que abre a pasta de uma biblioteca no gerenciador de
arquivos não funciona dentro do Docker.
