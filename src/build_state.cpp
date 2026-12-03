/**
 * @file        build_state.cpp
 * @brief       Implementation for build_state.hpp
 * @description Recognises the version folder of a published build by its place
 *              (builds/<product>/<platform>/v<digit>...) and its BUILD.json,
 *              then reads the two verdicts the publish script writes there.
 *              The test is the one scripts/publish_build.sh uses to keep the
 *              newest green build: the top-level line `  "green": true,` and
 *              the line `  "acceptance": {"green": true`, both read from the
 *              file at every bind, so a republished build shows its new state
 *              on the next repaint.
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

#include <explorer/build_state.hpp>

#include <ase/fileio/text_reader.hpp>
#include <ase/utils/fs.hpp>

#include <cctype>

namespace ase::explorer::build_state {

namespace {

// PANEL_GREEN and PANEL_RED of the explorer palette, the colours git_status.cpp
// gives an added and a deleted entry.
constexpr const char* GREEN_COLOUR = "#4A8C6A";
constexpr const char* RED_COLOUR   = "#A84A4A";

// The two lines publish_build.sh writes into BUILD.json for a green verdict,
// each preceded by the line break of the line before it.
constexpr const char* CTEST_GREEN_LINE      = "\n  \"green\": true,\n";
constexpr const char* ACCEPTANCE_GREEN_LINE = "\n  \"acceptance\": {\"green\": true";

constexpr const char* BUILDS_FOLDER = "builds";
constexpr const char* BUILD_RECORD  = "BUILD.json";

// A version folder is named v followed by a digit (v00.113.34.05684).
bool is_version_name(const std::string& name) {
    return name.size() > 1 && name[0] == 'v'
        && std::isdigit(static_cast<unsigned char>(name[1])) != 0;
}

}  // namespace

const char* version_folder_colour(const std::string& full_path) {
    namespace fs = ase::utils::fs;
    if (!is_version_name(fs::filename_of(full_path))) return nullptr;

    const std::string platform_dir = fs::parent_of(full_path);
    const std::string product_dir  = fs::parent_of(platform_dir);
    const std::string builds_dir   = fs::parent_of(product_dir);
    if (fs::filename_of(builds_dir) != BUILDS_FOLDER) return nullptr;

    const std::string record = (fs::Path(full_path) / BUILD_RECORD).str();
    if (!ase::fileio::file_exists(record)) return nullptr;

    const std::string text = ase::fileio::read_text(record);
    const bool ctest_green      = text.find(CTEST_GREEN_LINE) != std::string::npos;
    const bool acceptance_green = text.find(ACCEPTANCE_GREEN_LINE) != std::string::npos;
    return (ctest_green && acceptance_green) ? GREEN_COLOUR : RED_COLOUR;
}

}  // namespace ase::explorer::build_state
