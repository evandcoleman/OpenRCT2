/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../zoo/ZooUiStringIds.h"
#include "Windows.h"
#include "ZooWindows.h"

#include <openrct2-ui/interface/Dropdown.h>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/config/Config.h>
#include <openrct2/drawing/ColourMap.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/PickupPeep.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/zoo/actions/AnimalMoveAction.h>
#include <openrct2/zoo/actions/AnimalRemoveAction.h>
#include <openrct2/zoo/actions/AnimalSellAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/presentation/AnimalLifeSummary.h>
#include <openrct2/zoo/presentation/AnimalWindowLines.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/MapSelection.h>
#include <openrct2/world/Park.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>

using namespace OpenRCT2::Drawing;
using OpenRCT2::Zoo::Animal;
using OpenRCT2::Zoo::AnimalState;

namespace OpenRCT2::Ui::Windows
{
    enum WindowZooAnimalWidgetIdx : WidgetIndex
    {
        WIDX_BACKGROUND,
        WIDX_TITLE,
        WIDX_CLOSE,
        WIDX_VIEWPORT,
        WIDX_LOCATE,
        WIDX_ENCLOSURE,
        WIDX_REMOVE,
        WIDX_PICKUP,
        WIDX_FULLNESS_LABEL,
        WIDX_FULLNESS_BAR,
        WIDX_WATER_LABEL,
        WIDX_WATER_BAR,
        WIDX_SPACE_LABEL,
        WIDX_SPACE_BAR,
        WIDX_ENRICHMENT_LABEL,
        WIDX_ENRICHMENT_BAR,
        WIDX_HEALTH_LABEL,
        WIDX_HEALTH_BAR,
        WIDX_WELFARE_LABEL,
        WIDX_WELFARE_BAR,
        WIDX_SELL,
    };

    // One row per need, then the composite welfare row (D-1001).
    static constexpr int32_t kNeedRows = 6;
    static constexpr ScreenSize kWindowSize = { 220, 348 };
    static constexpr ScreenSize kButtonSize = { 24, 24 };
    static constexpr int32_t kViewportHeight = 96;
    static constexpr int32_t kInfoTop = 17 + kViewportHeight + 4;
    static constexpr int32_t kLineHeight = kListRowHeight + 2;
    // Species, home, life (M9), expecting (M9), condition and escape (M11, D-2115), status and thoughts lines, then the
    // "Needs:" heading; the bars follow it, then the sell button.
    static constexpr int32_t kInfoLines = 9;
    static constexpr int32_t kNeedsTop = kInfoTop + kLineHeight * kInfoLines;
    static constexpr int32_t kSellTop = kNeedsTop + kLineHeight * kNeedRows + 2;
    static constexpr int32_t kSellHeight = 14;
    static_assert(kSellTop + kSellHeight + 4 <= kWindowSize.height, "need bars and the sell button fit in the window");
    static constexpr int32_t kBarLeft = 82;
    static constexpr int32_t kBarWidth = kWindowSize.width - kBarLeft - 6;
    // Below this percentage a bar blinks, as the guest window's hunger bar does.
    static constexpr uint8_t kLowNeedBlinkPercent = 30;

