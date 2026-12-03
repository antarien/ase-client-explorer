/**
 * @file        window.cpp
 * @brief       Implementation for window.hpp
 * @description build_ui() lays out header + breadcrumb + scrolled tree view,
 *              installs every feature slice, and wires their slots back to
 *              this->handle_* methods. load_root() and refresh() are the two
 *              state-mutating entry points everyone else routes through.
 *              The header bar and its handlers stand in window_header.cpp,
 *              the row actions and the drag source in window_actions.cpp.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-13
 * @modified    2026-12-03
 * @version     00.00.17.00017 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/window.hpp>

#include <explorer/settings_dialog.hpp>
#include <explorer/types.hpp>

#include <ase/adp/gtk/gesture.hpp>
#include <ase/adp/gtk/widget.hpp>
#include <ase/utils/fs.hpp>

#include <gdk/gdk.h>
#include <glib.h>
#include <gtk/gtk.h>

#include <string>
#include <utility>

namespace ase::explorer {

ExplorerWindow::ExplorerWindow(ase::adp::gtk::ApplicationWindow window)
    : m_window(std::move(window))
{}

void ExplorerWindow::build_ui() {
    m_window.set_default_size(DEFAULT_WIDTH, DEFAULT_HEIGHT);
    m_window.set_title("ASE Explorer");

    // HEADER BAR
    build_header();

    // MAIN VERTICAL LAYOUT: BREADCRUMB + SCROLLED TREE VIEW
    auto vbox = ase::adp::gtk::Box::vertical(0);

    vbox.append(m_breadcrumb.widget());

    auto scrolled = ase::adp::gtk::ScrolledWindow::create();
    scrolled.set_vexpand(true);
    scrolled.set_hexpand(true);
    scrolled.set_child(m_tree_view.list_view());
    vbox.append(scrolled);

    m_window.set_child(vbox);

    // SEARCH BAR HANDLERS (DELEGATE INTO this->handle_*)
    m_search_bar.entry().on_search_changed([this](const std::string& text) {
        handle_filter_changed(text);
    });
    m_search_bar.entry().on_stop_search([this]() {
        m_search_bar.toggle(false);
        // Restore the "ASE Explorer" title label that handle_search_toggle
        // hides when search opens. on_stop_search fires when the user
        // presses Escape inside the entry — without this restore the
        // header would stay empty until the search button is clicked again.
        if (m_title_label_native) {
            gtk_widget_set_visible(m_title_label_native, TRUE);
        }
    });

    // BREADCRUMB SEGMENT CLICK → NAVIGATE IN PLACE
    // Within the current root we expand ancestors and select the target
    // row so the tree stays loaded and only the clicked sub-path becomes
    // visible. Clicks on segments OUTSIDE the current root fall back to
    // load_root so the user can still jump upwards (e.g. via the
    // BREADCRUMB_BASE anchor levels).
    m_breadcrumb.on_segment_clicked([this](const std::string& path) {
        if (path == m_root_path) return;  // clicking current root is a no-op

        const bool inside_root =
            path.size() > m_root_path.size() &&
            path.compare(0, m_root_path.size(), m_root_path) == 0 &&
            path[m_root_path.size()] == '/';

        if (inside_root) {
            m_tree_view.navigate_to(path);
        } else {
            load_root(path);
        }
    });

    // FILE ACTIVATION → CONSULT FileAssociations AND LAUNCH (NO FALLBACK)
    m_tree_view.on_file_activated([this](const std::string& path) {
        handle_file_activated(path);
    });

    // MAPPING INDICATOR DOT: TREE ROW FACTORY CONSULTS THIS PREDICATE
    m_tree_view.set_extension_mapping_check([this](const std::string& ext) {
        return !m_file_associations.lookup(ext).empty();
    });

    // APPLY PERSISTED BREADCRUMB MAX SEGMENTS SETTING
    m_breadcrumb.set_max_segments(m_settings.breadcrumb_max_segments());

    // TREE SELECTION CHANGE → BREADCRUMB UPDATE
    // Shows the absolute directory path of the currently-selected row as
    // clickable segments. Files never appear as trailing segments: when a
    // file is selected the breadcrumb shows the path to its containing
    // directory instead. Empty selection falls back to the current root so
    // the bar never becomes blank.
    m_tree_view.on_selection_changed([this](const std::string& selected) {
        if (selected.empty()) {
            m_breadcrumb.update(m_root_path);
            return;
        }
        const std::string dir = ase::utils::fs::is_directory(selected)
            ? selected
            : ase::utils::fs::parent_of(selected);
        const std::string target = dir.empty() ? m_root_path : dir;
        if (m_breadcrumb.is_ancestor_of_current(target)) {
            // Click landed on an ancestor of the deeper visited path —
            // keep the longer breadcrumb path, just shift the visible
            // window so the clicked ancestor lands inside it.
            m_breadcrumb.shift_focus_to(target);
        } else {
            // Selection at-or-deeper, or in a different branch — extend
            // / replace the breadcrumb path to match the new selection.
            m_breadcrumb.update(target);
        }
    });

    // SINGLE-CLICK GESTURE: TOGGLE FOLDERS ANYWHERE ON THE ROW
    // GtkGestureClick with n_press is unreliable for double-click on a
    // GtkListView because the listview's internal click handling consumes
    // the second event before our gesture sees n_press=2. We therefore
    // use the gesture ONLY for the custom n_press=1 folder-toggle and
    // delegate true row activation (= n_press=2 / Enter) to the canonical
    // GtkListView::activate signal below.
    auto click = ase::adp::gtk::ClickGesture::create();
    click.set_button(ase::adp::gtk::MouseButton::Primary);
    click.on_released([this](int n_press, double, double) {
        if (n_press == 1) m_tree_view.toggle_selected_folder();
    });
    m_tree_view.list_view().add_controller(click);

    // CANONICAL ROW ACTIVATION (DOUBLE-CLICK + ENTER)
    // GtkListView emits "activate" on its own — drop straight to the
    // C signal so the wrapper layer doesn't have to grow an `on_activate`.
    g_signal_connect(
        G_OBJECT(m_tree_view.list_view().native()->gobj()),
        "activate",
        G_CALLBACK(+[](GtkListView*, guint /*position*/, gpointer user_data) {
            auto* self = static_cast<ExplorerWindow*>(user_data);
            if (self) self->handle_activate_selection();
        }),
        this);

    // CONTEXT MENU
    m_context_menu.on_open         ([this]() { handle_activate_selection(); });
    m_context_menu.on_open_with    ([this]() { handle_right_click_open_with(); });
    m_context_menu.on_copy_path    ([this]() { handle_copy_path(false); });
    m_context_menu.on_copy_rel_path([this]() { handle_copy_path(true); });
    m_context_menu.on_open_terminal([this]() { handle_right_click_open_terminal(); });
    m_context_menu.on_reveal       ([this]() { handle_right_click_reveal(); });
    m_context_menu.on_delete       ([this]() { handle_right_click_delete(); });
    m_context_menu.build(m_tree_view.list_view());

    // DRAG SOURCE (DRAG SELECTED PATHS INTO EXTERNAL APPS)
    install_drag_source();

    // KEYBOARD SHORTCUTS
    m_shortcuts.on_refresh          ([this]() { refresh(); });
    m_shortcuts.on_settings         ([this]() { settings_dialog::show(m_window, m_file_associations, m_settings, m_root_path,
                              handle_settings_closed, this); });
    m_shortcuts.on_toggle_search    ([this]() { handle_search_toggle(); });
    m_shortcuts.on_copy_absolute    ([this]() { handle_copy_path(false); });
    m_shortcuts.on_copy_relative    ([this]() { handle_copy_path(true); });
    m_shortcuts.on_activate_selection([this]() { handle_activate_selection(); });
    m_shortcuts.on_escape_in_search ([this]() { handle_escape_close_search(); });
    m_shortcuts.set_search_open_predicate([this]() -> bool { return m_search_bar.is_visible(); });
    m_shortcuts.build(m_window);

    // FILE WATCHER
    // Filesystem changes refresh the tree AND reschedule a VCS rescan.
    // The scan pool deduplicates pending paths, so a storm of events
    // collapses to one rescan per repo per cycle.
    //
    // The rescan is scheduled inside refresh() itself and therefore not here as well:
    // two calls would be harmless through the deduplication, but they would leave open
    // which of the two places is the one in charge.
    m_file_watcher.on_changed([this]() { refresh(); });

    // VCS STATUS CACHE WIRING
    m_tree_view.set_status_cache(&m_status_cache);
    m_status_cache.on_updated().connect(
        [this]() { handle_status_updated(); });

    // Spawn the scan workers once libgit2 has been initialised by the
    // m_libgit2 RAII guard (constructed at member-init time, before
    // build_ui runs). Default thread count = min(hardware_concurrency,
    // 16) inside ScanPool::start().
    m_scan_pool.start();

    // ESCAPE ON THE MAIN WINDOW: CLOSE THE APPLICATION
    // The keyboard_shortcuts module already routes Escape into the search
    // bar when it's open. When search is closed, Escape falls through to
    // here and closes the explorer (cascading window close convention).
    {
        GtkEventController* esc = gtk_event_controller_key_new();
        g_signal_connect(esc, "key-pressed",
            G_CALLBACK(+[](GtkEventControllerKey*, guint keyval, guint,
                           GdkModifierType, gpointer w) -> gboolean {
                if (keyval == GDK_KEY_Escape) {
                    gtk_window_close(GTK_WINDOW(w));
                    return TRUE;
                }
                return FALSE;
            }), m_window.native()->gobj());
        gtk_widget_add_controller(GTK_WIDGET(m_window.native()->gobj()), esc);
    }

    // TYPE-AHEAD SEARCH: ANY PRINTABLE KEYSTROKE OPENS THE SEARCH BAR
    // Capture phase so this handler runs BEFORE the tree view's own key
    // controllers consume the keystroke. Returns TRUE only when we actually
    // hijack the event, so unrelated keys (arrows, Tab, F5, shortcuts …)
    // continue to propagate normally.
    {
        GtkEventController* type_ahead = gtk_event_controller_key_new();
        gtk_event_controller_set_propagation_phase(type_ahead, GTK_PHASE_CAPTURE);
        g_signal_connect(type_ahead, "key-pressed",
            G_CALLBACK(+[](GtkEventControllerKey*, guint keyval, guint,
                           GdkModifierType state, gpointer self) -> gboolean {
                auto* w = static_cast<ExplorerWindow*>(self);
                return w->handle_type_ahead(keyval, static_cast<unsigned>(state)) ? TRUE : FALSE;
            }), this);
        gtk_widget_add_controller(GTK_WIDGET(m_window.native()->gobj()), type_ahead);
    }
}

