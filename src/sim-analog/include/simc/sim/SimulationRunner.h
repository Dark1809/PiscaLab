// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include "simc/core/Netlist.h"
#include "simc/sim/SimulationResult.h"

#include <QObject>
#include <QThread>
#include <QTimer>
#include <QPointer>
#include <functional>
#include <memory>

namespace simc {

using ResultPtr = std::shared_ptr<const SimulationResult>;

// Runs ngspice on its own thread and reports back through Qt signals, so
// the interface never blocks while a simulation is running. Signals are
// emitted from the worker thread: connect them to a QObject living in the
// GUI thread (or pass a context object) so they are delivered queued.
class SimulationRunner : public QObject {
    Q_OBJECT
public:
    explicit SimulationRunner(QObject* parent = nullptr);
    ~SimulationRunner() override;

    // Until the result reaches this object's thread. So whoever hears
    // finished() there can start the next simulation at once.
    bool isRunning() const { return running_; }

public slots:
    // Ignored (returns false) if a simulation is already running.
    bool start(simc::Netlist netlist);
    // Runs any simulation job (e.g. the fast digital simulator) the same way.
    bool startJob(std::function<simc::SimulationResult()> job);
    void stop();

signals:
    void started();
    void progress(double percent);
    void finished(simc::ResultPtr result);

private:
    bool launch(QThread* thread);

    QPointer<QThread> thread_;
    QTimer stopping_;
    bool running_ = false; // only touched on this object's thread
};

} // namespace simc

Q_DECLARE_METATYPE(simc::ResultPtr)
