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

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

namespace OpenRCT2
{
    class Object;
    struct RCTObjectEntry;
    enum class ObjectType : uint8_t;
} // namespace OpenRCT2

namespace OpenRCT2::ObjectFactory
{
    [[nodiscard]] std::unique_ptr<Object> CreateObjectFromFile(u8string_view path, bool loadImages);
    [[nodiscard]] std::unique_ptr<Object> CreateObjectFromLegacyFile(const utf8* path, bool loadImages);
    [[nodiscard]] std::unique_ptr<Object> CreateObjectFromLegacyData(
        const RCTObjectEntry* entry, const void* data, size_t dataSize);
    [[nodiscard]] std::unique_ptr<Object> CreateObjectFromZipFile(std::string_view path, bool loadImages);
    [[nodiscard]] std::unique_ptr<Object> CreateObject(ObjectType type);

    [[nodiscard]] std::unique_ptr<Object> CreateObjectFromJsonFile(const std::string& path, bool loadImages);

    /**
     * Object types a sim module adds (PLAN 1.6 M3): the constructor and the JSON "objectType"
     * name for an ObjectType slot the core reserves (ids are saved in park object lists).
     */
    class ModuleObjectTypeRegistry
    {
    public:
        using Constructor = std::unique_ptr<Object> (*)();

        struct Entry
        {
            Constructor create{};
            std::string_view jsonName{};
        };

        // Throws std::logic_error for an out-of-range type or a slot that already has another
        // constructor (registering the same one again, from a second Context, is a no-op).
        void add(ObjectType type, std::string_view jsonName, Constructor create);
        [[nodiscard]] const Entry* find(ObjectType type) const;
        [[nodiscard]] std::optional<ObjectType> findByJsonName(std::string_view jsonName) const;

    private:
        static constexpr size_t kMaxObjectTypes = 256;
        std::array<Entry, kMaxObjectTypes> _entries{};
    };

    // Process-wide, like the ObjectType ids it indexes.
    ModuleObjectTypeRegistry& GetModuleObjectTypeRegistry();
} // namespace OpenRCT2::ObjectFactory
