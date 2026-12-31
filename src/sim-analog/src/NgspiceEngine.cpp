// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/sim/NgspiceEngine.h"

#include "simc/core/Text.h"

#include <ngspice/sharedspice.h>

#include <algorithm>
#include <cctype>
#include <clocale>
#include <deque>
#include <set>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <utility>
#include <vector>

namespace simc {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool containsNoCase(const std::string& hay, const char* needle) {
    return lower(hay).find(needle) != std::string::npos;
}

bool isScaleName(const std::string& n) {
    return n == "time" || n == "frequency" || n == "v-sweep" || n == "i-sweep" ||
           n == "temp-sweep" || n == "res-sweep";
}

// Drops the changes before `start`, except the one that tells the level there.
void forgetBefore(LogicTrace& trace, double start) {
    const auto first = std::upper_bound(trace.begin(), trace.end(), start,
                                        [](double t, const LogicEvent& e) { return t < e.time; });
    if (first - trace.begin() > 1) trace.erase(trace.begin(), first - 1);
}

// The package that runs on any Linux carries its own ngspice, in a folder that
// changes every time it opens (appimage/). The start-up file of ngspice only
// takes fixed paths, so the digital models are loaded from here. Empty when
// the ngspice of the system is used.
std::filesystem::path bundledModels() {
    std::error_code ec;
    const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (ec) return {};
    const auto dir = exe.parent_path().parent_path() / "lib" / SIMC_APP_ID / "ngspice";
    return std::filesystem::exists(dir / "digital.cm", ec) ? dir : std::filesystem::path();
}

} // namespace

// ngspice keeps every point of an analysis until its end, and has no way to
// forget the old ones. A run that lasts until the person stops it would fill
// the memory, so there ngspice keeps nothing (".save none") and the points it
// reports are recorded here, only the recent ones.
//
// ngspice never leaves that mode (a static variable in outitf.c, the same in
// versions 36 to 45): from the first such run on, every run records here.
class NgspiceEngine::Recorder {
public:
    struct Node {
        std::string name;
        std::vector<char> key; // the name as ngspice wants it
        LogicTrace trace;
    };
    std::vector<Node> logic; // empty: ngspice keeps the logic nodes
    double window = 0.0;     // seconds; 0 keeps everything
    bool cut = false;        // something was forgotten
    bool ngspiceGrows = false; // it keeps the past of the logic nodes
    double values = 0.0;       // that came so far

    void begin(const std::vector<std::string>& names) {
        names_ = names;
        time_ = int(std::find(names.begin(), names.end(), "time") - names.begin());
        if (time_ == int(names.size())) time_ = -1;
        blocks_.clear();
        skip_ = 0;
        cut = false;
        values = 0.0;
    }

    void add(pvecvalues* values, int count) {
        if (count != int(names_.size())) return;
        if (blocks_.empty() || blocks_.back().points == kBlock) nextBlock();
        Block& b = blocks_.back();
        for (int i = 0; i < count; ++i) {
            b.real.push_back(values[i]->creal);
            if (!values[i]->is_complex) continue;
            b.imag.resize(std::size_t(kBlock) * names_.size());
            b.imag[b.real.size() - 1] = values[i]->cimag;
        }
        ++b.points;
        values += count;
    }

    // Time of the oldest point kept.
    double start() const { return blocks_.empty() || time_ < 0 ? 0.0 : blocks_.front().real[skip_ * names_.size() + std::size_t(time_)]; }

    // The run is over: what is a bit older than the window goes too.
    void finish() {
        if (!cut || blocks_.size() < 2) return;
        const double from = last() - window;
        const Block& b = blocks_.front();
        while (skip_ + 1 < std::size_t(b.points) && b.real[(skip_ + 1) * names_.size() + std::size_t(time_)] <= from) ++skip_;
    }

