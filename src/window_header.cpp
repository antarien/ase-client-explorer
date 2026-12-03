/**
 * @file        window_header.cpp
 * @brief       ExplorerWindow header bar and the search and filter handlers
 * @description build_header() lays out the header bar: the title label, the
 *              search entry in the centre slot and the glyph buttons for
 *              settings, refresh, search, the VCS filter, expand and copy.
 *              The handlers the buttons and the type-ahead controller reach
 *              stand here as well: search toggle, escape, filter text, VCS
 *              filter toggle and type-ahead.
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

#include <explorer/window.hpp>

#include <explorer/icons.hpp>
#include <explorer/settings_dialog.hpp>

#include "colors.hpp"
#include "ui_icons.hpp"

#include <ase/adp/gtk/io.hpp>
#include <ase/adp/gtk/widget.hpp>

#include <gdk/gdk.h>
#include <glib.h>
#include <gtk/gtk.h>

#include <cstdint>
#include <string>

namespace ase::explorer {

void ExplorerWindow::build_header() {
    auto header = ase::adp::gtk::HeaderBar::create();
    header.set_show_title_buttons(false);

    auto title_label = ase::adp::gtk::Label::create("ASE Explorer");
    title_label.add_css_class("title");
    header.pack_start(title_label);
    m_title_label_native = title_label.native_widget()
        ? title_label.native_widget()->gobj() : nullptr;

    // Search entry sits in the center title slot. Initially invisible
    // (handled by SearchBar). When the user toggles search on, the title
    // label hides and the search entry expands to fill the entire header
    // width — see handle_search_toggle().
    header.set_title_widget(m_search_bar.entry());
    m_search_bar.entry().set_hexpand(true);

    // Header-bar glyph buttons. Every glyph traces back to the SSOT
    // (icon-definitions.ts → ui_icons.hpp). gnome-icon-theme symbolic
    // names are FORBIDDEN in this client per INST_ASE_ICO_SYS.md.
    constexpr uint32_t header_glyph_color = ase::colors::TEXT_LIGHT & 0xFFFFFF;
    auto set_glyph = [](ase::adp::gtk::Button& b, char32_t g) {
        GtkWidget* lbl = ase::explorer::icons::make_glyph_label(
            g, header_glyph_color, ase::explorer::icons::ICON_FONT_SIZE);
        gtk_button_set_child(GTK_BUTTON(b.native()->gobj()), lbl);
    };

    auto btn_settings = ase::adp::gtk::Button::create();
    set_glyph(btn_settings, ase::ui_icons::ICON_SETTINGS);
    btn_settings.set_tooltip_text("Settings (Ctrl+,)");
    btn_settings.on_clicked([this]() { settings_dialog::show(m_window, m_file_associations, m_settings, m_root_path,
                              handle_settings_closed, this); });
    header.pack_end(btn_settings);

    auto btn_refresh = ase::adp::gtk::Button::create();
    set_glyph(btn_refresh, ase::ui_icons::ICON_REFRESH);
    btn_refresh.set_tooltip_text("Refresh (F5)");
    btn_refresh.on_clicked([this]() { refresh(); });
    header.pack_end(btn_refresh);

    auto btn_search = ase::adp::gtk::Button::create();
    set_glyph(btn_search, ase::ui_icons::ICON_SEARCH);
    btn_search.set_tooltip_text("Search (Ctrl+F)");
    btn_search.on_clicked([this]() { handle_search_toggle(); });
    header.pack_end(btn_search);

    auto btn_git = ase::adp::gtk::Button::create();
    set_glyph(btn_git, ase::ui_icons::ICON_BRANCH);
    btn_git.set_tooltip_text("VCS-Filter: nur geänderte Dateien zeigen");
    btn_git.on_clicked([this]() { handle_vcs_filter_toggle(); });
    header.pack_end(btn_git);
    m_btn_git_native = btn_git.native_widget()
        ? btn_git.native_widget()->gobj() : nullptr;

    auto btn_expand = ase::adp::gtk::Button::create();
    set_glyph(btn_expand, ase::ui_icons::ICON_CARET_DOWN);
    btn_expand.set_tooltip_text("Expand / collapse selected item");
    btn_expand.on_clicked([this]() {
        m_tree_view.toggle_recursive_expand_selected();
    });
    header.pack_end(btn_expand);

    auto btn_copy = ase::adp::gtk::Button::create();
    set_glyph(btn_copy, ase::ui_icons::ICON_COPY);
    btn_copy.set_tooltip_text("Copy current path");
    btn_copy.on_clicked([this]() {
        if (!m_root_path.empty()) {
            ase::adp::gtk::copy_to_clipboard(m_tree_view.list_view(), m_root_path);
        }
    });
    header.pack_end(btn_copy);

    m_window.set_titlebar(header);
}

void ExplorerWindow::handle_search_toggle() {
    const bool show = !m_search_bar.is_visible();
    m_search_bar.toggle(show);
    // Hide the "ASE Explorer" title label when search is active so the
    // entry fills the header bar end-to-end (between pack_start = empty
    // and pack_end = button cluster). Restore it when search closes.
    if (m_title_label_native) {
        gtk_widget_set_visible(m_title_label_native, !show);
    }
}

void ExplorerWindow::handle_escape_close_search() {
    m_search_bar.toggle(false);
    // Restore the title label that handle_search_toggle hid.
    if (m_title_label_native) {
        gtk_widget_set_visible(m_title_label_native, TRUE);
    }
}

void ExplorerWindow::handle_filter_changed(const std::string& text) {
    // Forward the filter string to the tree view, which re-populates with
    // a name-substring match applied to files. Directories always remain
    // visible so the user can keep navigating into them.
    m_tree_view.set_filter(text);
}

void ExplorerWindow::handle_vcs_filter_toggle() {
    m_vcs_filter_active = !m_vcs_filter_active;
    m_tree_view.set_vcs_filter_active(m_vcs_filter_active);

    // Visual toggled-look: add / remove the "toggled" CSS class so the
    // theme renders the button with the SURFACE_5_SELECT background.
    if (m_btn_git_native != nullptr) {
        if (m_vcs_filter_active) {
            gtk_widget_add_css_class(m_btn_git_native, "toggled");
        } else {
            gtk_widget_remove_css_class(m_btn_git_native, "toggled");
        }
    }

    // When activating filter mode, force a fresh scan so the cache is
    // current — without this, switching on right after a filesystem
    // change would prune away rows that are actually dirty.
    if (m_vcs_filter_active && !m_root_path.empty()) {
        m_scan_pool.schedule_full_rescan(m_root_path);
    }
}

bool ExplorerWindow::handle_type_ahead(unsigned keyval, unsigned state) {
    // Already in search mode → let the entry handle the key normally.
    if (m_search_bar.is_visible()) return false;

    // Skip when any modifier is held so Ctrl+F, Ctrl+C, F5, Alt+… still
    // route to their own handlers / shortcuts.
    constexpr unsigned MODIFIERS =
        static_cast<unsigned>(GDK_CONTROL_MASK) |
        static_cast<unsigned>(GDK_ALT_MASK) |
        static_cast<unsigned>(GDK_SUPER_MASK) |
        static_cast<unsigned>(GDK_META_MASK);
    if (state & MODIFIERS) return false;

    // Convert the GDK keyval to a Unicode codepoint. Non-printable keys
    // (arrows, Enter, Tab, F-keys, Escape …) return 0 or a control char.
    const gunichar uc = gdk_keyval_to_unicode(keyval);
    if (uc == 0 || g_unichar_iscntrl(uc)) return false;

    // Open the search bar (this also hides the title label via
    // handle_search_toggle's wiring).
    handle_search_toggle();

    // Seed the entry with the typed character.
    char utf8[8] = {0};
    const int len = g_unichar_to_utf8(uc, utf8);
    utf8[len] = '\0';
    m_search_bar.entry().set_text(utf8);

    // GtkEditable::set_text leaves the cursor at its previous position
    // (0 for a freshly-shown entry), so subsequent keystrokes would
    // insert BEFORE the seeded character (typing c, p, p would show
    // "ppc" instead of "cpp"). Move the cursor to the end explicitly.
    gtk_editable_set_position(
        GTK_EDITABLE(m_search_bar.entry().native()->gobj()), -1);

    return true;
}

}  // namespace ase::explorer