    // clang-format off
    static constexpr auto _zooAnimalWidgets = makeWidgets(
        makeWindowShim(STR_ZOO_THEME_ANIMAL, kWindowSize),
        makeWidget     ({ 3, 17 },                                      { kWindowSize.width - 32, kViewportHeight }, WidgetType::viewport, WindowColour::secondary),
        makeWidget     ({ kWindowSize.width - 26, 17 },                 kButtonSize,                                 WidgetType::flatBtn,  WindowColour::secondary, ImageId(SPR_LOCATE),   STR_LOCATE_SUBJECT_TIP),
        makeWidget     ({ kWindowSize.width - 26, 17 + 24 },            kButtonSize,                                 WidgetType::flatBtn,  WindowColour::secondary, ImageId(SPR_MAP),      STR_ZOO_SHOW_ENCLOSURE_TIP),
        makeWidget     ({ kWindowSize.width - 26, 17 + 48 },            kButtonSize,                                 WidgetType::flatBtn,  WindowColour::secondary, ImageId(SPR_DEMOLISH), STR_ZOO_REMOVE_ANIMAL_TIP),
        makeWidget     ({ kWindowSize.width - 26, 17 + 72 },            kButtonSize,                                 WidgetType::flatBtn,  WindowColour::secondary, ImageId(SPR_PICKUP_BTN), STR_ZOO_MOVE_ANIMAL_TIP),
        makeWidget     ({ 6, kNeedsTop },                       { kBarLeft - 8, 10 }, WidgetType::label, WindowColour::secondary, STR_ZOO_NEED_FULLNESS),
        makeProgressBar({ kBarLeft, kNeedsTop },                { kBarWidth, 10 },    Drawing::Colour::brightGreen, 0, kLowNeedBlinkPercent),
        makeWidget     ({ 6, kNeedsTop + kLineHeight },         { kBarLeft - 8, 10 }, WidgetType::label, WindowColour::secondary, STR_ZOO_NEED_WATER),
        makeProgressBar({ kBarLeft, kNeedsTop + kLineHeight },  { kBarWidth, 10 },    Drawing::Colour::brightGreen, 0, kLowNeedBlinkPercent),
        makeWidget     ({ 6, kNeedsTop + kLineHeight * 2 },     { kBarLeft - 8, 10 }, WidgetType::label, WindowColour::secondary, STR_ZOO_NEED_SPACE),
        makeProgressBar({ kBarLeft, kNeedsTop + kLineHeight * 2 }, { kBarWidth, 10 }, Drawing::Colour::brightGreen, 0, kLowNeedBlinkPercent),
        makeWidget     ({ 6, kNeedsTop + kLineHeight * 3 },     { kBarLeft - 8, 10 }, WidgetType::label, WindowColour::secondary, STR_ZOO_NEED_ENRICHMENT),
        makeProgressBar({ kBarLeft, kNeedsTop + kLineHeight * 3 }, { kBarWidth, 10 }, Drawing::Colour::brightGreen, 0, kLowNeedBlinkPercent),
        makeWidget     ({ 6, kNeedsTop + kLineHeight * 4 },     { kBarLeft - 8, 10 }, WidgetType::label, WindowColour::secondary, STR_ZOO_NEED_HEALTH),
        makeProgressBar({ kBarLeft, kNeedsTop + kLineHeight * 4 }, { kBarWidth, 10 }, Drawing::Colour::brightGreen, 0, kLowNeedBlinkPercent),
        makeWidget     ({ 6, kNeedsTop + kLineHeight * 5 },     { kBarLeft - 8, 10 }, WidgetType::label, WindowColour::secondary, STR_ZOO_NEED_WELFARE),
        makeProgressBar({ kBarLeft, kNeedsTop + kLineHeight * 5 }, { kBarWidth, 10 }, Drawing::Colour::brightGreen, 0, kLowNeedBlinkPercent),
        makeWidget     ({ 6, kSellTop },                        { kWindowSize.width - 12, kSellHeight }, WidgetType::button, WindowColour::secondary, STR_ZOO_SELL_ANIMAL_FREE, STR_ZOO_SELL_ANIMAL_TIP)
    );
    // clang-format on

    StringId ZooAnimalStateString(AnimalState state)
    {
        switch (state)
        {
            case AnimalState::idle:
                return STR_ZOO_ANIMAL_STATE_IDLE;
            case AnimalState::roaming:
                return STR_ZOO_ANIMAL_STATE_ROAMING;
            case AnimalState::goingToFood:
                return STR_ZOO_ANIMAL_STATE_GOING_TO_FOOD;
            case AnimalState::eating:
                return STR_ZOO_ANIMAL_STATE_EATING;
            case AnimalState::unhoused:
                return STR_ZOO_ANIMAL_STATE_UNHOUSED;
            case AnimalState::goingToWater:
                return STR_ZOO_ANIMAL_STATE_GOING_TO_WATER;
            case AnimalState::drinking:
                return STR_ZOO_ANIMAL_STATE_DRINKING;
            case AnimalState::sedated:
                return STR_ZOO_ANIMAL_STATE_SEDATED;
            case AnimalState::led:
                return STR_ZOO_ANIMAL_STATE_LED;
            case AnimalState::beingTreated:
                return STR_ZOO_ANIMAL_STATE_BEING_TREATED;
            case AnimalState::flying:
                return STR_ZOO_ANIMAL_STATE_FLYING;
            case AnimalState::goingToGuest:
                return STR_ZOO_ANIMAL_STATE_GOING_TO_GUEST;
            case AnimalState::meeting:
                return STR_ZOO_ANIMAL_STATE_MEETING;
            case AnimalState::count:
                break;
        }
        return kStringIdEmpty;
    }

