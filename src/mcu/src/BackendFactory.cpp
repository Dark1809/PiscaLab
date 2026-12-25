// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/mcu/BackendFactory.h"
#include "simc/core/Text.h"
#include "simc/mcu/QemuBackend.h"
#ifdef SIMC_HAVE_SIMAVR
#include "simc/mcu/SimavrBackend.h"
#endif

namespace simc::mcu {

std::unique_ptr<McuBackend> createBackend(const std::string& chip, double clock, const std::string& program,
                                          std::string& error) {
    std::unique_ptr<McuBackend> backend;
    if (const EspChip* esp = espChip(chip)) {
        backend = std::make_unique<QemuBackend>(*esp);
    } else {
#ifdef SIMC_HAVE_SIMAVR
        backend = std::make_unique<SimavrBackend>(uint32_t(clock), chip);
#else
        (void)clock;
        error = translate("Core", "este app foi compilado sem o simavr; instale libsimavr-dev e compile de novo (make deps)");
        return nullptr;
#endif
    }
    if (!backend->load(program, error)) return nullptr;
    return backend;
}

} // namespace simc::mcu
