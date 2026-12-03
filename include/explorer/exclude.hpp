#pragma once

/**
 * @file        exclude.hpp
 * @brief       Directory-entry exclusion rules for the tree view
 * @description Centralised list of filenames and prefix patterns that the tree
 *              view must hide: build directories, editor caches, VCS metadata,
 *              and OS junk files. The filter predicate is used by the adapter's
 *              FilterListModel around every DirectoryList in the tree.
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

namespace ase::explorer::exclude {

/** Returns true if a directory entry with this basename should be hidden. */
bool should_exclude(const std::string& name);

}  // namespace ase::explorer::exclude