    static StringId ZooAnimalThoughtString(OpenRCT2::Zoo::AnimalThought thought)
    {
        using OpenRCT2::Zoo::AnimalThought;
        switch (thought)
        {
            case AnimalThought::escaped:
                return STR_ZOO_ANIMAL_THOUGHT_ESCAPED;
            case AnimalThought::hungry:
                return STR_ZOO_ANIMAL_THOUGHT_HUNGRY;
            case AnimalThought::thirsty:
                return STR_ZOO_ANIMAL_THOUGHT_THIRSTY;
            case AnimalThought::unwell:
                return STR_ZOO_ANIMAL_THOUGHT_UNWELL;
            case AnimalThought::cramped:
                return STR_ZOO_ANIMAL_THOUGHT_CRAMPED;
            case AnimalThought::bored:
                return STR_ZOO_ANIMAL_THOUGHT_BORED;
            case AnimalThought::homesick:
                return STR_ZOO_ANIMAL_THOUGHT_HOMESICK;
            case AnimalThought::stressed:
                return STR_ZOO_ANIMAL_THOUGHT_STRESSED;
            case AnimalThought::content:
                return STR_ZOO_ANIMAL_THOUGHT_CONTENT;
            case AnimalThought::elderly:
                return STR_ZOO_ANIMAL_THOUGHT_ELDERLY;
            case AnimalThought::expecting:
                return STR_ZOO_ANIMAL_THOUGHT_EXPECTING;
            case AnimalThought::ill:
                return STR_ZOO_ANIMAL_THOUGHT_ILL;
            case AnimalThought::injured:
                return STR_ZOO_ANIMAL_THOUGHT_INJURED;
            case AnimalThought::count:
                break;
        }
        return kStringIdEmpty;
    }

    static StringId ZooWindowThoughtString(const OpenRCT2::Zoo::WindowThought& thought)
    {
        using OpenRCT2::Zoo::WindowThoughtKind;
        switch (thought.kind)
        {
            case WindowThoughtKind::sedated:
                return STR_ZOO_ANIMAL_THOUGHT_SEDATED;
            case WindowThoughtKind::ledHome:
                return STR_ZOO_ANIMAL_THOUGHT_LED_HOME;
            case WindowThoughtKind::need:
                break;
        }
        return ZooAnimalThoughtString(thought.thought);
    }

    // Every current thought, most pressing first, as one line (D-1011). An escapee being taken back thinks only of
    // that (M13, D-2306).
    static std::string ZooAnimalThoughtsLine(
        const Animal& animal, const OpenRCT2::Zoo::AnimalObject* species, OpenRCT2::Zoo::EscapeStatus escape)
    {
        std::string line;
        for (const auto& thought : OpenRCT2::Zoo::WindowThoughtsOf(animal, species, escape))
        {
            if (!line.empty())
                line += " / ";
            line += FormatStringID(ZooWindowThoughtString(thought));
        }
        return line;
    }

    static const OpenRCT2::Zoo::AnimalObject* SpeciesOf(const Animal& animal)
    {
        return GetContext()->GetObjectManager().GetLoadedObject<OpenRCT2::Zoo::AnimalObject>(animal.speciesIndex);
    }

    std::string ZooAnimalDisplayName(const Animal& animal)
    {
        // TODO(M9): animals get stored names (Animal::nameIndex is always 0 today).
        const auto* species = SpeciesOf(animal);
        const auto speciesName = species != nullptr ? std::string(species->GetName()) : std::string("?");
        return FormatStringID(STR_ZOO_ANIMAL_NAME, speciesName.c_str(), static_cast<int32_t>(animal.id.ToUnderlying()));
    }

    static StringId SexString(OpenRCT2::Zoo::AnimalSex sex)
    {
        return sex == OpenRCT2::Zoo::AnimalSex::male ? STR_ZOO_SEX_MALE : STR_ZOO_SEX_FEMALE;
    }

    static StringId StageString(OpenRCT2::Zoo::LifeStage stage)
    {
        switch (stage)
        {
            case OpenRCT2::Zoo::LifeStage::juvenile:
                return STR_ZOO_STAGE_JUVENILE;
            case OpenRCT2::Zoo::LifeStage::elder:
                return STR_ZOO_STAGE_ELDER;
            default:
                return STR_ZOO_STAGE_ADULT;
        }
    }

