# syntax=docker/dockerfile:1
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# The simulator with everything it needs, for people who do not want to
# install packages or compile (docs/docker.md). Use "make docker".

# --- ESP32 simulator (QEMU): slow to build, so it only depends on its folder
FROM ubuntu:24.04 AS esp32
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential pkg-config git ca-certificates ninja-build python3 python3-venv flex bison \
    libglib2.0-dev libpixman-1-dev libslirp-dev libgcrypt20-dev
COPY tools/qemu-esp32 /src/tools/qemu-esp32
RUN sh /src/tools/qemu-esp32/build.sh /esp32

# The exact QEMU source that was compiled, which the GPL asks to go along.
FROM esp32 AS qemu-source
RUN tar -C /root/.cache/simcircuito --exclude=qemu-esp32/build --exclude=.git \
    -cJf /qemu-esp32-fonte.tar.xz qemu-esp32
FROM scratch AS source
COPY --from=qemu-source /qemu-esp32-fonte.tar.xz /

# --- The application, built from the project and checked by its tests -------
FROM ubuntu:24.04 AS build
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential cmake pkg-config git locales qt6-base-dev libngspice0-dev ngspice catch2 \
    libtomlplusplus-dev libzip-dev libsimavr-dev libelf-dev libpoppler-qt6-dev \
    qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
    libglib2.0-0t64 libpixman-1-0 libslirp0 libgcrypt20 fonts-dejavu-core \
 && localedef -i pt_BR -f UTF-8 pt_BR.UTF-8
COPY . /src
COPY --from=esp32 /esp32/dist /src/build-esp32/dist
WORKDIR /src
RUN cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DSIMC_WITH_SIMAVR=ON \
 && cmake --build /build -j"$(nproc)" \
 && QT_QPA_PLATFORM=offscreen ctest --test-dir /build --output-on-failure \
 && DESTDIR=/install cmake --install /build --strip

# --- The same files as a .deb, to install with two clicks ("make deb") -------
FROM build AS deb-build
RUN sh deb/montar.sh /install /deb
FROM scratch AS deb
COPY --from=deb-build /deb/ /

# --- What goes to the user: only the programs and the libraries they load ---
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    locales tzdata fonts-dejavu-core fonts-wqy-zenhei qt6-qpa-plugins libqt6widgets6t64 qt6-translations-l10n \
    libngspice0 ngspice libtomlplusplus3t64 libzip4t64 libsimavr2 libelf1t64 libpoppler-qt6-3t64 \
    libglib2.0-0t64 libpixman-1-0 libslirp0 libgcrypt20 \
 && for l in pt_BR en_US zh_TW; do localedef -i $l -f UTF-8 $l.UTF-8 || exit 1; done \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build /install/ /
# A missing library should stop the build here, not on the user's computer.
RUN for f in /usr/bin/simcircuito /usr/lib/simcircuito/qemu-esp32/qemu-system-*; do \
        ldd "$f" >/tmp/ldd && ! grep "not found" /tmp/ldd || exit 1; done; rm /tmp/ldd
ENV LANG=pt_BR.UTF-8 QT_QPA_PLATFORM=xcb QT_X11_NO_MITSHM=1 QT_XCB_NO_MITSHM=1
ENTRYPOINT ["/usr/bin/simcircuito"]
