/**
 * @file        source_tree.cpp
 * @brief       Implementation for source_tree.hpp
 * @description WHY IT IS NEEDED AT ALL: a .desktop entry names its program
 *              without a path ("Exec=ase-viewer %F"), so PATH decides, and
 *              there the system prefix wins. Who starts the explorer from the
 *              source tree and has built the viewer beside it would still get
 *              the INSTALLED one, which can be of any age. Measured, exactly
 *              that let a double click run into nothing while the fresh build
 *              lay beside it.
 *
 *              THE NAME IS SEARCHED, NOT FORMED. Deriving `ase-client-viewer`
 *              from `ase-viewer` would be an invented mapping; instead every
 *              client directory under clients/ is listed and its build/bin is
 *              asked for the binary.
 *
 *              The root comes from the OWN address: when it lies under
 *              <root>/clients/<x>/build/bin, <root> is four levels above it.
 *              When this process does not run from a source tree - as an
 *              installed package, say - the condition fails and the .desktop
 *              entry stays in charge. `self_path` is a PARAMETER so that this
 *              decision can be tested: a probe shows both cases, the path of a
 *              source tree that MUST find the build and the path of an
 *              installed program that MUST find nothing. A promise only
 *              visible in operation is none.
 *
 * @module      ase-client-explorer
 * @layer       5
 * @category    render/ui
 * @usecase     usecase:101133 - open a file with
 * @created     2026-12-03
 * @modified    2026-12-03
 * @version     00.00.01.00002 [seed]
 *
 * Copyright (c) Jan Ohlmann. All rights reserved.
 * Licensed to ANTARES SIMULACAO LTDA. Use is governed by LICENSE.md and PJV.md in this repository.
 * SPDX-License-Identifier: LicenseRef-ASE-LIC
 */

#include <explorer/source_tree.hpp>

#include <ase/fileio/directory.hpp>
#include <ase/fileio/path.hpp>
#include <ase/fileio/text_reader.hpp>
#include <ase/utils/fs.hpp>

#include <unistd.h>  // readlink for /proc/self/exe

#include <cstdint>
#include <string>

namespace ase::explorer::source_tree {

std::string own_executable() {
    // /proc/self/exe is the OWN address, not argv[0]: the latter carries what the
    // caller wrote into it, and a start through a .desktop entry gives the bare name.
    char buf[ase::fileio::DIR_PATH_MAX] = {};
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return {};
    buf[n] = '\0';
    return std::string(buf);
}

std::string local_build(const std::string& binary, const std::string& self_path) {
    if (binary.empty()) return {};
    const std::string self = self_path.empty() ? own_executable() : self_path;
    if (self.empty()) return {};

    const std::string bin_dir   = fileio::parent_of(self);             // …/build/bin
    const std::string build_dir = fileio::parent_of(bin_dir);          // …/build
    const std::string client    = fileio::parent_of(build_dir);        // …/clients/<x>
    const std::string clients   = fileio::parent_of(client);           // …/clients
    if (bin_dir.empty() || build_dir.empty() || client.empty() || clients.empty()) return {};

    // The form has to hold, otherwise this is no start from a source tree.
    if (ase::utils::fs::filename_of(bin_dir) != "bin") return {};
    if (ase::utils::fs::filename_of(build_dir) != "build") return {};
    if (ase::utils::fs::filename_of(clients) != "clients") return {};

    ase::fileio::DirEntry entries[64];
    const uint32_t count = ase::fileio::list_dir(
        clients.c_str(), static_cast<uint32_t>(clients.size()), entries, 64u);

    for (uint32_t i = 0; i < count; ++i) {
        if (!entries[i].is_dir) continue;
        std::string cand = fileio::path_join(clients, entries[i].name);
        cand = fileio::path_join(cand, "build");
        cand = fileio::path_join(cand, "bin");
        cand = fileio::path_join(cand, binary);
        if (fileio::file_exists(cand)) return cand;
    }
    return {};
}

}  // namespace ase::explorer::source_tree
