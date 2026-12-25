// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Component.h"

#include <algorithm>
#include <cctype>

namespace simc {

Component::Component(std::string reference) : reference_(std::move(reference)) {}

void Component::addPin(std::string name, std::string number, PinRole role) {
    modelPinOrder_.push_back(static_cast<int>(pins_.size()));
    pins_.push_back({std::move(name), std::move(number), role});
}

void Component::clearPins() {
    pins_.clear();
    modelPinOrder_.clear();
}

int Component::pinIndex(const std::string& key) const {
    for (size_t i = 0; i < pins_.size(); ++i)
        if (pins_[i].name == key) return static_cast<int>(i);
    for (size_t i = 0; i < pins_.size(); ++i)
        if (pins_[i].number == key) return static_cast<int>(i);
    return -1;
}

PinRef Component::pin(const std::string& key) const {
    return PinRef{id_, pinIndex(key)};
}

bool Component::setModelPinOrder(std::vector<int> order) {
    if (order.size() != pins_.size()) return false;
    std::vector<int> sorted = order;
    std::sort(sorted.begin(), sorted.end());
    for (size_t i = 0; i < sorted.size(); ++i)
        if (sorted[i] != static_cast<int>(i)) return false;
    modelPinOrder_ = std::move(order);
    return true;
}

void Component::copyBaseInto(Component& target) const {
    target.reference_ = reference_;
    target.modelPinOrder_ = modelPinOrder_;
    target.precision_ = precision_;
    target.levelsMask_ = levelsMask_;
    target.limits_ = limits_;
    target.spreads_ = spreads_;
    target.libraryId_ = libraryId_;
    target.variantId_ = variantId_;
}

std::optional<double> Component::parameter(const std::string&) const { return std::nullopt; }

void Component::setSupportedLevels(const std::vector<PrecisionLevel>& levels) {
    unsigned m = 0;
    for (auto l : levels) m |= 1u << int(l);
    levelsMask_ = m ? m : 7;
}

PrecisionLevel Component::effectivePrecision() const {
    if (supports(precision_)) return precision_;
    const int want = int(precision_);
    for (int d = 1; d <= 2; ++d) {
        if (want - d >= 0 && supports(PrecisionLevel(want - d))) return PrecisionLevel(want - d);
        if (want + d <= 2 && supports(PrecisionLevel(want + d))) return PrecisionLevel(want + d);
    }
    return PrecisionLevel::Basic;
}

bool Component::setParameter(const std::string&, double) { return false; }

std::string Component::spiceName() const {
    const char p = spicePrefix();
    if (!reference_.empty() &&
        std::toupper(static_cast<unsigned char>(reference_[0])) == std::toupper(static_cast<unsigned char>(p)))
        return reference_;
    return std::string(1, p) + reference_;
}

} // namespace simc
