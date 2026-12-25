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
}

SimulationRunner::~SimulationRunner() {
    if (thread_) {
        stop();
        thread_->wait();
    }
}

bool SimulationRunner::isRunning() const { return thread_ && thread_->isRunning(); }

bool SimulationRunner::start(Netlist netlist) {
    if (isRunning()) return false;
    // Signals emitted from the worker are queued to this object's thread.
    thread_ = QThread::create([this, nl = std::move(netlist)] {
        auto result = std::make_shared<SimulationResult>(NgspiceEngine::instance().run(
            nl, [this](double p) { emit progress(p); }));
        emit finished(result);
    });
    connect(thread_, &QThread::finished, thread_, &QObject::deleteLater);
    emit started();
    thread_->start();
    return true;
}

bool SimulationRunner::startJob(std::function<SimulationResult()> job) {
    if (isRunning()) return false;
    thread_ = QThread::create([this, job = std::move(job)] {
        emit finished(std::make_shared<SimulationResult>(job()));
    });
    connect(thread_, &QThread::finished, thread_, &QObject::deleteLater);
    emit started();
    thread_->start();
    return true;
}

void SimulationRunner::stop() {
    if (isRunning()) NgspiceEngine::instance().requestStop();
}

} // namespace simc
