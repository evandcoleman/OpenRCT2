/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "AnimalObject.h"

#include "../../Context.h"
#include "../../core/Json.hpp"
#include "../../drawing/Drawing.h"
#include "../../interface/ScreenCoords.hpp"
#include "../../localisation/Language.h"
#include "../enclosure/TrackClearance.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace OpenRCT2::Zoo
{
    namespace
    {
        constexpr std::array<const char*, static_cast<size_t>(AnimalAnimation::count)> kAnimationNames = {
            "walk", "idle", "eat", "swim", "fly",
        };

        constexpr int32_t kMaxAppeal = 100;
        constexpr int64_t kMaxSpacePerAnimal = 64;       // tiles
        constexpr int64_t kMaxEnrichmentWanted = 16;     // items
        constexpr int64_t kMaxFeedCostPerRation = 10000; // £1,000 a ration
        constexpr uint64_t kMaxDungImage = 0xFFFF;       // a sanity bound; the image table check follows

        void LogError(IReadObjectContext* context, const std::string& message)
        {
            context->LogError(ObjectError::invalidProperty, message.c_str());
        }

        // The member `name` of `object`, or nullptr when `object` is not an object or lacks it.
        // Never use const operator[] on loaded JSON: a missing key is an assert / UB in nlohmann.
        const json_t* FindMember(const json_t& object, const char* name)
        {
            if (!object.is_object())
                return nullptr;
            const auto it = object.find(name);
            return it == object.end() ? nullptr : &*it;
        }

        // Reads an integer property that must be present and within [min, max].
        template<typename T>
        T ReadRequired(IReadObjectContext* context, const json_t& properties, const char* name, int64_t min, int64_t max)
        {
            const auto it = properties.find(name);
            if (it == properties.end() || !it->is_number_integer())
            {
                LogError(context, std::string("Animal property '") + name + "' is missing or not an integer.");
                return T{};
            }
            const auto value = it->get<int64_t>();
            if (value < min || value > max)
            {
                LogError(context, std::string("Animal property '") + name + "' is out of range.");
                return T{};
            }
            return static_cast<T>(value);
        }

        constexpr double kMaxGaitTilesPerSecond = 3.0;
        constexpr double kMaxWalkStride = 64.0; // world units a cycle: two tiles

        // A gait in tiles a game-second, (0, 3], as Q16 world units a tick (32 units a tile, 40 ticks a second).
        uint32_t ReadGait(IReadObjectContext* context, const json_t& gaits, const char* name)
        {
            const auto* member = FindMember(gaits, name);
            const auto value = member != nullptr && member->is_number() ? member->get<double>() : 0.0;
            if (!std::isfinite(value) || value <= 0.0 || value > kMaxGaitTilesPerSecond)
            {
                LogError(context, std::string("Animal gait '") + name + "' must be a number above 0 and at most 3.");
                return 0;
            }
            return static_cast<uint32_t>(std::max<long>(1, std::lround(value * 32.0 / 40.0 * 65536.0)));
        }

        // An optional gait (M21: swim, fly): absent is 0, "cannot"; present, it is as valid as any other.
        uint32_t ReadOptionalGait(IReadObjectContext* context, const json_t& gaits, const char* name)
        {
            return FindMember(gaits, name) == nullptr ? 0 : ReadGait(context, gaits, name);
        }

        // `properties.gaits` (D-2701): required, every gait valid.
        AnimalGaits ReadGaits(IReadObjectContext* context, const json_t& properties)
        {
            const auto* gaits = FindMember(properties, "gaits");
            if (gaits == nullptr || !gaits->is_object())
            {
                LogError(context, "Animal property 'gaits' is missing or not an object.");
                return {};
            }
            return { ReadGait(context, *gaits, "amble"), ReadGait(context, *gaits, "walk"), ReadGait(context, *gaits, "run"),
                     ReadOptionalGait(context, *gaits, "swim"), ReadOptionalGait(context, *gaits, "fly") };
        }

        // `properties.walkStride` (D-2702): world units a walk cycle, (0, 64]; the default (with a warning) when absent.
        uint32_t ReadWalkStride(IReadObjectContext* context, const json_t& properties)
        {
            const auto* member = FindMember(properties, "walkStride");
            if (member == nullptr)
            {
                context->LogWarning(ObjectError::invalidProperty, "Animal has no 'walkStride'; using 4 units a cycle.");
                return kDefaultWalkStride;
            }
            const auto value = member->is_number() ? member->get<double>() : 0.0;
            if (!std::isfinite(value) || value <= 0.0 || value > kMaxWalkStride)
            {
                LogError(context, "Animal 'walkStride' must be a number above 0 and at most 64.");
                return kDefaultWalkStride;
            }
            return static_cast<uint32_t>(std::max<long>(1, std::lround(value * 65536.0)));
        }

        // `properties.standingHeight` (D-2805): world z an adult stands, 1-255; 32 when absent.
        int32_t ReadStandingHeight(IReadObjectContext* context, const json_t& properties)
        {
            constexpr int32_t kMaxStandingHeight = 255;
            const auto* member = FindMember(properties, "standingHeight");
            if (member == nullptr)
                return kDefaultStandingHeight;
            const auto value = member->is_number_integer() ? member->get<int64_t>() : 0;
            if (value < 1 || value > kMaxStandingHeight)
            {
                LogError(context, "Animal 'standingHeight' must be a whole number from 1 to 255.");
                return kDefaultStandingHeight;
            }
            return static_cast<int32_t>(value);
        }

        void LogSectionWarning(IReadObjectContext* context, const char* section, const std::string& message)
        {
            context->LogWarning(ObjectError::invalidProperty, (std::string("Animal ") + section + ": " + message).c_str());
        }

        void LogHabitatWarning(IReadObjectContext* context, const std::string& message)
        {
            LogSectionWarning(context, "habitat", message);
        }

        // An integer (or whole-valued number) clamped to [min, max]; `fallback` when absent or not a number.
        int64_t ReadClampedInteger(
            IReadObjectContext* context, const json_t& object, const char* name, int64_t min, int64_t max, int64_t fallback,
            const char* section = "habitat")
        {
            const auto* member = FindMember(object, name);
            if (member == nullptr)
                return fallback;
            if (!member->is_number())
            {
                LogSectionWarning(context, section, std::string("'") + name + "' is not a number; using the default.");
                return fallback;
            }
            const auto number = member->is_number_integer() ? 0.0 : member->get<double>();
            if (!member->is_number_integer() && !std::isfinite(number))
            {
                LogSectionWarning(context, section, std::string("'") + name + "' is not finite; using the default.");
                return fallback;
            }
            const auto value = member->is_number_integer()
                ? member->get<int64_t>()
                : static_cast<int64_t>(std::lround(std::clamp(number, -1e15, 1e15)));
            if (value < min || value > max)
                LogSectionWarning(context, section, std::string("'") + name + "' is out of range and was clamped.");
            return std::clamp(value, min, max);
        }

        // Bounds of `properties.lifecycle` (D-1902): about 80 game years at most, litters of up to 8.
        constexpr int64_t kMaxLifecycleDays = 30000;
        constexpr int64_t kMaxGestationDays = 1000;
        constexpr int64_t kMaxBreedingIntervalDays = 3650;
        constexpr int64_t kMaxLitter = 8;
        constexpr int64_t kMaxPercent = 100;

        // [min, max] young per litter; the defaults when the value is not a two-integer array.
        void ReadLitter(IReadObjectContext* context, const json_t& lifecycle, LifecycleParams& params)
        {
            const auto* litter = FindMember(lifecycle, "litter");
            if (litter == nullptr)
                return;
            if (!litter->is_array() || litter->size() != 2 || !litter->at(0).is_number_integer()
                || !litter->at(1).is_number_integer())
            {
                LogSectionWarning(context, "lifecycle", "'litter' is not [min, max]; using the default.");
                return;
            }
            const auto clampLitter = [&](int64_t value) {
                if (value < 1 || value > kMaxLitter)
                    LogSectionWarning(context, "lifecycle", "'litter' is out of range and was clamped.");
                return static_cast<uint8_t>(std::clamp<int64_t>(value, 1, kMaxLitter));
            };
            params.litterMax = clampLitter(litter->at(1).get<int64_t>());
            params.litterMin = clampLitter(litter->at(0).get<int64_t>());
            if (params.litterMin > params.litterMax)
            {
                LogSectionWarning(context, "lifecycle", "'litter' minimum is above its maximum and was lowered.");
                params.litterMin = params.litterMax;
            }
        }

        /**
         * `properties.lifecycle` (M9, D-1902). Optional: a species without it neither ages nor breeds. Like the
         * habitat block, bad values fall back to the defaults or are clamped, with a warning; the object still loads.
         */
        std::optional<LifecycleParams> ReadLifecycle(IReadObjectContext* context, const json_t& properties)
        {
            const auto* member = FindMember(properties, "lifecycle");
            if (member == nullptr)
                return std::nullopt;
            if (!member->is_object())
            {
                LogSectionWarning(context, "lifecycle", "'lifecycle' is not an object; the species has no lifecycle.");
                return std::nullopt;
            }
            const auto& json = *member;
            const LifecycleParams defaults;
            LifecycleParams params;
            const auto read = [&](const char* name, int64_t min, int64_t max, int64_t fallback) {
                return ReadClampedInteger(context, json, name, min, max, fallback, "lifecycle");
            };
            params.maturityDays = static_cast<uint16_t>(read("maturityDays", 1, kMaxLifecycleDays - 1, defaults.maturityDays));
            params.lifespanDays = static_cast<uint16_t>(read("lifespanDays", 2, kMaxLifecycleDays, defaults.lifespanDays));
            if (params.lifespanDays <= params.maturityDays)
            {
                LogSectionWarning(context, "lifecycle", "'lifespanDays' is not past 'maturityDays' and was raised.");
                params.lifespanDays = static_cast<uint16_t>(params.maturityDays + 1);
            }
            if (const auto* share = FindMember(json, "elderShare"); share != nullptr)
            {
                if (share->is_number() && std::isfinite(share->get<double>()))
                {
                    const auto value = share->get<double>();
                    const auto clamped = std::clamp(value, 0.0, 1.0);
                    if (clamped != value)
                        LogSectionWarning(context, "lifecycle", "'elderShare' is outside 0-1 and was clamped.");
                    params.elderPercent = static_cast<uint8_t>(std::lround(clamped * kMaxPercent));
                }
                else
                {
                    LogSectionWarning(context, "lifecycle", "'elderShare' is not a number; using the default.");
                }
            }
            params.gestationDays = static_cast<uint16_t>(read("gestationDays", 1, kMaxGestationDays, defaults.gestationDays));
            ReadLitter(context, json, params);
            params.breedingIntervalDays = static_cast<uint16_t>(
                read("breedingIntervalDays", 0, kMaxBreedingIntervalDays, defaults.breedingIntervalDays));
            params.conceptionChance = static_cast<uint8_t>(read("conceptionChance", 0, 255, defaults.conceptionChance));
            params.minBreedingWelfare = static_cast<uint8_t>(read("minBreedingWelfare", 0, 255, defaults.minBreedingWelfare));
            return params;
        }

        /**
         * `properties.care` (M11, D-2103). Optional: a species without it never falls ill or gets hurt. Like the
         * lifecycle block, bad values fall back to the defaults or are clamped, with a warning. The health loss and
         * the injury cap are at least 1, so an illness always progresses and an injury never kills.
         */
        std::optional<CareParams> ReadCare(IReadObjectContext* context, const json_t& properties)
        {
            const auto* member = FindMember(properties, "care");
            if (member == nullptr)
                return std::nullopt;
            if (!member->is_object())
            {
                LogSectionWarning(context, "care", "'care' is not an object; the species never falls ill.");
                return std::nullopt;
            }
            const CareParams defaults;
            const auto read = [&](const char* name, int64_t min, int64_t max, int64_t fallback) {
                return ReadClampedInteger(context, *member, name, min, max, fallback, "care");
            };
            CareParams params;
            params.illnessChance = static_cast<uint16_t>(read("illnessChance", 0, UINT16_MAX, defaults.illnessChance));
            params.injuryChance = static_cast<uint16_t>(read("injuryChance", 0, UINT16_MAX, defaults.injuryChance));
            params.illnessHealthLoss = static_cast<uint8_t>(read("illnessHealthLoss", 1, 255, defaults.illnessHealthLoss));
            params.injuryHealthCap = static_cast<uint8_t>(read("injuryHealthCap", 1, 255, defaults.injuryHealthCap));
            return params;
        }

        /**
         * `properties.encounter` (M23, D-3304). Optional: a species without it has no paid encounters. A `kind` that is
         * missing or not "feed" or "meet" drops the block with a warning; the price and the daily allowance fall back
         * to the defaults or are clamped, like the care block. The allowance is at least 1.
         */
        std::optional<EncounterSpec> ReadEncounter(IReadObjectContext* context, const json_t& properties)
        {
            const auto* member = FindMember(properties, "encounter");
            if (member == nullptr)
                return std::nullopt;
            if (!member->is_object())
            {
                LogSectionWarning(context, "encounter", "'encounter' is not an object; the species has no encounters.");
                return std::nullopt;
            }
            const auto* kindMember = FindMember(*member, "kind");
            const auto kind = kindMember != nullptr && kindMember->is_string()
                ? EncounterKindFromName(kindMember->get<std::string>())
                : std::nullopt;
            if (!kind.has_value())
            {
                LogSectionWarning(context, "encounter", "'kind' must be \"feed\" or \"meet\"; the species has no encounters.");
                return std::nullopt;
            }
            const EncounterSpec defaults;
            EncounterSpec spec;
            spec.kind = *kind;
            spec.price = static_cast<money64>(
                ReadClampedInteger(context, *member, "price", 0, kMaxEncounterPrice, defaults.price, "encounter"));
            spec.dailyPerAnimal = static_cast<uint8_t>(ReadClampedInteger(
                context, *member, "dailyPerAnimal", 1, kMaxEncounterDailyPerAnimal, defaults.dailyPerAnimal, "encounter"));
            return spec;
        }

        // A list of names that FromName parses, as a bit set; unknown names are dropped with a warning.
        template<typename FromName, typename Bit>
        uint8_t ReadNameBits(
            IReadObjectContext* context, const json_t& block, const char* name, FromName fromName, Bit bit,
            const char* section)
        {
            uint8_t bits = 0;
            const auto* list = FindMember(block, name);
            if (list == nullptr || !list->is_array())
            {
                LogSectionWarning(context, section, std::string("'") + name + "' is not a list.");
                return 0;
            }
            for (const auto& entry : *list)
            {
                const auto value = entry.is_string() ? fromName(entry.get<std::string>()) : std::nullopt;
                if (value.has_value())
                    bits |= bit(*value);
                else
                    LogSectionWarning(context, section, std::string("an unknown name in '") + name + "' was dropped.");
            }
            return bits;
        }

        // The member names of one of the two blocks that describe a species' display traits.
        struct DisplayBlockKeys
        {
            const char* section;  // the block's key, for messages
            const char* kinds;    // its list of kinds
            const char* maxPer;   // its per-display cap
            DisplayKindSet allowedKinds; // the kinds the block may name
        };
        constexpr DisplayBlockKeys kDisplayKeys{
            "display", "kinds", "maxPerDisplay", static_cast<DisplayKindSet>((1u << kDisplayKindCount) - 1u)
        };
        // M24 (D-3405): the legacy block of a tank-only species names tank kinds only.
        constexpr DisplayBlockKeys kAquariumKeys{
            "aquarium", "tankKinds", "maxPerTank", static_cast<DisplayKindSet>((1u << kTankKindCount) - 1u)
        };

        // `properties.displayOnly` (M27, D-3750): false when absent; nullopt, after a load error, when it is not a boolean.
        std::optional<bool> ReadDisplayOnlyFlag(IReadObjectContext* context, const json_t& properties)
        {
            const auto* flag = FindMember(properties, "displayOnly");
            if (flag == nullptr)
                return false;
            if (!flag->is_boolean())
            {
                LogError(context, "Animal 'displayOnly' must be true or false.");
                return std::nullopt;
            }
            return flag->get<bool>();
        }

        /**
         * `themes` of a display block (D-3768): a non-empty list of house theme names. An unknown name or a malformed list
         * fails the load, as a bad `kinds` set does: a species that no house lists is a content bug. The legacy `aquarium`
         * block has none and is the aquarium theme's.
         */
        bool ReadThemes(IReadObjectContext* context, const json_t& block, const DisplayBlockKeys& keys, DisplaySpeciesTraits& traits)
        {
            if (std::string_view(keys.section) == "aquarium")
            {
                traits.themes = HouseThemeBit(HouseTheme::aquarium);
                return true;
            }
            const auto* list = FindMember(block, "themes");
            if (list == nullptr)
                return true;
            bool valid = list->is_array() && !list->empty();
            for (const auto& entry : valid ? *list : json_t::array())
            {
                const auto theme = entry.is_string() ? HouseThemeFromName(entry.get<std::string>()) : std::nullopt;
                valid = valid && theme.has_value();
                if (theme.has_value())
                    traits.themes |= HouseThemeBit(*theme);
            }
            if (!valid)
                LogError(
                    context,
                    "Animal 'display' 'themes' must be a non-empty list of \"aquarium\", \"reptile\", \"bird\", \"nocturnal\", "
                    "\"small_mammal\" or \"jungle\".");
            return valid;
        }

        /**
         * `properties.display` (M26, D-3733), or the legacy `properties.aquarium` (M24, D-3405). Unknown kinds and
         * temperatures are dropped and numbers clamped, with a warning. A block that leaves no allowed kind or no
         * temperature is a content error: a species with nowhere to live fails the load, as a bad `exhibitKinds` does.
         */
        std::optional<DisplaySpeciesTraits> ReadDisplayBlock(
            IReadObjectContext* context, const json_t& block, const DisplayBlockKeys& keys)
        {
            if (!block.is_object())
            {
                LogError(context, std::string("Animal '") + keys.section + "' must be an object.");
                return std::nullopt;
            }
            DisplaySpeciesTraits traits;
            traits.kinds = ReadNameBits(context, block, keys.kinds, DisplayKindFromName, DisplayKindBit, keys.section);
            if ((traits.kinds & ~keys.allowedKinds) != 0)
            {
                LogSectionWarning(context, keys.section, std::string("'") + keys.kinds + "' names a kind this block cannot hold.");
                traits.kinds &= keys.allowedKinds;
            }
            traits.temperature = ReadNameBits(
                context, block, "temperature", WaterTemperatureFromName, TemperatureBit, keys.section);
            if (traits.kinds == 0 || traits.temperature == 0)
            {
                LogError(
                    context,
                    std::string("Animal '") + keys.section + "' needs at least one known kind and one known temperature.");
                return std::nullopt;
            }
            if (!ReadThemes(context, block, keys, traits))
                return std::nullopt;
            traits.size = static_cast<uint8_t>(
                ReadClampedInteger(context, block, "size", 1, kMaxTankSpeciesSize, 1, keys.section));
            traits.groupMin = static_cast<uint8_t>(ReadClampedInteger(context, block, "groupMin", 1, 255, 1, keys.section));
            traits.maxPerDisplay = static_cast<uint8_t>(
                ReadClampedInteger(context, block, keys.maxPer, 0, 255, 0, keys.section));
            traits.icon = static_cast<uint32_t>(ReadClampedInteger(context, block, "icon", 0, kMaxDungImage, 0, keys.section));
            if (const auto* escape = FindMember(block, "escapeArtist"); escape != nullptr)
            {
                if (escape->is_boolean())
                    traits.escapeArtist = escape->get<bool>();
                else
                    LogSectionWarning(context, keys.section, "'escapeArtist' is not true or false; it is false.");
            }
            return traits;
        }

        std::optional<DisplaySpeciesTraits> ReadDisplay(
            IReadObjectContext* context, const json_t& properties, const char* key, const DisplayBlockKeys& keys)
        {
            const auto* member = FindMember(properties, key);
            return member == nullptr ? std::nullopt : ReadDisplayBlock(context, *member, keys);
        }

        /**
         * `properties.habitat` (M5). Optional, unlike the M4 needs: species written before M5 load with
         * the defaults, and bad values are clamped or dropped with a warning instead of rejecting the object.
         * Sim state stays integral: foliageDensity (0-1) is stored as a whole percentage.
         */
        // M21 (D-3104): `exhibitKinds`, `water`, `shadeShare`, `groupSize` of the habitat block. A malformed exhibit field
        // fails the load: a species stuck in the wrong exhibit kind is a content bug worth stopping on.
        void ReadExhibitFields(IReadObjectContext* context, const json_t& json, HabitatPreferences& habitat)
        {
            if (const auto* kinds = FindMember(json, "exhibitKinds"); kinds != nullptr)
            {
                std::vector<ExhibitKind> parsed;
                bool valid = kinds->is_array() && !kinds->empty();
                for (const auto& name : valid ? *kinds : json_t::array())
                {
                    const auto kind = name.is_string() ? ExhibitKindFromName(name.get<std::string>()) : std::nullopt;
                    valid = valid && kind.has_value();
                    if (kind.has_value())
                        parsed.push_back(*kind);
                }
                if (!valid)
                    LogError(context, "Animal habitat 'exhibitKinds' must be a non-empty list of \"pen\", \"water\", \"aviary\" or \"tank\".");
                else
                {
                    std::sort(parsed.begin(), parsed.end());
                    parsed.erase(std::unique(parsed.begin(), parsed.end()), parsed.end());
                    habitat.exhibitKinds = std::move(parsed);
                }
            }
            if (const auto* water = FindMember(json, "water"); water != nullptr)
            {
                WaterNeeds needs;
                needs.minDeepTiles = static_cast<uint8_t>(ReadClampedInteger(context, *water, "minDeepTiles", 0, 255, 0));
                const auto* share = FindMember(*water, "landShare");
                const bool shareOk = share == nullptr
                    || (share->is_array() && share->size() == 2 && (*share)[0].is_number_integer()
                        && (*share)[1].is_number_integer() && (*share)[0].get<int64_t>() >= 0
                        && (*share)[0].get<int64_t>() <= (*share)[1].get<int64_t>() && (*share)[1].get<int64_t>() <= 100);
                if (!water->is_object() || !shareOk)
                    LogError(context, "Animal habitat 'water' must be an object with landShare [min, max] within 0-100.");
                else
                {
                    if (share != nullptr)
                    {
                        needs.landShareMin = static_cast<uint8_t>((*share)[0].get<int64_t>());
                        needs.landShareMax = static_cast<uint8_t>((*share)[1].get<int64_t>());
                    }
                    habitat.water = needs;
                }
            }
            if (const auto* wades = FindMember(json, "wades"); wades != nullptr)
            {
                if (!wades->is_boolean())
                    LogError(context, "Animal habitat 'wades' must be true or false.");
                else
                    habitat.wades = wades->get<bool>();
            }
            if (const auto* shade = FindMember(json, "shadeShare"); shade != nullptr)
            {
                const auto value = shade->is_number() ? shade->get<double>() : -1.0;
                if (!std::isfinite(value) || value < 0.0 || value > 1.0)
                    LogError(context, "Animal habitat 'shadeShare' must be a number from 0 to 1.");
                else
                    habitat.shadeShare = static_cast<uint8_t>(std::lround(value * 100.0));
            }
            if (const auto* group = FindMember(json, "groupSize"); group != nullptr)
            {
                const auto* min = FindMember(*group, "min");
                const auto* max = FindMember(*group, "max");
                const bool valid = min != nullptr && max != nullptr && min->is_number_integer() && max->is_number_integer()
                    && min->get<int64_t>() >= 1 && min->get<int64_t>() <= max->get<int64_t>() && max->get<int64_t>() <= 255;
                if (!valid)
                    LogError(context, "Animal habitat 'groupSize' must be {min, max} with 1 <= min <= max <= 255.");
                else
                {
                    habitat.groupMin = static_cast<uint8_t>(min->get<int64_t>());
                    habitat.groupMax = static_cast<uint8_t>(max->get<int64_t>());
                }
            }
        }

        HabitatPreferences ReadHabitat(IReadObjectContext* context, const json_t& properties)
        {
            HabitatPreferences habitat;
            const auto* member = FindMember(properties, "habitat");
            if (member == nullptr)
                return habitat;
            if (!member->is_object())
            {
                LogHabitatWarning(context, "'habitat' is not an object; using the defaults.");
                return habitat;
            }
            const auto& json = *member;

            if (const auto* surface = FindMember(json, "preferredSurface"); surface != nullptr)
            {
                if (surface->is_string())
                    habitat.preferredSurface = surface->get<std::string>();
                else
                    LogHabitatWarning(context, "'preferredSurface' is not a string; no preference.");
            }

            if (const auto* foliage = FindMember(json, "foliageDensity"); foliage != nullptr)
            {
                if (foliage->is_number())
                {
                    const auto density = foliage->get<double>();
                    const auto clamped = std::isfinite(density) ? std::clamp(density, 0.0, 1.0) : 0.0;
                    if (clamped != density)
                        LogHabitatWarning(context, "'foliageDensity' is outside 0-1 and was clamped.");
                    habitat.foliagePercent = static_cast<uint8_t>(std::lround(clamped * 100.0));
                }
                else
                {
                    LogHabitatWarning(context, "'foliageDensity' is not a number; using 0.");
                }
            }

            if (const auto* needsWater = FindMember(json, "needsWater"); needsWater != nullptr)
            {
                if (needsWater->is_boolean())
                    habitat.needsWater = needsWater->get<bool>();
                else
                    LogHabitatWarning(context, "'needsWater' is not a boolean; using true.");
            }
            habitat.needsFloodedWater = ReadClampedInteger(context, json, "waterDepth", 0, 1, 0) == 1;
            habitat.barrierStrength = static_cast<uint8_t>(
                ReadClampedInteger(context, json, "barrierStrength", kMinBarrierStrength, kMaxBarrierStrength, kMinBarrierStrength));

            if (const auto* groups = FindMember(json, "compatibilityGroups"); groups != nullptr)
            {
                if (!groups->is_array())
                    LogHabitatWarning(context, "'compatibilityGroups' is not an array; mixes with anyone.");
                else
                {
                    for (const auto& group : *groups)
                    {
                        if (group.is_string() && !group.get<std::string>().empty())
                            habitat.compatibilityGroups.push_back(group.get<std::string>());
                        else
                            LogHabitatWarning(context, "a compatibility group is not a non-empty string and was ignored.");
                    }
                    auto& list = habitat.compatibilityGroups;
                    std::sort(list.begin(), list.end());
                    list.erase(std::unique(list.begin(), list.end()), list.end());
                }
            }
            if (const auto* exclusive = FindMember(json, "exclusive"); exclusive != nullptr)
            {
                if (exclusive->is_boolean())
                    habitat.exclusive = exclusive->get<bool>();
                else
                    LogHabitatWarning(context, "'exclusive' is not a boolean; using false.");
            }
            ReadExhibitFields(context, json, habitat);
            return habitat;
        }

        // Parses one animation into `out`; returns why it is unusable, or nothing.
        std::optional<std::string> ParseAnimation(const json_t& animations, const char* name, AnimalAnimationFrames& out)
        {
            const auto it = animations.find(name);
            if (it == animations.end() || !it->is_object())
                return std::string("animation '") + name + "' is missing.";
            const auto& animation = *it;
            const auto offset = animation.find("offset");
            const auto frames = animation.find("frameOffsets");
            if (offset == animation.end() || !offset->is_number_unsigned() || frames == animation.end() || !frames->is_array()
                || frames->empty())
            {
                return std::string("animation '") + name + "' needs an offset and frameOffsets.";
            }
            out.offset = offset->get<uint32_t>();
            out.frameOffsets.clear();
            for (const auto& frame : *frames)
            {
                if (!frame.is_number_unsigned() || frame.get<uint32_t>() > std::numeric_limits<uint8_t>::max())
                    return std::string("animation '") + name + "' has an invalid frame offset.";
                out.frameOffsets.push_back(frame.get<uint8_t>());
            }
            return std::nullopt;
        }

        // Every animation of a set, or why the set is unusable.
        std::optional<std::string> ParseAnimationSet(const json_t& animations, AnimalAnimationSet& out)
        {
            for (size_t i = 0; i < kAnimationNames.size(); i++)
            {
                // Swim and fly are optional: without them the walk frames stand in (D-3104).
                if (i >= kRequiredAnimationCount && animations.find(kAnimationNames[i]) == animations.end())
                {
                    out[i] = out[static_cast<size_t>(AnimalAnimation::walk)];
                    continue;
                }
                if (auto error = ParseAnimation(animations, kAnimationNames[i], out[i]))
                    return error;
            }
            return std::nullopt;
        }

        // `properties.juvenileAnimations` (D-1907): optional; dropped with a warning unless every animation parses
        // and has the adult's frame count, so a stage change never leaves an animation frame out of range.
        std::optional<AnimalAnimationSet> ReadJuvenileAnimations(
            IReadObjectContext* context, const json_t& properties, const AnimalAnimationSet& adult)
        {
            const auto* juvenile = FindMember(properties, "juvenileAnimations");
            if (juvenile == nullptr)
                return std::nullopt;
            constexpr const char* kSection = "juvenileAnimations";
            if (!juvenile->is_object())
            {
                LogSectionWarning(context, kSection, "must be an object; juveniles use the adult images.");
                return std::nullopt;
            }
            AnimalAnimationSet set;
            if (auto error = ParseAnimationSet(*juvenile, set))
            {
                LogSectionWarning(context, kSection, *error + " Juveniles use the adult images.");
                return std::nullopt;
            }
            for (size_t i = 0; i < set.size(); i++)
            {
                if (set[i].frameOffsets.size() != adult[i].frameOffsets.size())
                {
                    LogSectionWarning(
                        context, kSection,
                        std::string("animation '") + kAnimationNames[i]
                            + "' must have as many frames as the adult one; juveniles use the adult images.");
                    return std::nullopt;
                }
            }
            return set;
        }
    } // namespace

    void AnimalObject::ReadJson(IReadObjectContext* context, json_t& root)
    {
        const auto* propertiesMember = FindMember(root, "properties");
        if (propertiesMember == nullptr || !propertiesMember->is_object())
        {
            LogError(context, "Animal object has no properties.");
            return;
        }
        const auto& properties = *propertiesMember;

        _species.appeal = ReadRequired<uint8_t>(context, properties, "appeal", 0, kMaxAppeal);
        _species.price = ReadRequired<money64>(context, properties, "price", 0, std::numeric_limits<int32_t>::max());
        const bool hasAquarium = FindMember(properties, "aquarium") != nullptr;
        const bool hasDisplay = FindMember(properties, "display") != nullptr;
        if (hasAquarium && hasDisplay)
        {
            LogError(context, "Animal has both 'aquarium' and 'display'; a tank species uses 'aquarium' alone.");
            return;
        }
        // M27 (D-3750): `displayOnly: true` makes a `display` block's species a display-only one, as the legacy
        // `aquarium` block does.
        const auto displayOnly = ReadDisplayOnlyFlag(context, properties);
        if (!displayOnly.has_value())
            return;
        if (*displayOnly && !hasDisplay)
        {
            LogError(context, "Animal 'displayOnly' needs a 'display' block (not 'aquarium').");
            return;
        }
        if (hasAquarium)
        {
            ReadDisplayOnlySpecies(context, root, properties, true);
            return;
        }
        if (*displayOnly)
        {
            ReadDisplayOnlySpecies(context, root, properties, false);
            return;
        }
        _species.gaits = ReadGaits(context, properties);
        _species.walkStride = ReadWalkStride(context, properties);
        _species.standingHeight = ReadStandingHeight(context, properties);
        _species.foodDecayPer128Ticks = ReadRequired<uint8_t>(context, properties, "foodDecayPer128Ticks", 0, 255);
        _species.mealSize = ReadRequired<uint8_t>(context, properties, "mealSize", 1, 255);
        _species.hungryThreshold = ReadRequired<uint8_t>(context, properties, "hungryThreshold", 0, 255);
        // M4 needs (D-1002).
        _species.thirstDecayPer128Ticks = ReadRequired<uint8_t>(context, properties, "thirstDecayPer128Ticks", 0, 255);
        _species.drinkSize = ReadRequired<uint8_t>(context, properties, "drinkSize", 1, 255);
        _species.thirstyThreshold = ReadRequired<uint8_t>(context, properties, "thirstyThreshold", 0, 255);
        _species.spacePerAnimal = ReadRequired<uint8_t>(context, properties, "spacePerAnimal", 0, kMaxSpacePerAnimal);
        _species.enrichmentWanted = ReadRequired<uint8_t>(context, properties, "enrichmentWanted", 0, kMaxEnrichmentWanted);
        _species.feedCostPerRation = ReadRequired<money64>(context, properties, "feedCostPerRation", 0, kMaxFeedCostPerRation);

        _species.habitat = ReadHabitat(context, properties);
        _species.lifecycle = ReadLifecycle(context, properties);
        _species.care = ReadCare(context, properties);
        _species.encounter = ReadEncounter(context, properties);
        _species.display = ReadDisplay(context, properties, "display", kDisplayKeys);
        if (const auto* dung = FindMember(properties, "dungImage"); dung != nullptr)
        {
            if (dung->is_number_unsigned() && dung->get<uint64_t>() <= kMaxDungImage)
                _species.dungImage = dung->get<uint32_t>();
            else
                context->LogWarning(ObjectError::invalidProperty, "Animal property 'dungImage' must be an image index.");
        }

        if (const auto* shadow = FindMember(properties, "shadowImage"); shadow != nullptr)
        {
            if (shadow->is_number_unsigned() && shadow->get<uint64_t>() <= kMaxDungImage)
                _species.shadowImage = shadow->get<uint32_t>();
            else
                context->LogWarning(ObjectError::invalidProperty, "Animal property 'shadowImage' must be an image index.");
        }

        const auto* footprint = FindMember(properties, "footprint");
        if (footprint != nullptr && footprint->is_array() && footprint->size() == 2 && footprint->at(0).is_number_unsigned()
            && footprint->at(1).is_number_unsigned() && footprint->at(0).get<uint32_t>() >= 1
            && footprint->at(1).get<uint32_t>() >= 1)
        {
            // M1 animals are one tile; larger species come with multi-part painting (M5).
            _species.footprintX = static_cast<uint8_t>(std::min<uint32_t>(footprint->at(0).get<uint32_t>(), 255));
            _species.footprintY = static_cast<uint8_t>(std::min<uint32_t>(footprint->at(1).get<uint32_t>(), 255));
        }
        else
        {
            LogError(context, "Animal property 'footprint' must be [x, y] with both at least 1.");
        }

        const auto* animations = FindMember(properties, "animations");
        if (animations == nullptr || !animations->is_object())
        {
            LogError(context, "Animal object has no animations.");
            return;
        }
        if (auto error = ParseAnimationSet(*animations, _animations))
        {
            LogError(context, "Animal " + *error);
            return;
        }
        _juvenileAnimations = ReadJuvenileAnimations(context, properties, _animations);

        PopulateTablesFromJson(context, root);

        // Without images loaded the table is empty; the count is checked whenever it is real.
        if (context->ShouldLoadImages() && GetImageTable().GetCount() < getRequiredImageCount())
        {
            context->LogError(ObjectError::badImageTable, "Animal object has fewer images than its animations use.");
        }
        if (context->ShouldLoadImages() && _species.dungImage.has_value() && *_species.dungImage >= GetImageTable().GetCount())
        {
            context->LogWarning(ObjectError::invalidProperty, "Animal property 'dungImage' is past the last image.");
            _species.dungImage.reset();
        }
        if (context->ShouldLoadImages() && _species.display.has_value() && _species.display->icon >= GetImageTable().GetCount())
        {
            context->LogWarning(ObjectError::invalidProperty, "Animal property 'display.icon' is past the last image.");
            _species.display->icon = 0;
        }
        if (context->ShouldLoadImages() && _species.shadowImage.has_value() && *_species.shadowImage >= GetImageTable().GetCount())
        {
            context->LogWarning(ObjectError::invalidProperty, "Animal property 'shadowImage' is past the last image.");
            _species.shadowImage.reset();
        }
    }

    // A display-only species (a tank species, M24, D-3405, or a `displayOnly` one, M27, D-3750): appeal, price, its
    // display block and at least one image (its icon). It is never an entity, so it has no animations, needs tuning,
    // gaits or footprint, and it lives only in a house display.
    void AnimalObject::ReadDisplayOnlySpecies(
        IReadObjectContext* context, json_t& root, const json_t& properties, bool isLegacyAquarium)
    {
        const char* key = isLegacyAquarium ? "aquarium" : "display";
        _species.displayOnly = true;
        _species.display = ReadDisplay(context, properties, key, isLegacyAquarium ? kAquariumKeys : kDisplayKeys);
        _species.habitat = ReadHabitat(context, properties);
        if (_species.habitat.exhibitKinds != std::vector<ExhibitKind>{ ExhibitKind::tank })
        {
            LogSectionWarning(context, key, "a display-only species lives only in a house display; 'exhibitKinds' is [\"tank\"].");
            _species.habitat.exhibitKinds = { ExhibitKind::tank };
        }
        PopulateTablesFromJson(context, root);
        if (context->ShouldLoadImages() && GetImageTable().GetCount() < 1)
            context->LogError(ObjectError::badImageTable, "A display-only species needs an icon image.");
    }

    void AnimalObject::Load()
    {
        GetStringTable().Sort();
        // Object strings live in the context's localisation service; tools without one get no id.
        _nameStringId = GetContext() != nullptr ? LanguageAllocateObjectString(GetName()) : kStringIdNone;
        const auto plural = GetString(ObjectStringID::plural);
        _pluralStringId = GetContext() != nullptr && !plural.empty() ? LanguageAllocateObjectString(plural) : kStringIdNone;
        _baseImageIndex = LoadImages();
    }

    void AnimalObject::Unload()
    {
        if (_nameStringId != kStringIdNone && GetContext() != nullptr)
            LanguageFreeObjectString(_nameStringId);
        _nameStringId = kStringIdNone;
        if (_pluralStringId != kStringIdNone && GetContext() != nullptr)
            LanguageFreeObjectString(_pluralStringId);
        _pluralStringId = kStringIdNone;
        UnloadImages();
        _baseImageIndex = kImageIndexUndefined;
    }

    void AnimalObject::DrawPreview(Drawing::RenderTarget& rt, int32_t width, int32_t height) const
    {
        if (_species.isDisplayOnly())
        {
            if (_baseImageIndex != kImageIndexUndefined)
                GfxDrawSprite(rt, ImageId(_baseImageIndex), ScreenCoordsXY{ width / 2 - 12, height / 2 - 12 });
            return;
        }
        const auto image = getImage(AnimalAnimation::idle, 0, 2);
        if (image == kImageIndexUndefined)
            return;
        GfxDrawSprite(rt, ImageId(image), ScreenCoordsXY{ width / 2, (height / 2) + 8 });
    }

    const AnimalAnimationFrames& AnimalObject::getAnimation(AnimalAnimation animation, LifeStage stage) const
    {
        const auto& set = stage == LifeStage::juvenile && _juvenileAnimations.has_value() ? *_juvenileAnimations : _animations;
        return set[static_cast<size_t>(animation)];
    }

    uint8_t AnimalObject::getFrameCount(AnimalAnimation animation) const
    {
        return static_cast<uint8_t>(getAnimation(animation).frameOffsets.size());
    }

    uint32_t AnimalObject::getRequiredImageCount() const
    {
        uint32_t required = 0;
        const auto addSet = [&required](const AnimalAnimationSet& set) {
            for (const auto& animation : set)
            {
                for (auto frame : animation.frameOffsets)
                    required = std::max(required, animation.offset + (frame + 1u) * kNumViews);
            }
        };
        addSet(_animations);
        if (_juvenileAnimations.has_value())
            addSet(*_juvenileAnimations);
        return required;
    }

    uint32_t AnimalObject::getRelativeImage(AnimalAnimation animation, uint8_t frame, uint8_t view, LifeStage stage) const
    {
        const auto& frames = getAnimation(animation, stage);
        if (frames.frameOffsets.empty())
            return frames.offset;
        const auto group = frames.frameOffsets[frame % frames.frameOffsets.size()];
        return frames.offset + group * kNumViews + (view % kNumViews);
    }

    ImageIndex AnimalObject::getDungImage() const
    {
        if (_baseImageIndex == kImageIndexUndefined || !_species.dungImage.has_value())
            return kImageIndexUndefined;
        return _baseImageIndex + *_species.dungImage;
    }

    ImageIndex AnimalObject::getShadowImage() const
    {
        if (_baseImageIndex == kImageIndexUndefined || !_species.shadowImage.has_value())
            return kImageIndexUndefined;
        return _baseImageIndex + *_species.shadowImage;
    }

    ImageIndex AnimalObject::getImage(AnimalAnimation animation, uint8_t frame, uint8_t view, LifeStage stage) const
    {
        if (_baseImageIndex == kImageIndexUndefined)
            return kImageIndexUndefined;
        return _baseImageIndex + getRelativeImage(animation, frame, view, stage);
    }
} // namespace OpenRCT2::Zoo
