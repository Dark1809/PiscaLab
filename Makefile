# SPDX-License-Identifier: GPL-3.0-or-later
# Shortcuts over CMake so nobody has to type the build commands by hand.
#   make all      everything a new version needs: packages, ESP32 simulator,
#                 application and tests; redoes only what changed
#   make          compile only the application
#   make test     compile and run the automated tests
#   make run      compile and open the application
#   make esp32    download and build the ESP32 simulator (once, takes minutes)
#   make deb      the package people install with two clicks (docs/instalar.md)
#   make appimage one file that runs on any Linux, without installing
#   make docker   one installer file, for people who do not compile
#   make deps     install the Ubuntu/Mint packages (asks for sudo)
#   make textos   collect the texts of the interface for translation
#   make ci       clean build + tests in a separate folder (local CI)
#   make clean    remove the build folder
#   make limpar-pc  take away everything compiling left on this computer

BUILD_DIR  ?= build
BUILD_TYPE ?= RelWithDebInfo
JOBS       ?= $(shell nproc 2>/dev/null || echo 4)
APP        := $(BUILD_DIR)/bin/simcircuito

.DEFAULT_GOAL := build

.PHONY: all configure build test run sem-atalho esp32 textos deb appimage docker deps install clean limpar-pc rebuild ci help \
    deps-faltando esp32-opcional testes-se-mudou

# The steps of "make all", in order. A new part of the project adds its own
# here: a target that does nothing when it is already up to date.
ALL_STEPS := deps-faltando esp32-opcional build testes-se-mudou

all:
	@for step in $(ALL_STEPS); do \
	    $(MAKE) --no-print-directory $$step || exit 1; \
	done
	@echo
	@echo "Tudo em dia. Para abrir: clique no icone do PiscaLab, ou rode make run"

# Always (re)configure: it takes a second when nothing changed, and it
# recovers a build folder left half-done by an earlier failed configure
# (for example, "make" run before "make deps"). CMake refuses a build folder
# made under another path, so say what to do when the project was moved.
configure:
	@old=$$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$(BUILD_DIR)/CMakeCache.txt" 2>/dev/null); \
	if [ -n "$$old" ] && ! [ "$$old" -ef . ]; then \
	    echo "A pasta do projeto mudou de nome ou de lugar, e a compilacao antiga nao serve mais."; \
	    echo "Seu codigo esta certo. Rode:"; \
	    echo; \
	    echo "    cd \"$(CURDIR)\""; \
	    echo "    make rebuild"; \
	    echo; \
	    exit 1; \
	fi
	@sh tools/mudancas.sh "$(BUILD_DIR)"
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)

build: configure
	cmake --build $(BUILD_DIR) -j$(JOBS)
	@echo
	@echo "Executavel pronto: $(APP)"
	@echo "Versao compilada: $$(git log -1 --format='%h %s' 2>/dev/null || echo 'sem git')"
	@sh tools/atalho.sh criar "$(APP)" || true
	@echo "Para abrir: clique no icone do PiscaLab, ou rode make run"
	@test -x build-esp32/dist/qemu-system-xtensa || \
	    echo "ESP32: o simulador dele ainda nao foi compilado. Rode: make esp32 (uma vez so)"

test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

# Runs the tests again only if something they use changed since they passed.
TESTS_OK := $(BUILD_DIR)/testes-ok
testes-se-mudou:
	@if [ -e "$(TESTS_OK)" ] && [ -z "$$(find $(wildcard $(BUILD_DIR)/bin data examples tests build-esp32/dist) -newer "$(TESTS_OK)" -print -quit)" ]; then \
	    echo "Testes: nada mudou desde a ultima vez que passaram."; \
	elif QT_QPA_PLATFORM=offscreen ctest --test-dir $(BUILD_DIR) --output-on-failure; then \
	    touch "$(TESTS_OK)"; \
	else \
	    echo; \
	    echo "Algum teste falhou (veja acima). O PiscaLab foi compilado e abre, mas algo pode nao funcionar."; \
	    exit 1; \
	fi

run: build
	./$(APP)

