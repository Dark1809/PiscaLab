// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/mcu/QemuBackend.h"
#include "simc/core/Text.h"
#include "simc/mcu/Esp32Image.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace simc::mcu {
namespace {

int gpioNumber(const std::string& pin) { return pin.rfind("GPIO", 0) == 0 ? std::atoi(pin.c_str() + 4) : -1; }

namespace fs = std::filesystem;
constexpr int kLinkFd = 3;         // the socket, as the child sees it
constexpr int kAnswerTimeout = 20; // s; a step takes well under a millisecond

bool isInstall(const fs::path& dir) {
    std::error_code ec;
    return fs::exists(dir / "qemu-system-xtensa", ec) && fs::exists(dir / "rom" / "esp32-v3-rom.bin", ec);
}

int hexDigit(char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; }

} // namespace

std::string QemuBackend::installFolder() {
    std::vector<fs::path> dirs;
    if (const char* env = std::getenv("SIMC_QEMU_ESP32"); env && *env) dirs.emplace_back(env);
    std::error_code ec;
    if (const fs::path exe = fs::read_symlink("/proc/self/exe", ec); !ec)
        dirs.push_back(exe.parent_path().parent_path() / "lib" / SIMC_APP_ID / "qemu-esp32");
    dirs.emplace_back(SIMC_QEMU_ESP32_DIR); // where "make esp32" leaves it
    for (const auto& d : dirs)
        if (isInstall(d)) return d.string();
    return {};
}

QemuBackend::QemuBackend(const EspChip& chip)
    : chip_(chip), millivolts_(size_t(chip.pins), -1), colours_(size_t(chip.pins), -1), watched_(size_t(chip.pins), -1) {
    for (int n = 0; n < chip.pins; ++n) pins_.push_back({"GPIO" + std::to_string(n), false, false, false});
}

QemuBackend::~QemuBackend() { stop(); }

void QemuBackend::stop() {
    if (fd_ >= 0) ::close(fd_); // QEMU ends by itself when the socket closes
    fd_ = -1;
    if (pid_ > 0) {
        int status = 0;
        for (int i = 0; i < 100 && ::waitpid(pid_, &status, WNOHANG) == 0; ++i) {
            if (i == 99) {
                ::kill(pid_, SIGKILL);
                ::waitpid(pid_, &status, 0);
                break;
            }
            ::usleep(5000);
        }
    }
    pid_ = -1;
    if (log_ >= 0) ::close(log_);
    log_ = -1;
    if (image_ >= 0) ::close(image_);
    image_ = -1;
}

// What QEMU wrote (its error messages), one line.
std::string QemuBackend::programOutput() const {
    char buf[600] = {};
    const ssize_t n = log_ >= 0 ? ::pread(log_, buf, sizeof buf - 1, 0) : 0;
    std::string s(buf, n > 0 ? size_t(n) : 0);
    std::replace(s.begin(), s.end(), '\n', ' ');
    return s;
}

