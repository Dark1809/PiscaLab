// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The SPI hardware of the AVR with something that answers: other chips and an
// SD card. And several chips on the same wires.
#include "simc/core/BoxPart.h"
#include "simc/core/CardDisk.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/SdCard.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace simc;

namespace {
const std::string kData = SIMC_SOURCE_DIR "/tests/data/";

struct Board {
    Circuit c;
    std::vector<BoxPart*> chips;
    Component *v, *gnd, *card = nullptr;
    McuCoSim sim{50e-6};
    ChipMemory kept; // on the card
    SimulationResult result;
    std::map<std::string, std::string> serial;

    explicit Board(int count, bool withCard = false) {
        gnd = &c.add<Ground>();
        v = &c.add<VoltageSource>("V1", DcWave{5.0});
        c.connect(v->pin("-"), gnd->pin(0));
        for (int k = 1; k <= count; ++k) {
            BoxPart* u = &c.add<BoxPart>("U" + std::to_string(k), atmega328pDefinition());
            chips.push_back(u);
            for (int i = 0; i < u->pinCount(); ++i) {
                const std::string t = u->definition().pins[size_t(i)].target;
                if (t == "GND") c.connect(u->pin(i), gnd->pin(0));
                if (t == "VCC" || t == "AVCC" || t == "RESET") c.connect(u->pin(i), v->pin("+"));
            }
        }
        if (!withCard) return;
        card = &c.adopt(ComponentFactory::create("sdcard", "SD1"));
        c.connect(card->pin("GND"), gnd->pin(0));
        c.connect(card->pin("VCC"), v->pin("+"));
    }
    void wireCard(const char* miso = "PB4", const char* mosi = "PB3") {
        c.connect(card->pin("MISO"), pin(1, miso));
        c.connect(card->pin("MOSI"), pin(1, mosi));
        c.connect(card->pin("SCK"), pin(1, "PB5"));
        c.connect(card->pin("CS"), pin(1, "PB2"));
    }
    PinRef pin(int chip, const std::string& target) {
        BoxPart* u = chips.at(size_t(chip - 1));
        for (int i = 0; i < u->pinCount(); ++i)
            if (u->definition().pins[size_t(i)].target == target) return u->pin(i);
        FAIL(target);
        return u->pin(0);
    }
    void wire(int a, const std::string& pa, int b, const std::string& pb) { c.connect(pin(a, pa), pin(b, pb)); }
    // Seconds on the wall for one of the simulation.
    double run(double time, const std::vector<std::string>& programs) {
        Diagnostics d;
        markOpenPins(c, c.resolveNets(d));
        TranAnalysis tran = TranAnalysis::fromSamples(time, 1000);
        tran.maxStep = 50e-6;
        const Netlist nl = NetlistGenerator::generate(c, tran, d, "card");
        const auto nodes = [&](Component* part) {
            std::vector<std::string> out;
            for (int i = 0; i < part->pinCount(); ++i) out.push_back(nl.nets.netOf(part->pin(i)));
            return out;
        };
        for (size_t k = 0; k < chips.size(); ++k) {
            std::string error;
            auto backend = mcu::createBackend("atmega328p", 16e6, (std::filesystem::path(kData) / programs[std::min(k, programs.size() - 1)]).string(), error);
            INFO(error);
            REQUIRE(backend);
            sim.addChip(*chips[k], nodes(chips[k]), std::move(backend));
        }
        if (card) sim.addSdCard(*card, nodes(card), &kept);
        const auto start = std::chrono::steady_clock::now();
        result = NgspiceEngine::instance().run(nl, {}, &sim);
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        REQUIRE(result.ok());
        serial = result.serial;
        return wall / time;
    }
};
} // namespace

