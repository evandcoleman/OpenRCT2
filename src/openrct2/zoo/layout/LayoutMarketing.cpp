/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// D-3793: reading a layout's `marketing[]`, the campaigns it opens with.

#include "../../management/Marketing.h"
#include "../../ride/ShopItem.h"
#include "LayoutInternal.h"

#include <array>
#include <utility>

namespace OpenRCT2::Zoo::Layout::Detail
{
    namespace
    {
        // In the order of the ADVERTISING_CAMPAIGN_ enum, which is the action's `type`.
        const std::vector<std::string_view> kCampaignNames{
            "parkEntryFree", "rideFree", "parkEntryHalfPrice", "foodOrDrinkFree", "park", "ride",
        };
        static_assert(ADVERTISING_CAMPAIGN_COUNT == 6, "a campaign type was added: name it in kCampaignNames");

        // The food and drink items a "foodOrDrinkFree" campaign may give away.
        constexpr std::array<std::pair<std::string_view, ShopItem>, 28> kFoodAndDrink{ {
            { "drink", ShopItem::drink },
            { "burger", ShopItem::burger },
            { "chips", ShopItem::chips },
            { "iceCream", ShopItem::iceCream },
            { "candyfloss", ShopItem::candyfloss },
            { "pizza", ShopItem::pizza },
            { "popcorn", ShopItem::popcorn },
            { "hotDog", ShopItem::hotDog },
            { "tentacle", ShopItem::tentacle },
            { "toffeeApple", ShopItem::toffeeApple },
            { "doughnut", ShopItem::doughnut },
            { "coffee", ShopItem::coffee },
            { "chicken", ShopItem::chicken },
            { "lemonade", ShopItem::lemonade },
            { "pretzel", ShopItem::pretzel },
            { "chocolate", ShopItem::chocolate },
            { "icedTea", ShopItem::icedTea },
            { "funnelCake", ShopItem::funnelCake },
            { "beefNoodles", ShopItem::beefNoodles },
            { "friedRiceNoodles", ShopItem::friedRiceNoodles },
            { "wontonSoup", ShopItem::wontonSoup },
            { "meatballSoup", ShopItem::meatballSoup },
            { "fruitJuice", ShopItem::fruitJuice },
            { "soybeanMilk", ShopItem::soybeanMilk },
            { "sujeonggwa", ShopItem::sujeonggwa },
            { "subSandwich", ShopItem::subSandwich },
            { "cookie", ShopItem::cookie },
            { "roastSausage", ShopItem::roastSausage },
        } };

        std::vector<std::string_view> FoodAndDrinkNames()
        {
            std::vector<std::string_view> names;
            for (const auto& [name, item] : kFoodAndDrink)
                names.push_back(name);
            return names;
        }

        bool IsRideCampaign(int32_t type)
        {
            return type == ADVERTISING_CAMPAIGN_RIDE_FREE || type == ADVERTISING_CAMPAIGN_RIDE;
        }

        // Reads the key that belongs to this kind of campaign, and reports one that does not.
        void ReadTarget(ObjectReader& reader, int32_t type, size_t rideCount, LayoutMarketing& entry)
        {
            const bool needsRide = IsRideCampaign(type);
            const bool needsItem = type == ADVERTISING_CAMPAIGN_FOOD_OR_DRINK_FREE;
            if (needsRide)
            {
                const auto limit = rideCount == 0 ? 0 : static_cast<int64_t>(rideCount) - 1;
                if (const auto ride = reader.integer("ride", 0, limit, true); ride.has_value())
                    entry.ride = static_cast<uint32_t>(*ride);
                if (rideCount == 0 && reader.has("ride"))
                    reader.errors().add(reader.pathOf("ride"), "the layout has no `rides[]` to advertise");
            }
            else if (reader.has("ride"))
            {
                reader.get("ride");
                reader.errors().add(reader.pathOf("ride"), "\"ride\" belongs to \"ride\" and \"rideFree\" campaigns");
            }
            if (needsItem)
            {
                if (const auto item = reader.choice("item", FoodAndDrinkNames(), true); item.has_value())
                    entry.item = static_cast<uint8_t>(kFoodAndDrink[*item].second);
            }
            else if (reader.has("item"))
            {
                reader.get("item");
                reader.errors().add(reader.pathOf("item"), "\"item\" belongs to \"foodOrDrinkFree\" campaigns");
            }
        }
    } // namespace

    std::optional<LayoutMarketing> ParseMarketing(
        const json_t& json, const std::string& path, size_t rideCount, ErrorSink& errors)
    {
        ObjectReader reader(json, path, errors);
        const auto type = reader.choice("type", kCampaignNames, true);
        const auto weeks = reader.integer("weeks", kMinCampaignWeeks, kMaxCampaignWeeks, true);
        LayoutMarketing entry;
        if (type.has_value())
            ReadTarget(reader, static_cast<int32_t>(*type), rideCount, entry);
        else
        {
            reader.get("ride");
            reader.get("item");
        }
        reader.finish();
        if (!reader.isValid() || !type || !weeks)
            return std::nullopt;
        entry.type = static_cast<uint8_t>(*type);
        entry.weeks = static_cast<uint8_t>(*weeks);
        return entry;
    }

    std::vector<LayoutMarketing> ParseMarketingList(const json_t* value, const std::string& path, size_t rideCount, ErrorSink& errors)
    {
        auto entries = ReadList<LayoutMarketing>(value, path, errors, [&](const json_t& item, const std::string& itemPath) {
            return ParseMarketing(item, itemPath, rideCount, errors);
        });
        // The game keeps one campaign of each type, so a second would overwrite the first.
        for (size_t i = 0; i < entries.size(); i++)
            for (size_t j = 0; j < i; j++)
                if (entries[i].type == entries[j].type)
                {
                    errors.add(IndexPath(path, i) + ".type", "a \"" + std::string(kCampaignNames[entries[i].type]) + "\" campaign is already started by " + IndexPath(path, j));
                    break;
                }
        return entries;
    }
} // namespace OpenRCT2::Zoo::Layout::Detail