void ExplorerWindow::load_root(const std::string& path) {
    // Breadcrumb segments may point at files (the user clicked a file in
    // the tree; the breadcrumb shows the full selection path down to that
    // filename). Jumping to a file as a new root makes no sense - resolve
    // file paths to their containing directory instead.
    const std::string resolved = ase::utils::fs::is_directory(path)
        ? path
        : ase::utils::fs::parent_of(path);
    if (resolved.empty()) return;

    m_root_path = resolved;
    m_tree_view.populate(resolved);
    // Anchor the breadcrumb at the parent of the project root so the first
    // visible segment is always the project's basename.
    m_breadcrumb.set_base(ase::utils::fs::parent_of(resolved));
    m_breadcrumb.update(resolved);
    m_file_watcher.start(resolved);
    m_window.set_title("ASE Explorer \u2014 " + ase::utils::fs::filename_of(resolved));

    // Reset the VCS status cache and dispatch an initial scan over root
    // + every nested submodule. Workers stream their results back via
    // StatusCache::publish_repo, which fires on_updated() on the GTK
    // main thread; handle_status_updated() repaints visible badges.
    m_status_cache.set_root(resolved);
    m_scan_pool.schedule_full_rescan(resolved);
}

void ExplorerWindow::load_default_root() {
    load_root(m_settings.default_root());
}

