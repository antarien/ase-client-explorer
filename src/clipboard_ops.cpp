/**
 * @file        clipboard_ops.cpp
 * @brief       Implementation for clipboard_ops.hpp
 * @description Thin wrapper around ase::adp::gtk::copy_to_clipboard with the
 *              relative-path computation delegated to ase::utils::fs.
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

#include <explorer/clipboard_ops.hpp>

#include <ase/adp/gtk/io.hpp>
#include <ase/utils/fs.hpp>

namespace ase::explorer::clipboard_ops {

void copy_path(ase::adp::gtk::ListView& anchor,
               const std::string& path,
               const std::string& root,
               bool relative)
{
    if (path.empty()) return;
    std::string text = path;
    if (relative && !root.empty()) {
        text = ase::utils::fs::relative_to(path, root);
    }
    ase::adp::gtk::copy_to_clipboard(anchor, text);
}

}  // namespace ase::explorer::clipboard_ops
