# syntax=docker/dockerfile:1
# SPDX-License-Identifier: GPL-3.0-or-later
# This file is part of PiscaLab.
# Copyright (C) 2026 The PiscaLab contributors
#
# PiscaLab.AppImage: one file that runs on any 64-bit Linux without installing
# (docs/instalar.md). Use "make appimage".
#
# A program only runs on systems with a C library as new as the one it was
# built with, so everything is compiled on an old system, Ubuntu 22.04. What is
# missing or too old there comes from the sources of Ubuntu 24.04.

FROM ubuntu:24.04 AS sources
RUN sed -i 's/^Types: deb$/Types: deb deb-src/' /etc/apt/sources.list.d/ubuntu.sources \
 && apt-get update && apt-get install -y --no-install-recommends dpkg-dev \
 && mkdir /sources && cd /sources \
 && for p in ngspice poppler tomlplusplus catch2 qt6-base qt6-tools qt6-translations; do apt-get source "$p" && mv "$p"-*/ "$p" || exit 1; done

FROM ubuntu:22.04 AS base
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build pkg-config git ca-certificates curl locales python3 python3-venv python3-tomli \
    bison flex autoconf automake libtool \
    libx11-dev libx11-xcb-dev libxcb1-dev libxcb-cursor-dev libxcb-glx0-dev libxcb-icccm4-dev libxcb-image0-dev \
    libxcb-keysyms1-dev libxcb-randr0-dev libxcb-render-util0-dev libxcb-shape0-dev libxcb-shm0-dev \
    libxcb-sync-dev libxcb-util-dev libxcb-xfixes0-dev libxcb-xinerama0-dev libxcb-xinput-dev libxcb-xkb-dev \
    libxkbcommon-dev libxkbcommon-x11-dev libxrender-dev libdbus-1-dev libatspi2.0-dev libssl-dev libpcre2-dev zlib1g-dev \
    libharfbuzz-dev libdouble-conversion-dev libzstd-dev libb2-dev libzip-dev libsimavr-dev libelf-dev \
    libfreetype-dev libfontconfig-dev libjpeg-dev libopenjp2-7-dev libboost-dev liblcms2-dev libpng-dev \
    libglib2.0-dev libpixman-1-dev libslirp-dev libgcrypt20-dev \
    fonts-dejavu-core patchelf squashfs-tools libssl3 \
 && localedef -i pt_BR -f UTF-8 pt_BR.UTF-8

# --- ESP32 simulator (QEMU): slow to build, so it only depends on its folder
FROM base AS esp32
COPY tools/qemu-esp32 /src/tools/qemu-esp32
RUN sh /src/tools/qemu-esp32/build.sh /esp32

# The same Qt the program is tested with, only with the parts it uses.
FROM base AS qt
COPY --from=sources /sources/qt6-base /sources/qt6-base
COPY --from=sources /sources/qt6-tools /sources/qt6-tools
COPY --from=sources /sources/qt6-translations /sources/qt6-translations
RUN cmake -G Ninja -S /sources/qt6-base -B /b/qt -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local \
    -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF -DINPUT_opengl=no -DFEATURE_vulkan=OFF -DFEATURE_sql=OFF \
    -DFEATURE_icu=OFF -DFEATURE_gtk3=OFF -DFEATURE_linuxfb=OFF -DFEATURE_vnc=OFF -DFEATURE_eglfs=OFF \
    -DFEATURE_xcb=ON -DFEATURE_xcb_xinput=ON -DFEATURE_openssl_linked=OFF -DFEATURE_dbus=ON -DFEATURE_fontconfig=ON \
 && cmake --build /b/qt && cmake --install /b/qt \
 && cmake -G Ninja -S /sources/qt6-tools -B /b/tools -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/usr/local \
    -DCMAKE_INSTALL_PREFIX=/usr/local -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF -DFEATURE_assistant=OFF \
    -DFEATURE_designer=OFF -DFEATURE_qdoc=OFF -DFEATURE_clang=OFF -DFEATURE_qtdiag=OFF -DFEATURE_qtplugininfo=OFF \
 && cmake --build /b/tools && cmake --install /b/tools \
 && cmake -G Ninja -S /sources/qt6-translations -B /b/tr -DCMAKE_PREFIX_PATH=/usr/local -DCMAKE_INSTALL_PREFIX=/usr/local \
 && cmake --build /b/tr && cmake --install /b/tr

FROM base AS libraries
COPY --from=qt /usr/local /usr/local
COPY --from=sources /sources /sources
RUN cd /sources/ngspice && { [ -x configure ] || ./autogen.sh; } && mkdir b && cd b \
 && ../configure --prefix=/usr/local --with-ngshared --enable-xspice --enable-cider --disable-debug \
 && make -j"$(nproc)" && make install
RUN cmake -G Ninja -S /sources/poppler -B /b/poppler -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local \
    -DENABLE_QT6=ON -DENABLE_QT5=OFF -DENABLE_GLIB=OFF -DENABLE_CPP=OFF -DENABLE_UTILS=OFF -DENABLE_NSS3=OFF \
    -DENABLE_GPGME=OFF -DENABLE_LIBCURL=OFF -DENABLE_LIBTIFF=OFF -DBUILD_QT6_TESTS=OFF -DBUILD_MANUAL_TESTS=OFF \
    -DBUILD_CPP_TESTS=OFF -DBUILD_GTK_TESTS=OFF -DRUN_GPERF_IF_PRESENT=OFF \
 && cmake --build /b/poppler && cmake --install /b/poppler
RUN cmake -G Ninja -S /sources/catch2 -B /b/catch2 -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
 && cmake --build /b/catch2 && cmake --install /b/catch2 \
 && cp -r /sources/tomlplusplus/include/toml++ /usr/local/include/ \
 && printf 'Name: tomlplusplus\nDescription: TOML\nVersion: 3\nCflags: -I/usr/local/include\n' \
    >/usr/local/lib/pkgconfig/tomlplusplus.pc \
 && ldconfig

# --- The application, checked by its tests on this system too ---------------
FROM libraries AS build
COPY . /src
COPY --from=esp32 /esp32/dist /src/build-esp32/dist
WORKDIR /src
RUN cmake -G Ninja -S . -B /build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DSIMC_WITH_SIMAVR=ON \
 && cmake --build /build \
 && QT_QPA_PLATFORM=offscreen ctest --test-dir /build -j"$(nproc)" --output-on-failure \
 && DESTDIR=/AppDir cmake --install /build --strip

# The small program at the start of the file, which opens the rest.
ADD --checksum=sha256:2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d \
    https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 /runtime
RUN sh appimage/montar.sh /AppDir /runtime /out

# Source code that goes along with the file (THIRD_PARTY.md).
FROM ubuntu:22.04 AS simavr-source
RUN sed -i 's/^# deb-src/deb-src/' /etc/apt/sources.list && apt-get update \
 && apt-get install -y --no-install-recommends dpkg-dev \
 && mkdir /sources && cd /sources && apt-get source --download-only simavr
FROM scratch AS library-source
COPY --from=sources /sources/*.dsc /sources/*.tar.* /
COPY --from=simavr-source /sources/ /

FROM scratch AS appimage
COPY --from=build /out/ /