void ExplorerWindow::refresh() {
    if (m_root_path.empty()) return;
    m_tree_view.populate(m_root_path);
    // THE RESCAN BELONGS HERE AND NOT TO THE CALLERS. populate() reads the status
    // cache; without a new pass the window shows the state of the last pass. Exactly
    // that showed when a submodule was added: the display stood on the in-between
    // state between the removal of the cache entry and the commit.
    //
    // The key, the button and the file watcher all reach the tree through this one
    // call, so none of the three callers has to remember the rescan. The queue merges
    // equal paths, so the call costs nothing here and keeps one behaviour for all
    // three.
    m_scan_pool.schedule_full_rescan(m_root_path);
}

void ExplorerWindow::present() {
    m_window.present();
}

// SLOT HANDLERS THAT ACT ON THE WHOLE WINDOW

void ExplorerWindow::handle_settings_closed(void* user_data) {
    auto* self = static_cast<ExplorerWindow*>(user_data);
    if (!self) return;

    self->m_breadcrumb.set_max_segments(self->m_settings.breadcrumb_max_segments());
    // If the user changed the default root, jump to it now;
    // otherwise just refresh so newly-mapped extensions show.
    if (self->m_settings.default_root() != self->m_root_path) {
        self->load_root(self->m_settings.default_root());
    } else {
        self->refresh();
    }
}

void ExplorerWindow::handle_status_updated() {
    // Fired on the GTK main thread by StatusCache::publish_repo (via
    // Glib idle). In filter mode, file membership may have changed
    // (rows appear / disappear) so we have to repopulate. Otherwise
    // only the badges changed and a queue_draw is enough — visible
    // rows naturally rebind and pick up the fresh markup.
    if (m_vcs_filter_active) {
        refresh();
    } else {
        gtk_widget_queue_draw(GTK_WIDGET(
            m_tree_view.list_view().native()->gobj()));
    }
    // The breadcrumb is intentionally NOT refreshed here. on_updated
    // emits once per repo publish — with hundreds of nested submodules
    // that is hundreds of emits during an initial scan. Re-rendering
    // the breadcrumb on every emit tears its segment buttons down and
    // rebuilds them in rapid succession, so any user click that lands
    // mid-cycle falls through to the tree view underneath and is
    // misinterpreted as a row toggle. Breadcrumb VCS aggregates pick
    // up the latest cache state on the next natural render trigger
    // (selection change, load_root, set_max_segments).
}

}  // namespace ase::explorer
