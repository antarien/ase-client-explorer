/**
 * @file        tree_view.cpp
 * @brief       Implementation for tree_view.hpp: the model the tree view shows
 * @description populate() lists the root synchronously through
 *              tree_store::build_sync_dir_store (exclude list, name filter,
 *              VCS filter, dirs first), wraps it in a TreeListModel whose child
 *              creator lists every opened folder the same way, installs a
 *              MultiSelection and a SignalListItemFactory whose rows
 *              tree_row::setup_row and tree_row::bind_row build and fill from
 *              a side-table keyed by the native ListItem pointer, and opens
 *              again every folder that was open before the refresh. The
 *              selection, activation and navigation members stand in
 *              tree_select.cpp; the guide rail in tree_guide.cpp.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-13
 * @modified    2026-12-03
 * @version     00.00.43.00043 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/tree_view.hpp>

#include <explorer/git_status.hpp>
#include <explorer/tree_row.hpp>
#include <explorer/tree_store.hpp>

#include <ase/adp/gtk/tree.hpp>
#include <ase/adp/gtk/widget.hpp>
#include <ase/containers/ordered.hpp>

#include <gtkmm/treelistrow.h>
#include <giomm/liststore.h>

#include <memory>
#include <string>

namespace ase::explorer {

TreeView::TreeView()
    : m_list_view(std::make_unique<ase::adp::gtk::ListView>(ase::adp::gtk::ListView::create()))
{
    m_list_view->set_vexpand(true);
    m_list_view->set_hexpand(true);
}

void TreeView::populate(const std::string& root_path) {
    // Record the expanded directory paths of the previous model so that a
    // refresh (F5 / file-watcher / filter change) doesn't collapse the tree
    // the user is currently working in. Only absolute paths are captured;
    // depth, selection and scroll are intentionally not restored.
    ase::containers::Set<std::string> previously_expanded;
    if (m_tree_model && m_tree_model->native()) {
        auto native = m_tree_model->native();
        unsigned int pos = 0;
        while (auto row = native->get_row(pos)) {
            if (row->get_expanded()) {
                ase::adp::gtk::TreeListRow tree_row(row);
                auto path = tree_row.get_file_info().get_full_path();
                if (!path.empty()) previously_expanded.insert(std::move(path));
            }
            pos += 1;
        }
    }

    m_current_root = root_path;
    m_submodule_paths = submodule::parse_gitmodules(root_path);
    // Root /VERSION is the SSOT (per WORK_ASE_VERSION_CATALOG.md) — parse it
    // once per populate() and resolve every submodule up front, so bind()
    // only does a map lookup and never reads the VERSION file of a submodule.
    m_metadata_cache = submodule::parse_root_version(root_path, m_submodule_paths);

    // Build the root list synchronously. The resulting Gio::ListStore is
    // already filtered (exclude list + filename filter) and sorted (dirs
    // first, alphabetical case insensitive), so no FilterListModel /
    // SortListModel is needed on top of it. Synchronous enumeration also
    // means set_expanded() on any descendant row below makes its children
    // visible to subsequent get_row() calls in the same call frame.
    const std::string filter_value = m_filter;  // captured by value into child_creator
    const bool vcs_filter_value    = m_vcs_filter_active;
    const auto* cache_value        = m_status_cache;
    auto root_store = tree_store::build_sync_dir_store(root_path, filter_value,
                                                       cache_value, vcs_filter_value);

    // When a filter is active we autoexpand every directory the model
    // creates, so the user immediately sees the matching files inside
    // pruned subdirectories without having to click each parent open.
    //
    // VCS-filter mode is NOT autoexpanded on purpose: with hundreds
    // of nested submodules each carrying dirty content, recursive
    // autoexpand forces TreeListModel's child_creator to fire on
    // every dirty descendant, and each call hits enumerate_children
    // synchronously on the GTK main thread (filesystem I/O is NOT
    // O(1) — only the libcuckoo cache lookups are). The aggregate
    // counters on parent rows already communicate "dirty content
    // below"; the user clicks to drill down lazily.
    const bool autoexpand = !filter_value.empty();
    auto tree = ase::adp::gtk::TreeListModel::create(
        Glib::RefPtr<Gio::ListModel>(root_store),
        /*passthrough*/ false,
        /*autoexpand*/  autoexpand,
        [filter_value, cache_value, vcs_filter_value](
                ase::adp::gtk::FileInfo& info) -> Glib::RefPtr<Gio::ListModel> {
            if (!info.is_directory()) return {};
            auto child_path = info.get_full_path();
            if (child_path.empty()) return {};
            return tree_store::build_sync_dir_store(child_path, filter_value,
                                                    cache_value, vcs_filter_value);
        });

    m_tree_model = std::make_unique<ase::adp::gtk::TreeListModel>(tree);
    // MultiSelection gives us Shift-click range selection and Ctrl-click
    // toggle for free. ListView::set_model on the adapter wrapper only
    // accepts SingleSelection so we reach through native() and install the
    // raw selection model ourselves.
    m_selection = Gtk::MultiSelection::create(m_tree_model->native());
    m_list_view->native()->set_model(m_selection);

    // Forward selection-change events to the installed callback so the
    // window can update the breadcrumb bar live as the user clicks around
    // in the tree.
    m_selection->signal_selection_changed().connect(
        [this](guint, guint) {
            if (m_on_selection_changed) {
                m_on_selection_changed(selected_path());
            }
        });

    auto state = std::make_shared<tree_row::FactoryState>();
    state->submodule_paths = &m_submodule_paths;
    state->metadata_cache = &m_metadata_cache;
    state->root_model = root_store;
    state->is_extension_mapped = &m_is_extension_mapped;
    state->status_cache = m_status_cache;

    auto factory = ase::adp::gtk::ListItemFactory::create();

    factory.on_setup([state](ase::adp::gtk::ListItem& item) {
        tree_row::setup_row(*state, item);
    });

    factory.on_bind([state](ase::adp::gtk::ListItem& item) {
        tree_row::bind_row(*state, item);
    });

    factory.on_teardown([state](ase::adp::gtk::ListItem& item) {
        state->row_widgets.erase(item.native().get());
    });

    m_factory = std::make_unique<ase::adp::gtk::ListItemFactory>(factory);
    // set_model was already installed via native() right after creating the
    // MultiSelection above; we only need to attach the factory here.
    m_list_view->set_factory(*m_factory);

    // Re-expand every directory that was open in the previous model. Skipped
    // when autoexpand is already on (filter active → TreeListModel expands
    // everything itself). Walks the flattened model forward: because the
    // sync dir store materialises children in-frame, expanding an ancestor
    // inserts its children immediately after the current cursor, so the
    // same linear sweep naturally descends into restored subtrees.
    if (!autoexpand && !previously_expanded.empty() && m_tree_model && m_tree_model->native()) {
        auto native = m_tree_model->native();
        unsigned int pos = 0;
        while (auto row = native->get_row(pos)) {
            if (row->is_expandable() && !row->get_expanded()) {
                ase::adp::gtk::TreeListRow tree_row(row);
                auto path = tree_row.get_file_info().get_full_path();
                if (!path.empty() && previously_expanded.count(path) > 0) {
                    row->set_expanded(true);
                }
            }
            pos += 1;
        }
    }
}

void TreeView::set_filter(const std::string& filter) {
    if (filter == m_filter) return;
    m_filter = filter;
    if (!m_current_root.empty()) populate(m_current_root);
}

void TreeView::set_status_cache(const ase::explorer::git::StatusCache* cache) {
    // Cheap pointer assignment — the next bind() automatically reads
    // from the new cache. No repopulate needed; the caller does that
    // after the first scan completes (via window's on_updated handler).
    m_status_cache = cache;
}

void TreeView::set_vcs_filter_active(bool active) {
    if (active == m_vcs_filter_active) return;
    m_vcs_filter_active = active;
    if (!m_current_root.empty()) populate(m_current_root);
}

}  // namespace ase::explorer
