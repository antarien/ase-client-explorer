#pragma once

/**
 * @file        tree_view.hpp
 * @brief       Hierarchical file tree view backed by synchronous directory stores
 * @description Owns the list view widget, the TreeListModel over the
 *              synchronous stores of tree_store, the MultiSelection and the
 *              ListItemFactory whose rows tree_row renders (guide rail, icon,
 *              name, mapping dot, submodule and VCS badges). The window
 *              attaches click/drag/key controllers to list_view() after
 *              build(), and triggers repopulation via populate() whenever
 *              the root changes or a refresh is requested.
 *
 *              Submodule metadata is cached per path so repeated bind()
 *              calls during scrolling stay cheap.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-13
 * @modified    2026-12-03
 * @version     00.00.10.00010 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/submodule.hpp>

#include <ase/adp/gtk/list_view.hpp>

namespace ase::explorer::git { class StatusCache; }
#include <ase/adp/gtk/tree.hpp>

#include <gtkmm/multiselection.h>
#include <glibmm/refptr.h>

#include <ase/containers/hash_map.hpp>
#include <ase/containers/ordered.hpp>
#include <ase/containers/vector.hpp>

#include <sigc++/slot.h>

#include <memory>
#include <string>
#include <utility>

namespace ase::explorer {

class TreeView {
public:
    TreeView();

    /** The list view widget - pack into a ScrolledWindow and attach controllers. */
    ase::adp::gtk::ListView& list_view() noexcept { return *m_list_view; }

    /** Rebuild the model from root_path; caches submodule metadata internally. */
    void populate(const std::string& root_path);

    /**
     * Apply a case-insensitive substring filter against file names.
     * Directories always remain visible (so the user can navigate into
     * them); only files are filtered. Empty string clears the filter.
     * Triggers a re-populate of the current root.
     */
    void set_filter(const std::string& filter);

    /**
     * Install (or clear, with nullptr) the StatusCache the row factory
     * consults for VCS badges. Cheap pointer assignment — the next
     * row rebind picks the new cache up. The cache must outlive the
     * tree view; the explorer window owns both as members.
     */
    void set_status_cache(const ase::explorer::git::StatusCache* cache);

    /**
     * Toggle the "show only VCS-dirty entries" pruning mode. When on,
     * build_sync_dir_store filters out files whose state is Clean and
     * directories whose rollup is empty. Triggers a re-populate of
     * the current root, as set_filter() does.
     */
    void set_vcs_filter_active(bool active);
    bool vcs_filter_active() const noexcept { return m_vcs_filter_active; }

    /** Returns the FileInfo of the first-selected row, empty if none. */
    ase::adp::gtk::FileInfo selected_file_info() const;

    /** Returns the full path of the first-selected row, or empty string. */
    std::string selected_path() const;

    /**
     * Returns the full paths of ALL currently-selected rows in tree order.
     * Used by the drag source so multi-selection drops carry every marked
     * file/folder, not just the focused one.
     */
    ase::containers::Vector<std::string> selected_paths() const;

    /** Activate the current selection: open file or toggle folder expansion. */
    void activate_selection();

    /**
     * Single-click handler: if the currently-selected row is a folder,
     * toggle its expansion. Files are intentionally a no-op so that
     * single-click on a file row only updates the selection — the
     * dedicated double-click path still launches them.
     */
    void toggle_selected_folder();

    /**
     * Recursively expand or collapse the currently-selected row. When expanding,
     * every descendant directory is expanded as well so the whole subtree is
     * visible in one click. Returns true if anything changed.
     */
    bool toggle_recursive_expand_selected();

    /**
     * Navigate to an absolute filesystem path WITHIN the currently-loaded
     * root. Walks the flattened TreeListModel, expands every ancestor of
     * the target along the way, selects the matching row and scrolls it
     * into view. Used by the breadcrumb bar so clicking a segment jumps
     * to that folder in place instead of reloading the entire tree.
     * Returns true if the target was found and selected.
     */
    bool navigate_to(const std::string& target_path);

    /**
     * Install a listener fired whenever the row selection changes. The
     * callback receives the absolute path of the newly-selected row, or an
     * empty string if the selection was cleared. Used by the window to show
     * the path of the currently-selected item in the breadcrumb bar.
     */
    template <typename Callback>
    void on_selection_changed(Callback&& callback) {
        m_on_selection_changed = sigc::slot<void(const std::string&)>(
            [cb = std::forward<Callback>(callback)](const std::string& path) { cb(path); });
    }

    /**
     * Install a listener fired when a FILE row is activated (double-click
     * or Enter). Folder rows still toggle expansion internally. The window
     * uses this to consult the FileAssociations store and launch the user's
     * configured handler — there is no implicit Gio fallback.
     */
    template <typename Callback>
    void on_file_activated(Callback&& callback) {
        m_on_file_activated = sigc::slot<void(const std::string&)>(
            [cb = std::forward<Callback>(callback)](const std::string& path) { cb(path); });
    }

    /**
     * Install a predicate the row factory consults to decide whether to
     * paint the "extension is mapped" indicator dot next to a file row.
     * Receives the lowercase extension WITHOUT the leading dot.
     */
    template <typename Predicate>
    void set_extension_mapping_check(Predicate&& predicate) {
        m_is_extension_mapped = sigc::slot<bool(const std::string&)>(
            [p = std::forward<Predicate>(predicate)](const std::string& ext) { return p(ext); });
    }

private:
    ase::containers::Set<std::string> m_submodule_paths;
    ase::containers::HashMap<std::string, submodule::SubmoduleInfo> m_metadata_cache;

    std::unique_ptr<ase::adp::gtk::ListView> m_list_view;
    std::unique_ptr<ase::adp::gtk::TreeListModel> m_tree_model;
    // Gtk::MultiSelection lets the user extend the selection with Shift-click
    // and Ctrl-click out of the box. Held as a raw gtkmm refptr because the
    // adapter currently only wraps Gtk::SingleSelection; no wrapper is
    // needed here since tree_view is the only consumer.
    Glib::RefPtr<Gtk::MultiSelection> m_selection;
    std::unique_ptr<ase::adp::gtk::ListItemFactory> m_factory;

    sigc::slot<void(const std::string&)> m_on_selection_changed;
    sigc::slot<void(const std::string&)> m_on_file_activated;
    sigc::slot<bool(const std::string&)> m_is_extension_mapped;

    std::string m_current_root;  ///< last populate() input, for set_filter re-populate
    std::string m_filter;        ///< current case-insensitive substring filter
    const ase::explorer::git::StatusCache* m_status_cache = nullptr;
    bool m_vcs_filter_active = false;
};

}  // namespace ase::explorer
