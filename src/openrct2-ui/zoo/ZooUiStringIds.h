/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <openrct2/localisation/StringIdType.h>

namespace OpenRCT2::Ui
{
    // Zoo UI strings (data/language/en-GB.txt). Core zoo strings are 7500-7509 in
    // openrct2/localisation/StringIds.h; the UI owns 7510-7599.
    enum : StringId
    {
        STR_ZOO_TOOLBAR_TIP = 7510,
        STR_ZOO_ANIMALS_TITLE = 7511,
        STR_ZOO_SPECIES_LIST_TIP = 7512,
        STR_ZOO_SPECIES_PRICE = 7513,
        STR_ZOO_SPECIES_APPEAL = 7514,
        STR_ZOO_PLACE_HINT = 7515,
        STR_ZOO_ENCLOSURE_NAME = 7516,
        STR_ZOO_ANIMAL_NAME = 7517,
        STR_ZOO_ENCLOSURE_SIZE = 7518,
        STR_ZOO_ENCLOSURE_ANIMALS = 7519,
        STR_ZOO_ENCLOSURE_FOOD = 7520,
        STR_ZOO_ENCLOSURE_VIEWS = 7521,
        STR_ZOO_ENCLOSURE_SATISFACTION = 7522,
        STR_ZOO_ENCLOSURE_SATISFACTION_NONE = 7523,
        STR_ZOO_ENCLOSURE_WELFARE = 7524,
        STR_ZOO_ENCLOSURE_WELFARE_NONE = 7525,
        STR_ZOO_ENCLOSURE_NO_FEED_POINT = 7526,
        STR_ZOO_NEED_FULLNESS = 7527,
        STR_ZOO_NEED_WELFARE = 7528,
        STR_ZOO_ANIMAL_SPECIES = 7529,
        STR_ZOO_ANIMAL_HOME = 7530,
        STR_ZOO_ANIMAL_HOME_NONE = 7531,
        STR_ZOO_ANIMAL_DOING = 7532,
        STR_ZOO_ANIMAL_STATE_IDLE = 7533,
        STR_ZOO_ANIMAL_STATE_ROAMING = 7534,
        STR_ZOO_ANIMAL_STATE_GOING_TO_FOOD = 7535,
        STR_ZOO_ANIMAL_STATE_EATING = 7536,
        STR_ZOO_ANIMAL_STATE_UNHOUSED = 7537,
        STR_ZOO_SHOW_ENCLOSURE_TIP = 7538,
        STR_ZOO_REMOVE_ANIMAL_TIP = 7539,
        // 7540-7542 (the zookeeper's plural, singular and hire strings) moved to core StringIds.h for the staff
        // registry row (M11, D-2110).
        STR_ZOO_STAFF_STAT_FEEDS = 7543,
        STR_ZOO_NO_SPECIES = 7544,
        STR_ZOO_NEEDS_HEADING = 7545,
        STR_ZOO_LOCATE_ENCLOSURE_TIP = 7546,
        STR_ZOO_THEME_ANIMAL = 7547,
        STR_ZOO_THEME_ENCLOSURE = 7548,
        STR_ZOO_PRICE_ROW = 7549,
        STR_ZOO_ANIMAL_MAP_TIP = 7550,
        STR_ZOO_ANIMAL_STATE_GOING_TO_WATER = 7551,
        STR_ZOO_ANIMAL_STATE_DRINKING = 7552,
        STR_ZOO_NEED_WATER = 7553,
        STR_ZOO_NEED_SPACE = 7554,
        STR_ZOO_NEED_ENRICHMENT = 7555,
        STR_ZOO_NEED_HEALTH = 7556,
        STR_ZOO_ANIMAL_THOUGHTS = 7557,
        STR_ZOO_ENCLOSURE_WATER = 7558,
        STR_ZOO_ENCLOSURE_WATER_NONE = 7559,
        STR_ZOO_ENCLOSURE_SPACE = 7560,
        STR_ZOO_ENCLOSURE_SPACE_LOW = 7561,
        STR_ZOO_ENCLOSURE_SPACE_NONE = 7562,
        STR_ZOO_ENCLOSURE_ENRICHMENT = 7563,
        STR_ZOO_ENCLOSURE_ENRICHMENT_LOW = 7564,
        // M9 lifecycle and trade.
        STR_ZOO_ANIMAL_LIFE = 7565,
        STR_ZOO_ANIMAL_LIFE_NONE = 7566,
        STR_ZOO_SEX_FEMALE = 7567,
        STR_ZOO_SEX_MALE = 7568,
        STR_ZOO_STAGE_JUVENILE = 7569,
        STR_ZOO_STAGE_ADULT = 7570,
        STR_ZOO_STAGE_ELDER = 7571,
        STR_ZOO_ANIMAL_EXPECTING = 7572,
        STR_ZOO_SELL_ANIMAL = 7573,
        STR_ZOO_SELL_ANIMAL_FREE = 7574,
        STR_ZOO_SELL_ANIMAL_TIP = 7575,
        // Animal moves (D-3480): the pick-up button's tooltip, and why it is disabled.
        STR_ZOO_MOVE_ANIMAL_TIP = 7795,
        STR_ZOO_MOVE_BLOCKED_ENCOUNTER_TIP = 7796,
        STR_ZOO_MOVE_BLOCKED_CARE_TIP = 7797,
        STR_ZOO_ENCLOSURE_ANIMALS_CAPACITY = 7576,
        STR_ZOO_ENCLOSURE_BREEDING = 7577,
        STR_ZOO_ENCLOSURE_BREEDING_TIP = 7578,
        STR_ZOO_STAFF_STAT_TREATMENTS = 7579,
        // M11 (D-2115): the animal window's condition and escape lines, the enclosure window's trough line.
        STR_ZOO_ANIMAL_CONDITION_ILL = 7580,
        STR_ZOO_ANIMAL_CONDITION_INJURED = 7581,
        STR_ZOO_ANIMAL_CONDITION_TREATED = 7582,
        STR_ZOO_ANIMAL_ESCAPED_DAY = 7583,
        STR_ZOO_ANIMAL_ESCAPED_SEDATED = 7584,
        STR_ZOO_ANIMAL_ESCAPED_LED = 7585,
        STR_ZOO_ENCLOSURE_TROUGHS = 7586,
        STR_ZOO_ENCLOSURE_TROUGHS_DRY = 7587,
        // Animal list tab of the rides and stalls list (D-3500): 8100-8119 (below 8192: 0x2000-0x4fff is the object string cache).
        STR_ZOO_ANIMAL_LIST_TIP = 8100,
        STR_ZOO_ANIMAL_LIST_TITLE = 8101,
        STR_ZOO_ANIMAL_LIST_HEADER_ANIMAL = 8102,
        STR_ZOO_ANIMAL_LIST_HEADER_PEN = 8103,
        STR_ZOO_ANIMAL_LIST_COUNT = 8104,
        STR_ZOO_ANIMAL_LIST_STAT_WELFARE = 8105,
        STR_ZOO_ANIMAL_LIST_STAT_HEALTH = 8106,
        STR_ZOO_ANIMAL_LIST_STAT_HUNGER = 8107,
        STR_ZOO_ANIMAL_LIST_STAT_AGE = 8108,
        STR_ZOO_ANIMAL_LIST_STAT_SEX = 8109,
        STR_ZOO_ANIMAL_LIST_STAT_STATUS = 8110,
        STR_ZOO_ANIMAL_LIST_PERCENT = 8111,
        STR_ZOO_ANIMAL_LIST_AGE_DAYS = 8112,
        STR_ZOO_ANIMAL_LIST_NONE = 8113,
        STR_ZOO_ANIMAL_LIST_PEN = 8114,
        STR_ZOO_ANIMAL_LIST_PREGNANT = 8115,
        STR_ZOO_ANIMAL_LIST_JUVENILE = 8116,
        STR_ZOO_ANIMAL_LIST_ADULT = 8117,
        STR_ZOO_ANIMAL_LIST_SEX_FEMALE = 8118,
        STR_ZOO_ANIMAL_LIST_SEX_MALE = 8119,
    };
} // namespace OpenRCT2::Ui
