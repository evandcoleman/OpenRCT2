/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/LegacyImport.h"
#include "../core/StringTypes.h"
#include "RideTypes.h"

#include <memory>
#include <vector>

struct TrackDesignFileRef
{
    u8string name;
    u8string path;
};

namespace OpenRCT2
{
    struct IPlatformEnvironment;
}

struct ITrackDesignRepository
{
    virtual ~ITrackDesignRepository() = default;

    [[nodiscard]] virtual size_t GetCount() const = 0;
    [[nodiscard]] virtual size_t GetCountForObjectEntry(ride_type_t rideType, const std::string& entry) const = 0;
    [[nodiscard]] virtual std::vector<TrackDesignFileRef>
        GetItemsForObjectEntry(ride_type_t rideType, const std::string& entry) const = 0;

    virtual void Scan(int32_t language) = 0;
    virtual bool Delete(const std::string& path) = 0;
    virtual std::string Rename(const std::string& path, const std::string& newName) = 0;
    virtual std::string Install(const std::string& path, const std::string& name) = 0;
};

// Legacy import off: no .td4 or .td6 designs (D-1811).
[[nodiscard]] std::unique_ptr<ITrackDesignRepository> CreateTrackDesignRepository(
    OpenRCT2::IPlatformEnvironment& env, OpenRCT2::LegacyImport legacyImport);
[[nodiscard]] std::string GetNameFromTrackPath(const std::string& path);

void TrackRepositoryScan();
bool TrackRepositoryDelete(const u8string& path);
bool TrackRepositoryRename(const u8string& path, const u8string& newName);
bool TrackRepositoryInstall(const u8string& srcPath, const u8string& name);
