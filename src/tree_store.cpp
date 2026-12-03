/**
 * @file        tree_store.cpp
 * @brief       Implementation for tree_store.hpp
 * @description Replaces the async Gtk::DirectoryList + FilterListModel +
 *              SortListModel chain for the explorer tree with one synchronous
 *              enumeration. The name filter prunes directories without a
 *              matching file below them; the VCS filter asks the StatusCache,
 *              whose directory rollup is precomputed at scan time, so its
 *              lookups need no recursion.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-12-03
 * @modified    2026-12-03
 * @version     00.00.01.00001 [seed]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/tree_store.hpp>

#include <explorer/exclude.hpp>
#include <explorer/git_status.hpp>

#include <ase/containers/vector.hpp>
#include <ase/utils/fs.hpp>

#include <giomm/file.h>
#include <giomm/fileenumerator.h>
#include <gio/gio.h>

#include <algorithm>
#include <cctype>
#include <fnmatch.h>

namespace ase::explorer::tree_store {

namespace {

// Filter match. Two modes:
//   - If `filter` contains glob metacharacters (`*`, `?`, `[`), treat it
//     as an fnmatch pattern (case-insensitive via FNM_CASEFOLD).
//     `*.cpp` matches `window.cpp`, `test_?.txt` matches `test_a.txt`, etc.
//   - Otherwise plain case-insensitive substring match.
//   - Empty needle matches everything.
bool name_matches_filter(const std::string& name, const std::string& filter) {
    if (filter.empty()) return true;

    if (filter.find_first_of("*?[") != std::string::npos) {
        return fnmatch(filter.c_str(), name.c_str(), FNM_CASEFOLD) == 0;
    }

    if (name.size() < filter.size()) return false;
    for (size_t i = 0; i + filter.size() <= name.size(); ++i) {
        bool ok = true;
        for (size_t j = 0; j < filter.size(); ++j) {
            char a = std::tolower(static_cast<unsigned char>(name[i + j]));
            char b = std::tolower(static_cast<unsigned char>(filter[j]));
            if (a != b) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

// Recursively scan `path` for any file whose name matches the filter.
// Used to prune directories that contain no matches when a filter is
// active — without this, the tree shows a forest of empty subdirectories
// after filtering. Honours exclude::should_exclude so .git, node_modules,
// etc. are skipped during the scan, matching the visible tree exactly.
// Recursion is hand-rolled on top of ase::utils::fs::list_directory so
// that std::filesystem stays confined to the foundation layer.
bool dir_has_filter_match(const std::string& path, const std::string& filter) {
    if (filter.empty()) return true;
    if (!ase::utils::fs::is_directory(path)) return false;

    for (const auto& entry : ase::utils::fs::list_directory(path)) {
        if (exclude::should_exclude(entry.name)) continue;
        if (entry.is_directory) {
            if (dir_has_filter_match(entry.full_path, filter)) return true;
        } else {
            if (name_matches_filter(entry.name, filter)) return true;
        }
    }
    return false;
}

// VCS-mode predicate: does the directory tree at `abs_path` contain any
// dirty entry according to the StatusCache? Pure cache lookup — no
// recursion needed because dir_rollup() is precomputed transitively at
// scan time. Empty cache (or path outside any tracked repo) → false.
bool dir_has_vcs_dirty(const std::string& abs_path,
                       const ase::explorer::git::StatusCache* cache)
{
    return cache != nullptr && cache->dir_has_dirty(abs_path);
}

// File-row predicate for VCS filter. A file passes if its cached state
// is anything other than Clean / Ignored. With no cache we fall through
// to "show everything" so the user is never stranded with an empty tree
// while the first scan is still in flight.
bool file_passes_vcs_filter(const std::string& abs_path,
                            const ase::explorer::git::StatusCache* cache)
{
    if (cache == nullptr) return true;
    using ase::explorer::git::FileState;
    const FileState s = cache->file_state(abs_path);
    return s != FileState::Clean && s != FileState::Ignored;
}

}  // namespace

Glib::RefPtr<Gio::ListStore<Gio::FileInfo>> build_sync_dir_store(
    const std::string& path,
    const std::string& filter,
    const ase::explorer::git::StatusCache* cache,
    bool vcs_filter_active)
{
    auto store = Gio::ListStore<Gio::FileInfo>::create();
    auto dir_file = Gio::File::create_for_path(path);

    ase::containers::Vector<Glib::RefPtr<Gio::FileInfo>> items;
    try {
        auto enumerator = dir_file->enumerate_children(
            "standard::name,standard::display-name,standard::type,standard::is-hidden");
        while (auto info = enumerator->next_file()) {
            const auto name = info->get_name();
            if (exclude::should_exclude(name)) continue;

            // Filter logic when a filter is active:
            //  - Files: must match the filter (substring).
            //  - Dirs : must contain at least one matching descendant
            //           file, otherwise we'd show empty branches that the
            //           user has to manually click through. dir_has_filter_match
            //           does a bounded recursive walk via ase::utils::fs.
            const bool is_dir = info->get_file_type() == Gio::FileType::DIRECTORY;
            const std::string child_path = (ase::utils::fs::Path(path) / name).str();
            if (!filter.empty()) {
                if (is_dir) {
                    if (!dir_has_filter_match(child_path, filter)) continue;
                } else {
                    if (!name_matches_filter(name, filter)) continue;
                }
            }
            // VCS filter: layered AFTER the substring filter so the two
            // can compose (e.g. "show *.cpp that are also dirty"). Cache
            // lookups are O(1) — see git_status.hpp.
            if (vcs_filter_active) {
                if (is_dir) {
                    if (!dir_has_vcs_dirty(child_path, cache)) continue;
                } else {
                    if (!file_passes_vcs_filter(child_path, cache)) continue;
                }
            }

            auto child_file = dir_file->get_child(name);
            // Gio::File is an interface, not a concrete GObject subclass in
            // gtkmm's type hierarchy, so the typed set_attribute_object()
            // C++ overload rejects a Glib::RefPtr<Gio::File>. Drop to the
            // C API which takes a plain GObject* pointer.
            g_file_info_set_attribute_object(
                info->gobj(), "standard::file", G_OBJECT(child_file->gobj()));
            items.push_back(info);
        }
        enumerator->close();
    } catch (const Glib::Error&) {
        return store;
    }

    std::sort(items.begin(), items.end(),
        [](const Glib::RefPtr<Gio::FileInfo>& a, const Glib::RefPtr<Gio::FileInfo>& b) {
            const bool a_dir = a->get_file_type() == Gio::FileType::DIRECTORY;
            const bool b_dir = b->get_file_type() == Gio::FileType::DIRECTORY;
            if (a_dir != b_dir) return a_dir;
            std::string la(a->get_name());
            std::string lb(b->get_name());
            for (auto& c : la) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            for (auto& c : lb) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return la < lb;
        });

    for (auto& info : items) {
        store->append(info);
    }
    return store;
}

}  // namespace ase::explorer::tree_store
