#pragma once

/**
 * @file        source_tree.hpp
 * @brief       Finds a program in a build of the source tree the explorer runs from
 * @description A .desktop entry names its program without a path
 *              ("Exec=ase-viewer %F"), so PATH decides and the system prefix
 *              wins. When the explorer itself runs from a source tree, the
 *              program built under clients/ of that tree is the one to start.
 *              local_build answers where that build lies, or nothing when the
 *              explorer does not run from a source tree.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101133 - open a file with
 * @created     2026-12-03
 * @modified    2026-12-03
 * @version     00.00.01.00001 [seed]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <string>

namespace ase::explorer::source_tree {

/** The executable this process runs from (/proc/self/exe), or an empty string. */
std::string own_executable();

/**
 * Find `binary` under <root>/clients/<x>/build/bin, where <root> is four levels
 * above `self_path` (the own executable when empty) and only when `self_path`
 * itself has the form <root>/clients/<x>/build/bin/<name>. Empty when the form
 * does not hold or no client build carries the binary.
 */
std::string local_build(const std::string& binary, const std::string& self_path);

}  // namespace ase::explorer::source_tree
