// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


// .zip export and import of libraries and components (libzip).

#include "simc/library/Library.h"

#include "simc/core/Text.h"

#include <zip.h>

#include <fstream>
#include <set>
#include <vector>

namespace simc::library {

namespace {

// Entry names must stay inside the target folder ("zip slip").
bool safeName(const std::string& name) {
    if (name.empty() || name[0] == '/' || name.find('\\') != std::string::npos) return false;
    const fs::path p(name);
    for (const auto& part : p)
        if (part == "..") return false;
    return true;
}

std::string topOf(const std::string& name) {
    const auto slash = name.find('/');
    return slash == std::string::npos ? std::string() : name.substr(0, slash);
}

} // namespace

bool LibraryManager::exportZip(const fs::path& folder, const fs::path& zipPath, std::string* error, bool keepFolder) {
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) {
        if (error) *error = fillText(translate("Core", "%1 não é uma pasta."), {folder.string()});
        return false;
    }
    int err = 0;
    zip_t* z = zip_open(zipPath.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &err);
    if (!z) {
        if (error) *error = zipPath.string() + ": " + translate("Core", "não foi possível criar o arquivo .zip.");
        return false;
    }
    const std::string top = keepFolder ? folder.filename().string() + "/" : std::string();
    bool ok = true;
    for (fs::recursive_directory_iterator it(folder, ec), end; ok && !ec && it != end; it.increment(ec)) {
        const fs::path rel = fs::relative(it->path(), folder);
        const std::string name = top + rel.generic_string();
        if (it->is_directory()) {
            zip_dir_add(z, name.c_str(), ZIP_FL_ENC_UTF_8);
        } else if (it->is_regular_file()) {
            zip_source_t* src = zip_source_file(z, it->path().c_str(), 0, -1);
            if (!src || zip_file_add(z, name.c_str(), src, ZIP_FL_OVERWRITE | ZIP_FL_ENC_UTF_8) < 0) {
                if (src) zip_source_free(src);
                ok = false;
            }
        }
    }
    if (zip_close(z) < 0) {
        zip_discard(z);
        ok = false;
    }
    if (!ok && error) *error = zipPath.string() + ": " + translate("Core", "erro ao gravar o .zip.");
    return ok;
}

bool LibraryManager::importZip(const fs::path& zipPath, std::string* error, std::string* imported) {
    int err = 0;
    zip_t* z = zip_open(zipPath.c_str(), ZIP_RDONLY, &err);
    if (!z) {
        if (error) *error = zipPath.string() + ": " + translate("Core", "não é um .zip válido.");
        return false;
    }
    struct Entry { zip_uint64_t index; std::string name; bool dir; };
    std::vector<Entry> entries;
    std::set<std::string> tops;
    bool libraryPackage = false;
    const zip_int64_t n = zip_get_num_entries(z, 0);
    for (zip_int64_t i = 0; i < n; ++i) {
        const char* raw = zip_get_name(z, zip_uint64_t(i), ZIP_FL_ENC_GUESS);
        const std::string name = raw ? raw : "";
        if (!safeName(name) || topOf(name).empty()) {
            zip_close(z);
            if (error) *error = fillText(translate("Core", "O .zip tem um caminho inválido (%1). Nada foi importado."), {name});
            return false;
        }
        tops.insert(topOf(name));
        if (name == topOf(name) + "/biblioteca.toml") libraryPackage = true;
        entries.push_back({zip_uint64_t(i), name, name.back() == '/'});
    }
    if (tops.empty()) {
        zip_close(z);
        if (error) *error = translate("Core", "O .zip está vazio.");
        return false;
    }
    fs::path target;
    if (libraryPackage) {
        if (tops.size() != 1) {
            zip_close(z);
            if (error) *error = translate("Core", "O pacote de biblioteca deve ter uma única pasta.");
            return false;
        }
        target = paths_.userData / "bibliotecas";
    } else {
        if (!ensureUserLibraryFolder(error)) {
            zip_close(z);
            return false;
        }
        target = paths_.userLibrary();
    }
    // Nothing is overwritten: stop if any folder already exists.
    std::error_code ec;
    for (const auto& t : tops)
        if (fs::exists(target / t, ec)) {
            zip_close(z);
            if (error) *error = fillText(translate("Core", "Já existe %1. Renomeie ou apague essa pasta antes, nada foi importado."), {(target / t).string()});
            return false;
        }
    bool ok = true;
    for (const auto& e : entries) {
        const fs::path out = target / e.name;
        if (e.dir) {
            fs::create_directories(out, ec);
            continue;
        }
        fs::create_directories(out.parent_path(), ec);
        zip_file_t* f = zip_fopen_index(z, e.index, 0);
        if (!f) {
            ok = false;
            break;
        }
        std::ofstream o(out, std::ios::binary);
        char buf[8192];
        zip_int64_t got;
        while ((got = zip_fread(f, buf, sizeof buf)) > 0) o.write(buf, got);
        zip_fclose(f);
        if (got < 0 || !o) {
            ok = false;
            break;
        }
    }
    zip_close(z);
    if (!ok) {
        if (error) *error = zipPath.string() + ": " + translate("Core", "erro ao extrair.");
        return false;
    }
    if (libraryPackage) {
        const fs::path root = target / *tops.begin();
        insertBelowUserLibrary(Library::load(root, false));
        if (imported) *imported = root.string();
    } else {
        reloadUserLibrary();
        if (imported) *imported = paths_.userLibrary().string();
    }
    return true;
}

} // namespace simc::library
