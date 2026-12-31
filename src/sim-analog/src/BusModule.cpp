// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/sim/BusModule.h"

#include "simc/core/Component.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ctime>
#include <utility>
#include <vector>

namespace simc {
namespace {

long long localNow() {
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    // The digits of the local clock, taken as if there were no time zones.
    const int y = local.tm_year + 1900 - (local.tm_mon < 2), m = (local.tm_mon + 10) % 12;
    const long long days = 365LL * y + y / 4 - y / 100 + y / 400 + (m * 306 + 5) / 10 + local.tm_mday - 1 - 719468;
    return days * 86400 + local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
}

// Registers one after the other, as most parts have them: a write begins with
// the number of the first, and every byte read or written goes on to the next.
class Registers : public BusModule {
protected:
    bool begun(bool read) override {
        first_ = !read;
        latch();
        return true;
    }
    bool written(std::uint8_t byte) override {
        if (std::exchange(first_, false)) pointer_ = byte;
        else set(pointer_++, byte);
        return true;
    }
    std::uint8_t read() override { return get(pointer_++); }

    virtual void latch() {} // new readings, all of the same instant
    virtual std::uint8_t get(int address) = 0;
    virtual void set(int address, std::uint8_t value) = 0;
    int pointer_ = 0;
    bool first_ = false;
};

// Pressure and temperature. Registers, formulas and settings of the datasheet
// (BST-BMP280-DS001). Each real one has its own calibration numbers.
class Bmp280 final : public Registers {
    // T1..T3 and P1..P9, as the registers from 0x88 on.
    static constexpr std::array<double, 12> kCal{27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000};