    static uint8_t NeedPercent(uint8_t value)
    {
        return static_cast<uint8_t>((value * 100) / Animal::kMaxNeed);
    }

    class ZooAnimalWindow final : public Window
    {
    private:
        std::string _title;
        std::string _speciesName;
        std::string _thoughts;
        std::string _sellText;
        OpenRCT2::Zoo::AnimalLifeSummary _life;
        // Animal moves (D-3480): this window holds the pick-up tool, with the animal in the player's hand.
        bool _carrying{};
        std::optional<TileCoordsXY> _hoverTile;
        // The scripted showcase's cursor: while set it stands in for the mouse, which the input loop reports every frame.
        std::optional<ScreenCoordsXY> _scriptedCursor;

        Animal* GetAnimal() const
        {
            return getGameState().entities.getEntity<Animal>(EntityId::FromUnderlying(number));
        }

        void CreateViewport()
        {
            const auto& viewportWidget = widgets[WIDX_VIEWPORT];
            ViewportCreate(
                *this, windowPos + ScreenCoordsXY{ viewportWidget.left + 1, viewportWidget.top + 1 },
                viewportWidget.width() - 2, viewportWidget.height() - 2, Focus(EntityId::FromUnderlying(number)));
            if (viewport != nullptr && Config::Get().general.alwaysShowGridlines)
                viewport->flags.set(ViewportFlag::gridlines);
            flags |= WindowFlag::noScrolling;
            invalidate();
        }

        void ShowLocateDropdown()
        {
            const auto& widget = widgets[WIDX_LOCATE];
            gDropdown.items[0] = Dropdown::PlainMenuLabel(STR_LOCATE_SUBJECT_TIP);
            gDropdown.items[1] = Dropdown::PlainMenuLabel(STR_FOLLOW_SUBJECT_TIP);
            WindowDropdownShowText(
                { windowPos.x + widget.left, windowPos.y + widget.top }, widget.height(), colours[1],
                { Dropdown::Flag::autoClose }, 2);
            gDropdown.defaultIndex = 0;
        }

        struct InfoLine
        {
            int32_t row{};
            StringId format{};
            Formatter ft;
        };

        void DrawInfoLine(RenderTarget& rt, const InfoLine& line)
        {
            const auto pos = windowPos + ScreenCoordsXY{ 6, kInfoTop + kLineHeight * line.row };
            drawTextEllipsised(rt, pos, width - 12, line.format, line.ft);
        }

    public:
        void onOpen() override
        {
            setWidgets(_zooAnimalWidgets);
            WindowInitScrollWidgets(*this);
        }

        void initialise(EntityId animalId)
        {
            number = animalId.ToUnderlying();
            CreateViewport();
        }

        void onMouseDown(WidgetIndex widgetIndex) override
        {
            if (widgetIndex == WIDX_LOCATE)
                ShowLocateDropdown();
        }

        void onDropdown(WidgetIndex widgetIndex, int32_t dropdownIndex) override
        {
            if (widgetIndex != WIDX_LOCATE || dropdownIndex == -1)
                return;
            if (dropdownIndex == 0)
            {
                scrollToViewport();
                return;
            }
            auto* main = WindowGetMain();
            if (main != nullptr)
                WindowFollowSprite(*main, EntityId::FromUnderlying(number));
        }

        void onClose() override
        {
            if (isToolActive(classification, number))
                ToolCancel();
            ClearCarryVisuals();
        }

        void ClearCarryVisuals()
        {
            gMapSelectFlags.unset(MapSelectFlag::enable, MapSelectFlag::enableConstruct, MapSelectFlag::green);
            MapSelection::clearSelectedTiles();
            _hoverTile.reset();
            _scriptedCursor.reset();
            Drawing::pickupPeepClear();
        }

        // Picks the animal up; on success the window takes the picker tool and the animal follows the cursor.
        void PickUp()
        {
            const auto animalId = EntityId::FromUnderlying(number);
            auto action = OpenRCT2::Zoo::AnimalMoveAction(OpenRCT2::Zoo::AnimalMoveStep::pickUp, animalId);
            action.SetCallback([animalId](const GameActions::GameAction*, const GameActions::Result* result) {
                if (result->error != GameActions::Status::ok)
                    return;
                auto* w = GetWindowManager()->FindByNumber(WindowClass::zooAnimal, animalId.ToUnderlying());
                if (w != nullptr)
                {
                    static_cast<ZooAnimalWindow*>(w)->BeginCarry();
                    return;
                }
                // The window closed while the pickup was in flight (multiplayer round trip): nothing is left to carry
                // or to abort the tool, so put the animal back (D-3486).
                auto cancel = OpenRCT2::Zoo::AnimalMoveAction(OpenRCT2::Zoo::AnimalMoveStep::cancel, animalId);
                GameActions::Execute(&cancel, getGameState());
            });
            GameActions::Execute(&action, getGameState());
        }

