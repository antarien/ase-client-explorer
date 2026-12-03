#pragma once

/**
 * @file        extension_scan.hpp
 * @brief       Recursive file-extension census for a given root
 * @description Walks a directory tree and counts how many files exist per
 *              extension. Honours explorer::exclude::should_exclude so the
 *              result matches what the user sees in the tree view (no .git,
 *              no node_modules, no editor caches). Used by the Associations
 *              settings tab to offer "extensions actually present in this
 *              project" instead of forcing the user to type them by hand.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    persistence
 * @usecase     usecase:101130 - map an extension
 * @created     2026-04-14
 * @modified    2026-12-03
 * @version     00.00.04.00004 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <ase/containers/vector.hpp>

#include <string>

namespace ase::explorer::extension_scan {

struct ExtensionCount {
    std::string extension;  ///< lowercase, no leading dot
    int         count = 0;
};

/**
 * Recursively scan root and return a list of unique file extensions sorted
 * by file count descending, then alphabetically. Files without an extension
 * and entries matching exclude::should_exclude are skipped. Hidden dotfiles
 * (whose basename starts with '.') are also skipped: their name carries no
 * extension a user would map to an application.
 */
ase::containers::Vector<ExtensionCount> scan(const std::string& root);

}  // namespace ase::explorer::extension_scan
