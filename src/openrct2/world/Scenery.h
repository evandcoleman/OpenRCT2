/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/Money.hpp"
#include "../drawing/Colour.h"
#include "ScenerySelection.h"

#include <optional>
#include <vector>

struct CoordsXY;
struct CoordsXYZ;

namespace OpenRCT2
{
    enum class ObjectType : uint8_t;
}

constexpr uint8_t kSceneryWitherAgeThreshold1 = 0x28;
constexpr uint8_t kSceneryWitherAgeThreshold2 = 0x37;

enum
{
    SCENERY_TYPE_SMALL,
    SCENERY_TYPE_PATH_ITEM,
    SCENERY_TYPE_WALL,
    SCENERY_TYPE_LARGE,
    SCENERY_TYPE_BANNER,

    SCENERY_TYPE_COUNT,
};

enum
{
    SCENERY_GHOST_FLAG_0 = (1 << SCENERY_TYPE_SMALL),
    SCENERY_GHOST_FLAG_1 = (1 << SCENERY_TYPE_PATH_ITEM),
    SCENERY_GHOST_FLAG_2 = (1 << SCENERY_TYPE_WALL),
    SCENERY_GHOST_FLAG_3 = (1 << SCENERY_TYPE_LARGE),
    SCENERY_GHOST_FLAG_4 = (1 << SCENERY_TYPE_BANNER)
};

enum class ScatterToolDensity : uint8_t
{
    lowDensity,
    mediumDensity,
    highDensity
};

extern uint8_t gSceneryQuadrant;

extern money64 gSceneryPlaceCost;
extern ScenerySelection gSceneryPlaceObject;
extern int16_t gSceneryPlaceZ;
extern uint8_t gSceneryPlaceRotation;

extern uint8_t gSceneryGhostType;
extern CoordsXYZ gSceneryGhostPosition;
extern uint8_t gSceneryGhostWallRotation;

extern int16_t gSceneryShiftPressed;
extern int16_t gSceneryShiftPressX;
extern int16_t gSceneryShiftPressY;
extern int16_t gSceneryShiftPressZOffset;

extern int16_t gSceneryCtrlPressed;
extern int16_t gSceneryCtrlPressZ;

extern const CoordsXY SceneryQuadrantOffsets[];

void SceneryUpdateTile(const CoordsXY& sceneryPos);
void SceneryRemoveGhostToolPlacement();

bool IsSceneryAvailableToBuild(const ScenerySelection& item);

bool IsSceneryItemRestricted(const ScenerySelection& item);
void ClearRestrictedScenery();
void RestrictAllMiscScenery();
void MarkAllUnrestrictedSceneryAsInvented();
std::vector<ScenerySelection>& GetRestrictedScenery();
void SetSceneryItemRestricted(const ScenerySelection& item, bool on);
bool ObjectTypeCanBeRestricted(OpenRCT2::ObjectType objectType);

OpenRCT2::ObjectType GetObjectTypeFromSceneryType(uint8_t type);

// Zoo fork (D-2015): the primary colour the scenery tool presets when `item` is selected: a recolourable wall's
// colourSettings.defaultPrimary. nullopt for anything else (every upstream object), which keeps the tool's colour.
std::optional<OpenRCT2::Drawing::Colour> SceneryDefaultPrimaryColour(const ScenerySelection& item);
// Zoo fork (M17, D-2713): the primary colour the scenery window previews `item` in. The selected item, and anything
// without a default, shows the tool's colour; any other zoo fence shows its own default.
OpenRCT2::Drawing::Colour SceneryPreviewPrimaryColour(
    const ScenerySelection& item, const ScenerySelection& selected, OpenRCT2::Drawing::Colour toolColour);
uint8_t GetSceneryTypeFromObjectType(OpenRCT2::ObjectType type);
