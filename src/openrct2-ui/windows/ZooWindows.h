/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <openrct2/Identifiers.h>
#include <openrct2/localisation/StringIdType.h>
#include <openrct2/object/ObjectTypes.h>
#include <openrct2/world/Location.hpp>
#include <openrct2/interface/ScreenCoords.hpp>
#include <openrct2/zoo/ZooIdentifiers.h>
#include <string>
#include <vector>

namespace OpenRCT2
{
    struct WindowBase;
    struct Widget;
}

namespace OpenRCT2::Drawing
{
    struct RenderTarget;
}

namespace OpenRCT2::Zoo
{
    struct Animal;
    enum class AnimalState : uint8_t;
} // namespace OpenRCT2::Zoo

// Zoo fork windows (M2). Kept out of Windows.h so upstream merges stay clean.
namespace OpenRCT2::Ui::Windows
{
    // The "Zoo" toolbar window: species picker plus the animal placement tool.
    WindowBase* ZooAnimalPlaceOpen();
    void ZooAnimalPlaceToggle();
    // The toolbar button's picture: the first available species, drawn into the button.
    void ZooDrawToolbarIcon(Drawing::RenderTarget& rt, const ScreenCoordsXY& topLeft, const ScreenSize& size);
    // Drive the placement tool without a mouse (ZooUiShowcase).
    void ZooAnimalPlacePreview(const TileCoordsXY& tile);
    // The species card's rows as text and a way to pick the species (habitat info, D-3490).
    std::vector<std::string> ZooAnimalPlaceCardText(WindowBase& window);
    void ZooAnimalPlaceSelect(WindowBase& window, ObjectEntryIndex species);
    void ZooAnimalPlaceClick(const TileCoordsXY& tile);

    // One animal: needs bars, status, a viewport that follows it.
    WindowBase* ZooAnimalOpen(EntityId animal);
    // Hover text over an animal in the main view: its name and what it is doing.
    void ZooAnimalSetMapTooltip(EntityId animal);
    // Animal moves (D-3480): for the scripted showcase, what the pick-up button, a hover and a click on a tile do. The
    // pick-up presses the button; the hover is a cursor position, the drop a tile. Game actions take a tick to run.
    void ZooAnimalMovePickUp(EntityId animal);
    void ZooAnimalMoveHover(EntityId animal, const ScreenCoordsXY& cursor);
    void ZooAnimalMoveDrop(EntityId animal, const TileCoordsXY& tile);

    // One enclosure: size, animals, food stock, guest views, welfare.
    WindowBase* ZooEnclosureOpen(Zoo::EnclosureId enclosure);

    // What an open animal or enclosure window shows the player, as text: its info rows in order, then its button
    // or checkbox caption (the sell button; the breeding checkbox, prefixed "[x] " when ticked). Empty for any
    // other window. The M9 walk (ZooUiShowcaseM9.cpp) checks these.
    std::vector<std::string> ZooAnimalWindowText(WindowBase& window);
    std::vector<std::string> ZooEnclosureWindowText(WindowBase& window);
    // Switches an open enclosure window between its Overview and Habitat tabs (habitat info, D-3490); with the Habitat
    // tab shown, ZooEnclosureWindowText lists its rows.
    void ZooEnclosureShowTab(WindowBase& window, bool isHabitat);
    // A widget's caption, whether it holds a string id or a string.
    std::string ZooWidgetCaption(const Widget& widget);

    // "Capybara 12": species name and entity number (animals have no stored names yet).
    std::string ZooAnimalDisplayName(const Zoo::Animal& animal);
    StringId ZooAnimalStateString(Zoo::AnimalState state);

    // Players see enclosures numbered from 1. TODO: player-chosen names need a saved field (zoo chunk).
    inline uint16_t ZooEnclosureDisplayNumber(Zoo::EnclosureId enclosure)
    {
        return static_cast<uint16_t>(enclosure.ToUnderlying() + 1);
    }

    // Starts the scripted window showcase when ZOO_UI_SHOWCASE is set (ZooUiShowcase.cpp).
    void ZooUiShowcaseMaybeStart();
} // namespace OpenRCT2::Ui::Windows
