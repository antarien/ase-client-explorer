#pragma once

/**
 * @file        breadcrumb.hpp
 * @brief       Path segment bar with clickable ancestors and smart truncation
 * @description Renders the current root path as a sequence of flat buttons.
 *              When the segment count exceeds set_max_segments(), middle
 *              segments collapse into clickable ellipsis (…) buttons. Click
 *              an ellipsis to slide the visible window towards the hidden
 *              range — the bar reshapes itself to keep the total cell count
 *              at exactly `max_segments`, swapping new ellipses in on the
 *              opposite side as needed.
 *
 *              Default max is 5; the explorer pulls a user-configured value
 *              from ExplorerSettings on startup and re-applies it whenever
 *              the user changes the setting in the preferences dialog.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui/widget
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-13
 * @modified    2026-12-03
 * @version     00.00.10.00010 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <ase/adp/gtk/widget.hpp>
#include <ase/containers/vector.hpp>

#include <sigc++/slot.h>

#include <string>
#include <utility>

namespace ase::explorer {

class Breadcrumb {
public:
    struct Segment {
        std::string label;
        std::string target_path;
    };

    Breadcrumb();

    /** Widget that must be packed into a vertical Box above the tree view. */
    ase::adp::gtk::Box& widget() noexcept { return m_box; }

    /** Install the segment click handler: void(const std::string& path). */
    template <typename Callback>
    void on_segment_clicked(Callback&& callback) {
        m_on_segment_clicked = sigc::slot<void(const std::string&)>(
            [cb = std::forward<Callback>(callback)](const std::string& path) { cb(path); });
    }

    /** Configure the max number of cells (segments + ellipses) in the bar. */
    void set_max_segments(int n);
    int  max_segments() const noexcept { return m_max_segments; }

    /**
     * Set the absolute path under which the breadcrumb starts emitting
     * segments. Anything above this anchor is hidden so the first visible
     * segment is the project root's basename. Window calls this from
     * load_root() with the parent of the current root.
     */
    void set_base(const std::string& absolute_base);

    /** Rebuild the bar for a new absolute path. Resets the focus offset. */
    void update(const std::string& absolute_path);

    /**
     * True if `path` is a strict ancestor of the breadcrumb's current
     * deeper path (path/something is a prefix of m_current_path).
     */
    bool is_ancestor_of_current(const std::string& path) const;

    /**
     * Shift the visible truncation window so that the segment whose
     * target_path equals `path` is inside the middle visible range.
     * Does NOT change m_current_path. No-op if path is not part of
     * the current breadcrumb segments.
     */
    void shift_focus_to(const std::string& path);

private:
    void render();
    ase::containers::Vector<Segment> current_segments() const;

    ase::adp::gtk::Box m_box;
    sigc::slot<void(const std::string&)> m_on_segment_clicked;

    std::string m_current_path;
    std::string m_base = "/mnt/code/SRC/GITHUB";  // initial fallback
    int         m_max_segments = 5;
    int         m_focus_offset = 0;  // shifts the visible middle window
};

}  // namespace ase::explorer
