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

#ifndef Q_MOC_RUN // the moc of Qt 6.2 cannot read this one
#include <filesystem>
#endif
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "simc/core/BoxPart.h"

namespace simc {
class Component;
}

namespace simc::library {

namespace fs = std::filesystem;

// One datasheet variant of a component family (manufacturer, part number,
// package...). Parameters and the symbol-to-model pin map belong to the
// variant, because they change with the package.
// Where a datasheet number came from and how it was measured (section 6.3
// of the specification): typical is the value used; min and max are the
// corners; the condition says at which temperature, current or voltage.
struct ParamDetail {
    std::optional<double> min, max;
    std::string condition; // "25 °C, IF = 10 mA"
    std::string source;    // "pág. 3, fig. 2"
};

struct Variant {
    std::string id;
    bool isDefault = false;
    std::string manufacturer;
    std::string partNumber;
    std::string package;
    std::string datasheetRevision;
    std::string datasheet; // link or file of the user
    // For the board: a name of docs/pcb.md or the .kicad_mod file, in the
    // folder of the component, that footprintText holds. May be empty.
    std::string footprint;
    std::string footprintText;
    std::map<std::string, std::string> footprintPins; // symbol pin -> pads; empty = in order
    std::vector<std::pair<std::string, double>> parameters; // in order
    std::map<std::string, std::string> pinMap;               // symbol pin -> model pin
    std::map<std::string, ParamDetail> details;              // per parameter, optional
    // Parameters the datasheet does not give: the model keeps the SPICE
    // default and the app says so. Never invent a value.
    std::vector<std::string> notInformed;
    // Absolute maximum ratings: "vmax" (V), "imax" (average A), "pmax" (W),
    // "tjmax" (°C). Passing one during a run marks the part as burnt.
    std::map<std::string, double> limits;

    std::optional<double> parameter(const std::string& key) const;
    bool informed(const std::string& key) const;
    bool hasFootprintFile() const; // footprint names a file, not one of the app
};

// A library component: one folder with componente.toml (see
// docs/formato-biblioteca.md). It simulates as one of the built-in kinds
// (`base`) with the parameters of the chosen variant.
struct ComponentDef {
    int format = 1;
    std::string id; // folder name
    std::string name;
    std::string category;
    std::string description;
    std::string author;
    std::string version; // of the package, written by its author ("1.0")
    std::string license;
    std::string base;
    std::vector<std::string> levels; // "basico", "intermediario", "avancado"
    struct Origin {
        std::string type; // "generico", "fabricante", "usuario"
        std::string manufacturer;
        std::string url;
        std::string license; // licence stated by the source
    } origin;
    std::string modelFile;  // optional, relative to the folder
    // The model in modelFile (telas/Imagem 5): its .model/.subckt name and
    // kind, and the text (read from / written to modelFile). It is the
    // advanced level of the component.
    std::string modelName;
    bool modelSubckt = false;
    std::string modelText;
    std::string symbolFile; // optional, relative to the folder
    // Parts with free pins (base "mcu" or "subckt", telas/Imagem 8): the
    // box symbol, the pins and the behaviour. A subcircuit keeps its text
    // in modelFile/modelText.
    std::optional<BoxDefinition> box;
    std::vector<Variant> variants;

    fs::path folder; // where it was read from (not written)

