/**
 * @file        tree_select.cpp
 * @brief       Selection, activation, navigation and expansion of the tree view
 * @description The members of TreeView that work on the rows the model already
 *              holds: what is selected (one row, its path, every selected
 *              path), what an activation does (a folder toggles, a file goes
 *              to the window's FileAssociations), the jump to a path with its
 *              ancestors expanded, and the recursive expand of a subtree. Each
 *              walks the flattened TreeListModel that populate() built in
 *              tree_view.cpp.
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

#include <explorer/tree_view.hpp>

#include <ase/adp/gtk/tree.hpp>
#include <ase/containers/vector.hpp>

#include <gtkmm/treelistrow.h>
#include <gtk/gtk.h>

#include <string>

namespace ase::explorer {

namespace {

// Return the first position (in model order) that is selected in `sel`, or
// GTK_INVALID_LIST_POSITION if nothing is selected. O(n) over the visible
// tree - fast enough for interactive use even on large trees.
guint first_selected_position(const Glib::RefPtr<Gtk::MultiSelection>& sel) {
    if (!sel) return GTK_INVALID_LIST_POSITION;
    const guint n = sel->get_n_items();
    for (guint p = 0; p < n; ++p) {
        if (sel->is_selected(p)) return p;
    }
    return GTK_INVALID_LIST_POSITION;
}

}  // namespace

ase::adp::gtk::FileInfo TreeView::selected_file_info() const {
    const guint pos = first_selected_position(m_selection);
    if (pos == GTK_INVALID_LIST_POSITION) {
        return ase::adp::gtk::FileInfo(Glib::RefPtr<Gio::FileInfo>{});
    }
    auto sel_obj = m_selection->get_object(pos);
    auto row = std::dynamic_pointer_cast<Gtk::TreeListRow>(sel_obj);
    if (!row) return ase::adp::gtk::FileInfo(Glib::RefPtr<Gio::FileInfo>{});
    ase::adp::gtk::TreeListRow tree_row(row);
    return tree_row.get_file_info();
}

std::string TreeView::selected_path() const {
    auto info = selected_file_info();
    if (!info.native()) return std::string{};
    return info.get_full_path();
}

ase::containers::Vector<std::string> TreeView::selected_paths() const {
    ase::containers::Vector<std::string> result;
    if (!m_selection) return result;
    const guint n = m_selection->get_n_items();
    for (guint pos = 0; pos < n; ++pos) {
        if (!m_selection->is_selected(pos)) continue;
        auto obj = m_selection->get_object(pos);
        auto row = std::dynamic_pointer_cast<Gtk::TreeListRow>(obj);
        if (!row) continue;
        ase::adp::gtk::TreeListRow tree_row(row);
        auto full = tree_row.get_file_info().get_full_path();
        if (!full.empty()) result.push_back(std::move(full));
    }
    return result;
}

void TreeView::activate_selection() {
    const guint pos = first_selected_position(m_selection);
    if (pos == GTK_INVALID_LIST_POSITION) return;
    auto sel_obj = m_selection->get_object(pos);
    auto row = std::dynamic_pointer_cast<Gtk::TreeListRow>(sel_obj);
    if (!row) return;
    ase::adp::gtk::TreeListRow tree_row(row);
    auto info = tree_row.get_file_info();
    if (info.is_directory()) {
        tree_row.set_expanded(!tree_row.get_expanded());
        return;
    }
    auto full_path = info.get_full_path();
    if (full_path.empty()) return;

    // File activation is delegated to the window so the FileAssociations
    // store can drive the launch. No implicit Gio fallback here — files
    // without an explicit user mapping intentionally do nothing on
    // activation; the user opens them via the context menu's Open With…
    if (m_on_file_activated) m_on_file_activated(full_path);
}

void TreeView::toggle_selected_folder() {
    const guint pos = first_selected_position(m_selection);
    if (pos == GTK_INVALID_LIST_POSITION) return;
    auto sel_obj = m_selection->get_object(pos);
    auto row = std::dynamic_pointer_cast<Gtk::TreeListRow>(sel_obj);
    if (!row) return;
    ase::adp::gtk::TreeListRow tree_row(row);
    auto info = tree_row.get_file_info();
    if (!info.is_directory()) return;
    tree_row.set_expanded(!tree_row.get_expanded());
}

bool TreeView::navigate_to(const std::string& target_path) {
    if (target_path.empty() || !m_tree_model || !m_selection || !m_list_view) {
        return false;
    }

    // DFS walk through the flattened view. For every row whose full_path
    // is a proper ancestor of target_path we expand it (safe because the
    // sync dir store materialises children immediately). When we find the
    // row whose full_path matches target_path exactly, we select it,
    // expand it so its own children become visible, and scroll the list
    // view so the row is in view.
    unsigned int pos = 0;
    while (true) {
        auto row = m_tree_model->native()->get_row(pos);
        if (!row) break;

        ase::adp::gtk::TreeListRow tree_row(row);
        auto info = tree_row.get_file_info();
        const std::string row_path = info.get_full_path();

        if (row_path == target_path) {
            // Replace the selection with just this row (second arg "true" =
            // unselect everything else). The navigate-to flow is a jump,
            // not an extension of the user's multi-selection.
            m_selection->select_item(pos, true);
            if (info.is_directory() && !row->get_expanded()) {
                row->set_expanded(true);
            }
            // Scroll the newly-selected row into view. GTK 4.12+ exposes
            // gtk_list_view_scroll_to with a flags enum; FOCUS alone is
            // enough to bring it on screen without fighting the selection
            // state that we already set above.
            gtk_list_view_scroll_to(
                GTK_LIST_VIEW(m_list_view->native()->gobj()),
                pos,
                GTK_LIST_SCROLL_FOCUS,
                nullptr);
            return true;
        }

        // Expand row if it is a strict prefix ancestor of target_path,
        // i.e. target_path starts with row_path + "/". Skip empty
        // row_path (e.g. virtual root) to avoid matching everything.
        if (!row_path.empty() && target_path.size() > row_path.size() &&
            target_path.compare(0, row_path.size(), row_path) == 0 &&
            target_path[row_path.size()] == '/') {
            if (info.is_directory() && !row->get_expanded()) {
                row->set_expanded(true);
            }
        }
        pos += 1;
    }
    return false;
}

bool TreeView::toggle_recursive_expand_selected() {
    if (!m_selection || !m_tree_model) return false;

    // Multi-selection: recursive expand operates on the FIRST selected row
    // (the "anchor"). Users who want to expand many subtrees at once can
    // click each root separately; applying it to every selected row would
    // be surprising and potentially slow.
    const guint selected_pos = first_selected_position(m_selection);
    if (selected_pos == GTK_INVALID_LIST_POSITION) return false;

    auto root_row = m_tree_model->native()->get_row(selected_pos);
    if (!root_row) return false;

    // Only directories can be expanded - silently ignore file selections.
    ase::adp::gtk::TreeListRow root_tree_row(root_row);
    if (!root_tree_row.get_file_info().is_directory()) return false;

    const bool want_expand = !root_row->get_expanded();
    const unsigned int root_depth = root_row->get_depth();

    root_row->set_expanded(want_expand);

    // Collapsing is one-shot: gtk tears the descendants down automatically
    // when the parent flips back to collapsed, so we have no follow-up work.
    if (!want_expand) return true;

    // Expanding deeply: walk forward through the flattened TreeListModel
    // and expand every descendant directory we encounter. Because the
    // flattened view lists rows in depth-first order, advancing pos by one
    // each step naturally descends into the just-exposed first child. When
    // we reach a row whose depth is <= root_depth, we have left the subtree
    // rooted at the initial selection and can stop.
    //
    // Note: set_expanded(true) on an intermediate row inserts new rows
    // right after it without changing our cursor position, so the next
    // iteration picks up the first newly-visible descendant automatically.
    unsigned int pos = selected_pos + 1;
    while (true) {
        auto row = m_tree_model->native()->get_row(pos);
        if (!row) break;
        if (row->get_depth() <= root_depth) break;

        if (row->is_expandable() && !row->get_expanded()) {
            row->set_expanded(true);
        }
        pos += 1;
    }
    return true;
}

}  // namespace ase::explorer
