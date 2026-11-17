/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/StringTypes.h"

#include <string_view>

/**
 * Zoo fork runtime switches. Everything here is read from the environment so the
 * bypasses stay isolated from upstream config and command-line plumbing.
 *
 *  ZOO_NO_RCT2=1           Run without RollerCoaster Tycoon 2 data: skip the RCT2 path
 *                          prompt, use a blank stub g1 sprite table, and force
 *                          no-graphics when headless.
 *  ZOO_USER_DATA_PATH=dir  User data/config/cache directory, used when no
 *                          --user-data-path was given (subcommands ignore that flag).
 */
namespace OpenRCT2::OpenData
{
    constexpr const char* kEnvNoRCT2 = "ZOO_NO_RCT2";
    constexpr const char* kEnvUserDataPath = "ZOO_USER_DATA_PATH";

    bool ParseTruthy(std::string_view value);

    // ZOO_NO_RCT2 is set, or ForceNoRCT2Mode was called.
    bool IsNoRCT2Mode();

    // Run without RCT2 data for the rest of the process, as ZOO_NO_RCT2 does. The context calls it when legacy import
    // is off and no RCT2 data path was given (D-1811).
    void ForceNoRCT2Mode();

    u8string GetUserDataPathOverride();
} // namespace OpenRCT2::OpenData
