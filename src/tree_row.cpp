/**
 * @file        tree_row.cpp
 * @brief       Implementation for tree_row.hpp
 * @description setup_row lays out guide rail, icon, name, mapping dot and
 *              badge column inside a TreeExpander whose own depth indent is
 *              switched off. bind_row recomputes the rail from the parent
 *              chain, colours the name (the version folder of a published
 *              build by its test state, a docs folder purple, a hidden or
 *              private name grey), resolves the icon and composes the badge
 *              column from the submodule status and the VCS state.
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

#include <explorer/tree_row.hpp>

#include <explorer/build_state.hpp>
#include <explorer/git_status.hpp>
#include <explorer/icons.hpp>

#include <ase/utils/strops.hpp>

#include <glibmm/markup.h>
#include <gtkmm/treelistrow.h>
#include <gtk/gtk.h>

#include <cctype>
#include <string>

namespace ase::explorer::tree_row {

namespace {

// Lowercase the basename's extension without leading dot. Empty if the file
// has no extension or starts with a dot (hidden file).
std::string extension_of(const std::string& filename) {
    if (filename.empty() || filename[0] == '.') return {};
    const auto dot = filename.rfind('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= filename.size()) return {};
    std::string ext = filename.substr(dot + 1);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}

// Pango markup for the "extension is mapped" indicator. Same NerdFont
// family + same 9pt size as the submodule status badge (build_badge_markup)
// so both indicators have identical visual weight. The glyph is the SSOT
// nf-fa-square (U+F0C8, ICON_SQUARE in ui_icons.hpp) — NOT the raw Unicode
// black square U+25A0 — so it traces back to icon-definitions.ts and the
// icon offset system. The colour is PANEL_PURPLE to stay distinct from
// the submodule palette (cyan/green/orange/yellow).
//
// nf-fa-square is not in iconOffsetExceptions, so the canonical offset
// per icon-replacer.ts is DEFAULT_ICON_OFFSET = { x: -2, y: -1 }. We do
// not apply it here for parity with build_badge_markup, which also omits
// pixel offsets — both labels rely on natural Pango centering inside the
// flowing row layout.
constexpr const char* MAPPING_DOT_MARKUP =
    "<span font_family='FiraCode Nerd Font, JetBrainsMono Nerd Font Mono'"
    " foreground='#7A5A9C' font_size='9216'>\xEF\x83\x88</span>";  // nf-fa-square

std::string build_badge_markup(const submodule::SubmoduleInfo& meta) {
    char hex[8];
    ase::utils::format_hex_color(hex, sizeof(hex), submodule::status_color(meta.status));
    // SSOT square: nf-fa-square (U+F0C8 = ICON_SQUARE in ui_icons.hpp). The
    // file-mapping indicator uses the exact same glyph + size so both row
    // markers have identical visual weight; only the colour differs.
    std::string badge = "<span font_family='" + std::string(icons::ICON_FONT) + "' font_size='"
        + std::to_string(9 * 1024) + "' foreground='" + std::string(hex) + "'>\xEF\x83\x88</span>"
        " <span font_family='" + std::string(icons::TEXT_FONT) + "' font_size='"
        + std::to_string(9 * 1024) + "' foreground='#5A5A5A'>[";
    if (meta.layer >= 0) badge += "L" + std::to_string(meta.layer) + " ";
    badge += meta.status + "]</span>";
    return badge;
}

// Case-insensitive substring test, used for the docs folder marker.
bool contains_ci_substr(const std::string& haystack, const std::string& needle) {
    const size_t nlen = needle.size();
    if (haystack.size() < nlen) return false;
    for (size_t i = 0; i + nlen <= haystack.size(); ++i) {
        bool ok = true;
        for (size_t j = 0; j < nlen; ++j) {
            char a = std::tolower(static_cast<unsigned char>(haystack[i + j]));
            char b = std::tolower(static_cast<unsigned char>(needle[j]));
            if (a != b) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

// Name text of a row in the given Pango colour.
std::string coloured_name(const char* colour, const std::string& name) {
    return std::string("<span foreground='") + colour + "'>"
        + Glib::Markup::escape_text(name).raw() + "</span>";
}

}  // namespace

void setup_row(FactoryState& state, ase::adp::gtk::ListItem& item) {
    // Tree guide rail: a Gtk::DrawingArea painted via Cairo in
    // guide_draw_trampoline. The state struct is owned by the drawing
    // area through the destroy notify so freeing the widget frees the
    // state automatically.
    auto* guide_area = Gtk::make_managed<Gtk::DrawingArea>();
    auto* guide_state = tree_guide::alloc_guide_state();
    gtk_drawing_area_set_draw_func(
        GTK_DRAWING_AREA(guide_area->gobj()),
        tree_guide::guide_draw_trampoline,
        guide_state,
        tree_guide::guide_destroy_notify);
    guide_area->set_size_request(0, -1);  // width is updated per row in bind

    auto inner = ase::adp::gtk::Box::horizontal(4);

    auto icon_label = ase::adp::gtk::Label::create("");
    icon_label.set_xalign(0.5f);
    icon_label.set_size_request(22, -1);

    auto name_label = ase::adp::gtk::Label::create("");
    name_label.set_xalign(0.0f);
    name_label.enable_ellipsize_end();
    name_label.set_hexpand(true);
    name_label.set_margin_start(6);

    // Mapping indicator: a small coloured dot painted in the accent
    // colour (PANEL_CYAN) when the file's extension has an explicit
    // FileAssociations entry. Hidden by default — bind sets the
    // markup per row.
    auto mapping_dot = ase::adp::gtk::Label::create("");
    mapping_dot.set_xalign(0.5f);
    mapping_dot.set_margin_start(4);
    mapping_dot.set_margin_end(4);

    auto badge_label = ase::adp::gtk::Label::create("");
    badge_label.set_xalign(1.0f);

    inner.append(icon_label);
    inner.append(name_label);
    inner.append(mapping_dot);
    inner.append(badge_label);
    // The drawing area spans the full row height (no padding) so adjacent
    // rows' guide rails touch at their seams; the vertical spacing sits on
    // the inner content as margin.
    inner.set_margin_top(4);
    inner.set_margin_bottom(4);

    // TreeExpander still handles expand/collapse arrows, but its own
    // depth-indent is off: the guide rail in guide_area draws the corners
    // and the ancestor pipes.
    auto expander = ase::adp::gtk::TreeExpander::create();
    expander.native()->set_indent_for_depth(false);
    expander.set_child(inner);

    auto outer = ase::adp::gtk::Box::horizontal(0);
    outer.native()->append(*guide_area);
    outer.append(expander);
    item.set_child(outer);

    RowWidgets widgets{guide_area, guide_state, icon_label, name_label,
                       mapping_dot, badge_label, expander};
    state.row_widgets.insert_or_assign(item.native().get(), widgets);
}

void bind_row(FactoryState& state, ase::adp::gtk::ListItem& item) {
    auto it = state.row_widgets.find(item.native().get());
    if (it == state.row_widgets.end()) return;
    auto& widgets = it->second;

    auto row_obj = item.get_item_native();
    auto row = std::dynamic_pointer_cast<Gtk::TreeListRow>(row_obj);
    if (!row) return;
    ase::adp::gtk::TreeListRow tree_row(row);
    widgets.expander.set_list_row(tree_row);

    // Recompute the per-row guide state: depth + is_last chain walking
    // the parent hierarchy. Then resize the drawing area to exactly
    // `depth` columns wide and queue a repaint.
    const unsigned int depth = row->get_depth();
    widgets.guide_state->depth = depth;
    widgets.guide_state->is_last.clear();
    widgets.guide_state->is_last.reserve(depth + 1);
    {
        auto cur = row;
        while (cur) {
            widgets.guide_state->is_last.push_back(
                tree_guide::is_last_in_parent(cur, state.root_model));
            cur = cur->get_parent();
        }
    }
    widgets.guide_area->set_size_request(
        static_cast<int>(depth) * tree_guide::GUIDE_COL_WIDTH, -1);
    widgets.guide_area->queue_draw();

    auto info = tree_row.get_file_info();
    const std::string name = info.get_name();
    const std::string full_path = info.get_full_path();
    const bool is_dir = info.is_directory();
    const bool is_submodule = state.submodule_paths->count(full_path) > 0;

    // Name colour, first match wins:
    //
    //  build    : the version folder of a published build (its BUILD.json
    //             under builds/<product>/<platform>/) → PANEL_GREEN when
    //             the ctest run and the acceptance are green, PANEL_RED
    //             otherwise. Only the name of that folder; its icon and
    //             every row inside it keep their own colour.
    //  is_docs  : any FOLDER whose name contains "docs" (case insensitive),
    //             at any depth → PANEL_PURPLE (#7A5A9C), name AND icon.
    //  is_muted : any name starting with '.' or '_' (hidden / private
    //             convention) → TEXT_DIM (#4A4A4A), name AND icon, files
    //             AND folders, at any depth.
    //
    // is_docs takes precedence over is_muted: a folder literally named
    // "_docs" would otherwise be muted, but the docs marker conveys more
    // semantic information so it stays visible in purple.
    const char* build_colour = is_dir ? build_state::version_folder_colour(full_path) : nullptr;
    const bool is_docs  = is_dir && contains_ci_substr(name, std::string("docs"));
    const bool is_muted = !name.empty() && (name[0] == '.' || name[0] == '_');

    if (build_colour != nullptr) {
        widgets.name_label.set_markup(coloured_name(build_colour, name));
    } else if (is_docs) {
        widgets.name_label.set_markup(coloured_name("#7A5A9C", name));
    } else if (is_muted) {
        widgets.name_label.set_markup(coloured_name("#4A4A4A", name));
    } else {
        widgets.name_label.set_text(name);
    }

    icons::ResolvedIcon ri = is_dir
        ? icons::get_folder_icon(tree_row.get_expanded(), is_submodule)
        : icons::get_file_icon(name);
    if (is_docs) {
        ri.r = 0x7A / 255.0;
        ri.g = 0x5A / 255.0;
        ri.b = 0x9C / 255.0;
    } else if (is_muted) {
        ri.r = 0x4A / 255.0;
        ri.g = 0x4A / 255.0;
        ri.b = 0x4A / 255.0;
    }
    widgets.icon_label.set_markup(icons::icon_markup(ri));

    // Mapping indicator: only files, only when the extension is
    // configured in FileAssociations. The check comes from a slot
    // installed by ExplorerWindow so this module stays decoupled.
    if (!is_dir && state.is_extension_mapped && *state.is_extension_mapped) {
        const std::string ext = extension_of(name);
        if (!ext.empty() && (*state.is_extension_mapped)(ext)) {
            widgets.mapping_dot.set_markup(MAPPING_DOT_MARKUP);
            widgets.mapping_dot.set_tooltip_text("." + ext + " is mapped");
        } else {
            widgets.mapping_dot.set_markup("");
            widgets.mapping_dot.set_tooltip_text("");
        }
    } else {
        widgets.mapping_dot.set_markup("");
        widgets.mapping_dot.set_tooltip_text("");
    }

    // Right-aligned badge column. Composed of TWO independent indicators
    // that share a single Pango markup string:
    //   1. Submodule status     [L3 feat]   — only on submodule rows
    //   2. VCS file/dir status  M3 ?5 / M / ?  — when StatusCache has data
    // Either, both, or neither may render. When both are present, the
    // submodule badge prints first (left side of the column) and the
    // VCS aggregate trails it on the right.
    std::string badge_left;
    std::string badge_tip;

    if (is_submodule) {
        auto cache_it = state.metadata_cache->find(full_path);
        if (cache_it != state.metadata_cache->end() && !cache_it->second.status.empty()) {
            const auto& meta = cache_it->second;
            badge_left = build_badge_markup(meta);
            if (!meta.version.empty()) {
                badge_tip = name + " v" + meta.version + " [" + meta.status + "]";
            }
        }
    }

    std::string badge_vcs;
    if (state.status_cache != nullptr) {
        if (is_dir) {
            // Directory rows (incl. submodule roots) get the
            // aggregate counter built from cache.dir_rollup().
            auto rollup = state.status_cache->dir_rollup(full_path);
            badge_vcs = ase::explorer::git::vcs_dir_badge_markup(rollup);
        } else {
            badge_vcs = ase::explorer::git::vcs_file_badge_markup(
                state.status_cache->file_state(full_path));
        }
    }

    if (!badge_left.empty() && !badge_vcs.empty()) {
        widgets.badge_label.set_markup(badge_left + " " + badge_vcs);
    } else if (!badge_left.empty()) {
        widgets.badge_label.set_markup(badge_left);
    } else if (!badge_vcs.empty()) {
        widgets.badge_label.set_markup(badge_vcs);
    } else {
        widgets.badge_label.set_markup("");
    }
    widgets.badge_label.set_tooltip_text(badge_tip);
}

}  // namespace ase::explorer::tree_row
