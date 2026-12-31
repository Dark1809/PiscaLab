// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "RcCircuit.h"
#include "simc/sim/SimulationRunner.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace simc;

TEST_CASE("runner simulates on a worker thread and signals the Qt thread", "[runner]") {
    test::RcStep rc;
    Diagnostics d;
    TranAnalysis tran;
    tran.stop = 20e-3;
    tran.step = 10e-6;
    Netlist nl = NetlistGenerator::generate(rc.circuit, tran, d);

    SimulationRunner runner;
    ResultPtr result;
    Qt::HANDLE resultThread = nullptr;
    QEventLoop loop;
    // A context object (&loop) makes the connection queued to this thread.
    QObject::connect(&runner, &SimulationRunner::finished, &loop, [&](ResultPtr r) {
        result = r;
        resultThread = QThread::currentThreadId();
        loop.quit();
    });
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);

    REQUIRE(runner.start(nl));
    CHECK(runner.isRunning());
    CHECK_FALSE(runner.start(nl)); // only one run at a time
    loop.exec();

    REQUIRE(result);
    CHECK(result->ok());
    CHECK(resultThread == QThread::currentThreadId());
}

TEST_CASE("the next run can start as soon as the result arrives") {
    SimulationRunner runner;
    QEventLoop loop;
    int done = 0;
    bool refused = false;
    const auto next = [&] { return runner.startJob([] { return SimulationResult(); }); };
    QObject::connect(&runner, &SimulationRunner::finished, &loop, [&] {
        if (++done == 500) loop.quit();
        else if (!next()) {
            refused = true;
            loop.quit();
        }
    });
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    REQUIRE(next());
    loop.exec();
    CHECK_FALSE(refused);
    CHECK(done == 500);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return Catch::Session().run(argc, argv);
}
