/**
 * @file        exclude.cpp
 * @brief       Implementation for exclude.hpp
 * @description Exact-match set for the well-known filenames plus a prefix check
 *              for cmake-build-* variants. Set lookup is O(log n) which is
 *              dwarfed by filesystem-stat cost on the calling side.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-13
 * @modified    2026-12-03
 * @version     00.00.04.00004 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/exclude.hpp>

#include <ase/containers/ordered.hpp>

namespace ase::explorer::exclude {

namespace {

const ase::containers::Set<std::string>& excluded_names() {
    static const ase::containers::Set<std::string> names = {
        "build", "cmake-build-debug", "cmake-build-release", ".cache",
        "node_modules", ".git", ".idea", ".vscode", "__pycache__",
        ".DS_Store", "dist", ".tsbuildinfo",
    };
    return names;
}

}  // namespace

bool should_exclude(const std::string& name) {
    if (excluded_names().count(name) > 0) return true;
    if (name.size() > 12 && name.substr(0, 12) == "cmake-build-") return true;
    return false;
}

}  // namespace ase::explorer::exclude