    // Fills the values of the vector called v.name.
    void read(SimVector& v, bool complex) const {
        const auto it = std::find(names_.begin(), names_.end(), v.name);
        if (it == names_.end()) return;
        std::size_t points = 0;
        for (const auto& b : blocks_) points += std::size_t(b.points);
        if (complex) v.complex.reserve(points);
        else v.real.reserve(points);
        std::size_t k = skip_;
        for (const auto& b : blocks_) {
            for (; k < std::size_t(b.points); ++k) {
                const std::size_t at = k * names_.size() + std::size_t(it - names_.begin());
                if (complex) v.complex.emplace_back(b.real[at], b.imag.empty() ? 0.0 : b.imag[at]);
                else v.real.push_back(b.real[at]);
            }
            k = 0;
        }
    }

private:
    static constexpr int kBlock = 1024;         // points
    static constexpr std::size_t kChanges = 4000000; // of all the logic nodes
    // Points one after the other, each with one value per vector.
    struct Block {
        std::vector<double> real, imag;
        int points = 0;
    };

    double last() const { return blocks_.back().real[blocks_.back().real.size() - names_.size() + std::size_t(time_)]; }

    void nextBlock() {
        Block fresh;
        if (window > 0 && time_ >= 0 && !blocks_.empty()) {
            const double from = last() - window;
            const auto most = std::max<std::size_t>(2, std::size_t(kMaxValues / (double(kBlock) * double(names_.size()))));
            while (blocks_.size() > 1 && (blocks_[1].real[std::size_t(time_)] <= from || blocks_.size() >= most)) {
                fresh = std::move(blocks_.front()); // its memory serves again
                blocks_.pop_front();
                cut = true;
            }
            if (cut) forgetLogic();
        }
        fresh.points = 0;
        fresh.real.clear();
        fresh.imag.clear();
        fresh.real.reserve(std::size_t(kBlock) * names_.size());
        blocks_.push_back(std::move(fresh));
    }

    void forgetLogic() {
        const std::size_t most = kChanges / std::max<std::size_t>(1, logic.size());
        for (auto& n : logic) {
            // Moving what stays costs time: only once half of it is old.
            if (n.trace.size() > 64 && n.trace[n.trace.size() / 2].time < start()) forgetBefore(n.trace, start());
            if (n.trace.size() > 2 * most) n.trace.erase(n.trace.begin(), n.trace.end() - long(most));
        }
    }

    std::vector<std::string> names_;
    int time_ = -1; // index in names_
    std::deque<Block> blocks_;
    std::size_t skip_ = 0; // points of the first block that are too old
};

NgspiceEngine& NgspiceEngine::instance() {
    static NgspiceEngine engine;
    return engine;
}

// ngspice reads and writes numbers with the C library, so a locale that
// uses a decimal comma (pt_BR, de_DE...) breaks every netlist line.
// Qt sets the locale from the environment at startup; force "C" for numbers.
static void useCNumbers() { std::setlocale(LC_NUMERIC, "C"); }

NgspiceEngine::NgspiceEngine() {
    useCNumbers();
    const auto models = bundledModels();
    if (!models.empty()) setenv("SPICE_LIB_DIR", models.c_str(), 1);
    const int rc = ngSpice_Init(&NgspiceEngine::onOutput, &NgspiceEngine::onStatus,
                                &NgspiceEngine::onExit, &NgspiceEngine::onData, &NgspiceEngine::onInitData,
                                &NgspiceEngine::onBackgroundRunning, this);
    usable_ = (rc == 0);
    // "external" sources and step control for the co-simulation.
    if (usable_)
        ngSpice_Init_Sync(&NgspiceEngine::onVsrc, &NgspiceEngine::onIsrc, &NgspiceEngine::onSync, &ident_, this);
    if (usable_ && !models.empty())
        for (const auto& file : std::filesystem::directory_iterator(models))
            if (file.path().extension() == ".cm") command("codemodel " + file.path().string());
}

NgspiceEngine::~NgspiceEngine() = default;

bool NgspiceEngine::command(const std::string& cmd) {
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back('\0');
    return ngSpice_Command(buf.data()) == 0;
}

int NgspiceEngine::onOutput(char* text, int, void* self) {
    auto* e = static_cast<NgspiceEngine*>(self);
    std::string line = text ? text : "";
    std::lock_guard<std::mutex> lock(e->stateMutex_);
    constexpr const char* kErr = "stderr ";
    if (line.rfind(kErr, 0) == 0) {
        line.erase(0, std::strlen(kErr));
        // Asking a purely analog circuit for its event (digital) nodes makes
        // XSPICE print this; it is not a failure.
        const bool harmless = containsNoCase(line, "no event nodes found");
        if (containsNoCase(line, "error") && !harmless) e->errors_ += line + "\n";
    } else if (line.rfind("stdout ", 0) == 0) {
        line.erase(0, 7);
    }
    e->log_ += line + "\n";
    return 0;
}

