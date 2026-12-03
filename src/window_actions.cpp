/**
 * @file        window_actions.cpp
 * @brief       ExplorerWindow row actions: open, open with, terminal, reveal, delete, copy, drag
 * @description What the user does with a selected row once it is chosen:
 *              activation launches the program the extension is mapped to,
 *              the context menu opens with, reveals, starts a terminal,
 *              deletes after a confirmation or copies the path, and the drag
 *              source hands every selected row to another program as a file.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101133 - open a file with
 * @created     2026-12-03
 * @modified    2026-12-03
 * @version     00.00.01.00001 [seed]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/window.hpp>

#include <explorer/app_catalog.hpp>
#include <explorer/clipboard_ops.hpp>
#include <explorer/open_with_dialog.hpp>

#include <ase/adp/gtk/gesture.hpp>
#include <ase/adp/gtk/io.hpp>
#include <ase/containers/vector.hpp>
#include <ase/log/log.hpp>
#include <ase/utils/fs.hpp>

#include <giomm/file.h>
#include <gdkmm/contentprovider.h>
#include <glibmm/value.h>
#include <glibmm/ustring.h>
#include <glibmm/wrap.h>

#include <gdk/gdk.h>
#include <gio/gio.h>
#include <glib.h>
#include <gtk/gtk.h>

#include <memory>
#include <string>
#include <utility>

namespace ase::explorer {

namespace {

constexpr const char* kLogSystem = "ExplorerWindow";

}  // namespace

void ExplorerWindow::install_drag_source() {
    // Multi-selection aware: every currently-selected row contributes one
    // GFile to the GdkFileList, and the text/plain fallback is a single
    // space-separated string of all absolute paths. File managers drop
    // every selected item as separate files; terminals and chat apps get
    // one text payload that can be pasted as a single shell argv line.
    //
    // GTK4-native file DnD via GdkFileList avoids text/uri-list CRLF
    // control-code false positives in terminal sanitiser checks.
    auto drag_source = ase::adp::gtk::DragSource::create();
    drag_source.set_actions(ase::adp::gtk::DragAction::Copy);
    drag_source.native()->signal_prepare().connect(
        [this](double, double) -> Glib::RefPtr<Gdk::ContentProvider> {
            const ase::containers::Vector<std::string> paths = m_tree_view.selected_paths();
            if (paths.empty()) return {};

            // Build the GdkFileList: every selected absolute path becomes
            // a GFile in the list. Prepend in reverse order so the final
            // GSList order matches the selection order.
            ase::containers::Vector<Glib::RefPtr<Gio::File>> file_refs;  // keep refs alive
            file_refs.reserve(paths.size());
            GSList* slist = nullptr;
            for (auto it = paths.rbegin(); it != paths.rend(); ++it) {
                auto gfile = Gio::File::create_for_path(*it);
                file_refs.push_back(gfile);
                slist = g_slist_prepend(slist, gfile->gobj());
            }
            GdkFileList* file_list = gdk_file_list_new_from_list(slist);
            g_slist_free(slist);

            GValue file_gvalue = G_VALUE_INIT;
            g_value_init(&file_gvalue, GDK_TYPE_FILE_LIST);
            g_value_take_boxed(&file_gvalue, file_list);
            GdkContentProvider* file_cp = gdk_content_provider_new_for_value(&file_gvalue);
            g_value_unset(&file_gvalue);
            auto file_provider = Glib::wrap(file_cp);

            // text/plain: all selected paths joined by a single space so a
            // terminal or chat app can paste them as one argv line. Each
            // path is passed through verbatim - callers that need shell
            // quoting can post-process.
            std::string joined;
            for (size_t i = 0; i < paths.size(); ++i) {
                if (i > 0) joined += ' ';
                joined += paths[i];
            }
            auto text_value = Glib::Value<Glib::ustring>();
            text_value.init(text_value.value_type());
            text_value.set(joined);
            auto text_provider = Gdk::ContentProvider::create(text_value);

            ase::containers::Vector<Glib::RefPtr<Gdk::ContentProvider>> providers;
            providers.push_back(file_provider);
            providers.push_back(text_provider);
            return Gdk::ContentProvider::create(providers);
        }, false);
    m_tree_view.list_view().add_controller(drag_source);
}

void ExplorerWindow::handle_activate_selection() {
    m_tree_view.activate_selection();
}

void ExplorerWindow::handle_right_click_open_with() {
    const std::string path = m_tree_view.selected_path();
    if (path.empty()) return;
    open_with_dialog::show(m_window, path, m_file_associations);
}

void ExplorerWindow::handle_file_activated(const std::string& path) {
    if (path.empty()) return;
    // Strict explicit-mapping policy: extract the lowercase extension and
    // look it up. If no mapping is configured, do nothing — there is no
    // implicit fallback to the OS-default app, by user policy.
    //
    // CRITICAL: parse the dot from the BASENAME, not the full path.
    // /a/foo.bar/baz would otherwise pick up ".bar/baz" as the extension.
    const std::string filename = ase::utils::fs::filename_of(path);
    const auto dot = filename.rfind('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= filename.size()) {
        // Not an error, but the reason a double click did nothing. Without this line it
        // cannot be told apart from a failed start - and exactly that confusion cost
        // months during the libcgraph soname jump.
        //
        // THE ONE-ARGUMENT FORM IS THE MEASURED ONE: ase::log::debug takes ONE message and
        // carries the owner as a prefix in brackets, unlike error and warn, which keep the
        // slot and the category apart.
        ase::log::debug(std::string("[") + kLogSystem + "] file activated without extension: "
                        + filename);
        return;
    }
    const std::string ext = filename.substr(dot + 1);
    const std::string desktop_id = m_file_associations.lookup(ext);
    if (desktop_id.empty()) {
        ase::log::debug(std::string("[") + kLogSystem + "] no association for extension: " + ext);
        return;
    }
    // THE RETURN VALUE IS CHECKED, NOT DISCARDED. The error line itself falls in
    // app_catalog::launch, because only there the GError lies; here stands what the user
    // wanted and did not get, so that the log carries the chain from the click to the cause.
    if (!app_catalog::launch(desktop_id, path)) {
        ase::log::warn(ase::log::WRN::CAT::HOST_OP_FAILED, kLogSystem,
                       "file_activated_launch", desktop_id.c_str());
    }
}

void ExplorerWindow::handle_right_click_open_terminal() {
    auto info = m_tree_view.selected_file_info();
    if (!info.native()) return;
    auto full = info.get_full_path();
    if (full.empty()) return;
    auto dir = info.is_directory() ? full : ase::utils::fs::parent_of(full);
    ase::adp::gtk::spawn_command_async("foot --working-directory=" + dir);
}

void ExplorerWindow::handle_right_click_reveal() {
    auto info = m_tree_view.selected_file_info();
    if (!info.native()) return;
    auto full = info.get_full_path();
    if (full.empty()) return;
    auto dir = info.is_directory() ? full : ase::utils::fs::parent_of(full);
    auto file = ase::adp::gtk::File::create_for_path(dir);
    auto launcher = ase::adp::gtk::FileLauncher::create(file);
    launcher.launch(m_tree_view.list_view());
}

// File/folder deletion guarded by a modal confirmation. The alert dialog is
// the GTK4 native API (AdwMessageDialog is Adwaita-only and the explorer
// already uses raw gtk_* for its Open-With dialog). The continuation owns the
// state via unique_ptr so cancellation, confirmation, and error all release
// it exactly once.
void ExplorerWindow::handle_right_click_delete() {
    auto info = m_tree_view.selected_file_info();
    if (!info.native()) return;
    auto full = info.get_full_path();
    if (full.empty()) return;
    // Refuse to delete the current root — users should close / change root
    // instead, and blowing away the whole explorer root from a context
    // click is almost certainly an accident.
    if (full == m_root_path) return;

    const std::string name  = ase::utils::fs::filename_of(full);
    const bool        isdir = info.is_directory();
    const std::string question = isdir
        ? ("Delete folder \"" + name + "\" and all of its contents?")
        : ("Delete file \"" + name + "\"?");

    GtkAlertDialog* dialog = gtk_alert_dialog_new("%s", question.c_str());
    gtk_alert_dialog_set_detail(dialog, "This cannot be undone.");
    const char* buttons[] = { "Cancel", "Delete", nullptr };
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_set_default_button(dialog, 0);

    struct CallbackState {
        ExplorerWindow* self;
        std::string     path;
    };
    auto state = std::make_unique<CallbackState>(CallbackState{ this, std::move(full) });

    GtkWindow* parent = GTK_WINDOW(m_window.native()->gobj());
    gtk_alert_dialog_choose(
        dialog, parent, nullptr,
        [](GObject* src, GAsyncResult* res, gpointer user_data) {
            std::unique_ptr<CallbackState> s(static_cast<CallbackState*>(user_data));
            GError* err = nullptr;
            int choice = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(src), res, &err);
            if (err) { g_error_free(err); return; }
            if (choice == 1) {
                ase::utils::fs::remove(s->path);
                s->self->refresh();
            }
        },
        state.release());
    g_object_unref(dialog);
}

void ExplorerWindow::handle_copy_path(bool relative) {
    auto path = m_tree_view.selected_path();
    clipboard_ops::copy_path(m_tree_view.list_view(), path, m_root_path, relative);
}

}  // namespace ase::explorer