        void BeginCarry()
        {
            _carrying = true;
            ToolSet(*this, WIDX_PICKUP, Tool::picker);
        }

        static std::optional<TileCoordsXY> TileUnderCursor(const ScreenCoordsXY& screenCoords)
        {
            const auto mapCoords = ScreenGetMapXY(screenCoords, nullptr);
            if (!mapCoords.has_value() || !MapIsLocationValid(*mapCoords))
                return std::nullopt;
            return TileCoordsXY(*mapCoords);
        }

        // The tile under the cursor, or the whole pen it would join in green when it is somewhere the animal can go.
        void HighlightDrop(const TileCoordsXY& tile)
        {
            if (_hoverTile == tile)
                return;
            ClearCarryVisualsKeepCursor();
            _hoverTile = tile;
            const auto* animal = GetAnimal();
            if (animal == nullptr)
                return;
            const auto check = OpenRCT2::Zoo::CheckAnimalPlacement(
                OpenRCT2::Zoo::EnclosureMapView{}, tile, {},
                OpenRCT2::Zoo::SpeciesPlacementAt(
                    OpenRCT2::Zoo::GetZooState(getGameState()), tile, animal->speciesIndex,
                    [](ObjectEntryIndex index) {
                        return GetContext()->GetObjectManager().GetLoadedObject<OpenRCT2::Zoo::AnimalObject>(index);
                    }));
            if (check.enclosed)
            {
                for (const auto& regionTile : check.tiles)
                    MapSelection::addSelectedTile(regionTile.toCoordsXY());
                gMapSelectFlags.set(MapSelectFlag::enableConstruct, MapSelectFlag::green);
                return;
            }
            gMapSelectType = MapSelectType::full;
            gMapSelectPositionA = tile.toCoordsXY();
            gMapSelectPositionB = tile.toCoordsXY();
            gMapSelectFlags.set(MapSelectFlag::enable);
        }

        void ClearCarryVisualsKeepCursor()
        {
            gMapSelectFlags.unset(MapSelectFlag::enable, MapSelectFlag::enableConstruct, MapSelectFlag::green);
            MapSelection::clearSelectedTiles();
            _hoverTile.reset();
        }

        void ScriptCursor(const ScreenCoordsXY& cursor)
        {
            _scriptedCursor = cursor;
            onToolUpdate(WIDX_PICKUP, cursor);
        }

        void onToolUpdate(WidgetIndex widgetIndex, const ScreenCoordsXY& mouseCoords) override
        {
            if (widgetIndex != WIDX_PICKUP || !_carrying)
                return;
            const auto screenCoords = _scriptedCursor.value_or(mouseCoords);
            const auto* animal = GetAnimal();
            const auto* species = animal != nullptr ? SpeciesOf(*animal) : nullptr;
            Drawing::pickupPeepClear();
            if (species != nullptr)
            {
                Drawing::pickupPeepSetPosition({ screenCoords.x - 1, screenCoords.y + 16 });
                // Facing the viewer, as upstream hangs a peep from the cursor.
                Drawing::pickupPeepSetImage(
                    animal->getImage(*species, 0), Drawing::Colour::black, Drawing::Colour::black);
            }
            const auto tile = TileUnderCursor(screenCoords);
            if (!tile.has_value())
            {
                ClearCarryVisualsKeepCursor();
                return;
            }
            HighlightDrop(*tile);
        }

        void onToolDown(WidgetIndex widgetIndex, const ScreenCoordsXY& screenCoords) override
        {
            if (widgetIndex != WIDX_PICKUP || !_carrying)
                return;
            const auto tile = TileUnderCursor(screenCoords);
            if (!tile.has_value())
                return;
            DropAt(*tile);
        }

