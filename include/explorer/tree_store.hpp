#pragma once

/**
 * @file        tree_store.hpp
 * @brief       Synchronous, filtered and sorted directory listing for the tree
 * @description Enumerates one directory synchronously, drops excluded entries,
 *              applies the name filter and the VCS filter, sorts directories
 *              first and alphabetically without case, and returns the result as
 *              a Gio::ListStore<Gio::FileInfo>. A synchronous store means
 *              set_expanded() exposes the new child rows at once, so the
 *              recursive expand can descend in a single call.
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

#include <giomm/fileinfo.h>
#include <giomm/liststore.h>
#include <glibmm/refptr.h>

#include <string>

namespace ase::explorer::git { class StatusCache; }

namespace ase::explorer::tree_store {

/**
 * List `path` for the tree. With a non-empty `filter` a file must match it
 * (glob when it carries `*`, `?` or `[`, case-insensitive substring
 * otherwise) and a directory must hold a matching file somewhere below it.
 * With `vcs_filter_active` a file must be dirty in `cache` and a directory
 * must hold dirty content. Every FileInfo carries the "standard::file"
 * attribute so FileInfo::get_full_path() resolves later in bind.
 */
Glib::RefPtr<Gio::ListStore<Gio::FileInfo>> build_sync_dir_store(
    const std::string& path,
    const std::string& filter,
    const ase::explorer::git::StatusCache* cache,
    bool vcs_filter_active);

}  // namespace ase::explorer::tree_store
