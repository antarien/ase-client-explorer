/**
 * @file        app_catalog.cpp
 * @brief       Implementation for app_catalog.hpp
 * @description Pure Gio bridging code: GAppInfo lists are converted into
 *              ASE-native AppEntry vectors so the rest of the client never
 *              touches GObject lifetime concerns. All g_object_unref happens
 *              here. launch() starts the program a desktop id names, and when
 *              the explorer runs from a source tree it starts the build of
 *              that program from the same tree (source_tree::local_build).
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101133 - open a file with
 * @created     2026-04-14
 * @modified    2026-12-03
 * @version     00.00.07.00007 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/app_catalog.hpp>
#include <explorer/source_tree.hpp>

#include <ase/containers/vector.hpp>
#include <ase/log/log.hpp>

#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#include <glib.h>

#include <algorithm>
#include <string>

namespace ase::explorer::app_catalog {

namespace {

constexpr const char* kLogSystem = "ExplorerAppCatalog";

AppEntry to_entry(GAppInfo* info) {
    AppEntry e;
    if (!info) return e;
    if (const char* id = g_app_info_get_id(info))         e.desktop_id = id;
    if (const char* nm = g_app_info_get_display_name(info)) e.name = nm;
    if (const char* ex = g_app_info_get_commandline(info))  e.exec = ex;
    if (GIcon* icon = g_app_info_get_icon(info)) {
        if (G_IS_THEMED_ICON(icon)) {
            const gchar* const* names = g_themed_icon_get_names(G_THEMED_ICON(icon));
            if (names && names[0]) e.icon_name = names[0];
        }
    }
    return e;
}

ase::containers::Vector<AppEntry> drain_glist(GList* list) {
    ase::containers::Vector<AppEntry> out;
    for (GList* node = list; node != nullptr; node = node->next) {
        auto* info = static_cast<GAppInfo*>(node->data);
        if (!info) continue;
        if (!g_app_info_should_show(info)) continue;
        AppEntry e = to_entry(info);
        if (!e.desktop_id.empty() && !e.name.empty()) out.push_back(std::move(e));
    }
    g_list_free_full(list, g_object_unref);

    std::sort(out.begin(), out.end(),
              [](const AppEntry& a, const AppEntry& b) { return a.name < b.name; });
    return out;
}

}  // namespace

ase::containers::Vector<AppEntry> all() {
    return drain_glist(g_app_info_get_all());
}

ase::containers::Vector<AppEntry> for_mime_type(const std::string& mime) {
    if (mime.empty()) return {};
    return drain_glist(g_app_info_get_all_for_type(mime.c_str()));
}

std::string mime_type_for_path(const std::string& path) {
    if (path.empty()) return {};
    GFile* file = g_file_new_for_path(path.c_str());
    if (!file) return {};
    GError* err = nullptr;
    GFileInfo* info = g_file_query_info(
        file,
        G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE,
        G_FILE_QUERY_INFO_NONE,
        nullptr, &err);
    std::string mime;
    if (info) {
        if (const char* ct = g_file_info_get_content_type(info)) mime = ct;
        g_object_unref(info);
    }
    if (err) g_error_free(err);
    g_object_unref(file);
    return mime;
}

AppEntry find_by_id(const std::string& desktop_id) {
    if (desktop_id.empty()) return {};
    GDesktopAppInfo* d = g_desktop_app_info_new(desktop_id.c_str());
    if (!d) return {};
    AppEntry e = to_entry(G_APP_INFO(d));
    g_object_unref(d);
    return e;
}

/// Start the application named by `desktop_id` on `file_path`.
///
/// WHAT A TRUE FROM HERE PROVES AND WHAT IT DOES NOT: g_app_info_launch returns TRUE as
/// soon as the process is CREATED. Everything after lies outside its promise - a child that
/// dies in the dynamic linker cannot be told apart from a running program at this
/// interface. This limit is measured, not assumed: an ase-viewer whose libcgraph soname
/// had jumped from 8 to 10 did not start, and the launch path reported success every time.
///
/// WHO DISCARDS THE RETURN VALUE TURNS IT INTO WHAT IT NEVER CLAIMED. This unit therefore
/// reports both failure cases itself instead of leaving them to the caller: this place
/// knows the GError, the caller only a bool.
bool launch(const std::string& desktop_id, const std::string& file_path) {
    if (desktop_id.empty() || file_path.empty()) {
        ase::log::error(ase::log::ERR::CAT::INPUT_REJECTED, kLogSystem,
                        "app_launch", "desktop id or file path empty");
        return false;
    }
    GDesktopAppInfo* d = g_desktop_app_info_new(desktop_id.c_str());
    if (!d) {
        // UNKNOWN_ID: the id stands in no registry. That hits a mapping onto a .desktop
        // entry that was uninstalled or renamed - the store still holds it, and without
        // this line the double click ended without a sound.
        ase::log::error(ase::log::ERR::CAT::UNKNOWN_ID, kLogSystem,
                        "app_launch_desktop_lookup", desktop_id.c_str());
        return false;
    }

    GFile* file = g_file_new_for_path(file_path.c_str());
    GList* files = g_list_append(nullptr, file);

    // A SOURCE TREE STARTS ITS OWN BUILDS, NOT THE SYSTEM PREFIX.
    //
    // When this explorer itself runs from a build/bin and the program of the .desktop
    // entry is built in the same tree, the fresh build wins. Without this step PATH
    // decides, and there the installed package stands first: who has just built both
    // tools would still get the old state and could not tell from the double click which
    // one it started.
    //
    // THE .desktop ENTRY STAYS THE SSOT OF THE MAPPING - it says WHICH program opens the
    // extension. Decided here is only WHICH BUILD of it runs. The start is therefore made
    // as a GAppInfo from the local command line and not as a process of its own: the same
    // interface, the same hand-over of the files, only another program.
    GAppInfo* local_app = nullptr;
    if (const char* exe = g_desktop_app_info_get_string(d, "Exec")) {
        gchar** parts = g_strsplit(exe, " ", 2);
        const std::string wanted = (parts != nullptr && parts[0] != nullptr)
            ? std::string(parts[0]) : std::string();
        g_strfreev(parts);
        const std::string local = source_tree::local_build(wanted, std::string());
        if (!local.empty()) {
            GError* mk_err = nullptr;
            local_app = g_app_info_create_from_commandline(
                local.c_str(), nullptr, G_APP_INFO_CREATE_NONE, &mk_err);
            if (local_app == nullptr) {
                // The local build lies there and cannot be used: a finding, no reason for
                // silence. After it the .desktop entry holds again.
                ase::log::warn(ase::log::WRN::CAT::HOST_OP_FAILED, kLogSystem,
                               "app_launch_local_build",
                               mk_err != nullptr && mk_err->message != nullptr
                                   ? mk_err->message : local.c_str());
            } else {
                ase::log::debug(std::string("[") + kLogSystem
                                + "] source tree build wins over PATH: " + local);
            }
            if (mk_err != nullptr) g_error_free(mk_err);
        }
    }

    GError* err = nullptr;
    gboolean ok = g_app_info_launch(
        local_app != nullptr ? local_app : G_APP_INFO(d), files, nullptr, &err);
    if (local_app != nullptr) g_object_unref(local_app);

    if (ok != TRUE) {
        // HOST_OP_FAILED: the operation ran and failed. The GError carries the text of the
        // operating system and is READ before it is freed.
        ase::log::error(ase::log::ERR::CAT::HOST_OP_FAILED, kLogSystem,
                        "app_launch", err && err->message ? err->message : "no error text");
    }

    g_list_free(files);
    g_object_unref(file);
    g_object_unref(d);
    if (err) g_error_free(err);
    return ok == TRUE;
}

}  // namespace ase::explorer::app_catalog
