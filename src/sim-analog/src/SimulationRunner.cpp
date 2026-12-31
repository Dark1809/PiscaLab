// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/sim/SimulationRunner.h"
#include "simc/sim/NgspiceEngine.h"

namespace simc {

SimulationRunner::SimulationRunner(QObject* parent) : QObject(parent) {
    qRegisterMetaType<simc::ResultPtr>("simc::ResultPtr");
    // Connected before anyone else can be, so it is the first to hear. The
    // signal is the last thing the worker does: it ends at once.
    connect(this, &SimulationRunner::finished, this, [this] {
        if (thread_) thread_->wait();
        running_ = false;
        stopping_.stop();
    });
    stopping_.setInterval(20);
    connect(&stopping_, &QTimer::timeout, this, [] { NgspiceEngine::instance().requestStop(); });
}

SimulationRunner::~SimulationRunner() {
    if (thread_) {
        do stop(); // see there: once may not be enough
        while (!thread_->wait(20));
    }
}

bool SimulationRunner::launch(QThread* thread) {
    thread_ = thread;
    running_ = true;
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    emit started();
    thread->start();
    return true;
}

bool SimulationRunner::start(Netlist netlist) {
    if (isRunning()) return false;
    // Signals emitted from the worker are queued to this object's thread.
    return launch(QThread::create([this, nl = std::move(netlist)] {
        auto result = std::make_shared<SimulationResult>(NgspiceEngine::instance().run(
            nl, [this](double p) { emit progress(p); }));
        emit finished(result);
    }));
}

bool SimulationRunner::startJob(std::function<SimulationResult()> job) {
    if (isRunning()) return false;
    return launch(QThread::create([this, job = std::move(job)] {
        emit finished(std::make_shared<SimulationResult>(job()));
    }));
}

void SimulationRunner::stop() {
    if (!isRunning()) return;
    NgspiceEngine::instance().requestStop();
    // A run that was just asked for may not have begun, and what begins does
    // not know of requests from before it: ask until it ends.
    stopping_.start();
}

} // namespace simc
