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

#include "simc/core/Component.h"
#include "simc/core/Diagnostics.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace simc {

// Electrical connection between two pins (the drawing geometry of a wire
// lives in the schematic editor; the core only needs connectivity).
struct Connection {
    PinRef a;
    PinRef b;
};

// Result of resolving connectivity: which SPICE node each pin belongs to.
class NetMap {
public:
    // SPICE node name of a pin ("0" for ground), or empty if unknown.
    std::string netOf(PinRef p) const;
    // All node names, ground first if present.
    const std::vector<std::string>& netNames() const { return names_; }
    // Pins attached to a node.
    std::vector<PinRef> pinsOf(const std::string& net) const;

private:
    friend class Circuit;
    std::map<PinRef, std::string> pinNet_;
    std::vector<std::string> names_;
};

// The circuit model: components plus connections. Independent of Qt.
class Circuit {
public:
    Circuit() = default;
    Circuit(const Circuit&) = delete;
    Circuit& operator=(const Circuit&) = delete;

    template <class T, class... Args>
    T& add(Args&&... args) {
        auto c = std::make_unique<T>(std::forward<Args>(args)...);
        T& ref = *c;
        adopt(std::move(c));
        return ref;
    }
    Component& adopt(std::unique_ptr<Component> c);
    // Removes the component and every connection and label touching it.
    bool remove(ComponentId id);

    const std::vector<std::unique_ptr<Component>>& components() const { return components_; }
    Component* find(ComponentId id) const;
    Component* findByReference(const std::string& ref) const;

    // Joins two pins electrically. Returns false if a pin does not exist.
    bool connect(PinRef a, PinRef b);
    bool disconnect(PinRef a, PinRef b);
    const std::vector<Connection>& connections() const { return connections_; }

    // Names the net a pin belongs to (like a net label on the schematic).
    // Nets with the same name are one net, and a net can have several names:
    // set replaces the names given to this pin, add gives it one more.
    bool setNetLabel(PinRef p, std::string label);
    bool addNetLabel(PinRef p, std::string label);
    const std::multimap<PinRef, std::string>& netLabels() const { return labels_; }

    // Resolves nets. Reports unconnected pins, missing ground, duplicate
    // references and conflicting labels as warnings: none of them block.
    NetMap resolveNets(Diagnostics& diag) const;

    bool isValid(PinRef p) const;

private:
    std::vector<std::unique_ptr<Component>> components_;
    std::vector<Connection> connections_;
    std::multimap<PinRef, std::string> labels_;
    ComponentId nextId_ = 1;
};

// Turns a free-form label into a valid, lower-case SPICE node name.
std::string sanitizeNodeName(const std::string& label);

} // namespace simc