bool QemuBackend::start(std::string& error) {
    stop();
    const std::string folder = installFolder();
    if (folder.empty()) {
        error = translate("Core", "o simulador do ESP32 ainda não foi compilado neste computador; feche o app, rode \"make esp32\" "
                "na pasta do projeto (uma vez só) e abra de novo");
        return false;
    }
    std::error_code ec;
    if (!fs::exists(fs::path(folder) / chip_.program, ec) || !fs::exists(fs::path(folder) / "rom" / chip_.rom, ec)) {
        // Built by a version of the app that only had the ESP32.
        error = fillText(translate("Core", "o simulador do %1 ainda não foi compilado neste computador; feche o app, rode \"make esp32\" "
                                             "de novo na pasta do projeto e abra outra vez"), {chip_.label});
        return false;
    }

    // The program may write to its flash, so it gets a temporary copy.
    std::string image = (fs::temp_directory_path() / "simcircuito-esp32-XXXXXX").string();
    const int file = ::mkostemp(image.data(), O_CLOEXEC);
    std::vector<uint8_t> flash = flash_;
    const auto areas = esp32DataAreas(flash_);
    for (const auto& [at, bytes] : kept_.blocks)
        // Only where this program keeps its data too.
        if (std::any_of(areas.begin(), areas.end(), [&, at = size_t(at), size = bytes.size()](const auto& a) { return at >= a.first && at + size <= a.second; }))
            std::copy(bytes.begin(), bytes.end(), flash.begin() + long(at));
    size_t done = 0;
    while (file >= 0 && done < flash.size()) {
        const ssize_t n = ::write(file, flash.data() + done, flash.size() - done);
        if (n <= 0) break;
        done += size_t(n);
    }
    if (file < 0 || done < flash.size()) {
        if (file >= 0) {
            ::close(file);
            ::unlink(image.c_str());
        }
        error = translate("Core", "não consegui criar o arquivo temporário da memória do ESP32");
        return false;
    }
    image_ = file;

    int link[2] = {-1, -1};
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, link) != 0) {
        ::unlink(image.c_str());
        error = translate("Core", "não consegui abrir a comunicação com o simulador do ESP32");
        return false;
    }
    if (FILE* t = std::tmpfile()) {
        log_ = ::fcntl(::fileno(t), F_DUPFD_CLOEXEC, 10);
        std::fclose(t);
    }

    const std::string program = folder + "/" + chip_.program, rom = folder + "/rom";
    const std::string machine = chip_.machine + ",simcircuito-fd=" + std::to_string(kLinkFd);
    const std::string drive = "file=" + image + ",if=mtd,format=raw";
    // One instruction = 2^4 ns: the clock of the chip only depends on what
    // it runs, never on the speed of this computer. The fixed seed makes the
    // random generator repeat, so two runs give the same waveforms.
    const char* argv[] = {program.c_str(), "-M", machine.c_str(), "-L", rom.c_str(), "-icount",
                          "shift=4,align=off,sleep=off", "-rtc", "clock=vm", "-seed", "1", "-display", "none", "-monitor", "none",
                          "-serial", "none", "-parallel", "none", "-drive", drive.c_str(), "-nic",
                          chip_.network.c_str(), nullptr};
    // The child gets the socket as descriptor 3. dup2 on itself would keep
    // close-on-exec, so move it away from 3 first.
    int childEnd = link[1];
    if (childEnd == kLinkFd) {
        childEnd = ::fcntl(link[1], F_DUPFD_CLOEXEC, 10);
        ::close(link[1]);
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    if (log_ >= 0) {
        posix_spawn_file_actions_adddup2(&actions, log_, 1);
        posix_spawn_file_actions_adddup2(&actions, log_, 2);
    }
    posix_spawn_file_actions_adddup2(&actions, childEnd, kLinkFd);
    const int failed = ::posix_spawn(&pid_, program.c_str(), &actions, nullptr, const_cast<char**>(argv), environ);
    posix_spawn_file_actions_destroy(&actions);
    ::close(childEnd);
    fd_ = link[0];
    if (failed) {
        pid_ = -1;
        ::unlink(image.c_str());
        error = translate("Core", "não consegui iniciar o simulador do ESP32:") + " " + std::strerror(failed);
        return false;
    }
    const timeval timeout{kAnswerTimeout, 0};
    ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);

    in_.clear();
    inPos_ = 0;
    pending_.clear();
    rx_.clear();
    tx_.clear();
    timeNs_ = 0;
    carry_ = 0.0;
    std::fill(millivolts_.begin(), millivolts_.end(), -1);
    std::fill(colours_.begin(), colours_.end(), -1);
    needsRadio_ = false;
    std::string hello;
    // Version 1 is from before the displays, and 2 cannot read them.
    protocol_ = 0;
    if (readLine(hello)) for (int v = 1; v <= 7; ++v)
            if (hello == "simcircuito " + std::to_string(v) + " " + chip_.id) protocol_ = v;
    const bool ok = protocol_ > 0 && readAnswer();
    ::unlink(image.c_str()); // QEMU has it open: it lives until QEMU ends
    if (!ok) {
        error = translate("Core", "o simulador do ESP32 não respondeu:") + " " + programOutput();
        stop();
    }
    i2cMisses_.clear();
    sendWatches();
    sendReads();
    sendDevices();
    sendContacts();
    sendPartners();
    later_ = 0;
    talking_.clear();
    hearing_.clear();
    return ok;
}

bool QemuBackend::load(const std::string& path, std::string& error) {
    std::vector<uint8_t> flash;
    if (!buildEsp32Flash(chip_, path, flash, error)) return false;
    flash_ = std::move(flash);
    return start(error);
}

