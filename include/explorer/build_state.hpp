#pragma once

/**
 * @file        build_state.hpp
 * @brief       Test state of a published build, read from its BUILD.json
 * @description scripts/publish_build.sh writes every published build into
 *              builds/<product>/<platform>/<version>/ with a BUILD.json that
 *              carries the verdict of the ctest run ("green") and of the
 *              acceptance ("acceptance": {"green": ...}). The tree colours the
 *              NAME of such a version folder, and only that name: green when
 *              both verdicts are green, red otherwise. Every other row, the
 *              files and folders inside the version folder included, keeps
 *              its own colour.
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

#include <string>

namespace ase::explorer::build_state {

/**
 * Pango colour for the name of the folder at `full_path`: "#4A8C6A"
 * (PANEL_GREEN) when it is the version folder of a published build whose
 * BUILD.json says green for the ctest run and for the acceptance, "#A84A4A"
 * (PANEL_RED) when it is such a folder and either verdict is not green,
 * nullptr when it is no version folder of a published build. A version
 * folder is a directory named v<digit>... whose grandparent's parent is
 * named "builds" and which holds a BUILD.json.
 */
const char* version_folder_colour(const std::string& full_path);

}  // namespace ase::explorer::build_state