// To try programs made with somebody's library: SIMC_CARD_PROGRAMS=a.hex,b.hex
// SIMC_CARD_TIME=1 build/bin/test_card "[outside]" prints what they write. All
// the chips are on the same SPI wires, and the card too.
TEST_CASE("Outside programs on the SPI wires with a card", "[.][outside]") {
    const char *list = std::getenv("SIMC_CARD_PROGRAMS"), *time = std::getenv("SIMC_CARD_TIME");
    if (!list) SKIP("SIMC_CARD_PROGRAMS diz os programas");
    std::vector<std::string> programs(1);
    for (const char* p = list; *p; ++p)
        if (*p == ',') programs.emplace_back();
        else programs.back() += *p;
    Board b(int(programs.size()), true);
    b.wireCard();
    for (int k = 2; k <= int(programs.size()); ++k)
        for (const char* p : {"PB2", "PB3", "PB4", "PB5"}) b.wire(1, p, k, p);
    const double pace = b.run(time ? std::atof(time) : 1.0, programs);
    std::string all = "wall/simulated " + std::to_string(pace);
    for (const auto& [name, text] : b.serial) all += "\n--- " + name + "\n" + text;
    const CardDisk disk(b.sim.memories()["SD1"]);
    for (const auto& f : disk.files()) {
        const auto data = *disk.content(f.path);
        all += "\n>>> " + f.path + " " + std::to_string(f.size) + "\n" + std::string(data.begin(), data.begin() + long(std::min<size_t>(200, data.size())));
    }
    if (const char* image = std::getenv("SIMC_CARD_IMAGE")) { // for other tools
        std::ofstream out(image, std::ios::binary);
        for (std::uint32_t i = 0; i < CardDisk::kSectors; ++i) {
            const auto s = disk.read(i);
            out.write(reinterpret_cast<const char*>(s.data()), 512);
        }
    }
    for (const auto& w : b.result.diagnostics.items()) all += "\n! " + std::to_string(int(w.code)) + " " + w.subject + " " + w.detail;
    WARN(all);
}

TEST_CASE("From two to six chips: serial in a ring, I2C and SPI", "[card][circuit]") {
    const int count = GENERATE(2, 4, 6);
    INFO(count << " chips");
    Board b(count);
    auto &r1 = b.c.add<Resistor>("R1", 4.7e3), &r2 = b.c.add<Resistor>("R2", 4.7e3);
    b.c.connect(r1.pin(0), b.v->pin("+"));
    b.c.connect(r2.pin(0), b.v->pin("+"));
    b.c.connect(r1.pin(1), b.pin(1, "PC4"));
    b.c.connect(r2.pin(1), b.pin(1, "PC5"));
    b.c.connect(b.pin(1, "PD7"), b.gnd->pin(0));
    const char* selects[] = {"PB0", "PB1", "PC0", "PC1", "PC2"};
    for (int k = 1; k <= count; ++k) b.wire(k, "PD1", k % count + 1, "PD0");
    for (int k = 2; k <= count; ++k) {
        const int number = k - 1;
        for (int bit = 0; bit < 3; ++bit)
            if (!(number >> bit & 1)) b.c.connect(b.pin(k, "PD" + std::to_string(4 + bit)), b.gnd->pin(0));
        for (const char* p : {"PC4", "PC5", "PB3", "PB4", "PB5"}) b.wire(1, p, k, p);
        b.wire(1, selects[number - 1], k, "PB2");
    }
    b.run(0.06, {"varios.hex"});
    const auto kept = b.sim.memories().at("U1").blocks.at(0);
    CHECK(int(kept[0]) == count); // 1, plus 1 at each of the others
    for (int who = 1; who <= 5; ++who) {
        INFO("follower " << who);
        const bool there = who < count;
        CHECK(int(kept[size_t(10 + who)]) == (there ? (who ^ who << 4) : 0xFF));
        if (there) CHECK(int(kept[size_t(20 + who)]) == ((who + 8) ^ who << 4));
    }
}