void QemuBackend::reset() {
    if (flash_.empty()) return;
    std::string ignored;
    if (timeNs_ == 0 && fd_ >= 0) return; // just started, nothing ran yet
    kept_ = memory();
    start(ignored);
}

ChipMemory QemuBackend::memory() const {
    if (image_ < 0 || timeNs_ == 0) return kept_;
    ::usleep(20000); // QEMU writes the file on a thread of its own
    ChipMemory out;
    std::vector<uint8_t> sector(kEspSector);
    for (const auto& [from, to] : esp32DataAreas(flash_))
        for (size_t at = from; at + kEspSector <= to; at += kEspSector) {
            if (::pread(image_, sector.data(), kEspSector, off_t(at)) != ssize_t(kEspSector)) continue;
            if (!std::equal(sector.begin(), sector.end(), flash_.begin() + long(at))) out.blocks[uint32_t(at)] = sector;
        }
    if (!out.empty()) out.chip = chip_.id;
    return out;
}

bool QemuBackend::readLine(std::string& line) {
    for (;;) {
        if (const size_t end = in_.find('\n', inPos_); end != std::string::npos) {
            line.assign(in_, inPos_, end - inPos_);
            inPos_ = end + 1;
            return true;
        }
        in_.erase(0, inPos_);
        inPos_ = 0;
        char buf[4096];
        ssize_t n;
        // The answer usually comes within microseconds, and waking up a
        // sleeping thread costs more than the step itself: look for it for
        // a moment before sleeping.
        n = -1;
        if (std::thread::hardware_concurrency() > 2) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::microseconds(200);
            do n = ::recv(fd_, buf, sizeof buf, MSG_DONTWAIT);
            while (n < 0 && (errno == EAGAIN || errno == EINTR) && std::chrono::steady_clock::now() < end);
        }
        if (n < 0) {
            do n = ::recv(fd_, buf, sizeof buf, 0);
            while (n < 0 && errno == EINTR);
        }
        if (n <= 0) return false;
        in_.append(buf, size_t(n));
    }
}

