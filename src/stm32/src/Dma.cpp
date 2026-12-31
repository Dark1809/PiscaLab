// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// DMA1: moves data between memory and peripherals without the processor.
#include "simc/stm32/Machine.h"

namespace simc::stm32 {
namespace {

class Dma final : public Peripheral {
public:
    explicit Dma(Machine& m) : Peripheral(m, 0x40020000) {
        enableRegister = 0x14;
        m.dma = [this](int channel) { return transfer(channel - 1); };
        m.dmaPeripheral = [this](int channel) { return channels_[size_t(channel - 1)].cpar; };
        m.dmaLeft = [this](int channel) { return channels_[size_t(channel - 1)].left; };
    }

    void reset() override {
        channels_ = {};
        isr_ = 0;
        update();
    }
    bool steady(std::uint32_t) const override { return true; }

    std::uint32_t read(std::uint32_t offset) override {
        if (offset == 0) return isr_;
        if (offset < 8 || offset >= 8 + 7 * 20) return 0;
        const Channel& c = channels_[(offset - 8) / 20];
        switch ((offset - 8) % 20) {
        case 0: return c.ccr;
        case 4: return c.left;
        case 8: return c.cpar;
        case 12: return c.cmar;
        default: return 0;
        }
    }

    void write(std::uint32_t offset, std::uint32_t v) override {
        if (offset == 4) {
            for (int i = 0; i < 7; ++i) {
                std::uint32_t bits = v >> (4 * i) & 15;
                if (bits & 1) bits = 15; // CGIF clears the four
                isr_ &= ~(bits << (4 * i));
                if (!(isr_ >> (4 * i) & 14)) isr_ &= ~(1u << (4 * i));
            }
            return update();
        }
        if (offset < 8 || offset >= 8 + 7 * 20) return;
        const int i = int(offset - 8) / 20;
        Channel& c = channels_[size_t(i)];
        const bool on = c.ccr & 1;
        switch ((offset - 8) % 20) {
        case 0:
            c.ccr = v & 0x7FFF;
            update();
            if ((v & 1) && !on) {
                c.total = c.left;
                c.done = 0;
                if (v & kMem2mem)
                    while (transfer(i)) {}
                else m_.dmaReady(i + 1);
                m_.scheduleChanged();
            }
            break;
        case 4: if (!on) c.left = c.total = v & 0xFFFF; break;
        case 8: if (!on) c.cpar = v; break;
        case 12: if (!on) c.cmar = v; break;
        default: break;
        }
    }

private:
    static constexpr std::uint32_t kMem2mem = 1u << 14;
    struct Channel {
        std::uint32_t ccr = 0, left = 0, total = 0, done = 0, cpar = 0, cmar = 0;
    };

    bool transfer(int i) {
        Channel& c = channels_[size_t(i)];
        if (!(c.ccr & 1) || c.left == 0 || !(m_.clockEnable[0] & 1)) return false;
        const int psize = 1 << std::min(2u, c.ccr >> 8 & 3), msize = 1 << std::min(2u, c.ccr >> 10 & 3);
        const std::uint32_t p = c.cpar + (c.ccr & 0x40 ? c.done * std::uint32_t(psize) : 0);
        const std::uint32_t m = c.cmar + (c.ccr & 0x80 ? c.done * std::uint32_t(msize) : 0);
        // Counted before it moves: writing to a peripheral may ask for the next.
        ++c.done;
        --c.left;
        const std::uint32_t half = c.total / 2, left = c.left;
        if (left == 0 && (c.ccr & 0x20)) { // circular
            c.left = c.total;
            c.done = 0;
        }
        if (c.ccr & 0x10) m_.writeMemory(p, psize, m_.readMemory(m, msize));
        else m_.writeMemory(m, msize, m_.readMemory(p, psize));
        if (left == c.total - half && half) flag(i, 4);
        if (left == 0) flag(i, 2);
        return true;
    }

    void flag(int i, std::uint32_t bit) {
        isr_ |= (bit | 1) << (4 * i);
        update();
        m_.changed();
    }

    void update() {
        for (int i = 0; i < 7; ++i) m_.irq(11 + i, isr_ >> (4 * i) & channels_[size_t(i)].ccr & 14);
    }

    std::array<Channel, 7> channels_{};
    std::uint32_t isr_ = 0;
};

} // namespace

void addDma(Machine& m, Parts& to) {
    if (m.chip().has("DMA1")) to.emplace_back("DMA1", std::make_unique<Dma>(m));
}

} // namespace simc::stm32
