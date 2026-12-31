// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Circuit.h"

#include <algorithm>
#include <cctype>
#include <numeric>
#include <set>

namespace simc {

std::string NetMap::netOf(PinRef p) const {
    auto it = pinNet_.find(p);
    return it == pinNet_.end() ? std::string() : it->second;
}

std::vector<PinRef> NetMap::pinsOf(const std::string& net) const {
    std::vector<PinRef> out;
    for (const auto& [pin, name] : pinNet_)
        if (name == net) out.push_back(pin);
    return out;
}

Component& Circuit::adopt(std::unique_ptr<Component> c) {
    c->id_ = nextId_++;
    components_.push_back(std::move(c));
    return *components_.back();
}

bool Circuit::remove(ComponentId id) {
    auto it = std::find_if(components_.begin(), components_.end(),
                           [id](const auto& c) { return c->id() == id; });
    if (it == components_.end()) return false;
    components_.erase(it);
    connections_.erase(std::remove_if(connections_.begin(), connections_.end(),
                                      [id](const Connection& w) {
                                          return w.a.component == id || w.b.component == id;
                                      }),
                       connections_.end());
    for (auto l = labels_.begin(); l != labels_.end();)
        l = l->first.component == id ? labels_.erase(l) : std::next(l);
    return true;
}

Component* Circuit::find(ComponentId id) const {
    for (const auto& c : components_)
        if (c->id() == id) return c.get();
    return nullptr;
}

Component* Circuit::findByReference(const std::string& ref) const {
    for (const auto& c : components_)
        if (c->reference() == ref) return c.get();
    return nullptr;
}

bool Circuit::isValid(PinRef p) const {
    const Component* c = find(p.component);
    return c && p.pin >= 0 && p.pin < c->pinCount();
}

bool Circuit::connect(PinRef a, PinRef b) {
    if (!isValid(a) || !isValid(b)) return false;
    connections_.push_back({a, b});
    return true;
}

bool Circuit::disconnect(PinRef a, PinRef b) {
    auto it = std::find_if(connections_.begin(), connections_.end(), [&](const Connection& w) {
        return (w.a == a && w.b == b) || (w.a == b && w.b == a);
    });
    if (it == connections_.end()) return false;
    connections_.erase(it);
    return true;
}

bool Circuit::setNetLabel(PinRef p, std::string label) {
    if (!isValid(p)) return false;
    labels_.erase(p);
    return label.empty() || addNetLabel(p, std::move(label));
}

bool Circuit::addNetLabel(PinRef p, std::string label) {
    if (!isValid(p) || label.empty()) return false;
    labels_.emplace(p, std::move(label));
    return true;
}

std::string sanitizeNodeName(const std::string& label) {
    std::string out;
    for (unsigned char c : label) {
        if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
        else if (c == '_' || c == '-' || c == ' ') out += '_';
    }
    if (out.empty() || out == "0" || out == "gnd") return out.empty() ? "net" : "0";
    if (std::isdigit(static_cast<unsigned char>(out[0]))) out = "n_" + out;
    return out;
}

NetMap Circuit::resolveNets(Diagnostics& diag) const {
    NetMap map;
    if (components_.empty()) {
        diag.warn(DiagCode::EmptyCircuit);
        return map;
    }

    // Duplicate references.
    std::set<std::string> seen;
    for (const auto& c : components_)
        if (!c->isGround() && !seen.insert(c->reference()).second)
            diag.warn(DiagCode::DuplicateReference, c->reference());

    // Flat index for every pin, then union-find over connections.
    std::vector<PinRef> pins;
    std::map<PinRef, size_t> index;
    for (const auto& c : components_)
        for (int i = 0; i < c->pinCount(); ++i) {
            index[c->pin(i)] = pins.size();
            pins.push_back(c->pin(i));
        }
    std::vector<size_t> parent(pins.size());
    std::iota(parent.begin(), parent.end(), 0);
    auto findRoot = [&](size_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    std::vector<int> degree(pins.size(), 0);
    for (const auto& w : connections_) {
        const size_t a = index.at(w.a), b = index.at(w.b);
        ++degree[a];
        ++degree[b];
        parent[findRoot(a)] = findRoot(b);
    }

    // The same name joins, also through a net that has several: with "0V" on a
    // ground symbol, every "0V" is ground.
    std::map<std::string, size_t> named;
    for (const auto& c : components_)
        if (c->isGround()) {
            const size_t root = findRoot(index.at(c->pin(0)));
            const auto [it, fresh] = named.try_emplace("0", root);
            if (!fresh) parent[root] = findRoot(it->second);
        }
    for (const auto& [pin, label] : labels_) {
        const size_t root = findRoot(index.at(pin));
        const auto [it, fresh] = named.try_emplace(sanitizeNodeName(label), root);
        if (!fresh) parent[root] = findRoot(it->second);
    }

    // Name each group: ground wins, then labels, then generated names in the
    // order components were added (stable between runs).
    std::map<size_t, std::string> groupName;
    bool hasGround = false;
    for (const auto& c : components_)
        if (c->isGround()) {
            hasGround = true;
            groupName[findRoot(index.at(c->pin(0)))] = "0";
        }
    std::set<std::string> told; // one warning for each extra name
    for (const auto& [pin, label] : labels_) {
        const size_t root = findRoot(index.at(pin));
        const std::string name = sanitizeNodeName(label);
        auto it = groupName.find(root);
        if (it == groupName.end()) groupName[root] = name;
        else if (it->second != name && told.insert(name).second) {
            const std::string& kept = it->second;
            diag.warn(DiagCode::ConflictingLabels, kept == "0" ? "GND" : kept, label);
        }
    }
    std::set<std::string> used;
    for (const auto& [root, name] : groupName) used.insert(name);
    hasGround = used.count("0") > 0; // a "GND" label also counts as ground
    int counter = 1;
    for (size_t i = 0; i < pins.size(); ++i) {
        const size_t root = findRoot(i);
        if (groupName.count(root)) continue;
        std::string name;
        do { name = "n" + std::to_string(counter++); } while (used.count(name));
        used.insert(name);
        groupName[root] = name;
    }

    for (size_t i = 0; i < pins.size(); ++i) map.pinNet_[pins[i]] = groupName[findRoot(i)];
    if (hasGround) map.names_.push_back("0");
    for (size_t i = 0; i < pins.size(); ++i) {
        const std::string& n = map.pinNet_[pins[i]];
        if (std::find(map.names_.begin(), map.names_.end(), n) == map.names_.end())
            map.names_.push_back(n);
    }

    // Unconnected pins: no wire, and not named by a label.
    for (size_t i = 0; i < pins.size(); ++i) {
        if (degree[i] > 0 || labels_.count(pins[i])) continue;
        const Component* c = find(pins[i].component);
        if (c->isGround() || c->pins()[pins[i].pin].optional) continue;
        const std::string tied = c->tiedPins(pins[i].pin);
        bool wired = false; // another pin of the same node of the part is
        for (size_t j = 0; j < pins.size() && !tied.empty() && !wired; ++j)
            wired = pins[j].component == pins[i].component && (degree[j] > 0 || labels_.count(pins[j])) &&
                    c->tiedPins(pins[j].pin) == tied;
        if (wired) continue;
        diag.warn(DiagCode::UnconnectedPin, c->reference(), c->pins()[pins[i].pin].name);
    }
    // Logic-only circuits need no ground symbol: logic levels are implicit.
    const bool anyAnalog = std::any_of(components_.begin(), components_.end(), [](const auto& c) { return !c->isDigital() && !c->isPassThrough(); });
    if (!hasGround && anyAnalog) diag.warn(DiagCode::NoGround);
    return map;
}

} // namespace simc