TEST_CASE("SD card: files put, found, replaced and taken away", "[card]") {
    CardDisk disk;
    REQUIRE(disk.readable());
    CHECK(disk.files().empty());
    CHECK(disk.memory().empty());
    CHECK(CardDisk::shortName("Dados da sala.csv") == "DADOSDAS.CSV");
    CHECK(CardDisk::shortName("água.texto") == "_GUA.TEX");
    CHECK(CardDisk::shortName(".txt") == "ARQUIVO.TXT");
    std::vector<std::uint8_t> big(5000);
    for (size_t i = 0; i < big.size(); ++i) big[i] = std::uint8_t(i * 7);
    REQUIRE(disk.put({"BIG.BIN", 0, 2028, 12, 31, 23, 58}, big));
    REQUIRE(disk.put({"EMPTY.TXT"}, {}));
    const CardDisk again(disk.memory()); // through the project file
    REQUIRE(again.files().size() == 2);
    const auto f = again.files()[0];
    CHECK((f.path == "BIG.BIN" && f.size == 5000 && f.year == 2028 && f.month == 12 && f.day == 31 && f.hour == 23 && f.minute == 58));
    CHECK(again.content("BIG.BIN") == big);
    CHECK(again.content("EMPTY.TXT") == std::vector<std::uint8_t>{});
    CHECK_FALSE(again.content("NONE.TXT"));
    big.resize(100);
    REQUIRE(disk.put({"BIG.BIN"}, big));
    CHECK(disk.files().size() == 2);
    CHECK(disk.content("BIG.BIN") == big);
    CHECK_FALSE(disk.put({"HUGE.BIN"}, std::vector<std::uint8_t>(70000000)));
    CHECK(disk.files().size() == 2); // nothing half done
    CHECK(disk.remove("BIG.BIN"));
    CHECK_FALSE(disk.remove("BIG.BIN"));
    disk.write(128, {}); // no file system any more
    CHECK_FALSE(disk.readable());
    CHECK(disk.files().empty());
}

namespace {
// The card alone, a byte at a time.
struct Card {
    double time = 0;
    SdCard card{[this] { return time; }};
    Card() { card.supply(5); }
    int swap(int byte) {
        const int got = card.offer();
        card.take(std::uint8_t(byte));
        time += 2e-6;
        return got;
    }
    int command(int number, std::uint32_t argument, int crc = 1) {
        swap(0x40 | number);
        for (int i = 24; i >= 0; i -= 8) swap(int(argument >> i & 0xFF));
        swap(crc);
        for (int i = 0; i < 8; ++i)
            if (const int r = swap(0xFF); r < 0x80) return r;
        return -1;
    }
    std::vector<int> data(int count) {
        int token = 0xFF;
        for (int i = 0; i < 500 && token == 0xFF; ++i) token = swap(0xFF);
        REQUIRE(token == 0xFE);
        std::vector<int> out;
        for (int i = 0; i < count; ++i) out.push_back(swap(0xFF));
        swap(0xFF);
        swap(0xFF);
        return out;
    }
    void start() {
        REQUIRE(command(0, 0, 0x95) == 1);
        for (int i = 0; i < 1000; ++i) {
            command(55, 0);
            if (command(41, 0) == 0) return;
            time += 1e-3;
        }
        FAIL("never ready");
    }
};
} // namespace

