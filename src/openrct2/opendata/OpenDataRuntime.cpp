/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "OpenDataRuntime.h"

#include "../core/String.hpp"

#include <array>
#include <atomic>
#include <cstdlib>

namespace OpenRCT2::OpenData
{
    static std::string_view GetEnv(const char* name)
    {
        const char* value = std::getenv(name);
        return value == nullptr ? std::string_view{} : std::string_view{ value };
    }

    bool ParseTruthy(std::string_view value)
    {
        constexpr std::array<std::string_view, 4> kTruthy = { "1", "true", "yes", "on" };
        for (auto candidate : kTruthy)
        {
            if (String::iequals(value, candidate))
                return true;
        }
        return false;
    }

    static std::atomic<bool> sForcedNoRCT2Mode{ false };

    bool IsNoRCT2Mode()
    {
        return sForcedNoRCT2Mode.load() || ParseTruthy(GetEnv(kEnvNoRCT2));
    }

    void ForceNoRCT2Mode()
    {
        sForcedNoRCT2Mode.store(true);
    }

    u8string GetUserDataPathOverride()
    {
        return u8string{ GetEnv(kEnvUserDataPath) };
    }
} // namespace OpenRCT2::OpenData
