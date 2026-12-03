/**
 * @file        main.cpp
 * @brief       ASE Project Explorer - entry point and lifecycle hooks
 * @description Pure orchestrator: creates the ase::adp::gtk::Application, installs
 *              the dark Adwaita color scheme and CSS once at startup, and
 *              hands every activate/open event to a freshly-created
 *              ExplorerWindow. No UI logic, no feature code, no file system
 *              work lives in this file - everything is delegated to the
 *              feature modules under include/explorer and src/.
 *
 * Start modes:
 *   ase-explorer /path/to/project/  : opens the given directory as root
 *   ase-explorer                    : opens the ASE SSOT root
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-12
 * @modified    2026-12-03
 * @version     00.00.11.00011 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/theme.hpp>
#include <explorer/types.hpp>
#include <explorer/window.hpp>

#include <ase/adp/adw/adw.hpp>
#include <ase/adp/gtk/application.hpp>
#include <ase/adp/gtk/style.hpp>
#include <ase/containers/vector.hpp>
#include <ase/fileio/path.hpp>
#include <ase/log/log_lifecycle.hpp>
#include <ase/utils/fs.hpp>

#include <glib.h>

#include <memory>
#include <string>
#include <utility>

namespace {

/// Append the fixed tail "ase/explorer/explorer.log" to a config root.
///
/// THE SAME FORM AS THE SETTINGS STORE, on purpose: explorer_settings.cpp puts its file
/// under the same head, and two different places for the files of ONE tool would be one
/// more place for everyone who looks for them. A relative path is no use here -
/// init_server_standalone resolves it against the PROJECT ROOT, and the installed build of
/// this client runs outside every project tree.
std::string log_path_under(const std::string& config_root) {
    std::string out = ase::fileio::path_join(config_root, "ase");
    out = ase::fileio::path_join(out, "explorer");
    return ase::fileio::path_join(out, "explorer.log");
}

std::string resolve_log_path() {
    if (const char* xdg = g_getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        return log_path_under(xdg);
    }
    if (const char* home = g_getenv("HOME"); home && *home) {
        return log_path_under(ase::fileio::path_join(home, ".config"));
    }
    return log_path_under(".config");
}

std::unique_ptr<ase::explorer::ExplorerWindow> make_window(ase::adp::gtk::Application& app) {
    auto window = ase::adp::gtk::ApplicationWindow::create(app);
    auto explorer_window = std::make_unique<ase::explorer::ExplorerWindow>(std::move(window));
    explorer_window->build_ui();
    return explorer_window;
}

std::string resolve_initial_path(const ase::containers::Vector<std::string>& paths) {
    if (paths.empty()) return std::string(ase::explorer::DEFAULT_ROOT);
    const auto& first = paths.front();
    return ase::utils::fs::is_directory(first) ? first : ase::utils::fs::parent_of(first);
}

}  // namespace

int main(int argc, char* argv[]) {
    // THE ERROR CHANNEL STANDS BEFORE EVERYTHING ELSE
    // Every line this client reports needs a logger that exists; before it the
    // null-logger gate swallows the line silently. The start therefore belongs to the
    // first statement of main and not into on_startup, because this body runs before it.
    //
    // "EXP" is the mark in the [ASE] [<label>] head, the same place where the tiers carry
    // WORLD or ENGINE. The file comes in addition to the console, not instead of it: who
    // starts the tool from a terminal sees the line at once, and who starts it through its
    // .desktop entry finds it afterwards.
    ase::log::init_server_standalone("ase-explorer", "EXP", resolve_log_path());

    // MAKE THE XDG-DESKTOP-PORTAL-GTK BACKEND ELIGIBLE ON HYPRLAND
    // The gtk portal's .portal file declares `UseIn=gnome`, so on a pure
    // Hyprland session it is filtered out and GtkFileDialog has NO
    // FileChooser portal provider. It then falls back to GTK4's internal
    // GtkPathBar-based file chooser which has a known box-finalisation
    // bug that fires `gtk_box_remove: GTK_IS_BOX (box) failed` cascades
    // when the picker tears down — and no folder picker ever appears.
    //
    // Claiming GNOME compatibility makes the backend eligibility check
    // pass, so the portal launches xdg-desktop-portal-gtk on demand and
    // serves the file chooser request out of process. The Hyprland
    // backend stays primary for everything else (screencasts, etc.) via
    // ~/.config/xdg-desktop-portal/portals.conf.
    if (const char* current = g_getenv("XDG_CURRENT_DESKTOP");
        !current || !g_strstr_len(current, -1, "GNOME"))
    {
        const std::string composed = current && *current
            ? std::string(current) + ":GNOME"
            : std::string("GNOME");
        g_setenv("XDG_CURRENT_DESKTOP", composed.c_str(), TRUE);
    }

    auto app = ase::adp::gtk::Application::create(
        "com.antarien.ase.explorer",
        ase::adp::gtk::Application::Flags::HandlesOpen);

    // Shared slot holding the currently-presented window so the app keeps it
    // alive for its whole lifetime.
    auto current_window = std::make_shared<std::unique_ptr<ase::explorer::ExplorerWindow>>();

    app.on_startup([]() {
        ase::adp::adw::style_manager::init();
        ase::adp::adw::style_manager::set_color_scheme(ase::adp::adw::ColorScheme::ForceDark);

        auto css = ase::adp::gtk::CssProvider::create();
        css.load_from_data(ase::explorer::theme::generate_css());
        css.install_for_default_display();
    });

    app.on_activate([&app, current_window]() {
        auto win = make_window(app);
        // Use the persisted ExplorerSettings.default_root() instead of the
        // hardcoded fallback constant so the user-configurable root from
        // ~/.config/ase/explorer/settings.json takes effect on launch.
        win->load_default_root();
        win->present();
        *current_window = std::move(win);
    });

    app.on_open([&app, current_window](const ase::containers::Vector<std::string>& paths) {
        auto win = make_window(app);
        win->load_root(resolve_initial_path(paths));
        win->present();
        *current_window = std::move(win);
    });

    const int rc = app.run(argc, argv);

    // Die Senken werden ausdruecklich geschlossen, damit die letzte Zeile die Datei
    // erreicht: eine gepufferte Meldung aus dem Abbau waere sonst genau die, die fehlt.
    ase::log::shutdown();
    return rc;
}