int NgspiceEngine::onStatus(char* text, int, void* self) {
    auto* e = static_cast<NgspiceEngine*>(self);
    if (!text) return 0;
    // Status strings look like "tran: 45.3%" or "--ready--".
    const char* pct = std::strrchr(text, '%');
    if (!pct) return 0;
    const char* start = pct;
    while (start > text && (std::isdigit(static_cast<unsigned char>(start[-1])) || start[-1] == '.'))
        --start;
    if (start == pct) return 0;
    const double value = std::strtod(std::string(start, pct).c_str(), nullptr);
    ProgressFn fn;
    {
        std::lock_guard<std::mutex> lock(e->stateMutex_);
        fn = e->progress_;
    }
    if (fn) fn(value);
    return 0;
}

int NgspiceEngine::onExit(int, bool, bool, int, void* self) {
    // ngspice wants to quit (fatal error). The library must not be used
    // again in this process; we report it instead of crashing.
    auto* e = static_cast<NgspiceEngine*>(self);
    e->usable_ = false;
    {
        std::lock_guard<std::mutex> lock(e->stateMutex_);
        e->errors_ += translate("Core", "ngspice encerrou") + "\n";
        e->bgFinished_ = true;
    }
    e->bgCv_.notify_all();
    return 0;
}

int NgspiceEngine::onBackgroundRunning(bool notRunning, int, void* self) {
    auto* e = static_cast<NgspiceEngine*>(self);
    if (notRunning) {
        {
            std::lock_guard<std::mutex> lock(e->stateMutex_);
            e->bgFinished_ = true;
        }
        e->bgCv_.notify_all();
    }
    return 0;
}

int NgspiceEngine::onInitData(pvecinfoall data, int, void* self) {
    auto* e = static_cast<NgspiceEngine*>(self);
    if ((!e->cosim_ && !e->recorder_) || !data) return 0;
    std::vector<std::string> names;
    for (int i = 0; i < data->veccount; ++i) names.push_back(lower(data->vecs[i]->vecname));
    if (e->recorder_) e->recorder_->begin(names);
    if (!e->cosim_) return 0;
    e->values_.assign(names.size(), 0.0);
    e->cosim_->begin(names);
    return 0;
}

int NgspiceEngine::onData(pvecvaluesall data, int, int, void* self) {
    auto* e = static_cast<NgspiceEngine*>(self);
    if ((!e->cosim_ && !e->recorder_) || !data) return 0;
    const int n = data->veccount;
    if (e->recorder_) {
        e->recorder_->add(data->vecsa, n);
        if (e->recorder_->ngspiceGrows && e->recorder_->values > kMaxValues) e->full_ = true;
        e->collectNewLogic();
    }
    if (!e->cosim_) return 0;
    if (int(e->values_.size()) != n) e->values_.assign(n, 0.0);
    for (int i = 0; i < n; ++i) e->values_[i] = data->vecsa[i]->creal;
    e->cosim_->accepted(e->values_.data(), n);
    return 0;
}

int NgspiceEngine::onVsrc(double* value, double time, char* name, int, void* self) {
    auto* e = static_cast<NgspiceEngine*>(self);
    *value = e->cosim_ && name ? e->cosim_->sourceValue(lower(name), time) : 0.0;
    return 0;
}

int NgspiceEngine::onIsrc(double* value, double, char*, int, void*) {
    *value = 0.0;
    return 0;
}

int NgspiceEngine::onSync(double time, double* delta, double, int, int, int, void* self) {
    auto* e = static_cast<NgspiceEngine*>(self);
    if (!e->cosim_ || !delta) return 0;
    const double limit = e->cosim_->maxStep(time);
    if (limit > 0 && *delta > limit) *delta = limit;
    return 0;
}

void NgspiceEngine::requestStop() {
    stopRequested_ = true;
    if (ngSpice_running()) command("bg_halt");
}

