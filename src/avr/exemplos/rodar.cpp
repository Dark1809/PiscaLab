// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Runs a program (.bin) for a while and tells what it does with the pins and
// with the serial port:
//
//     rodar atmega328p pisca.bin 2        (chip, program, seconds)
#include "simc/avr/Machine.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

int main(int argc, char** argv) {
    using namespace simc::avr;
    if (argc < 3) {
        std::printf("uso: %s <chip> <programa.bin> [segundos]\nchips:", argv[0]);
        for (const auto& c : chips()) std::printf(" %s", c.id.c_str());
        std::printf("\n");
        return 1;
    }
    const ChipData* data = chip(argv[1]);
    std::ifstream file(argv[2], std::ios::binary);
    const std::vector<std::uint8_t> program((std::istreambuf_iterator<char>(file)), {});
    if (!data || program.empty()) {
        std::printf("chip desconhecido ou programa vazio\n");
        return 1;
    }

    const double clock = 16e6;
    Machine avr(*data, clock);
    avr.loadFlash(program);
    // Pins the chip drives in another way: `changed` has one bit for each.
    avr.onOutput = [&](int port, std::uint8_t changed) {
        const PortState& p = avr.port(port);
        for (int bit = 0; bit < 8; ++bit)
            if (changed & p.out & (1 << bit))
                std::printf("%9.3f ms  P%c%d = %d\n", double(avr.now()) / clock * 1e3, 'A' + port, bit, p.drive >> bit & 1);
    };
    avr.onSerial = [&](int usart, std::uint8_t byte) {
        std::printf("%9.3f ms  serial %d: 0x%02X\n", double(avr.now()) / clock * 1e3, usart, unsigned(byte));
    };
    const double seconds = argc > 3 ? std::atof(argv[3]) : 1.0;
    if (!avr.run(Cycle(seconds * clock))) std::printf("o programa saiu do proprio codigo\n");
    return 0;
}