TEST_CASE("SD card: its start, sizes, blocks and errors", "[card]") {
    Card c;
    CHECK(c.command(17, 0) == -1); // not in the SPI mode yet
    CHECK(c.command(0, 0, 0x94) == -1);
    CHECK_FALSE(c.card.heard());
    CHECK(c.command(0, 0, 0x95) == 1);
    CHECK(c.card.heard());
    CHECK(c.command(8, 0x1AA, 0x86) == 9); // wrong sum
    CHECK(c.command(8, 0x1AA, 0x87) == 1);
    CHECK((c.swap(0xFF) == 0 && c.swap(0xFF) == 0 && c.swap(0xFF) == 1 && c.swap(0xFF) == 0xAA));
    CHECK(c.command(17, 0) == 5); // too early
    c.start();
    CHECK(c.time > 0.02);
    CHECK(c.command(9, 0) == 0);
    const auto csd = c.data(16);
    // Capacity, as in section 5.3.2 of the specification.
    const int size = (csd[6] & 3) << 10 | csd[7] << 2 | csd[8] >> 6, times = (csd[9] & 3) << 1 | csd[10] >> 7;
    CHECK((size + 1) * (1 << (times + 2)) * (1 << (csd[5] & 15)) == 64 * 1024 * 1024);
    CHECK(c.command(17, 0) == 0);
    const auto first = c.data(512);
    CHECK((first[510] == 0x55 && first[511] == 0xAA));
    CHECK(c.command(17, 100) == 0x20);
    CHECK(c.command(17, 64 * 1024 * 1024) == 0x40);
    CHECK(c.command(5, 0) == 4);
    // Two blocks in one go, busy after each, and both back with CMD18.
    REQUIRE(c.command(25, 512 * 1000) == 0);
    for (int k = 1; k <= 2; ++k) {
        c.swap(0xFC);
        for (int i = 0; i < 514; ++i) c.swap(k);
        CHECK((c.swap(0xFF) & 0x1F) == 5);
        CHECK(c.swap(0xFF) == 0);
        c.time += 5e-3;
        CHECK(c.swap(0xFF) == 0xFF);
    }
    c.swap(0xFD);
    c.time += 5e-3;
    REQUIRE(c.command(18, 512 * 1000) == 0);
    CHECK(c.data(512) == std::vector<int>(512, 1));
    CHECK(c.data(512) == std::vector<int>(512, 2));
    CHECK(c.command(12, 0) == 0);
    CHECK(c.swap(0xFF) == 0xFF);
    // Without power it forgets the mode, not the data.
    c.card.supply(0);
    c.card.supply(5);
    CHECK(c.command(13, 0) == -1);
    c.start();
    REQUIRE(c.command(17, 512 * 1001) == 0);
    CHECK(c.data(1) == std::vector<int>{2});
}

TEST_CASE("A program writes a file on the SD card, and goes on with it", "[card][circuit]") {
    const std::string program = SIMC_SOURCE_DIR "/data/biblioteca-basica/atmega328p/exemplos/registrador-sd.hex";
    std::vector<std::uint8_t> before(2040, 'x'); // the next line needs another cluster
    before.push_back('\n');
    const bool there = GENERATE(false, true);
    Board b(1, true);
    b.wireCard();
    if (there) {
        CardDisk disk;
        REQUIRE(disk.put({"DADOS.CSV"}, before));
        b.kept = disk.memory();
    }
    b.run(0.7, {program});
    CHECK(b.result.diagnostics.items().empty());
    const auto data = CardDisk(b.sim.memories().at("SD1")).content("DADOS.CSV");
    REQUIRE(data);
    const std::string text(data->begin(), data->end());
    CHECK(text == (there ? std::string(before.begin(), before.end()) : "segundos;volts\n") + "0,0;0,00\n0,5;0,00\n");
}

TEST_CASE("SD card: what is wrong with the wires", "[card][circuit]") {
    const std::string dir = SIMC_SOURCE_DIR "/data/biblioteca-basica/atmega328p/exemplos/";
    const auto says = [](const Board& b, DiagCode code) { return b.result.diagnostics.contains(code); };
    {
        Board b(1, true);
        b.wireCard("PB3", "PB4");
        b.run(1.2, {dir + "registrador-sd.hex"});
        CHECK(says(b, DiagCode::CardWrongPins));
    }
    {
        Board b(1, true);
        b.wireCard();
        b.run(1.2, {dir + "pisca-led.hex"});
        CHECK(says(b, DiagCode::CardSilent));
    }
    Board b(1, true);
    b.wireCard();
    b.v->setParameter("dc", 2.8);
    b.run(0.4, {dir + "registrador-sd.hex"});
    CHECK(says(b, DiagCode::SensorUnpowered));
}
