#pragma once

/**
 * @file        tree_guide.hpp
 * @brief       Guide rail of one tree row: depth pipes, tee and ell lead-in
 * @description The tree view draws its own guide rail instead of the indent of
 *              Gtk::TreeExpander, so every row gets proper corners and ancestor
 *              pipes. GuideState holds what one row's cairo callback paints:
 *              its depth and, for itself and every ancestor, whether that row
 *              is the last child of its parent. The state lives on the heap and
 *              is owned by the row's DrawingArea through the destroy notify of
 *              gtk_drawing_area_set_draw_func.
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

#include <ase/containers/vector.hpp>

#include <giomm/listmodel.h>
#include <glibmm/refptr.h>
#include <gtkmm/treelistrow.h>
#include <gtk/gtk.h>
#include <cairo.h>

namespace ase::explorer::tree_guide {

/** What the cairo callback of one row paints. */
struct GuideState {
    unsigned int depth = 0;
    // Size = depth + 1. is_last[0] is the row itself, is_last[i] is the
    // ancestor at tree depth (depth - i).
    ase::containers::Vector<bool> is_last;
};

/** Width of one depth column in pixels: the render loop and the size request of the row read it. */
constexpr int GUIDE_COL_WIDTH = 20;

/** Allocates a GuideState whose lifetime the DrawingArea owns through guide_destroy_notify. */
GuideState* alloc_guide_state();

/** Destroy notify of gtk_drawing_area_set_draw_func: ends and frees one GuideState. */
void guide_destroy_notify(gpointer data);

/** Draw function of gtk_drawing_area_set_draw_func: paints the rail of one row. */
void guide_draw_trampoline(GtkDrawingArea* area, cairo_t* cr,
                           int width, int height, gpointer user_data);

/**
 * True if `row` is the last child in its parent row's child model. For a
 * root-level row (parent == null) `root_model` is queried instead.
 */
bool is_last_in_parent(const Glib::RefPtr<Gtk::TreeListRow>& row,
                       const Glib::RefPtr<Gio::ListModel>& root_model);

}  // namespace ase::explorer::tree_guide