# New packages here also go in docker/Dockerfile.
DEPS := build-essential cmake pkg-config qt6-base-dev \
    libngspice0-dev ngspice catch2 libtomlplusplus-dev libzip-dev \
    libsimavr-dev libelf-dev libpoppler-qt6-dev \
    qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools qt6-translations-l10n fonts-noto-cjk \
    git ninja-build python3-venv flex bison libglib2.0-dev \
    libpixman-1-dev libslirp-dev libgcrypt20-dev

deps:
	sudo apt update
	sudo apt install -y $(DEPS)

# Asks for the password only when a package is really missing.
deps-faltando:
	@if ! command -v dpkg-query >/dev/null; then \
	    echo "Pacotes: este sistema nao usa apt; instale as dependencias por conta propria."; exit 0; \
	fi; \
	missing=; \
	for p in $(DEPS); do \
	    [ "$$(dpkg-query -W -f='$${db:Status-Status}' $$p 2>/dev/null)" = installed ] || missing="$$missing $$p"; \
	done; \
	if [ -z "$$missing" ]; then echo "Pacotes: nada a instalar."; exit 0; fi; \
	echo "Pacotes que faltam:$$missing"; \
	if ! { sudo apt update && sudo apt install -y $$missing; }; then \
	    echo "Nao consegui instalar os pacotes. Confira a internet e a senha e rode make all de novo."; exit 1; \
	fi

# The ESP32 simulator is a program of its own (docs/esp32-qemu.md). This is
# the only target that downloads anything; without it everything else works.
esp32:
	sh tools/qemu-esp32/build.sh build-esp32

# Without internet the ESP32 has to wait, but the rest does not.
esp32-opcional:
	@sh tools/qemu-esp32/build.sh build-esp32 || \
	    echo "Aviso: o simulador do ESP32 ficou para depois; o resto continua. Para tentar de novo: make esp32"

# Updates data/idiomas/*.ts with the texts of the code (docs/traducao.md).
textos:
	python3 tools/idiomas/atualizar.py

# The package for Ubuntu 24.04 / Mint 22, built inside Docker.
deb:
	bash docker/empacotar.sh deb

# One file that runs on any Linux without installing. Needs Docker.
appimage:
	bash docker/empacotar.sh appimage

# One installer file with everything inside (docs/docker.md). Needs Docker.
docker:
	bash docker/empacotar.sh

# Takes away the icons that "make" puts in the menu and on the desktop.
sem-atalho:
	sh tools/atalho.sh remover

install: build
	sudo cmake --install $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)

# To try the .deb on a computer as clean as a new user's. Shows the list and
# asks first; the code and what the person saved stay (docs/instalar.md).
limpar-pc:
	@sh tools/limpar-pc.sh $(DEPS)

rebuild: clean build

# Local continuous integration: builds from scratch in its own folder and
# runs every test, exactly as a clean machine would.
ci:
	rm -rf build-ci
	cmake -S . -B build-ci -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build build-ci -j$(JOBS)
	QT_QPA_PLATFORM=offscreen ctest --test-dir build-ci --output-on-failure
	rm -rf build-ci
	@echo "CI local: tudo certo."

help:
	@echo "make all     faz tudo: pacotes, ESP32, aplicativo e testes (so refaz o que mudou)"
	@echo "make         compila so o aplicativo"
	@echo "make test    compila e roda os testes"
	@echo "make run     compila e abre o simulador"
	@echo "make esp32   baixa e compila o simulador do ESP32 (uma vez so)"
	@echo "make textos  junta os textos da interface para traduzir"
	@echo "make deb     gera o pacote que instala com dois cliques (precisa do Docker)"
	@echo "make docker  gera um instalador unico, com tudo dentro (precisa do Docker)"
	@echo "make deps    instala as dependencias (pede sudo)"
	@echo "make install instala em /usr/local (pede sudo)"
	@echo "make sem-atalho tira o icone do menu e da area de trabalho"
	@echo "make clean   apaga a pasta build"
	@echo "make limpar-pc tira do computador tudo o que a compilacao trouxe (mostra e pergunta antes)"
	@echo "make rebuild apaga e compila de novo"
	@echo "make ci      compila do zero numa pasta separada e roda os testes"