// Adds one change of an event (logic) node, as ngspice describes it.
static void addLogic(LogicTrace& trace, const evt_data* e) {
    if (!e || !e->node_value) return;
    const char v = e->node_value[0];
    const char strength = e->node_value[1];
    Logic l = v == '0' ? Logic::Low : v == '1' ? Logic::High : Logic::Unknown;
    if (strength == 'z') l = Logic::HighZ;
    if (!trace.empty() && trace.back().value == l) return;
    if (!trace.empty() && trace.back().time == e->step) trace.back().value = l;
    else trace.push_back({e->step, l});
}

// Event (logic) nodes of XSPICE digital models. Mixed-signal nets use
// "<net>_d" on the logic side; results are stored under the net name.
void NgspiceEngine::collectLogic(SimulationResult& out) {
    const std::set<std::string> known(out.nets.netNames().begin(), out.nets.netNames().end());
    const auto store = [&](const std::string& node, LogicTrace trace) {
        std::string net = node;
        if (!known.count(net) && net.size() > 2 && net.compare(net.size() - 2, 2, "_d") == 0)
            net = net.substr(0, net.size() - 2);
        if (known.count(net) && net != "0") out.digital[net] = std::move(trace);
    };
    if (recorder_ && !recorder_->logic.empty()) {
        for (auto& n : recorder_->logic) store(n.name, std::move(n.trace));
    } else {
        char** nodes = ngSpice_AllEvtNodes();
        for (int i = 0; nodes && nodes[i]; ++i) {
            const pevt_shared_data data = ngGet_Evt_NodeInfo(nodes[i]);
            if (!data) continue;
            LogicTrace trace;
            for (int k = 0; k < data->num_steps; ++k) addLogic(trace, data->evt_dect[k]);
            store(lower(nodes[i]), std::move(trace));
        }
    }
    if (recorder_ && recorder_->cut) {
        // Every trace is complete from digitalStart on; its first entry tells
        // the level there.
        double start = recorder_->start();
        for (const auto& [net, trace] : out.digital)
            if (!trace.empty() && trace.front().time > 0.0) start = std::max(start, trace.front().time);
        out.digitalStart = start;
        for (auto& [net, trace] : out.digital) forgetBefore(trace, start);
    }
}

// ngspice was told to keep only the last change of each event node (esave
// none): what happened since the last accepted point is still there.
void NgspiceEngine::collectNewLogic() {
    for (auto& n : recorder_->logic) {
        const pevt_shared_data data = ngGet_Evt_NodeInfo(n.key.data());
        if (!data) continue;
        for (int k = 0; k < data->num_steps; ++k) addLogic(n.trace, data->evt_dect[k]);
#ifndef _WIN32
        // ngspice never frees the array itself (delete_ret in evtshared.c),
        // and at one call per point that adds up. It is plain malloc memory.
        for (int k = 0; k < data->num_steps; ++k) {
            std::free(data->evt_dect[k]->node_value);
            std::free(data->evt_dect[k]);
        }
        std::free(data->evt_dect);
        data->evt_dect = nullptr;
        data->num_steps = 0;
#endif
    }
}

void NgspiceEngine::collectVectors(SimulationResult& out) {
    char* plot = ngSpice_CurPlot();
    if (!plot) return;
    const std::string plotName = plot;
    if (plotName == "const") return; // no analysis output was produced

    char** names = ngSpice_AllVecs(plot);
    for (int i = 0; names && names[i]; ++i) {
        const std::string full = plotName + "." + names[i];
        std::vector<char> key(full.begin(), full.end());
        key.push_back('\0');
        pvector_info info = ngGet_Vec_Info(key.data());
        if (!info || info->v_length <= 0) continue;

        SimVector v;
        v.name = lower(names[i]);
        if (recorder_) {
            recorder_->read(v, info->v_compdata != nullptr);
        } else if (info->v_compdata) {
            v.complex.reserve(info->v_length);
            for (int k = 0; k < info->v_length; ++k)
                v.complex.emplace_back(info->v_compdata[k].cx_real, info->v_compdata[k].cx_imag);
        } else if (info->v_realdata) {
            v.real.assign(info->v_realdata, info->v_realdata + info->v_length);
        }
        if (isScaleName(v.name)) out.scaleName = v.name;
        out.vectors.push_back(std::move(v));
    }
    collectLogic(out);
    // AC: the frequency scale is complex in ngspice; keep a real copy.
    if (SimVector* f = const_cast<SimVector*>(out.find("frequency")); f && f->isComplex()) {
        for (const auto& c : f->complex) f->real.push_back(c.real());
        f->complex.clear();
    }
}

