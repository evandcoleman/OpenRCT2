/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdlib>

namespace OpenRCT2::ZooTest
{
    // This machine in open mode (ZOO_NO_RCT2) for one scope. OpenData::IsNoRCT2Mode reads the variable on every
    // call, so setting it is enough, and unsetting it leaves no trace. Not for tests that run with it set already.
    class ScopedOpenMode
    {
    public:
        ScopedOpenMode()
        {
            setenv("ZOO_NO_RCT2", "1", 1);
        }
        ~ScopedOpenMode()
        {
            unsetenv("ZOO_NO_RCT2");
        }
        ScopedOpenMode(const ScopedOpenMode&) = delete;
        ScopedOpenMode& operator=(const ScopedOpenMode&) = delete;
    };
} // namespace OpenRCT2::ZooTest
