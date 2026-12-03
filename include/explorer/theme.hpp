#pragma once

/**
 * @file        theme.hpp
 * @brief       Dark-mode CSS generation for the explorer window
 * @description Builds the CSS that styles the window, header bar, list view,
 *              popovers, buttons and entries. Colours come from the generated
 *              ase::colors SSOT (sha-web-styles/src/colors.ts) so the desktop
 *              theme matches the web console 1:1. The CSS is installed for the
 *              default display at application startup.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-13
 * @modified    2026-12-03
 * @version     00.00.03.00003 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <string>

namespace ase::explorer::theme {

/** Builds the full CSS stylesheet for the explorer's dark theme. */
std::string generate_css();

}  // namespace ase::explorer::theme
