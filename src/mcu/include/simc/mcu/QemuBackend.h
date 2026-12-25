// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Backend of the ESP32 family: our build of QEMU, a separate program (GPLv2) that this
// one starts and talks to with lines of text over a socket
// (docs/esp32-qemu.md). Nothing of QEMU is linked here.
#pragma once
#include "simc/mcu/EspChip.h"
#include "simc/mcu/McuBackend.h"

#include <cstdint>
#include <string>
#include <sys/types.h>
#include <vector>

namespace simc::mcu {

class QemuBackend : public McuBackend {
public:
    explicit QemuBackend(const EspChip& chip);
    ~QemuBackend() override;
    QemuBackend(const QemuBackend&) = delete;
    QemuBackend& operator=(const QemuBackend&) = delete;

    // Folder with the QEMU programs and their rom/ folder; empty when the
    // simulator is not built. The SIMC_QEMU_ESP32 variable wins.
    static std::string installFolder();

    bool load(const std::string& path, std::string& error) override;
    void reset() override;
    bool runFor(double seconds) override;
    double time() const override { return double(timeNs_) * 1e-9; }
    std::vector<PinState> pins() const override { return pins_; }
    void setInput(const std::string& pin, bool high) override;
    // `channel` is the GPIO number (ADC1 and ADC2 pins).
    void setAnalog(int channel, double volts) override;
    void setSupply(double, double) override {}
    void serialWrite(const std::string& data) override { rx_ += data; }
    std::string serialRead() override;
    int ledColour(const std::string& pin) const override;
    bool needsRadio() const override { return needsRadio_; }
    void watchPins(const std::vector<std::string>& names) override;
    void setI2cDevices(const std::vector<I2cDevice>& devices) override;
    bool hasFastSignals() const override { return protocol_ >= 2; }
    void setReads(const std::vector<PinRead>& reads, std::function<void()> ask) override;
    void holdInput(const std::string& pin, std::optional<bool> high) override {
        if (high) setInput(pin, *high);
    }
    bool canAsk() const override { return protocol_ >= 3; }

private:
    bool start(std::string& error);
    void stop();
    bool readLine(std::string& line);
    bool readAnswer();
    std::string programOutput() const;
    bool sendAll(const std::string& text);
    void sendWatches();
    void sendReads();
    void sendDevices();

    EspChip chip_;
    std::vector<uint8_t> flash_;
    pid_t pid_ = -1;
    int fd_ = -1;
    int log_ = -1;
    std::string in_;
    size_t inPos_ = 0;

    std::vector<PinState> pins_;
    uint64_t inputs_ = 0;
    std::vector<int> millivolts_; // last value sent for each GPIO, -1 = none
    std::vector<int> colours_;    // of the RGB LED on each GPIO, -1 = none
    bool needsRadio_ = false;
    int protocol_ = 0; // version the simulator speaks: 2 has "watch" and "i2c", 3 has "read"
    std::vector<int> watched_; // per GPIO: index in watchPins(), -1 = none
    std::vector<I2cDevice> devices_;
    std::string pending_; // commands that go before the next "run"
    std::string rx_, tx_;
    int64_t timeNs_ = 0;
    double carry_ = 0.0; // fraction of a nanosecond not run yet
};

} // namespace simc::mcu
