/**
 * @file        file_associations.cpp
 * @brief       Implementation for file_associations.hpp
 * @description JSON-on-disk store at ~/.config/ase/explorer/file-associations.json.
 *              Schema is intentionally flat: { ".cpp": "subl.desktop", ... }.
 *              All extensions are normalized to lowercase, no leading dot,
 *              before storage and lookup so callers can pass either form.
 *
 *              PATH AND FILE ACCESS GO THROUGH ase-fileio (L0), place by
 *              place:
 *
 *                path joining       → fileio::path_join
 *                existence check    → fileio::path_exists
 *                parent directory   → fileio::parent_of
 *                directory creation → fileio::create_directories
 *                reading            → fileio::read_text
 *                writing            → fileio::write_text
 *
 *              THE EXISTENCE QUESTION IS THE WIDER ONE, not the narrower:
 *              path_exists is true for EVERY entry, a directory as well. The
 *              narrower question is file_exists and would change the
 *              behaviour here silently.
 *
 *              THIS CLIENT REPORTS THROUGH ase::log: a failed save of the
 *              mappings leaves a line in its log, so a double click that
 *              opens nothing can be traced to its cause.
 *
 *              A FAILED WRITE REPORTS, A FAILED READ DOES NOT: an empty
 *              store is the valid initial state and cannot be told apart
 *              from an unreadable one, because read_text returns an empty
 *              string for both. A failed write instead discards a mapping
 *              the user set and saw in the window.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    persistence
 * @usecase     usecase:101130 - map an extension
 * @created     2026-04-14
 * @modified    2026-12-03
 * @version     00.00.05.00005 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/file_associations.hpp>

#include <ase/fileio/path.hpp>
#include <ase/fileio/text_reader.hpp>
#include <ase/fileio/text_writer.hpp>
#include <ase/json/json.hpp>
#include <ase/log/log.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>

namespace ase::explorer {

using ase::json::Json;

namespace {

constexpr const char* kLogSystem = "ExplorerFileAssociations";

/// Append "ase/explorer/<file_name>" to a config root. Kept in one place so the
/// three roots below cannot drift apart.
std::string store_path_under(const std::string& config_root, const std::string& file_name) {
    std::string out = fileio::path_join(config_root, "ase");
    out             = fileio::path_join(out, "explorer");
    return fileio::path_join(out, file_name);
}

}  // anonymous namespace

std::string FileAssociations::normalize_extension(const std::string& ext) {
    std::string out;
    out.reserve(ext.size());
    for (char c : ext) {
        if (c == '.' && out.empty()) continue;
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

std::string FileAssociations::default_store_path() {
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        return store_path_under(xdg, "file-associations.json");
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return store_path_under(fileio::path_join(home, ".config"), "file-associations.json");
    }
    return store_path_under(".config", "file-associations.json");
}

FileAssociations FileAssociations::load() {
    FileAssociations out;
    out.m_path = default_store_path();

    if (!fileio::path_exists(out.m_path)) {
        return out;
    }

    // An empty result covers both "unreadable" and "empty file"; both end in an empty
    // store, exactly as the stream-based version did.
    const std::string text = fileio::read_text(out.m_path);
    if (text.empty()) return out;

    Json doc = Json::parse(text, /*cb*/ nullptr, /*allow_exceptions*/ false);
    if (!doc.is_object()) return out;

    for (auto it = doc.begin(); it != doc.end(); ++it) {
        if (!it.value().is_string()) continue;
        const std::string ext = normalize_extension(it.key());
        const std::string id  = it.value().get<std::string>();
        if (ext.empty() || id.empty()) continue;
        out.m_map[ext] = id;
    }
    return out;
}

void FileAssociations::save() const {
    // Already-exists counts as success here, which is what this call site needs: the
    // directory usually survives from the previous run.
    if (!fileio::create_directories(fileio::parent_of(m_path))) {
        ase::log::error(ase::log::ERR::CAT::HOST_OP_FAILED, kLogSystem,
                        "associations_dir_create", m_path.c_str());
        return;
    }

    Json doc = Json::object();
    for (const auto& [ext, id] : m_map) {
        doc["." + ext] = id;
    }

    // EIN STILLER SCHREIBFEHLSCHLAG IST HIER TEURER ALS EIN LESEFEHLSCHLAG: wer eine
    // Verknuepfung setzt, hat sie im Fenster gesehen und haelt sie fuer gespeichert. Beim
    // naechsten Start ist sie weg, und nichts verbindet das eine mit dem anderen.
    if (!fileio::write_text(m_path, doc.dump(2))) {
        ase::log::error(ase::log::ERR::CAT::HOST_OP_FAILED, kLogSystem,
                        "associations_write", m_path.c_str());
    }
}

std::string FileAssociations::lookup(const std::string& extension) const {
    const std::string key = normalize_extension(extension);
    auto it = m_map.find(key);
    if (it == m_map.end()) return {};
    return it->second;
}

void FileAssociations::set(const std::string& extension, const std::string& desktop_id) {
    const std::string key = normalize_extension(extension);
    if (key.empty() || desktop_id.empty()) return;
    m_map[key] = desktop_id;
}

void FileAssociations::remove(const std::string& extension) {
    m_map.erase(normalize_extension(extension));
}

std::vector<std::pair<std::string, std::string>> FileAssociations::all() const {
    std::vector<std::pair<std::string, std::string>> out;
    out.reserve(m_map.size());
    for (const auto& kv : m_map) out.emplace_back(kv.first, kv.second);
    std::sort(out.begin(), out.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    return out;
}

}  // namespace ase::explorer
