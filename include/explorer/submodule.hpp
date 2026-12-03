/**
 * @file        submodule.hpp
 * @brief       Submodule detection and VERSION metadata parsing
 * @description Parses a repository's .gitmodules file to enumerate submodule
 *              paths, and parses the repository root VERSION file (the SSOT
 *              per WORK_ASE_VERSION_CATALOG.md) to resolve layer/status/version
 *              per submodule. The tree view uses this metadata to render
 *              status badges. Submodule-local VERSION files are written from
 *              the root by `ase version sync` and are NOT read: the explorer
 *              reads the root alone, so it shows the authoritative state even
 *              when a submodule file lags behind.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101129 - choose a folder
 * @created     2026-04-13
 * @modified    2026-12-03
 * @version     00.00.05.00005 [core]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#pragma once

#include <ase/containers/hash_map.hpp>
#include <ase/containers/ordered.hpp>

#include <cstdint>
#include <string>

namespace ase::explorer::submodule {

/** Metadata resolved from the root /VERSION SSOT (all fields optional). */
struct SubmoduleInfo {
    int layer = -1;           ///< L0..L5, or -1 if no entry in root /VERSION
    std::string status;       ///< seed, poc, init, core, feat, refine, alpha, beta, stable
    std::string version;      ///< e.g. "00.05.23.00273"
};

/**
 * Parse `<root_path>/VERSION` once and resolve each submodule in
 * `submodule_paths` to its SubmoduleInfo. The result maps absolute submodule
 * directory paths to the data extracted from the root VERSION sections. The
 * section key per submodule is derived from the basename: dashes are
 * replaced with underscores and the whole thing is uppercased
 * (e.g. `ase-pl-sky` → `ASE_PL_SKY`, `aow-client-web` → `AOW_CLIENT_WEB`).
 * Submodules without an entry are simply omitted.
 */
ase::containers::HashMap<std::string, SubmoduleInfo> parse_root_version(
    const std::string& root_path,
    const ase::containers::Set<std::string>& submodule_paths);

/** Enumerate submodule absolute paths by reading root_path/.gitmodules. */
ase::containers::Set<std::string> parse_gitmodules(const std::string& root_path);

/** Map a status string to its 0xAARRGGBB badge colour. */
uint32_t status_color(const std::string& status);

}  // namespace ase::explorer::submodule