// The lines QEMU sends after each step, up to "pins".
bool QemuBackend::readAnswer() {
    for (auto& p : pins_) {
        p.level = -1.0;
        p.edge = 0.0;
    }
    pinEvents_.clear();
    spiBursts_.clear();
    i2cMessages_.clear();
    std::string line;
    while (readLine(line)) {
        int n = 0, ppm = 0, at = 0, bits = 0;
        unsigned colour = 0;
        int64_t ns = 0;
        uint64_t out = 0, high = 0, up = 0, down = 0;
        if (std::sscanf(line.c_str(), "pins %" SCNd64 " %" SCNx64 " %" SCNx64 " %" SCNx64 " %" SCNx64, &ns, &out, &high,
                        &up, &down) == 5) {
            timeNs_ = ns;
            for (int i = 0; i < chip_.pins; ++i) {
                const auto bit = [i](uint64_t v) { return ((v >> i) & 1) != 0; };
                pins_[size_t(i)].output = bit(out);
                pins_[size_t(i)].high = bit(high);
                pins_[size_t(i)].pullup = !bit(out) && bit(up);
                pins_[size_t(i)].pulldown = !bit(out) && bit(down);
            }
            return true;
        }
        if (std::sscanf(line.c_str(), "level %d %d", &n, &ppm) == 2 && n >= 0 && n < chip_.pins) {
            pins_[size_t(n)].level = ppm * 1e-6;
        } else if (std::sscanf(line.c_str(), "edge %d %d", &n, &at) == 2 && n >= 0 && n < chip_.pins) {
            pins_[size_t(n)].edge = at * 1e-9;
        } else if (std::sscanf(line.c_str(), "rgb %d %x", &n, &colour) == 2 && n >= 0 && n < chip_.pins) {
            colours_[size_t(n)] = int(colour);
        } else if (ns = 0; std::sscanf(line.c_str(), "pin %d %d %" SCNd64, &n, &at, &ns) >= 2 && n >= 0 && n < chip_.pins) {
            if (watched_[size_t(n)] >= 0) pinEvents_.push_back({watched_[size_t(n)], at != 0, double(ns) * 1e-9});
        } else if (int clock = 0; std::sscanf(line.c_str(), "spi %d %d %d %n", &clock, &n, &bits, &at) == 3 && at > 0) {
            const auto watch = [this](int gpio) { return gpio >= 0 && gpio < chip_.pins ? watched_[size_t(gpio)] : -1; };
            SpiBurst b{watch(clock), watch(n), bits, {}};
            b.bytes.reserve((line.size() - size_t(at)) / 2);
            for (size_t i = size_t(at); i + 1 < line.size(); i += 2)
                b.bytes.push_back(uint8_t(hexDigit(line[i]) * 16 + hexDigit(line[i + 1])));
            b.count = std::min(b.count, int(b.bytes.size()) * 8);
            pinEvents_.push_back({-1, false, 0.0, int(spiBursts_.size())});
            spiBursts_.push_back(std::move(b));
        } else if (line == "ask") {
            // The program is about to read a display and waits for the levels.
            if (ask_) ask_();
            char levels[32];
            std::snprintf(levels, sizeof levels, "in %" PRIx64 "\n", inputLevels());
            if (!sendAll(levels)) return false;
        } else if (line.rfind("call ", 0) == 0 || line.rfind("give ", 0) == 0 || line.rfind("take ", 0) == 0 ||
                   line.rfind("hold ", 0) == 0 || line.rfind("end ", 0) == 0) {
            if (!answerI2c(line)) return false;
        } else if (line.rfind("swap ", 0) == 0 || line.rfind("first ", 0) == 0 || line.rfind("last ", 0) == 0) {
            if (!answerSpi(line)) return false;
        } else if (char kind = 0; std::sscanf(line.c_str(), "i2c %d %c %n", &n, &kind, &at) == 2 && at > 0) {
            std::vector<uint8_t> bytes;
            for (size_t i = size_t(at); i + 1 < line.size(); i += 2)
                bytes.push_back(uint8_t(hexDigit(line[i]) * 16 + hexDigit(line[i + 1])));
            if (n >= 0 && n < int(devices_.size())) i2cBytes(n, kind == 's', bytes.data(), bytes.size());
        } else if (int scl = 0; std::sscanf(line.c_str(), "nack %d %d %x", &n, &scl, &colour) == 3) {
            if (i2cMisses_.size() < 128) i2cMisses_.insert({"GPIO" + std::to_string(n), "GPIO" + std::to_string(scl), int(colour)});
        } else if (line == "radio") {
            needsRadio_ = true;
        } else if (std::sscanf(line.c_str(), "uart %d %n", &n, &at) == 1 && at > 0) {
            if (n == 0) // the USB serial of the boards
                for (size_t i = size_t(at); i + 1 < line.size(); i += 2)
                    tx_ += char(hexDigit(line[i]) * 16 + hexDigit(line[i + 1]));
        }
    }
    return false;
}

bool QemuBackend::runFor(double seconds) {
    if (fd_ < 0) return false;
    carry_ += seconds * 1e9;
    const int64_t ns = std::llround(carry_);
    if (ns <= 0) return true;
    carry_ -= double(ns);
    if (!rx_.empty()) {
        static const char digits[] = "0123456789abcdef";
        pending_ += "uart 0 ";
        for (const char c : rx_) {
            const auto b = static_cast<unsigned char>(c);
            pending_ += digits[b >> 4];
            pending_ += digits[b & 15];
        }
        pending_ += '\n';
        rx_.clear();
    }
    char run[64];
    std::snprintf(run, sizeof run, "run %" PRId64 " %" PRIx64 "\n", ns, inputLevels());
    pending_ += run;
    if (!sendAll(pending_)) return false;
    pending_.clear();
    inputs_ = (inputs_ & ~later_) | laterLevels_;
    later_ = laterLevels_ = 0;
    return readAnswer();
}

void QemuBackend::inputAt(const std::string& pin, bool high, double at) {
    const int n = gpioNumber(pin);
    if (n < 0 || n >= chip_.pins || protocol_ < 7) return;
    char text[64];
    std::snprintf(text, sizeof text, "at %d %d %" PRId64 "\n", n, int(high), int64_t(std::llround(std::max(0.0, at) * 1e9)));
    pending_ += text;
    const uint64_t bit = uint64_t(1) << n;
    later_ |= bit;
    laterLevels_ = high ? laterLevels_ | bit : laterLevels_ & ~bit;
}