        // A refused drop shows the game's usual refusal and leaves the animal in hand.
        void DropAt(const TileCoordsXY& tile)
        {
            const auto animalId = EntityId::FromUnderlying(number);
            auto action = OpenRCT2::Zoo::AnimalMoveAction(
                OpenRCT2::Zoo::AnimalMoveStep::place, animalId, tile.toCoordsXY());
            action.SetCallback([animalId](const GameActions::GameAction*, const GameActions::Result* result) {
                if (result->error != GameActions::Status::ok)
                    return;
                auto* w = GetWindowManager()->FindByNumber(WindowClass::zooAnimal, animalId.ToUnderlying());
                if (w != nullptr)
                    static_cast<ZooAnimalWindow*>(w)->EndCarry();
            });
            GameActions::Execute(&action, getGameState());
            _hoverTile.reset();
        }

        void EndCarry()
        {
            _carrying = false;
            ClearCarryVisuals();
            ToolCancel();
        }

        // Esc, a right-click, another tool or closing the window: the animal goes back where it stood.
        void onToolAbort(WidgetIndex widgetIndex) override
        {
            if (widgetIndex != WIDX_PICKUP || !_carrying)
                return;
            _carrying = false;
            ClearCarryVisuals();
            const auto* animal = GetAnimal();
            if (animal == nullptr || !animal->isHeld())
                return;
            auto action = OpenRCT2::Zoo::AnimalMoveAction(
                OpenRCT2::Zoo::AnimalMoveStep::cancel, EntityId::FromUnderlying(number));
            GameActions::Execute(&action, getGameState());
        }

        void onMouseUp(WidgetIndex widgetIndex) override
        {
            auto* animal = GetAnimal();
            switch (widgetIndex)
            {
                case WIDX_CLOSE:
                    close();
                    break;
                case WIDX_ENCLOSURE:
                    if (animal != nullptr && !animal->enclosure.IsNull())
                        ZooEnclosureOpen(animal->enclosure);
                    break;
                case WIDX_PICKUP:
                    if (animal != nullptr && !_carrying)
                        PickUp();
                    break;
                case WIDX_REMOVE:
                    if (animal != nullptr)
                    {
                        auto action = OpenRCT2::Zoo::AnimalRemoveAction(animal->id);
                        GameActions::Execute(&action, getGameState());
                    }
                    break;
                case WIDX_SELL:
                    if (animal != nullptr)
                    {
                        auto action = OpenRCT2::Zoo::AnimalSellAction(animal->id);
                        GameActions::Execute(&action, getGameState());
                    }
                    break;
            }
        }

        void onUpdate() override
        {
            if (GetAnimal() == nullptr)
            {
                close();
                return;
            }
            // Needs change every 128 ticks; the viewport follows the animal on its own.
            if (currentFrame++ % 16 == 0)
                invalidate();
        }

        void onViewportRotate() override
        {
            removeViewport();
            CreateViewport();
        }

        void onPrepareDraw() override
        {
            const auto* animal = GetAnimal();
            if (animal == nullptr)
                return;

            _title = ZooAnimalDisplayName(*animal);
            widgets[WIDX_TITLE].setString(_title.c_str());
            const auto* species = SpeciesOf(*animal);
            _speciesName = species != nullptr ? std::string(species->GetName()) : std::string();
            const auto& gameState = getGameState();
            _life = OpenRCT2::Zoo::SummariseAnimalLife(*animal, species, !gameState.park.flags.has(ParkFlag::noMoney));
            _thoughts = ZooAnimalThoughtsLine(*animal, species, _life.escape);
            if (gameState.park.flags.has(ParkFlag::noMoney))
                widgets[WIDX_SELL].setString(STR_ZOO_SELL_ANIMAL_FREE);
            else
            {
                _sellText = FormatStringID(STR_ZOO_SELL_ANIMAL, _life.saleValue);
                widgets[WIDX_SELL].setString(_sellText.c_str());
            }

            setWidgetDisabled(WIDX_ENCLOSURE, animal->enclosure.IsNull());
            // Animal moves (D-3480): the button says why it is off when an encounter or a carer has the animal.
            using PickupBlock = Animal::PickupBlock;
            const auto block = animal->pickupBlock();
            setWidgetDisabled(WIDX_PICKUP, block != PickupBlock::none && !_carrying);
            widgets[WIDX_PICKUP].tooltip = block == PickupBlock::encounter ? STR_ZOO_MOVE_BLOCKED_ENCOUNTER_TIP
                : block == PickupBlock::care                              ? STR_ZOO_MOVE_BLOCKED_CARE_TIP
                                                                          : STR_ZOO_MOVE_ANIMAL_TIP;
            const auto needs = animal->needs();
            widgetProgressBarSetNewPercentage(widgets[WIDX_FULLNESS_BAR], NeedPercent(needs.food));
            widgetProgressBarSetNewPercentage(widgets[WIDX_WATER_BAR], NeedPercent(needs.water));
            widgetProgressBarSetNewPercentage(widgets[WIDX_SPACE_BAR], NeedPercent(needs.space));
            widgetProgressBarSetNewPercentage(widgets[WIDX_ENRICHMENT_BAR], NeedPercent(needs.enrichment));
            widgetProgressBarSetNewPercentage(widgets[WIDX_HEALTH_BAR], NeedPercent(needs.health));
            widgetProgressBarSetNewPercentage(widgets[WIDX_WELFARE_BAR], NeedPercent(animal->welfare));
        }

