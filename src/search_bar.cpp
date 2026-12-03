/**
 * @file        search_bar.cpp
 * @brief       Implementation for search_bar.hpp
 * @description Entry starts hidden with the "Filter files..." placeholder.
 *              toggle() focuses the entry when it opens and clears it when
 *              it closes.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui/widget
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-13
 * @modified    2026-12-03
 * @version     00.00.04.00004 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/search_bar.hpp>

namespace ase::explorer {

SearchBar::SearchBar() : m_entry(ase::adp::gtk::SearchEntry::create()) {
    m_entry.set_placeholder_text("Filter files...");
    m_entry.set_visible(false);
}

void SearchBar::toggle(bool visible) {
    m_visible = visible;
    m_entry.set_visible(visible);
    if (visible) {
        m_entry.grab_focus();
    } else {
        m_entry.set_text("");
    }
}

}  // namespace ase::explorer
