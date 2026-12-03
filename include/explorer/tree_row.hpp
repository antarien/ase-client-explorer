#pragma once

/**
 * @file        tree_row.hpp
 * @brief       Widgets and rendering of one tree row
 * @description A tree row is the guide rail, the icon, the name, the mapping
 *              dot and the badge column inside a Gtk::TreeExpander. setup_row
 *              builds those widgets once per ListItem and keeps them in the
 *              side-table of FactoryState, keyed by the native ListItem
 *              pointer, so bind_row updates them without walking the widget
 *              tree with dynamic_cast. bind_row sets everything a row shows:
 *              rail, name colour (version folder of a published build, docs
 *              folder, muted name), icon, mapping dot and badges.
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

#include <explorer/submodule.hpp>
#include <explorer/tree_guide.hpp>

#include <ase/adp/gtk/list_view.hpp>
#include <ase/adp/gtk/tree.hpp>
#include <ase/adp/gtk/widget.hpp>
#include <ase/containers/hash_map.hpp>
#include <ase/containers/ordered.hpp>

#include <giomm/listmodel.h>
#include <glibmm/refptr.h>
#include <gtkmm/drawingarea.h>
#include <sigc++/slot.h>

#include <string>

namespace ase::explorer::git { class StatusCache; }

namespace ase::explorer::tree_row {

/** The widgets inside one row, stored so bind_row can update them in place. */
struct RowWidgets {
    Gtk::DrawingArea* guide_area = nullptr;           // row-owned (managed), lives as long as the row widget
    tree_guide::GuideState* guide_state = nullptr;    // lifetime owned by guide_area via destroy notify
    ase::adp::gtk::Label icon_label;
    ase::adp::gtk::Label name_label;
    ase::adp::gtk::Label mapping_dot;
    ase::adp::gtk::Label badge_label;
    ase::adp::gtk::TreeExpander expander;
};

/** Per-factory state shared by the setup, bind and teardown callbacks; lives as long as the factory. */
struct FactoryState {
    ase::containers::HashMap<void*, RowWidgets> row_widgets;
    const ase::containers::Set<std::string>* submodule_paths = nullptr;
    ase::containers::HashMap<std::string, submodule::SubmoduleInfo>* metadata_cache = nullptr;
    // Root ListModel, asked by tree_guide::is_last_in_parent() for depth-0
    // rows whose get_parent() returns null.
    Glib::RefPtr<Gio::ListModel> root_model;
    // Predicate from ExplorerWindow that says whether a given file extension
    // is currently mapped in FileAssociations. Empty slot disables the dot.
    const sigc::slot<bool(const std::string&)>* is_extension_mapped = nullptr;
    // VCS status cache. Read lock-free in the bind hot path. Null means
    // VCS badges are disabled (e.g. before set_status_cache() is called).
    const ase::explorer::git::StatusCache* status_cache = nullptr;
};

/** Builds the widgets of one row and enters them into the side-table of `state`. */
void setup_row(FactoryState& state, ase::adp::gtk::ListItem& item);

/** Shows the row the ListItem is bound to: rail, name, icon, mapping dot, badges. */
void bind_row(FactoryState& state, ase::adp::gtk::ListItem& item);

}  // namespace ase::explorer::tree_row
