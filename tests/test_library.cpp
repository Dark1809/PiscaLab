// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Digital circuits in both modes (telas/Imagem 4): a 4-bit counter counts
// Component libraries in layers (Phase 4, telas/Imagem 7).

#include "simc/core/Circuit.h"
#include "simc/core/Component.h"
#include "simc/library/Library.h"

#include <catch2/catch_test_macros.hpp>
#include <zip.h>

#include <atomic>
#include <cstdint>
#include <fstream>
#include <map>
#include <random>
#include <sstream>

using namespace simc;
using namespace simc::library;

namespace {

// A fresh temporary folder per test, deleted at the end.
struct TempDir {
    fs::path path;
    TempDir() {
        static std::atomic<int> n{0};
        path = fs::temp_directory_path() /
               ("simc-lib-" + std::to_string(std::random_device{}()) + "-" + std::to_string(n++));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

const fs::path kBasic = fs::path(SIMC_SOURCE_DIR) / "data" / "biblioteca-basica";

Paths pathsIn(const fs::path& base, const fs::path& basic = kBasic) {
    Paths p;
    p.basicLibrary = basic;
    p.userData = base / "share" / "simcircuito";
    p.config = base / "config" / "simcircuito" / "bibliotecas.toml";
    return p;
}

// path -> FNV-1a hash of the content, plus the modification time, for every
// file under `root`.
std::map<std::string, std::string> snapshot(const fs::path& root) {
    std::map<std::string, std::string> out;
    std::error_code ec;
    if (!fs::exists(root, ec)) return out;
    for (const auto& e : fs::recursive_directory_iterator(root)) {
        const std::string rel = fs::relative(e.path(), root).generic_string();
        if (!e.is_regular_file()) {
            out[rel] = "dir";
            continue;
        }
        std::ifstream in(e.path(), std::ios::binary);
        std::uint64_t h = 1469598103934665603ull;
        char c;
        while (in.get(c)) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        const auto t = fs::last_write_time(e.path()).time_since_epoch().count();
        out[rel] = std::to_string(h) + "@" + std::to_string(t);
    }
    return out;
}

ComponentDef myDiode() {
    ComponentDef d;
    d.name = "Diodo 1N4148 (meu)";
    d.category = "Semicondutores";
    d.description = "Parâmetros que eu tirei do datasheet.";
    d.author = "Eu";
    d.license = "CC0-1.0";
    d.base = "diode";
    d.levels = {"basico", "intermediario"};
    d.origin.type = "usuario";
    Variant v;
    v.id = "1n4148w";
    v.isDefault = true;
    v.manufacturer = "Fabricante X";
    v.partNumber = "1N4148W";
    v.package = "SOD-123";
    v.parameters = {{"is", 2.52e-9}, {"n", 1.752}, {"rs", 0.568}};
    v.pinMap = {{"A", "1"}, {"K", "2"}};
    d.variants.push_back(v);
    Variant w = v;
    w.id = "outra";
    w.isDefault = false;
    w.parameters = {{"is", 4e-9}, {"n", 1.9}, {"rs", 0.7}};
    d.variants.push_back(w);
    return d;
}

} // namespace

TEST_CASE("basic library: 163 components, all readable and placeable", "[library]") {
    const Library lib = Library::load(kBasic, true);
    INFO((lib.problems.empty() ? std::string() : lib.problems.front()));
    CHECK(lib.problems.empty());
    CHECK(lib.name == "Básica (comunidade)");
    REQUIRE(lib.components.size() == 163);
    for (const auto& def : lib.components) {
        INFO(def.id);
        CHECK(!def.name.empty());
        CHECK(!def.category.empty());
        CHECK(def.license == "CC0-1.0");
        CHECK(def.origin.type == "generico");
        CHECK(def.origin.manufacturer.empty()); // nothing from a manufacturer
        REQUIRE(def.variant("") != nullptr);
        auto c = instantiate(def, "", "X1");
        REQUIRE(c);
        CHECK(c->kindId() == def.base);
        CHECK(c->libraryId() == def.id);
        // Every parameter written in the file is known by the component.
        for (const auto& [k, v] : def.variant("")->parameters) CHECK(c->parameter(k).value_or(-1e99) == v);
    }
}

TEST_CASE("pin map of the variant sets the symbol-to-model order", "[library]") {
    const Library lib = Library::load(kBasic, true);
    const ComponentDef* npn = nullptr;
    for (const auto& d : lib.components)
        if (d.id == "transistor-npn") npn = &d;
    REQUIRE(npn);
    auto q = instantiate(*npn, "", "Q1");
    // Symbol order B C E; SPICE wants C B E.
    CHECK(q->modelPinOrder() == std::vector<int>{1, 0, 2});

    ComponentDef swapped = *npn;
    swapped.variants[0].pinMap = {{"E", "1"}, {"B", "2"}, {"C", "3"}};
    auto q2 = instantiate(swapped, "", "Q2");
    CHECK(q2->modelPinOrder() == std::vector<int>{2, 0, 1});
}

TEST_CASE("componente.toml round trip keeps every field", "[library]") {
    TempDir t;
    const ComponentDef d = myDiode();
    std::string err;
    REQUIRE(writeComponent(d, t.path / "diodo", &err));
    auto back = readComponent(t.path / "diodo", &err);
    REQUIRE(back);
    CHECK(back->name == d.name);
    CHECK(back->category == d.category);
    CHECK(back->description == d.description);
    CHECK(back->base == "diode");
    CHECK(back->levels == d.levels);
    CHECK(back->origin.type == "usuario");
    REQUIRE(back->variants.size() == 2);
    CHECK(back->variant("")->id == "1n4148w");
    CHECK(back->variant("outra")->partNumber == "1N4148W");
    CHECK(back->variants[0].parameters == d.variants[0].parameters); // same order and values
    CHECK(back->variants[0].pinMap == d.variants[0].pinMap);
    CHECK(toToml(*back) == toToml(d));

    // Changing the variant changes the parameters of the placed part.
    auto a = instantiate(*back, "1n4148w", "D1");
    auto b = instantiate(*back, "outra", "D2");
    CHECK(a->parameter("n").value() == 1.752);
    CHECK(b->parameter("n").value() == 1.9);
    CHECK(b->variantId() == "outra");
}

TEST_CASE("a broken componente.toml is reported, not fatal", "[library]") {
    TempDir t;
    fs::create_directories(t.path / "lib" / "ruim");
    std::ofstream(t.path / "lib" / "ruim" / "componente.toml") << "nome = \"sem fim\n";
    fs::create_directories(t.path / "lib" / "sem-base");
    std::ofstream(t.path / "lib" / "sem-base" / "componente.toml") << "nome = \"X\"\n";
    const Library lib = Library::load(t.path / "lib", false);
    CHECK(lib.components.empty());
    CHECK(lib.problems.size() == 2);
}

TEST_CASE("priority: the library higher in the list wins", "[library]") {
    TempDir t;
    LibraryManager m(pathsIn(t.path));
    m.load();
    REQUIRE(m.libraries().size() == 2);
    CHECK(m.libraries()[0].name == "Minha biblioteca");
    CHECK(m.libraries()[1].basic);
    CHECK(m.components().size() == 163);
    CHECK(m.find("resistor")->library == 1);

    // A user resistor with the same id hides the basic one.
    ComponentDef r = *m.find("resistor")->def;
    r.variants[0].parameters = {{"value", 4.7e3}, {"tolerance", 1.0}};
    REQUIRE(m.saveToUserLibrary(r));
    CHECK(m.find("resistor")->library == 0);
    CHECK(m.find("resistor")->def->variant("")->parameters[0].second == 4.7e3);
    CHECK(m.components().size() == 163);
    REQUIRE(m.shadowed().size() == 1);
    CHECK(m.shadowed()[0] == std::pair<std::string, int>{"resistor", 1});

    // Lower priority: the basic one wins again.
    REQUIRE(m.move(0, 1));
    CHECK(m.libraries()[0].basic);
    CHECK(m.find("resistor")->library == 0);
    CHECK(m.find("resistor")->def->variant("")->parameters[0].second == 1e3);

    // A disabled library is skipped.
    m.setActive(0, false);
    CHECK(m.find("resistor")->library == 1);
    CHECK(m.components().size() == 1);

    // The order and the switches are kept in the configuration.
    REQUIRE(m.saveConfig());
    LibraryManager again(pathsIn(t.path));
    again.load();
    REQUIRE(again.libraries().size() == 2);
    CHECK(again.libraries()[0].basic);
    CHECK_FALSE(again.libraries()[0].active);
    CHECK(again.libraries()[1].name == "Minha biblioteca");
}

TEST_CASE("saving never overwrites a component in Minha biblioteca", "[library]") {
    TempDir t;
    LibraryManager m(pathsIn(t.path));
    m.load();
    CHECK_FALSE(fs::exists(m.paths().userLibrary())); // created only on the first save
    REQUIRE(m.saveToUserLibrary(myDiode()));
    REQUIRE(m.saveToUserLibrary(myDiode()));
    CHECK(fs::exists(m.paths().userLibrary() / "diodo-1n4148-meu" / "componente.toml"));
    CHECK(fs::exists(m.paths().userLibrary() / "diodo-1n4148-meu-2" / "componente.toml"));
    CHECK(m.libraries()[0].components.size() == 2);
}

TEST_CASE("libraries can be created, added and taken off the list", "[library]") {
    TempDir t;
    LibraryManager m(pathsIn(t.path));
    m.load();
    REQUIRE(m.createLibrary(t.path / "projetos" / "minha-placa", "Minha placa"));
    REQUIRE(m.libraries().size() == 3);
    CHECK(m.libraries()[1].name == "Minha placa"); // right below Minha biblioteca
    std::string err;
    CHECK_FALSE(m.addExisting(t.path / "projetos" / "minha-placa", &err));
    CHECK(!err.empty());
    CHECK_FALSE(m.removeFromList(0)); // Minha biblioteca stays
    CHECK_FALSE(m.removeFromList(2)); // the basic one stays
    REQUIRE(m.removeFromList(1));
    CHECK(fs::exists(t.path / "projetos" / "minha-placa" / "biblioteca.toml")); // files stay
}

TEST_CASE("zip export and import, without overwriting", "[library]") {
    TempDir t;
    LibraryManager m(pathsIn(t.path / "a"));
    m.load();
    REQUIRE(m.saveToUserLibrary(myDiode()));
    const fs::path comp = m.paths().userLibrary() / "diodo-1n4148-meu";

    // A loose component goes into Minha biblioteca of the other computer.
    REQUIRE(LibraryManager::exportZip(comp, t.path / "diodo.zip"));
    LibraryManager other(pathsIn(t.path / "b"));
    other.load();
    std::string err;
    REQUIRE(other.importZip(t.path / "diodo.zip", &err));
    REQUIRE(other.find("diodo-1n4148-meu"));
    CHECK(other.find("diodo-1n4148-meu")->library == 0);
    CHECK(toToml(*other.find("diodo-1n4148-meu")->def) == toToml(*m.find("diodo-1n4148-meu")->def));
    // A second import stops before writing anything.
    const auto before = snapshot(other.paths().userData);
    CHECK_FALSE(other.importZip(t.path / "diodo.zip", &err));
    CHECK(err.find("nada foi importado") != std::string::npos);
    CHECK(snapshot(other.paths().userData) == before);

    // A whole library becomes a new library below Minha biblioteca.
    REQUIRE(m.createLibrary(t.path / "a" / "placa", "Placa"));
    ComponentDef d = myDiode();
    d.name = "Diodo da placa";
    REQUIRE(writeComponent(d, t.path / "a" / "placa" / "diodo-da-placa"));
    REQUIRE(LibraryManager::exportZip(t.path / "a" / "placa", t.path / "placa.zip"));
    std::string where;
    REQUIRE(other.importZip(t.path / "placa.zip", &err, &where));
    CHECK(where == (other.paths().userData / "bibliotecas" / "placa").string());
    REQUIRE(other.libraries().size() == 3);
    CHECK(other.libraries()[1].name == "Placa");
    CHECK(other.find("diodo-da-placa")->library == 1);
}

TEST_CASE("zip with a path that leaves the folder is rejected", "[library]") {
    TempDir t;
    int err = 0;
    zip_t* z = zip_open((t.path / "mau.zip").c_str(), ZIP_CREATE | ZIP_TRUNCATE, &err);
    REQUIRE(z);
    static const char text[] = "formato = 1\n";
    zip_source_t* s1 = zip_source_buffer(z, text, sizeof text - 1, 0);
    zip_file_add(z, "ok/componente.toml", s1, 0);
    zip_source_t* s2 = zip_source_buffer(z, text, sizeof text - 1, 0);
    zip_file_add(z, "ok/../../../fora.txt", s2, 0);
    REQUIRE(zip_close(z) == 0);

    LibraryManager m(pathsIn(t.path));
    m.load();
    std::string msg;
    CHECK_FALSE(m.importZip(t.path / "mau.zip", &msg));
    CHECK(msg.find("caminho inválido") != std::string::npos);
    CHECK_FALSE(fs::exists(t.path / "fora.txt"));
    CHECK_FALSE(fs::exists(m.paths().userData)); // nothing created
}

TEST_CASE("acceptance: Minha biblioteca survives uninstalling and reinstalling", "[library][acceptance]") {
    TempDir t;
    // The "installed" basic library, as /usr/share/simcircuito/biblioteca-basica.
    const fs::path install = t.path / "usr" / "share" / "simcircuito" / "biblioteca-basica";
    fs::create_directories(install.parent_path());
    fs::copy(kBasic, install, fs::copy_options::recursive);

    {
        LibraryManager m(pathsIn(t.path, install));
        m.load();
        REQUIRE(m.saveToUserLibrary(myDiode()));
        REQUIRE(m.saveConfig());
    }
    const fs::path mine = pathsIn(t.path).userLibrary();
    const auto before = snapshot(mine);
    REQUIRE(before.count("diodo-1n4148-meu/componente.toml"));

    // Uninstall: the app's files go away...
    fs::remove_all(t.path / "usr");
    {
        LibraryManager m(pathsIn(t.path, install));
        m.load(); // the app still opens without its basic library
        CHECK(m.find("diodo-1n4148-meu"));
    }
    // ...and reinstall.
    fs::create_directories(install.parent_path());
    fs::copy(kBasic, install, fs::copy_options::recursive);

    LibraryManager m(pathsIn(t.path, install));
    m.load();
    REQUIRE(m.find("diodo-1n4148-meu"));
    CHECK(m.find("diodo-1n4148-meu")->def->variant("")->partNumber == "1N4148W");
    CHECK(m.components().size() == 164);
    CHECK(snapshot(mine) == before);
}

TEST_CASE("no file of the user library changes without a user action (hashes)", "[library][acceptance]") {
    TempDir t;
    const fs::path mine = pathsIn(t.path).userLibrary();
    {
        LibraryManager m(pathsIn(t.path));
        m.load();
        REQUIRE(m.saveToUserLibrary(myDiode()));
    }
    // A hand-written file with comments and odd spacing must stay as it is.
    fs::create_directories(mine / "escrito-a-mao");
    std::ofstream(mine / "escrito-a-mao" / "componente.toml")
        << "# feito por mim\nnome=\"Meu resistor\"\nbase   = \"resistor\"\ncategoria=\"Passivos\"\n"
           "[[variantes]]\nid=\"a\"\n[variantes.parametros]\nvalue = 220\n";
    std::ofstream(mine / "escrito-a-mao" / "notas.txt") << "anotações minhas\n";
    const auto before = snapshot(mine);

    LibraryManager m(pathsIn(t.path));
    m.load();
    REQUIRE(m.find("escrito-a-mao"));
    CHECK(m.find("escrito-a-mao")->def->variant("")->parameters[0].second == 220.0);
    (void)m.components();
    (void)m.shadowed();
    for (const auto& r : m.components()) (void)instantiate(*r.def, "", "X1");
    m.setActive(0, false);
    m.setActive(0, true);
    m.move(0, 1);
    m.move(1, -1);
    REQUIRE(m.saveConfig());
    REQUIRE(LibraryManager::exportZip(mine, t.path / "copia.zip"));
    REQUIRE(LibraryManager::exportZip(mine / "escrito-a-mao", t.path / "um.zip"));
    REQUIRE(m.createLibrary(t.path / "outra", "Outra"));
    m.load();
    CHECK(snapshot(mine) == before);
}
