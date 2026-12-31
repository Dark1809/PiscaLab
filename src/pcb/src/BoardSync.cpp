// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/BoardSync.h"

#include "simc/core/BoxPart.h"
#include "simc/core/Connectors.h"

#include "simc/pcb/Placement.h"

#include <algorithm>
#include <sstream>

namespace simc::pcb {

namespace {

std::string pinKey(const Component& c, int i) { return c.boxDefinition() ? c.pins()[i].number : c.pins()[i].name; }

std::map<std::string, std::string> padNets(const PinMap& pins, const std::map<std::string, std::string>& pinNet) {
    std::map<std::string, std::string> out;
    for (const auto& [pin, pads] : pins) {
        const auto net = pinNet.find(pin);
        if (net == pinNet.end() || net->second.empty()) continue;
        std::istringstream in(pads);
        for (std::string pad; std::getline(in, pad, ',');) out[pad] = net->second;
    }
    return out;
}

} // namespace

namespace {
// Supplies of the same voltage are different nets in the simulator, each
// with its ideal source, but one single rail on a real board: every +5V
// terminal and the 5 V source are the same copper. Names given by the user
// keep rails apart ("AVCC" and "VCC"). Net -> the one that stands for it.
std::map<std::string, std::string> sameRail(const Schematic& s, const Schematic::Built& built, const NetMap& nets, const std::set<std::string>& labelled) {
    std::map<double, std::vector<std::string>> rails;
    for (const auto& p : s.parts()) {
        const Component& c = *p.component;
        const std::string kind = c.kindId();
        const auto id = built.partToComponent.find(p.id);
        if (id == built.partToComponent.end()) continue;
        const bool terminal = kind == "vterm" || (kind == "vgen" && c.parameter("wave").value_or(0.0) == 0.0);
        const auto* conn = dynamic_cast<const Connector*>(&c);
        const bool plugged = conn && conn->supplies();
        if (!terminal && ((kind != "vdc" && !plugged) || nets.netOf({id->second, 1}) != "0")) continue;
        const std::string net = nets.netOf({id->second, 0});
        auto& same = rails[c.parameter(kind == "vdc" ? "dc" : "voltage").value_or(0.0)];
        if (net != "0" && std::find(same.begin(), same.end(), net) == same.end()) same.push_back(net);
    }
    std::map<std::string, std::string> out;
    for (auto& [volts, same] : rails) {
        std::vector<std::string> named, loose;
        for (const auto& n : same) (labelled.count(n) ? named : loose).push_back(n);
        if (volts == 0.0 || loose.empty()) continue;
        const std::string rail = named.size() == 1 ? named[0] : loose[0];
        for (const auto& n : loose)
            if (n != rail) out[n] = rail;
    }
    return out;
}

std::set<std::string> labelledNets(const Schematic& s) {
    std::set<std::string> out;
    for (const auto& l : s.labels()) out.insert(sanitizeNodeName(s.netName(l)));
    return out;
}
} // namespace

std::map<std::string, std::string> joinedRails(const Schematic& s, const Schematic::Built& built, const NetMap& nets) {
    return sameRail(s, built, nets, labelledNets(s));
}

SyncReport syncBoard(Board& b, const Schematic& s, const PartInfo& info) {
    SyncReport report;
    const auto built = s.buildCircuit();
    Diagnostics ignored; // the drawing shows its own warnings
    const NetMap nets = built.circuit->resolveNets(ignored);

    const std::set<std::string> labelled = labelledNets(s);

    // The drawing numbers its nets again when it changes: a current stays
    // with the pads it was given for.
    std::map<std::string, std::set<std::pair<int, std::string>>> carried;
    for (const auto& p : b.parts)
        for (const auto& [pad, net] : p.padNet)
            if (b.currents.count(net)) carried[net].insert({p.id, pad});

    // Net of each pin of each part; "" for a pin that goes nowhere.
    std::map<std::string, std::map<std::string, std::string>> wanted;
    const auto rails = sameRail(s, built, nets, labelled);
    std::set<std::string> power{"0"};
    std::map<std::string, std::string> names;
    std::vector<const Part*> mounted;
    for (const auto& p : s.parts()) {
        const Component& c = *p.component;
        const auto id = built.partToComponent.find(p.id);
        if (id == built.partToComponent.end()) continue;
        std::vector<std::string> pinNets;
        for (int i = 0; i < c.pinCount(); ++i) {
            const std::string net = nets.netOf({id->second, i});
            pinNets.push_back(net == "0" || labelled.count(net) || nets.pinsOf(net).size() > 1 ? net : std::string());
        }
        for (auto& n : pinNets)
            if (const auto it = rails.find(n); it != rails.end()) n = it->second;
        // The simulator joins the supply pins of a chip; on the board each
        // one needs its track. (A ready-made board joins them by itself.)
        if (const auto* box = c.boxDefinition(); box && box->behavior == BoxDefinition::Behavior::Microcontroller && isPackageLayout(*box))
            for (int i = 0; i < c.pinCount(); ++i)
                for (int j = 0; j < c.pinCount() && pinNets[i].empty(); ++j)
                    if (!c.tiedPins(i).empty() && c.tiedPins(i) == c.tiedPins(j)) pinNets[i] = pinNets[j];
        const BoardRole role = boardRole(c);
        const std::string kind = c.kindId();
        if (role == BoardRole::Power || kind == "vdc" || kind == "battery" || kind == "conn-dc" || kind == "conn-usbc") {
            // The contact of a jack and the CC pins carry almost nothing.
            for (std::size_t i = 0; i < std::min<std::size_t>(2, pinNets.size()); ++i)
                if (!pinNets[i].empty()) power.insert(pinNets[i]);
        }
        if (role == BoardRole::Power && !pinNets.empty() && !pinNets[0].empty() && info.value && !labelled.count(pinNets[0]))
            names[pinNets[0]] = info.value(c);
        if (role == BoardRole::Ideal) report.ideal.push_back(c.reference());
        if (role != BoardRole::Mounted || wanted.count(c.reference())) continue;
        auto& pins = wanted[c.reference()];
        for (int i = 0; i < c.pinCount(); ++i) pins[pinKey(c, i)] = pinNets[i];
        mounted.push_back(&p);
    }

    // A part that only changed its name keeps its place.
    std::vector<BoardPart*> orphans;
    for (auto& p : b.parts)
        if (!p.boardOnly && !wanted.count(p.reference)) orphans.push_back(&p);
    for (const Part* p : mounted) {
        const std::string& ref = p->component->reference();
        if (b.partByReference(ref)) continue;
        std::vector<BoardPart*> same;
        for (auto* o : orphans)
            if (o && o->kind == p->component->kindId()) same.push_back(o);
        const int fresh = int(std::count_if(mounted.begin(), mounted.end(), [&](const Part* q) {
            return !b.partByReference(q->component->reference()) && q->component->kindId() == p->component->kindId();
        }));
        if (same.size() != 1 || fresh != 1) continue;
        same[0]->reference = ref;
        std::replace(orphans.begin(), orphans.end(), same[0], static_cast<BoardPart*>(nullptr));
        report.netsChanged = true;
    }
    std::set<int> gone;
    for (const auto* o : orphans)
        if (o) {
            gone.insert(o->id);
            report.removed.push_back(o->reference);
        }
    b.parts.erase(std::remove_if(b.parts.begin(), b.parts.end(), [&](const BoardPart& p) { return gone.count(p.id) > 0; }), b.parts.end());

    std::vector<int> fresh;
    std::map<int, Pt> hint;
    for (const Part* p : mounted) {
        const Component& c = *p->component;
        BoardPart* bp = b.partByReference(c.reference());
        if (bp && (bp->boardOnly || bp->kind != c.kindId())) {
            // Another part took the name.
            if (bp->boardOnly) bp->reference = b.nextReference("J");
            else {
                bp->kind = c.kindId();
                bp->footprint.clear();
                bp->pins.clear();
            }
            if (bp->boardOnly) bp = nullptr;
        }
        if (!bp) {
            BoardPart n;
            n.id = b.newId();
            n.reference = c.reference();
            n.kind = c.kindId();
            b.parts.push_back(n);
            bp = &b.parts.back();
            fresh.push_back(n.id);
            // The sheets side by side.
            const int slot = Schematic::slotOf(p->placement.pos.x);
            hint[n.id] = {p->placement.pos.x - Schematic::originX(slot) + 150 * slot, p->placement.pos.y};
            report.added.push_back(n.reference);
        }
        const auto choices = footprintChoices(c);
        // A connector that got more or fewer pins keeps its kind of footprint.
        const auto family = [](std::string id) { return id.erase(id.find_last_not_of("0123456789") + 1); };
        const std::string before = bp->footprint;
        const bool resized = (c.parameter("pins") || c.parameter("pinsPerRow")) && int(bp->pins.size()) != c.pinCount();
        const bool known = !resized && !bp->footprint.empty() && makeFootprint(bp->footprint) &&
                           std::all_of(bp->pins.begin(), bp->pins.end(), [&](const auto& e) { return wanted[c.reference()].count(e.first); });
        if (!known) {
            const FootprintChoice given = info.footprint ? info.footprint(c) : FootprintChoice{};
            const auto asked = given.footprint.empty() ? std::nullopt : makeFootprint(given.footprint);
            const auto usual = std::find_if(choices.begin(), choices.end(), [&](const auto& ch) { return ch.footprint == given.footprint; });
            if (asked && (!given.pins.empty() || usual == choices.end())) {
                // Named in the library; without an order, pads in pin order.
                bp->footprint = given.footprint;
                bp->pins = given.pins.empty() ? pinsInOrder(c, *asked) : given.pins;
            } else if (!choices.empty()) {
                const auto same = std::find_if(choices.begin(), choices.end(), [&](const auto& ch) { return resized && family(ch.footprint) == family(before); });
                const FootprintChoice& pick = same != choices.end() ? *same : usual != choices.end() ? *usual : choices.front();
                bp->footprint = pick.footprint;
                bp->pins = pick.pins;
            }
        }
        if (info.value) bp->value = info.value(c);
        auto pads = padNets(bp->pins, wanted[c.reference()]);
        if (pads != bp->padNet) {
            bp->padNet = std::move(pads);
            report.netsChanged = true;
        }
    }

    // Nets that the drawing no longer has: loose pins of the connectors and
    // no copper fill.
    std::set<std::string> alive;
    for (const auto& n : nets.netNames())
        if (!rails.count(n)) alive.insert(n);
    for (auto& p : b.parts)
        if (p.boardOnly)
            for (auto& [pad, net] : p.padNet)
                if (!alive.count(net)) net.clear();
    for (auto& f : b.fill)
        if (!alive.count(f)) f.clear();

    if (!b.currents.empty()) {
        std::map<std::string, NetCurrent> now;
        for (const auto& [net, current] : b.currents) {
            std::map<std::string, int> votes;
            for (const auto& [id, pad] : carried[net])
                if (const BoardPart* p = b.part(id))
                    if (const auto it = p->padNet.find(pad); it != p->padNet.end() && !it->second.empty()) ++votes[it->second];
            std::string to;
            for (const auto& [n, count] : votes)
                if (to.empty() || count > votes[to] || (count == votes[to] && n == net)) to = n;
            // Two nets that became one: the larger current.
            if (to.empty()) continue;
            const auto [it, isNew] = now.emplace(to, current);
            if (isNew) continue;
            it->second.simulated = std::max(it->second.simulated, current.simulated);
            if (current.typed) it->second.typed = std::max(it->second.typed.value_or(0), *current.typed);
        }
        b.currents = std::move(now);
    }

    // The width of a supply the user chose by hand stays.
    for (const auto& n : power)
        if (!b.started || !b.netNames.count(n)) b.powerNets.insert(n);
    for (auto it = b.powerNets.begin(); it != b.powerNets.end();) it = alive.count(*it) ? std::next(it) : b.powerNets.erase(it);
    b.netNames.clear();
    for (const auto& n : alive) {
        const auto it = names.find(n);
        b.netNames[n] = it != names.end() ? it->second : n == "0" ? "GND" : n;
    }

    if (!fresh.empty()) placeNewParts(b, fresh, hint, !b.started);
    b.refreshNets();
    b.started = true;
    return report;
}

std::vector<std::string> netsWithoutConnector(const Board& b) {
    std::set<std::string> used, reached;
    for (const auto& p : b.parts) {
        const bool connector = p.boardOnly || p.footprint.rfind("TERMINAL", 0) == 0 || p.kind == "vdc" || p.kind == "battery" || p.kind.rfind("conn-", 0) == 0;
        for (const auto& [pad, net] : p.padNet) {
            if (net.empty()) continue;
            if (!connector) used.insert(net);
            else reached.insert(net);
        }
    }
    std::vector<std::string> out;
    for (const auto& n : b.powerNets)
        if (used.count(n) && !reached.count(n)) out.push_back(n);
    // Ground last, as the "-" of the connector.
    std::stable_partition(out.begin(), out.end(), [](const std::string& n) { return n != "0"; });
    return out;
}

int addConnector(Board& b, const std::string& footprint, const std::vector<std::string>& nets) {
    const auto f = makeFootprint(footprint);
    if (!f) return 0;
    BoardPart p;
    p.id = b.newId();
    p.reference = b.nextReference("J");
    p.footprint = footprint;
    p.boardOnly = true;
    const auto pads = f->padNumbers();
    for (std::size_t i = 0; i < pads.size(); ++i) p.padNet[pads[i]] = i < nets.size() ? nets[i] : std::string();
    b.parts.push_back(p);
    placeNewParts(b, {p.id}, {}, false);
    return p.id;
}

int addHole(Board& b, Pt at) {
    BoardPart p;
    p.id = b.newId();
    p.reference = b.nextReference("H");
    p.footprint = "HOLE-3.2";
    p.boardOnly = true;
    p.locked = true;
    p.showReference = false;
    p.pos = at;
    b.parts.push_back(p);
    return p.id;
}

void setFootprint(Board& b, int partId, const FootprintChoice& choice) {
    BoardPart* p = b.part(partId);
    if (!p || !makeFootprint(choice.footprint)) return;
    // Pins that no pad could tell about before keep an empty net.
    std::map<std::string, std::string> pinNet;
    for (const auto& [pin, pads] : p->pins) {
        const auto it = p->padNet.find(pads.substr(0, pads.find(',')));
        if (it != p->padNet.end()) pinNet[pin] = it->second;
    }
    b.place(partId, [&](BoardPart& q) {
        q.footprint = choice.footprint;
        q.pins = choice.pins;
        q.padNet = padNets(q.pins, pinNet);
        q.labelAt.reset();
    });
    b.refreshNets();
}

} // namespace simc::pcb