        void onDraw(RenderTarget& rt) override
        {
            drawWidgets(rt);
            if (viewport != nullptr)
                WindowDrawViewport(rt, *this);

            for (const auto& line : infoLines())
                DrawInfoLine(rt, line);
        }

        // What the info rows say, from the state onPrepareDraw cached; the expecting row only during a pregnancy.
        std::vector<InfoLine> infoLines() const
        {
            const auto* animal = GetAnimal();
            if (animal == nullptr)
                return {};

            std::vector<InfoLine> lines;
            auto ft = Formatter();
            ft.Add<const char*>(_speciesName.c_str());
            lines.push_back({ 0, STR_ZOO_ANIMAL_SPECIES, ft });

            ft = Formatter();
            using OpenRCT2::Zoo::HomeLineKind;
            const auto home = OpenRCT2::Zoo::HomeLineOf(*animal, _life.escape, OpenRCT2::Zoo::GetZooState(getGameState()).enclosures);
            switch (home.kind)
            {
                case HomeLineKind::none:
                    lines.push_back({ 1, STR_ZOO_ANIMAL_HOME_NONE, ft });
                    break;
                case HomeLineKind::pen:
                    ft.Add<uint16_t>(ZooEnclosureDisplayNumber(home.pen));
                    lines.push_back({ 1, STR_ZOO_ANIMAL_HOME, ft });
                    break;
                case HomeLineKind::takenBackToPen:
                    ft.Add<uint16_t>(ZooEnclosureDisplayNumber(home.pen));
                    lines.push_back({ 1, STR_ZOO_ANIMAL_HOME_TAKEN_BACK_PEN, ft });
                    break;
                case HomeLineKind::takenBack:
                    lines.push_back({ 1, STR_ZOO_ANIMAL_HOME_TAKEN_BACK, ft });
                    break;
            }

            ft = Formatter();
            if (_life.hasLifecycle)
            {
                ft.Add<StringId>(SexString(_life.sex));
                ft.Add<StringId>(StageString(_life.stage));
                ft.Add<uint16_t>(_life.ageDays);
                lines.push_back({ 2, STR_ZOO_ANIMAL_LIFE, ft });
            }
            else
            {
                lines.push_back({ 2, STR_ZOO_ANIMAL_LIFE_NONE, ft });
            }

            if (_life.daysToBirth.has_value())
            {
                ft = Formatter();
                ft.Add<uint16_t>(_life.expectedYoung);
                ft.Add<uint16_t>(*_life.daysToBirth);
                lines.push_back({ 3, STR_ZOO_ANIMAL_EXPECTING, ft });
            }

            AddCareLines(lines);

            ft = Formatter();
            ft.Add<StringId>(ZooAnimalStateString(animal->state));
            lines.push_back({ 6, STR_ZOO_ANIMAL_DOING, ft });

            ft = Formatter();
            ft.Add<const char*>(_thoughts.c_str());
            lines.push_back({ 7, STR_ZOO_ANIMAL_THOUGHTS, ft });

            lines.push_back({ 8, STR_ZOO_NEEDS_HEADING, Formatter() });
            return lines;
        }

