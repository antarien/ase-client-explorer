/**
 * @file        tree_guide.cpp
 * @brief       Implementation for tree_guide.hpp
 * @description Paints the guide rail of one tree row with cairo: an ancestor
 *              pipe per depth column (blank where that ancestor was the last
 *              child of its parent) and a tee-or-ell lead-in at the deepest
 *              column. The pipe x offset matches the expand arrow of
 *              Gtk::TreeExpander, so every child's pipe sits directly below
 *              its parent row's arrow.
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

#include <explorer/tree_guide.hpp>

#include <glib.h>

#include <new>

namespace ase::explorer::tree_guide {

namespace {

// X offset within a depth column where the pipe is rendered. The
// Gtk::TreeExpander draws its expand arrow not at the far left of its
// widget but inset by roughly the natural arrow radius (empirically ~10px
// in Adwaita on GTK 4.14+). Placing the pipe at the same x offset makes
// every child's vertical pipe sit directly BELOW the parent row's arrow,
// regardless of GUIDE_COL_WIDTH - the classic Windows-Explorer alignment.
constexpr int GUIDE_ARROW_CENTER_OFFSET = 8;

// Colour of the guide lines (0xAARRGGBB, matches ase::colors::TEXT_DIVIDER).
constexpr double GUIDE_R = 0x3A / 255.0;
constexpr double GUIDE_G = 0x3A / 255.0;
constexpr double GUIDE_B = 0x3A / 255.0;

}  // namespace

void guide_draw_trampoline(GtkDrawingArea* /*area*/, cairo_t* cr,
                           int /*width*/, int height, gpointer user_data)
{
    auto* state = static_cast<GuideState*>(user_data);
    if (!state || state->depth == 0) return;

    cairo_set_source_rgb(cr, GUIDE_R, GUIDE_G, GUIDE_B);
    cairo_set_line_width(cr, 1.0);

    const double h = static_cast<double>(height);
    const double mid_y = h * 0.5;

    for (unsigned int c = 0; c < state->depth; ++c) {
        // Pipe x = column_left + arrow_center_offset. The arrow_center_offset
        // matches the position at which gtk::TreeExpander draws its expand
        // arrow inside its own widget, so every child's pipe is rendered
        // directly underneath the parent row's arrow triangle. +0.5 keeps
        // the 1px cairo stroke aligned to the pixel grid (no antialiased
        // blur).
        const double col_x = c * GUIDE_COL_WIDTH + GUIDE_ARROW_CENTER_OFFSET + 0.5;

        if (c == state->depth - 1) {
            // Deepest column: self lead-in. Always draw a vertical from the
            // top of the row down to the middle, plus a horizontal branch
            // from col_x across the full column width so it reaches the
            // next column's left edge (= the position of this row's own
            // TreeExpander arrow). If the row is NOT the last child of its
            // parent, continue the vertical from the middle down to the
            // bottom so the rail flows into the row of the next child.
            const bool self_last = state->is_last[0];

            cairo_move_to(cr, col_x, 0);
            cairo_line_to(cr, col_x, mid_y);
            cairo_stroke(cr);

            cairo_move_to(cr, col_x, mid_y);
            cairo_line_to(cr, static_cast<double>((c + 1) * GUIDE_COL_WIDTH), mid_y);
            cairo_stroke(cr);

            if (!self_last) {
                cairo_move_to(cr, col_x, mid_y);
                cairo_line_to(cr, col_x, h);
                cairo_stroke(cr);
            }
        } else {
            // Ancestor column: full vertical pipe if that ancestor still has
            // further children of its parent below it (i.e., was not the
            // last); blank otherwise. is_last[depth - c - 1] picks the
            // ancestor at tree depth (c + 1).
            const bool ancestor_last = state->is_last[state->depth - c - 1];
            if (!ancestor_last) {
                cairo_move_to(cr, col_x, 0);
                cairo_line_to(cr, col_x, h);
                cairo_stroke(cr);
            }
        }
    }
}

GuideState* alloc_guide_state() {
    auto* storage = g_malloc0(sizeof(GuideState));
    auto* typed = static_cast<GuideState*>(storage);
    ::new (typed) GuideState();
    return typed;
}

void guide_destroy_notify(gpointer data) {
    auto* state = static_cast<GuideState*>(data);
    if (!state) return;
    state->~GuideState();
    g_free(state);
}

bool is_last_in_parent(const Glib::RefPtr<Gtk::TreeListRow>& row,
                       const Glib::RefPtr<Gio::ListModel>& root_model)
{
    if (!row) return false;
    Glib::RefPtr<Gio::ListModel> children;
    auto parent = row->get_parent();
    if (parent) {
        children = parent->get_children();
    } else {
        children = root_model;
    }
    if (!children) return false;

    auto my_item = row->get_item();
    if (!my_item) return false;
    const unsigned int n = children->get_n_items();
    if (n == 0) return false;

    for (unsigned int i = 0; i < n; ++i) {
        auto s = children->get_object(i);
        if (!s) continue;
        // The child model may contain raw FileInfo items (when child_creator
        // returned a SortListModel on top of a FilterListModel) or wrapped
        // TreeListRow instances (if passthrough=true were used at that
        // level). Handle both.
        auto s_as_row = std::dynamic_pointer_cast<Gtk::TreeListRow>(s);
        auto s_item = s_as_row ? s_as_row->get_item() : s;
        if (s_item.get() == my_item.get()) {
            return i == n - 1;
        }
    }
    return false;
}

}  // namespace ase::explorer::tree_guide