bool QemuBackend::sendAll(const std::string& text) {
    size_t sent = 0;
    while (sent < text.size()) {
        const ssize_t n = ::send(fd_, text.data() + sent, text.size() - sent, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        sent += size_t(n);
    }
    return true;
}

void QemuBackend::setInput(const std::string& pin, bool high) {
    if (pin.rfind("GPIO", 0) != 0) return;
    const int n = std::atoi(pin.c_str() + 4);
    if (n < 0 || n >= chip_.pins) return;
    const uint64_t bit = uint64_t(1) << n;
    inputs_ = high ? inputs_ | bit : inputs_ & ~bit;
    wired_ |= bit;
}

uint64_t QemuBackend::inputLevels() const {
    uint64_t levels = inputs_;
    for (int i = 0; i < chip_.pins; ++i)
        if (!((wired_ >> i) & 1) && pins_[size_t(i)].pullup) levels |= uint64_t(1) << i;
    return levels;
}

void QemuBackend::setAnalog(int channel, double volts) {
    if (channel < 0 || channel >= chip_.pins) return;
    const int mv = int(std::lround(std::clamp(volts, 0.0, 10.0) * 1000.0));
    if (mv == millivolts_[size_t(channel)]) return;
    millivolts_[size_t(channel)] = mv;
    pending_ += "adc " + std::to_string(channel) + " " + std::to_string(mv) + "\n";
}

void QemuBackend::watchPins(const std::vector<std::string>& names) {
    std::fill(watched_.begin(), watched_.end(), -1);
    for (size_t i = 0; i < names.size(); ++i)
        if (const int n = gpioNumber(names[i]); n >= 0 && n < chip_.pins) watched_[size_t(n)] = int(i);
    sendWatches();
}

void QemuBackend::sendWatches() {
    if (protocol_ < 2) return;
    uint64_t mask = 0;
    for (size_t n = 0; n < watched_.size(); ++n)
        if (watched_[n] >= 0) mask |= uint64_t(1) << n;
    char text[40];
    std::snprintf(text, sizeof text, "watch %" PRIx64 "\n", mask);
    pending_ += text;
}

void QemuBackend::setReads(const std::vector<PinRead>& reads, std::function<void()> ask) {
    McuBackend::setReads(reads, std::move(ask));
    sendReads();
}

void QemuBackend::sendReads() {
    if (protocol_ < 3) return;
    const auto gpio = [&](int watch) { return int(std::find(watched_.begin(), watched_.end(), watch) - watched_.begin()); };
    pending_ += "read clear\n";
    for (const auto& r : reads_) pending_ += "read " + std::to_string(gpio(r.rw)) + " " + std::to_string(gpio(r.enable)) + "\n";
}

void QemuBackend::setI2cDevices(const std::vector<I2cDevice>& devices) {
    if (devices == devices_) return;
    devices_ = devices;
    sendDevices();
}

void QemuBackend::sendDevices() {
    if (protocol_ < 2) return;
    pending_ += "i2c clear\n";
    for (const auto& d : devices_) {
        char text[64];
        if (d.responder && protocol_ >= 7)
            std::snprintf(text, sizeof text, "talk %d %d %x\n", gpioNumber(d.sda), gpioNumber(d.scl), unsigned(d.address));
        else
            std::snprintf(text, sizeof text, "i2c %d %d %x %x\n", gpioNumber(d.sda), gpioNumber(d.scl), unsigned(d.address),
                          unsigned(d.readValue));
        pending_ += text;
    }
    if (protocol_ < 7) return;
    for (const auto& [sda, scl] : buses_)
        pending_ += "chips " + std::to_string(gpioNumber(sda)) + " " + std::to_string(gpioNumber(scl)) + "\n";
}

// --- what answers in the middle of a run ----------------------------------------

void QemuBackend::setI2cPeers(const std::vector<I2cPeer>& peers, Meet meet) {
    peers_ = peers;
    meetI2c_ = std::move(meet);
    talking_.clear();
    buses_.clear();
    for (const auto& p : peers_)
        if (const std::pair bus(p.sda, p.scl); std::find(buses_.begin(), buses_.end(), bus) == buses_.end()) buses_.push_back(bus);
    sendDevices();
}

bool QemuBackend::answer(unsigned value) {
    char text[24];
    std::snprintf(text, sizeof text, "in %x\n", value);
    return sendAll(text);
}

// The wire is at 1: the circuit pulls it up, or this chip does.
bool QemuBackend::level(const std::string& pin) const {
    const int n = gpioNumber(pin);
    return n >= 0 && n < chip_.pins && (((inputs_ >> n) & 1) || pins_[size_t(n)].pullup);
}

bool QemuBackend::answerI2c(const std::string& line) {
    int device = 0, two = 0;
    unsigned one = 0;
    int64_t ns = 0;
    const bool call = std::sscanf(line.c_str(), "call %d %x %d %" SCNd64, &device, &one, &two, &ns) == 4;
    const bool give = !call && std::sscanf(line.c_str(), "give %d %x %" SCNd64, &device, &one, &ns) == 3;
    const bool take = !call && !give && std::sscanf(line.c_str(), "take %d %d %" SCNd64, &device, &two, &ns) == 3;
    const bool hold = !call && !give && !take && std::sscanf(line.c_str(), "hold %d %" SCNd64, &device, &ns) == 2;
    const bool end = !call && !give && !take && !hold && std::sscanf(line.c_str(), "end %d %" SCNd64, &device, &ns) == 2;
    if (device < 0) return answer(0);
    if (device < int(devices_.size())) {
        I2cResponder* r = devices_[size_t(device)].responder;
        if (end) {
            if (r) r->stopped();
            return true;
        }
        if (!r) return answer(0);
        return answer(call ? unsigned(r->called(two != 0)) : give ? unsigned(r->write(uint8_t(one))) : take ? r->read() : 0u);
    }
    const size_t bus = size_t(device) - devices_.size();
    if (bus >= buses_.size()) return end || answer(0);
    std::vector<I2cPeer> there;
    for (const auto& p : peers_)
        if (p.sda == buses_[bus].first && p.scl == buses_[bus].second) there.push_back(p);
    if (meetI2c_)
        for (const auto& p : there) meetI2c_(*p.chip, double(ns) * 1e-9);
    if (end) {
        for (const auto& p : talking_) p.chip->i2cStopped();
        talking_.clear();
        return true;
    }
    if (hold)
        return answer(std::any_of(there.begin(), there.end(), [&](const I2cPeer& p) { return p.chip->i2cHolds(talking_.empty()); }));
    if (call) {
        talking_.clear();
        // Two chips need the pull-up resistors: of the circuit, or of one of them.
        if (level(buses_[bus].first) && level(buses_[bus].second))
            for (const auto& p : there)
                if (p.chip->i2cCalled(int(one), two != 0)) talking_.push_back(p);
        return answer(!talking_.empty());
    }
    unsigned value = give ? 0 : 0xFF; // two that answer at once: every 0 wins
    for (const auto& p : talking_)
        if (give) value |= p.chip->i2cReceive(uint8_t(one));
        else value &= p.chip->i2cSend(two != 0);
    return answer(value);
}

void QemuBackend::setSpiPartners(const std::vector<SpiPartner>& partners, Meet meet) {
    partners_ = partners;
    meetSpi_ = std::move(meet);
    hearing_.clear();
    sendPartners();
}

void QemuBackend::sendPartners() {
    if (protocol_ < 7) return;
    uint64_t all = 0, chips = 0;
    for (const auto& p : partners_)
        if (const int n = gpioNumber(p.sck); n >= 0) {
            all |= uint64_t(1) << n;
            if (p.chip) chips |= uint64_t(1) << n;
        }
    char text[64];
    std::snprintf(text, sizeof text, "swap %" PRIx64 " %" PRIx64 "\n", all, chips);
    pending_ += text;
}

// By the pin of this chip on the select wire, at this very instant; or by the
// voltage there.
bool QemuBackend::selected(const SpiPartner& p, uint64_t levels) const {
    if (const int n = gpioNumber(p.select); n >= 0) return !((levels >> n) & 1);
    return p.device ? p.device->selected() : p.chip->spiSelected();
}

bool QemuBackend::answerSpi(const std::string& line) {
    int clock = 0, data = 0, back = 0, bits = 0, falling = 0, at = 0;
    uint64_t levels = 0;
    int64_t ns = 0;
    unsigned byte = 0;
    const auto on = [](const std::string& pin, int n) { return n >= 0 && gpioNumber(pin) == n; };
    // A card reads where the clock rises: in the other modes it is half a bit off.
    const auto toDevice = [this](uint8_t b) { return offBeat_ ? uint8_t(b << 1 | 1) : b; };
    if (std::sscanf(line.c_str(), "swap %d %d %d %d %d %" SCNx64 " %" SCNd64 " %n", &clock, &data, &back, &bits, &falling, &levels, &ns, &at) == 7) {
        offBeat_ = falling != 0;
        std::vector<const SpiPartner*> there;
        for (const auto& p : partners_) {
            if (!p.device || !on(p.sck, clock)) continue;
            if (selected(p, levels)) there.push_back(&p);
            else p.device->released();
        }
        std::string text = "in ";
        for (size_t i = size_t(at); i + 1 < line.size() && int(i - size_t(at)) / 2 < bits / 8 && !there.empty(); i += 2) {
            const auto sent = uint8_t(hexDigit(line[i]) * 16 + hexDigit(line[i + 1]));
            uint8_t reply = 0xFF; // two at once: every 0 wins
            for (const auto* p : there) {
                const uint8_t b = p->device->offer();
                if (on(p->miso, back)) reply &= toDevice(b);
            }
            for (const auto* p : there) p->device->take(toDevice(on(p->mosi, data) ? sent : 0xFF));
            char hex[4];
            std::snprintf(hex, sizeof hex, "%02x", unsigned(reply));
            text += hex;
        }
        return sendAll(text + "\n");
    }
    int bitNs = 0;
    if (std::sscanf(line.c_str(), "first %d %d %d %d %d %" SCNx64 " %" SCNd64, &clock, &data, &back, &falling, &bitNs, &levels, &ns) == 7) {
        offBeat_ = falling != 0;
        dataPin_ = data;
        hearing_.clear();
        std::optional<uint8_t> reply;
        for (const auto& p : partners_) {
            if (!on(p.sck, clock)) continue;
            if (p.chip && meetSpi_) meetSpi_(*p.chip, double(ns) * 1e-9);
            if (p.chip && !p.chip->spiListens()) continue;
            if (!selected(p, levels)) {
                if (p.device) p.device->released();
                continue;
            }
            hearing_.push_back(&p);
            const auto b = p.device ? std::optional(toDevice(p.device->offer())) : p.chip->spiBegin(offBeat_, bitNs * 1e-9);
            if (b && on(p.miso, back)) reply = uint8_t(reply.value_or(0xFF) & *b);
        }
        return answer(reply ? *reply : 0x100u);
    }
    if (std::sscanf(line.c_str(), "last %x %" SCNd64, &byte, &ns) == 2) {
        for (const auto* p : hearing_) {
            const uint8_t sent = on(p->mosi, dataPin_) ? uint8_t(byte) : uint8_t(0xFF);
            if (p->device) {
                p->device->take(toDevice(sent));
                continue;
            }
            if (meetSpi_) meetSpi_(*p->chip, double(ns) * 1e-9);
            p->chip->spiEnd(sent);
        }
        hearing_.clear();
    }
    return true;
}

void QemuBackend::setContacts(const std::vector<std::string>& pins, const Contacts& closed) {
    contactPins_ = pins;
    contacts_ = closed;
    sendContacts();
}

void QemuBackend::sendContacts() {
    if (protocol_ < 4) return;
    pending_ += "contact clear\n";
    const auto send = [this](const std::string& a, const std::string& b) {
        pending_ += "contact " + std::to_string(gpioNumber(a)) + " " + std::to_string(gpioNumber(b)) + "\n";
    };
    for (const auto& p : contactPins_) send(p, p);
    for (const auto& [a, b] : contacts_) send(a, b);
}

int QemuBackend::ledColour(const std::string& pin) const {
    const int n = pin.rfind("GPIO", 0) == 0 ? std::atoi(pin.c_str() + 4) : -1;
    return n >= 0 && n < chip_.pins ? colours_[size_t(n)] : -1;
}

std::string QemuBackend::serialRead() {
    std::string s;
    s.swap(tx_);
    return s;
}

} // namespace simc::mcu