        // M11 (D-2115): the condition row only while ill, injured or being treated; the escape row only while loose.
        void AddCareLines(std::vector<InfoLine>& lines) const
        {
            using OpenRCT2::Zoo::CareStatus;
            using OpenRCT2::Zoo::EscapeStatus;
            auto ft = Formatter();
            switch (_life.care)
            {
                case CareStatus::ill:
                    ft.Add<uint16_t>(_life.conditionDay);
                    lines.push_back({ 4, STR_ZOO_ANIMAL_CONDITION_ILL, ft });
                    break;
                case CareStatus::injured:
                    lines.push_back({ 4, STR_ZOO_ANIMAL_CONDITION_INJURED, ft });
                    break;
                case CareStatus::beingTreated:
                    lines.push_back({ 4, STR_ZOO_ANIMAL_CONDITION_TREATED, ft });
                    break;
                case CareStatus::healthy:
                    break;
            }

            ft = Formatter();
            switch (_life.escape)
            {
                case EscapeStatus::escaped:
                    ft.Add<uint16_t>(_life.escapeDay);
                    ft.Add<uint16_t>(_life.escapeDeadlineDays);
                    lines.push_back({ 5, STR_ZOO_ANIMAL_ESCAPED_DAY, ft });
                    break;
                case EscapeStatus::sedated:
                    lines.push_back({ 5, STR_ZOO_ANIMAL_ESCAPED_SEDATED, ft });
                    break;
                case EscapeStatus::ledHome:
                    lines.push_back({ 5, STR_ZOO_ANIMAL_ESCAPED_LED, ft });
                    break;
                case EscapeStatus::housed:
                    break;
            }
        }

        // The rows as text, then the sell button's caption (ZooAnimalWindowText).
        std::vector<std::string> text()
        {
            onPrepareDraw();
            std::vector<std::string> out;
            for (const auto& line : infoLines())
                out.push_back(FormatStringIDLegacy(line.format, line.ft.Data()));
            out.push_back(ZooWidgetCaption(widgets[WIDX_SELL]));
            return out;
        }
    };

    std::string ZooWidgetCaption(const Widget& widget)
    {
        if (widget.flags.has(WidgetFlag::textIsString))
            return widget.string != nullptr ? std::string(widget.string) : std::string();
        return widget.text == kStringIdNone ? std::string() : FormatStringID(widget.text);
    }

    std::vector<std::string> ZooAnimalWindowText(WindowBase& window)
    {
        if (window.classification != WindowClass::zooAnimal)
            return {};
        return static_cast<ZooAnimalWindow&>(window).text();
    }

    // Public for the scripted showcase: what clicking the pick-up button, hovering a tile and clicking it do.
    void ZooAnimalMovePickUp(EntityId animalId)
    {
        auto* w = GetWindowManager()->FindByNumber(WindowClass::zooAnimal, animalId.ToUnderlying());
        if (w != nullptr && w->classification == WindowClass::zooAnimal)
            static_cast<ZooAnimalWindow&>(*w).PickUp();
    }

    void ZooAnimalMoveHover(EntityId animalId, const ScreenCoordsXY& cursor)
    {
        auto* w = GetWindowManager()->FindByNumber(WindowClass::zooAnimal, animalId.ToUnderlying());
        if (w != nullptr)
            static_cast<ZooAnimalWindow&>(*w).ScriptCursor(cursor);
    }

    void ZooAnimalMoveDrop(EntityId animalId, const TileCoordsXY& tile)
    {
        auto* w = GetWindowManager()->FindByNumber(WindowClass::zooAnimal, animalId.ToUnderlying());
        if (w != nullptr)
            static_cast<ZooAnimalWindow&>(*w).DropAt(tile);
    }

    void ZooAnimalSetMapTooltip(EntityId animalId)
    {
        const auto* animal = getGameState().entities.getEntity<Animal>(animalId);
        if (animal == nullptr)
            return;
        // The tooltip keeps the raw char pointer until the next hover, so the text must outlive this call.
        static std::string tooltipName;
        tooltipName = ZooAnimalDisplayName(*animal);
        auto ft = Formatter();
        ft.Add<StringId>(STR_ZOO_ANIMAL_MAP_TIP);
        ft.Add<const char*>(tooltipName.c_str());
        ft.Add<StringId>(ZooAnimalStateString(animal->state));
        SetMapTooltip(ft);
    }

    WindowBase* ZooAnimalOpen(EntityId animalId)
    {
        auto* windowMgr = GetWindowManager();
        auto* existing = windowMgr->BringToFrontByNumber(WindowClass::zooAnimal, animalId.ToUnderlying());
        if (existing != nullptr)
            return existing;

        if (getGameState().entities.getEntity<Animal>(animalId) == nullptr)
            return nullptr;

        auto* w = windowMgr->Create<ZooAnimalWindow>(WindowClass::zooAnimal, kWindowSize, {});
        if (w != nullptr)
            w->initialise(animalId);
        return w;
    }
} // namespace OpenRCT2::Ui::Windows