    const Variant* variant(const std::string& id) const; // default when id is empty or unknown
};

// componente.toml <-> ComponentDef. Reading never changes the folder.
std::optional<ComponentDef> readComponent(const fs::path& folder, std::string* error = nullptr);
// Writes componente.toml in `folder` (created if needed).
bool writeComponent(const ComponentDef& def, const fs::path& folder, std::string* error = nullptr);
std::string toToml(const ComponentDef& def);

// Builds a circuit component from a library entry and one of its variants.
std::unique_ptr<Component> instantiate(const ComponentDef& def, const std::string& variantId,
                                       const std::string& reference);

// Folder ids: lower case letters, digits and dashes ("diodo-1n4148").
std::string makeId(const std::string& name);

// Two variants side by side (section 6.5): every parameter and limit of
// either, with a flag where they differ.
struct VariantDiff {
    std::string key; // parameter key, or "limite:vmax" for a limit
    std::optional<double> a, b;
    bool differs = false;
};
std::vector<VariantDiff> compareVariants(const Variant& a, const Variant& b);

// Names of the pieces of a drawn symbol in the files: "linha", "retangulo",
// "elipse", "arco", "texto".
const char* strokeName(SymbolStroke::Kind kind);
// False when the name is unknown or the points do not fit the kind.
bool readStrokeKind(const std::string& name, SymbolStroke& stroke);

// The footprint as BoxDefinition holds it (a name or the text of a drawing)
// into the variant, and back.
void setFootprint(Variant& v, const std::string& footprint, const std::map<std::string, std::string>& pins);
std::string footprintOf(const Variant& v);

// "basico" / "intermediario" / "avancado" -> 0 / 1 / 2 (nullopt if unknown).
std::optional<int> levelIndex(const std::string& name);

// A library folder: biblioteca.toml (optional) plus one folder per component.
struct Library {
    fs::path root;
    std::string name;
    std::string description;
    std::string license; // default licence of the content
    bool readOnly = false;
    bool active = true;
    bool basic = false;  // the community library shipped with the app
    std::vector<ComponentDef> components;
    std::vector<std::string> problems; // folders that could not be read

    static Library load(const fs::path& root, bool readOnly);
};

// Where things live (XDG directories).
struct Paths {
    fs::path basicLibrary; // read only, shipped with the app
    fs::path userData;     // ~/.local/share/simcircuito
    fs::path config;       // ~/.config/simcircuito/bibliotecas.toml

    fs::path userLibrary() const { return userData / "minha-biblioteca"; }
    static Paths standard();
};

// The ordered list of libraries (telas/Imagem 7). Number 1 has the highest
// priority: when two active libraries have a component with the same id,
// the one higher in the list wins. Nothing in a user folder is written,
// moved or deleted except by the explicit actions below.
class LibraryManager {
public:
    explicit LibraryManager(Paths paths);

    // Reads the configuration and every library. Read only.
    void load();
    const Paths& paths() const { return paths_; }
    const std::vector<Library>& libraries() const { return libraries_; }

    struct Resolved {
        const ComponentDef* def;
        int library; // index in libraries()
    };
    // Components of the active libraries, the higher priority winning.
    std::vector<Resolved> components() const;
    std::optional<Resolved> find(const std::string& id) const;
    // Same id in more than one active library: which ones lose.
    std::vector<std::pair<std::string, int>> shadowed() const;

    // --- explicit user actions ---
    void setActive(int index, bool active);
    bool move(int index, int delta);
    // Creates an empty library folder with biblioteca.toml and adds it.
    bool createLibrary(const fs::path& root, const std::string& name, std::string* error = nullptr);
    bool addExisting(const fs::path& root, std::string* error = nullptr);
    // Takes a library off the list. Its files stay where they are.
    bool removeFromList(int index);
    // Saves a component in "Minha biblioteca" (created on the first save).
    bool saveToUserLibrary(ComponentDef def, std::string* error = nullptr);
    // Saves a component in a writable library of the list (index in
    // libraries()). Never overwrites: a taken name gets -2, -3... `savedId`
    // receives the folder name used.
    bool saveToLibrary(ComponentDef def, int index, std::string* error = nullptr, std::string* savedId = nullptr);
    // Writes the list (order, active) to the configuration file.
    bool saveConfig(std::string* error = nullptr) const;
    // Imports a .zip made by exportZip: a whole library (with
    // biblioteca.toml) becomes a new library in the user data folder;
    // loose components go into "Minha biblioteca". Nothing is overwritten.
    bool importZip(const fs::path& zip, std::string* error = nullptr, std::string* imported = nullptr);

    // Zips a library folder or a component folder (read only for the source).
    // Without `keepFolder` the files go straight to the root of the .zip.
    static bool exportZip(const fs::path& folder, const fs::path& zip, std::string* error = nullptr, bool keepFolder = true);

private:
    void ensureUserLibraryListed();
    void insertBelowUserLibrary(Library lib);
    bool ensureUserLibraryFolder(std::string* error);
    void reloadUserLibrary();
    Paths paths_;
    std::vector<Library> libraries_;
};

} // namespace simc::library