    void powerUp() override {
        control_ = config_ = 0;
        raw_ = {kSkipped, kSkipped};
        started_ = -1;
    }
    static double fine(double adc) {
        const double a = (adc / 16384 - kCal[0] / 1024) * kCal[1], b = adc / 131072 - kCal[0] / 8192;
        return a + b * b * kCal[2];
    }
    static double pascals(double adc, double fine) {
        double a = fine / 2 - 64000, b = a * a * kCal[8] / 32768 + a * kCal[7] * 2;
        b = b / 4 + kCal[6] * 65536;
        a = (kCal[5] * a * a / 524288 + kCal[4] * a) / 524288;
        a = (1 + a / 32768) * kCal[3];
        const double p = (1048576 - adc - b / 4096) * 6250 / a;
        return p + (kCal[11] * p * p / 2147483648.0 + p * kCal[10] / 32768 + kCal[9]) / 16;
    }
    // The converter value for which `f`, that only grows or only falls, gives `wanted`.
    template <class F> static int solve(F f, double wanted) {
        const bool grows = f(1048575) > f(0);
        int low = 0, high = 1048575;
        while (low < high) {
            const int middle = (low + high) / 2;
            if ((f(middle) < wanted) == grows) low = middle + 1;
            else high = middle;
        }
        return low;
    }
    static int samples(int setting) { return setting == 0 ? 0 : std::min(16, 1 << (setting - 1)); }
    double duration() const { // typical, in seconds
        const int t = samples(control_ >> 5), p = samples(control_ >> 2 & 7);
        return (1 + 2 * t + (p ? 2 * p + 0.5 : 0)) * 1e-3;
    }
    double period() const {
        static constexpr double kStandby[] = {0.5e-3, 62.5e-3, 0.125, 0.25, 0.5, 1, 2, 4};
        return duration() + kStandby[config_ >> 5];
    }
    void measure() {
        // More samples, more bits: 16 with one.
        const auto cut = [](int value, int count) {
            int bits = 16;
            for (int n = 1; n < count; n *= 2) ++bits;
            return count == 0 ? kSkipped : value >> (20 - bits) << (20 - bits);
        };
        const double celsius = std::clamp(value_("ambient"), -40.0, 85.0), pa = std::clamp(value_("pressure"), 300.0, 1100.0) * 100;
        const int t = solve([](int adc) { return fine(adc) / 5120; }, celsius);
        const double f = fine(t);
        raw_ = {cut(solve([f](int adc) { return pascals(adc, f); }, pa), samples(control_ >> 2 & 7)), cut(t, samples(control_ >> 5))};
    }
    void latch() override {
        const int mode = control_ & 3;
        measuring_ = false;
        if (started_ < 0 || mode == 0) return;
        const double since = now() - started_;
        if (since >= duration()) measure();
        if (mode == 3) {
            measuring_ = std::fmod(since, period()) < duration();
        } else if (since >= duration()) { // one measurement, and back to sleep
            control_ &= 0xFC;
            started_ = -1;
        } else {
            measuring_ = true;
        }
    }
    std::uint8_t get(int a) override {
        if (a >= 0x88 && a < 0xA0) return std::uint8_t(int(kCal[size_t(a - 0x88) / 2]) >> (a & 1 ? 8 : 0));
        if (a == 0xD0) return 0x58;
        if (a == 0xF3) return measuring_ ? 0x08 : 0;
        if (a == 0xF4) return control_;
        if (a == 0xF5) return config_;
        if (a >= 0xF7 && a <= 0xFC) return std::uint8_t(raw_[size_t(a - 0xF7) / 3] << 4 >> (16 - 8 * ((a - 0xF7) % 3)));
        return 0;
    }
    // A write brings pairs: the number of the register comes before each byte.
    void set(int a, std::uint8_t v) override {
        first_ = true;
        if (a == 0xE0 && v == 0xB6) powerUp();
        if (a == 0xF5) config_ = v;
        if (a != 0xF4) return;
        control_ = v;
        started_ = v & 3 ? now() : -1;
    }
    static constexpr int kSkipped = 0x80000;
    std::uint8_t control_ = 0, config_ = 0;
    std::array<int, 2> raw_{}; // pressure, temperature
    double started_ = -1;
    bool measuring_ = false;
};

// Accelerometer and gyroscope. Register map RM-MPU-6000A.
class Mpu6050 final : public Registers {
    void powerUp() override {
        regs_.fill(0);
        regs_[0x6B] = 0x40; // asleep
        regs_[0x75] = 0x68;
        angle_ = {value_("roll"), value_("pitch")};
        rate_ = {};
        last_ = now();
        sampled_ = -1;
    }
    double sampleTime() const { // of the gyroscope: 8 kHz, or 1 kHz with the filter
        const int filter = regs_[0x1A] & 7;
        return (1 + regs_[0x19]) / (filter == 0 || filter == 7 ? 8000.0 : 1000.0);
    }
    void put(int a, double v) {
        const int n = int(std::lround(std::clamp(v, -32768.0, 32767.0)));
        regs_[size_t(a)] = std::uint8_t(n >> 8);
        regs_[size_t(a) + 1] = std::uint8_t(n);
    }
    void latch() override {
        const double t = now();
        if (regs_[0x6B] & 0x40) {
            last_ = t;
            return;
        }
        if (sampled_ >= 0 && t - sampled_ < sampleTime()) return;
        // The board turns to where the user put it, at a speed that it can feel.
        constexpr double kFastest = 200.0; // degrees per second
        const double dt = std::max(t - last_, 1e-6);
        last_ = t;
        const std::array<double, 2> target{value_("roll"), value_("pitch")};
        for (size_t i = 0; i < 2; ++i) {
            const double step = std::clamp(target[i] - angle_[i], -kFastest * dt, kFastest * dt);
            angle_[i] += step;
            rate_[i] = step / dt;
        }
        sampled_ = t;
        const double toRadians = 3.14159265358979323846 / 180, roll = angle_[0] * toRadians, pitch = angle_[1] * toRadians;
        const double g = 16384 >> (regs_[0x1C] >> 3 & 3), dps = 131.0 / (1 << (regs_[0x1B] >> 3 & 3));
        put(0x3B, -std::sin(pitch) * g);
        put(0x3D, std::sin(roll) * std::cos(pitch) * g);
        put(0x3F, std::cos(roll) * std::cos(pitch) * g);
        put(0x41, (value_("ambient") - 36.53) * 340);
        put(0x43, rate_[0] * dps);
        put(0x45, rate_[1] * dps);
        put(0x47, 0);
        regs_[0x3A] |= 1; // a new reading
    }
    std::uint8_t get(int a) override {
        a &= 0x7F;
        const std::uint8_t v = regs_[size_t(a)];
        if (a == 0x3A) regs_[0x3A] = 0;
        return v;
    }
    void set(int a, std::uint8_t v) override {
        a &= 0x7F;
        if (a == 0x6B && (v & 0x80)) {
            powerUp();
            return;
        }
        if ((a >= 0x3A && a <= 0x60) || a == 0x75) return; // only to read
        regs_[size_t(a)] = v;
    }
    std::array<std::uint8_t, 128> regs_{};
    std::array<double, 2> angle_{}, rate_{};
    double last_ = 0, sampled_ = -1;
};

// Light. No registers: one byte is a command, and a read gives the last count.
class Bh1750 final : public BusModule {
    void powerUp() override {
        on_ = false;
        mode_ = count_ = at_ = 0;
        time_ = 69;
        started_ = -1;
    }
    bool begun(bool read) override {
        const bool low = (mode_ & 3) == 3;
        const double duration = (low ? 16e-3 : 120e-3) * time_ / 69.0;
        if (started_ >= 0 && now() - started_ >= duration) {
            double lux = std::clamp(value_("lux"), 0.0, 65535.0);
            if (low) lux = std::floor(lux / 4) * 4;
            count_ = int(std::min(65535.0, std::round(lux * 1.2 * time_ / 69.0 * (mode_ == 0x11 || mode_ == 0x21 ? 2 : 1))));
            if (mode_ & 0x20) { // only one: it turns itself off
                started_ = -1;
                on_ = false;
            }
        }
        if (read) at_ = 0;
        return true;
    }
    bool written(std::uint8_t c) override {
        if (c == 0x00) on_ = false, started_ = -1;
        else if (c == 0x01) on_ = true;
        else if (c == 0x07 && on_) count_ = 0;
        else if (c == 0x10 || c == 0x11 || c == 0x13 || c == 0x20 || c == 0x21 || c == 0x23) {
            mode_ = c;
            on_ = true;
            started_ = now();
        } else if ((c & 0xF8) == 0x40) time_ = (time_ & 0x1F) | (c & 7) << 5;
        else if ((c & 0xE0) == 0x60) time_ = (time_ & 0xE0) | (c & 0x1F);
        time_ = std::clamp(time_, 1, 254);
        return true;
    }
    std::uint8_t read() override {
        const int i = at_++;
        return i == 0 ? std::uint8_t(count_ >> 8) : i == 1 ? std::uint8_t(count_) : 0xFF;
    }
    bool on_ = false;
    int mode_ = 0, time_ = 69, count_ = 0, at_ = 0;
    double started_ = -1;
};

// Clock with a battery. Registers of the datasheet of the DS3231. It comes set
// to the clock of the computer; what a program sets stays, as an offset to it.
class Ds3231 final : public Registers {
public:
    Ds3231() {
        // The battery kept it: nothing of this is lost with the supply.
        regs_[0x0E] = 0x1C;
        regs_[0x0F] = 0x08;
    }
    ChipMemory memory() const override {
        if (!changed_) return {};
        std::vector<std::uint8_t> bytes;
        for (int i = 0; i < 8; ++i) bytes.push_back(std::uint8_t((unsigned long long)(offset_) >> (8 * i)));
        bytes.push_back(std::uint8_t(weekday_));
        bytes.push_back(twelve_);
        return {"ds3231", {{0, bytes}}};
    }
    void setMemory(const ChipMemory& m) override {
        const auto it = m.blocks.find(0);
        if (m.chip != "ds3231" || it == m.blocks.end() || it->second.size() < 10) return;
        unsigned long long v = 0;
        for (int i = 0; i < 8; ++i) v |= (unsigned long long)(it->second[size_t(i)]) << (8 * i);
        offset_ = (long long)(v);
        weekday_ = it->second[8] % 7;
        twelve_ = it->second[9];
        changed_ = true;
    }

private:
    static constexpr long long kDay = 86400;
    static int bcd(int v) { return v / 10 << 4 | v % 10; }
    static int number(int b) { return (b >> 4) * 10 + (b & 15); }
    static long long floorDiv(long long a, long long b) { return a / b - (a % b < 0); }
    static void date(long long days, int& y, int& m, int& d) { // since 1970, in the Gregorian calendar
        days += 719468;
        const long long era = floorDiv(days, 146097), of = days - era * 146097;
        const long long year = (of - of / 1460 + of / 36524 - of / 146096) / 365, inYear = of - (365 * year + year / 4 - year / 100);
        const long long month = (5 * inYear + 2) / 153;
        d = int(inYear - (153 * month + 2) / 5 + 1);
        m = int(month < 10 ? month + 3 : month - 9);
        y = int(year + era * 400 + (m <= 2));
    }
    static long long days(int y, int m, int d) {
        y -= m <= 2;
        const long long era = floorDiv(y, 400), of = y - era * 400;
        return era * 146097 + of * 365 + of / 4 - of / 100 + (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1 - 719468;
    }

    void powerUp() override {
        if (started_) return;
        started_ = true;
        wall_ = wallClock() - (long long)std::floor(now());
        seen_ = time();
    }
    long long time() const { return wall_ + offset_ + (long long)std::floor(now() + phase_); }
    // 1 is Monday until the program says another thing.
    int weekday(long long t) const { return int(((floorDiv(t, kDay) + 3 + weekday_) % 7 + 7) % 7) + 1; }

    void show(long long t) {
        int y, m, d;
        date(floorDiv(t, kDay), y, m, d);
        const int s = int(t - floorDiv(t, kDay) * kDay), h = s / 3600;
        regs_[0] = std::uint8_t(bcd(s % 60));
        regs_[1] = std::uint8_t(bcd(s / 60 % 60));
        regs_[2] = std::uint8_t(twelve_ ? 0x40 | (h >= 12 ? 0x20 : 0) | bcd((h + 11) % 12 + 1) : bcd(h));
        regs_[3] = std::uint8_t(weekday(t));
        regs_[4] = std::uint8_t(bcd(d));
        regs_[5] = std::uint8_t(bcd(m));
        regs_[6] = std::uint8_t(bcd(((y - 2000) % 100 + 100) % 100));
    }
    int hour(int r) const { return r & 0x40 ? number(r & 0x1F) % 12 + (r & 0x20 ? 12 : 0) : number(r & 0x3F); }
    // The alarms match once in the second they name.
    void alarms(long long t) {
        const auto same = [&](int a, int now) { return (regs_[size_t(a)] & 0x80) || number(regs_[size_t(a)] & 0x7F) == now; };
        int y, m, d;
        date(floorDiv(t, kDay), y, m, d);
        const int s = int(t - floorDiv(t, kDay) * kDay);
        const auto dayAndHour = [&](int a) {
            const int hours = regs_[size_t(a)], day = regs_[size_t(a) + 1];
            return ((hours & 0x80) || hour(hours) == s / 3600) &&
                   ((day & 0x80) || (day & 0x40 ? (day & 0x0F) == weekday(t) : number(day & 0x3F) == d));
        };
        if (same(7, s % 60) && same(8, s / 60 % 60) && dayAndHour(9)) regs_[0x0F] |= 1;
        if (s % 60 == 0 && same(0x0B, s / 60 % 60) && dayAndHour(0x0C)) regs_[0x0F] |= 2;
    }
    void latch() override {
        const long long t = time();
        seen_ = std::max(seen_, t - 3600);
        while (seen_ < t) alarms(++seen_);
        show(t);
        const int quarters = int(std::lround(std::clamp(value_("ambient"), -40.0, 85.0) * 4));
        regs_[0x11] = std::uint8_t(quarters >> 2);
        regs_[0x12] = std::uint8_t((quarters & 3) << 6);
        regs_[0x0E] &= 0xDF; // the conversion is over
    }
    std::uint8_t get(int a) override {
        pointer_ = (a + 1) % 0x13;
        return regs_[size_t(a % 0x13)];
    }
    void set(int a, std::uint8_t v) override {
        a %= 0x13;
        pointer_ = (a + 1) % 0x13;
        if (a >= 0x11) return;
        if (a == 0x0F) v = std::uint8_t((v & 0x08) | (regs_[0x0F] & v & 0x83)); // these only go down
        regs_[size_t(a)] = v;
        if (a <= 6) setting_ = true;
        if (a == 0) phase_ = -(now() - std::floor(now())); // the second starts now
    }
    void ended() override {
        if (!std::exchange(setting_, false)) return;
        twelve_ = regs_[2] >> 6 & 1;
        const int month = std::clamp(number(regs_[5] & 0x1F), 1, 12), day = std::clamp(number(regs_[4] & 0x3F), 1, 31);
        const long long wanted = days(2000 + number(regs_[6]), month, day) * kDay + hour(regs_[2]) * 3600 + number(regs_[1] & 0x7F) * 60 +
                                 number(regs_[0] & 0x7F);
        offset_ += wanted - time();
        weekday_ = 0;
        weekday_ = ((regs_[3] & 7) - weekday(wanted) + 7) % 7;
        seen_ = wanted;
        changed_ = true;
    }
    std::array<std::uint8_t, 0x13> regs_{};
    bool started_ = false, setting_ = false, changed_ = false;
    std::uint8_t twelve_ = 0;
    long long wall_ = 0, offset_ = 0, seen_ = 0;
    double phase_ = 0;
    int weekday_ = 0;
};

// Memory of 32 Kbit (4096 bytes): two bytes of address, pages of 32 bytes, and
// up to 5 ms to write one, when it does not answer (datasheet of the CAT24C32).
class Eeprom24 final : public BusModule {
public:
    Eeprom24() : bytes_(4096, 0xFF) {}
    ChipMemory memory() const override {
        if (std::all_of(bytes_.begin(), bytes_.end(), [](std::uint8_t b) { return b == 0xFF; })) return {};
        return {"24c32", {{0, bytes_}}};
    }
    void setMemory(const ChipMemory& m) override {
        if (const auto it = m.blocks.find(0); m.chip == "24c32" && it != m.blocks.end() && it->second.size() == bytes_.size()) bytes_ = it->second;
    }

private:
    void powerUp() override {
        address_ = 0;
        page_.clear();
        busyUntil_ = -1;
    }
    bool begun(bool read) override {
        if (now() < busyUntil_) return false;
        page_.clear();
        got_ = read ? 2 : 0;
        return true;
    }
    bool written(std::uint8_t b) override {
        if (got_ < 2) {
            address_ = (got_ == 0 ? b << 8 : (address_ & 0xF00) | b) & 0xFFF;
            ++got_;
        } else {
            page_.push_back({address_, b});
            address_ = (address_ & ~31) | ((address_ + 1) & 31); // round the page
        }
        return true;
    }
    std::uint8_t read() override {
        const std::uint8_t b = bytes_[size_t(address_)];
        address_ = (address_ + 1) & 0xFFF;
        return b;
    }
    void ended() override {
        if (page_.empty()) return;
        for (const auto& [a, b] : page_) bytes_[size_t(a)] = b;
        page_.clear();
        busyUntil_ = now() + 5e-3;
    }
    std::vector<std::uint8_t> bytes_;
    std::vector<std::pair<int, std::uint8_t>> page_;
    int address_ = 0, got_ = 0;
    double busyUntil_ = -1;
};

} // namespace

std::function<long long()> BusModule::wallClock = localNow;

std::unique_ptr<BusModule> BusModule::create(const Component& part, ValueFn value, ClockFn clock) {
    const std::string kind = part.kindId();
    std::unique_ptr<BusModule> m;
    if (kind == "bmp280") m = std::make_unique<Bmp280>();
    else if (kind == "mpu6050") m = std::make_unique<Mpu6050>();
    else if (kind == "bh1750") m = std::make_unique<Bh1750>();
    else if (kind == "ds3231") m = std::make_unique<Ds3231>();
    else if (kind == "eeprom24c32") m = std::make_unique<Eeprom24>();
    if (!m) return nullptr;
    m->value_ = std::move(value);
    m->clock_ = std::move(clock);
    return m;
}

void BusModule::supply(double volts) {
    const bool on = volts >= (powered_ ? minSupply() - 0.2 : minSupply());
    if (on == powered_) return;
    powered_ = on;
    if (on) powerUp();
}

bool BusModule::called(bool read) {
    if (!powered_) return false;
    heard_ = true;
    return begun(read);
}

} // namespace simc
