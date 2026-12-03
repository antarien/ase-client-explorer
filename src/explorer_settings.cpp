/**
 * @file        explorer_settings.cpp
 * @brief       Implementation for explorer_settings.hpp
 * @description Same JSON-on-disk pattern as FileAssociations. Schema is
 *              flat:  { "breadcrumb_max_segments": 5, "default_root": "..." }
 *              Missing keys fall back to the default member values, so
 *              older settings files keep working when new fields are added.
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
 *                clamping           → ase::math::clamp
 *
 *              THE EXISTENCE QUESTION IS THE WIDER ONE, not the narrower, on
 *              purpose: path_exists is true for EVERY entry, a directory as
 *              well. The narrower question - is this a regular file - is
 *              file_exists and would change the behaviour here.
 *
 *              THIS CLIENT REPORTS THROUGH ase::log: a failed save leaves a
 *              line in its log, so a setting that did not reach the disk is
 *              visible to whoever reads the log.
 *
 *              A FAILED WRITE REPORTS, A FAILED READ DOES NOT: an unreadable
 *              store ends in the default values and cannot be told apart
 *              from a store never created, because read_text returns an
 *              empty string for both. A failed write instead discards a
 *              setting the user made.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    persistence
 * @usecase     usecase:101131 - set explorer preferences
 * @created     2026-04-14
 * @modified    2026-12-03
 * @version     00.00.06.00006 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/explorer_settings.hpp>

#include <ase/fileio/path.hpp>
#include <ase/fileio/text_reader.hpp>
#include <ase/fileio/text_writer.hpp>
#include <ase/json/json.hpp>
#include <ase/log/log.hpp>
#include <ase/math/scalar.hpp>

#include <cstdlib>
#include <string>

namespace ase::explorer {

using ase::json::Json;

namespace {

constexpr const char* kLogSystem = "ExplorerSettings";

/// Append the fixed tail "ase/explorer/settings.json" to a config root.
/// Kept in one place so the three roots below cannot drift apart.
std::string store_path_under(const std::string& config_root) {
    std::string out = fileio::path_join(config_root, "ase");
    out             = fileio::path_join(out, "explorer");
    return fileio::path_join(out, "settings.json");
}

}  // anonymous namespace

std::string ExplorerSettings::default_store_path() {
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        return store_path_under(xdg);
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return store_path_under(fileio::path_join(home, ".config"));
    }
    return store_path_under(".config");
}

ExplorerSettings ExplorerSettings::load() {
    ExplorerSettings out;
    out.m_path = default_store_path();

    if (!fileio::path_exists(out.m_path)) return out;

    // An empty result covers both "unreadable" and "empty file"; both end in the
    // defaults, exactly as the stream-based version did.
    const std::string text = fileio::read_text(out.m_path);
    if (text.empty()) return out;

    Json doc = Json::parse(text, /*cb*/ nullptr, /*allow_exceptions*/ false);
    if (!doc.is_object()) return out;

    if (auto it = doc.find("breadcrumb_max_segments"); it != doc.end() && it->is_number_integer()) {
        out.m_breadcrumb_max = it->get<int>();
    }
    if (auto it = doc.find("default_root"); it != doc.end() && it->is_string()) {
        const std::string s = it->get<std::string>();
        if (!s.empty()) out.m_default_root = s;
    }
    return out;
}

void ExplorerSettings::save() const {
    // Already-exists counts as success here, which is what this call site needs: the
    // directory usually survives from the previous run.
    if (!fileio::create_directories(fileio::parent_of(m_path))) {
        ase::log::error(ase::log::ERR::CAT::HOST_OP_FAILED, kLogSystem,
                        "settings_dir_create", m_path.c_str());
        return;
    }

    Json doc = Json::object();
    doc["breadcrumb_max_segments"] = m_breadcrumb_max;
    doc["default_root"]            = m_default_root;

    // Der Fehlschlag faellt beim naechsten Start auf, nicht hier: die Vorgabewerte sehen
    // aus wie eine nie gesetzte Einstellung, nicht wie eine verlorene.
    if (!fileio::write_text(m_path, doc.dump(2))) {
        ase::log::error(ase::log::ERR::CAT::HOST_OP_FAILED, kLogSystem,
                        "settings_write", m_path.c_str());
    }
}

void ExplorerSettings::set_breadcrumb_max_segments(int n) noexcept {
    m_breadcrumb_max = ase::math::clamp(n, 3, 20);
}

void ExplorerSettings::set_default_root(const std::string& path) {
    if (path.empty()) return;
    m_default_root = path;
}

}  // namespace ase::explorer