SimulationResult NgspiceEngine::run(const Netlist& netlist, const ProgressFn& progress, CoSimulation* cosim) {
    std::lock_guard<std::mutex> runLock(runMutex_);
    // Cleared on every way out of this function.
    struct CoSimGuard {
        CoSimulation*& slot;
        ~CoSimGuard() { slot = nullptr; }
    } guard{cosim_};
    SimulationResult result;
    result.kind = netlist.analysis;
    result.nets = netlist.nets;

    if (!usable_) {
        result.diagnostics.error(DiagCode::SimulatorError, {}, translate("Core", "libngspice indisponível"));
        return result;
    }

    // Drop the previous circuit and its plots.
    command("destroy all");
    if (ngSpice_CurPlot() && std::string(ngSpice_CurPlot()) != "const") command("remcirc");
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        log_.clear();
        errors_.clear();
        progress_ = progress;
    }
    stopRequested_ = false;
    full_ = false;

    std::vector<std::vector<char>> storage;
    std::vector<char*> lines;
    const double window = cosim && netlist.analysis == AnalysisKind::Tran ? cosim->window() : 0.0;
    if (window > 0) ngspiceForgets_ = true;
    recorder_.reset();
    if (ngspiceForgets_) {
        recorder_ = std::make_unique<Recorder>();
        recorder_->window = window;
    }
    std::vector<std::string> text = netlist.lines;
    if (window > 0) {
        const auto end = std::find_if(text.rbegin(), text.rend(), [](const std::string& l) { return lower(l) == ".end"; });
        text.insert(end == text.rend() ? text.end() : std::prev(end.base()), ".save none");
    }
    storage.reserve(text.size());
    for (const auto& l : text) {
        storage.emplace_back(l.begin(), l.end());
        storage.back().push_back('\0');
        lines.push_back(storage.back().data());
    }
    lines.push_back(nullptr);
    useCNumbers();
    cosim_ = cosim; // before loading: the operating point already asks the sources
    ngSpice_Circ(lines.data());

    bool loadFailed = false;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        loadFailed = !errors_.empty();
    }

    if (!loadFailed && usable_ && window > 0) {
        // The same for the logic nodes. ngspice 36 cannot: it keeps their
        // changes until the end, and what is old is left out only then.
        std::string before, errors;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            before = std::exchange(log_, {});
            errors = errors_;
        }
        command("esave none");
        const char* const* nodes = ngSpice_AllEvtNodes();
        std::lock_guard<std::mutex> lock(stateMutex_);
        const bool possible = !containsNoCase(log_, "no such command");
        for (int i = 0; possible && nodes && nodes[i]; ++i) {
            const std::string name = nodes[i];
            recorder_->logic.push_back({lower(name), std::vector<char>(name.c_str(), name.c_str() + name.size() + 1), {}});
        }
        recorder_->ngspiceGrows = !possible && nodes && nodes[0];
        log_ = std::move(before);
        errors_ = std::move(errors);
    }

    if (!loadFailed && usable_) {
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            bgFinished_ = false;
        }
        if (command("bg_run")) {
            std::unique_lock<std::mutex> lock(stateMutex_);
            bgCv_.wait(lock, [this] { return bgFinished_; });
        }
        if (recorder_) recorder_->finish();
        collectVectors(result);
    }
    recorder_.reset();

    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        result.log = log_;
        progress_ = nullptr;
        if (!errors_.empty()) result.diagnostics.error(DiagCode::SimulatorError, {}, errors_);
    }
    if (cosim) cosim->finish(result);
    if (stopRequested_) result.diagnostics.warn(DiagCode::SimulatorStopped);
    else if (result.vectors.empty() && !result.diagnostics.hasErrors())
        result.diagnostics.error(DiagCode::SimulatorError, {}, translate("Core", "sem resultados"));
    return result;
}

} // namespace simc
