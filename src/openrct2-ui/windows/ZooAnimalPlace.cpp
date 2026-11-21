/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "../zoo/ZooUiStringIds.h"
#include "ZooHabitatDraw.h"
#include "ZooWindows.h"

#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/audio/Audio.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/ColourMap.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/object/ObjectList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Map.h>
#include <openrct2/world/MapSelection.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/zoo/actions/AnimalPlaceAction.h>
#include <openrct2/zoo/enclosure/EnclosureMapView.h>
#include <openrct2/zoo/enclosure/PlacementCheck.h>
#include <openrct2/zoo/object/AnimalObject.h>
#include <openrct2/zoo/presentation/HabitatNeeds.h>
#include <openrct2/zoo/presentation/HabitatStringIds.h>
#include <openrct2/zoo/presentation/HabitatText.h>
#include <openrct2/zoo/research/AnimalResearch.h>
#include <optional>
#include <vector>

using namespace OpenRCT2::Drawing;

namespace OpenRCT2::Ui::Windows
{
    enum WindowZooAnimalPlaceWidgetIdx : WidgetIndex
    {
        WIDX_BACKGROUND,
        WIDX_TITLE,
        WIDX_CLOSE,
        WIDX_SPECIES_LIST,
        WIDX_PREVIEW,
    };

    // M5: 24 px taller for the placement warning under the hint. Habitat info (D-3490) adds the species card between the
    // preview and the hint: room for eight rows, and 60 px wider so its longest rows fit.
    static constexpr int32_t kCardHeight = 104;
    static constexpr ScreenSize kWindowSize = { 300, 250 + kCardHeight };
    static constexpr int32_t kListTop = 17;
    static constexpr int32_t kListHeight = 96;
    static constexpr int32_t kPreviewTop = kListTop + kListHeight + 4;
    static constexpr ScreenSize kPreviewSize = { 72, 72 };
    static constexpr int32_t kCardTop = kPreviewTop + 72 + 4;
    static constexpr int32_t kPriceColumnWidth = 60;

    // clang-format off
    static constexpr auto _zooAnimalPlaceWidgets = makeWidgets(
        makeWindowShim(STR_ZOO_ANIMALS_TITLE, kWindowSize),
        makeWidget({ 3, kListTop },    { kWindowSize.width - 6, kListHeight }, WidgetType::scroll, WindowColour::secondary, SCROLL_VERTICAL, STR_ZOO_SPECIES_LIST_TIP),
        makeWidget({ 3, kPreviewTop }, kPreviewSize,                          WidgetType::frame,  WindowColour::secondary)
    );
    // clang-format on

    // The species chosen last time, so reopening the window keeps it.
    static ObjectEntryIndex _lastSpecies = kObjectEntryIndexNull;

    class ZooAnimalPlaceWindow final : public Window
    {
    private:
        std::vector<ObjectEntryIndex> _species;
        ObjectEntryIndex _selected = kObjectEntryIndexNull;
        std::optional<size_t> _highlightedRow;
        std::optional<TileCoordsXY> _hoverTile;
        // Warning or species-specific error for the tile under the cursor (M5), drawn under the hint.
        StringId _hoverNotice = kStringIdNone;
        // What the selected species wants of its home (habitat info, D-3490): targets only, no pen is chosen yet.
        std::vector<Zoo::HabitatLine> _card;

        static const OpenRCT2::Zoo::AnimalObject* GetSpecies(ObjectEntryIndex index)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<OpenRCT2::Zoo::AnimalObject>(index);
        }

        void RefreshSpecies()
        {
            const auto speciesBefore = _species;
            const auto selectedBefore = _selected;
            // Species still waiting in research (D-1705) and tank species (M24, D-3423) are hidden.
            _species = OpenRCT2::Zoo::MapPlacementSpecies(
                getObjectEntryGroupCount(ObjectType::animal), GetSpecies,
                [](ObjectEntryIndex index) { return OpenRCT2::Zoo::IsSpeciesAvailable(getGameState(), index); });

            const auto stillLoaded = std::find(_species.begin(), _species.end(), _selected) != _species.end();
            if (!stillLoaded)
                _selected = _species.empty() ? kObjectEntryIndexNull : _species.front();
            _lastSpecies = _selected;
            if (_species != speciesBefore || _selected != selectedBefore)
                RefreshCard();
        }

        void RefreshCard()
        {
            _card.clear();
            const auto* species = GetSpecies(_selected);
            if (species == nullptr)
                return;
            const auto names = LoadedHabitatNames();
            for (const auto& row : Zoo::DescribeSpeciesTargets(species->getSpecies().habitat, _selected, _species, GetSpecies))
                _card.push_back(Zoo::DescribeLine(row, names));
        }

        void ClearHighlight()
        {
            gMapSelectFlags.unset(MapSelectFlag::enable, MapSelectFlag::enableConstruct, MapSelectFlag::green);
            MapSelection::clearSelectedTiles();
            _hoverTile.reset();
            if (_hoverNotice != kStringIdNone)
            {
                _hoverNotice = kStringIdNone;
                invalidate();
            }
        }

        // Highlights the whole enclosure under the cursor in green, or just the tile when it is not one.
        void HighlightPlacement(const TileCoordsXY& tile)
        {
            if (_hoverTile == tile)
                return;

            ClearHighlight();
            _hoverTile = tile;
            const auto species = OpenRCT2::Zoo::SpeciesPlacementAt(
                OpenRCT2::Zoo::GetZooState(getGameState()), tile, _selected, GetSpecies);
            const auto check = OpenRCT2::Zoo::CheckAnimalPlacement(OpenRCT2::Zoo::EnclosureMapView{}, tile, {}, species);
            const auto notice = check.warning != kStringIdNone ? check.warning
                : check.error == STR_ZOO_FENCE_TOO_WEAK       ? check.error
                                                                : kStringIdNone;
            if (notice != _hoverNotice)
            {
                _hoverNotice = notice;
                invalidate();
            }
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

        static std::optional<TileCoordsXY> TileUnderCursor(const ScreenCoordsXY& screenCoords)
        {
            const auto mapCoords = ScreenGetMapXY(screenCoords, nullptr);
            if (!mapCoords.has_value() || !MapIsLocationValid(*mapCoords))
                return std::nullopt;
            return TileCoordsXY(*mapCoords);
        }

        void DrawSelectedSpecies(RenderTarget& rt)
        {
            const auto* species = GetSpecies(_selected);
            const auto& previewWidget = widgets[WIDX_PREVIEW];
            const auto infoPos = windowPos + ScreenCoordsXY{ previewWidget.right + 6, previewWidget.top + 2 };
            if (species == nullptr)
            {
                drawTextWrapped(rt, infoPos, width - previewWidget.right - 12, STR_ZOO_NO_SPECIES, {}, { colours[1] });
                return;
            }

            RenderTarget clipped;
            const auto previewPos = windowPos + ScreenCoordsXY{ previewWidget.left + 1, previewWidget.top + 1 };
            if (ClipRenderTarget(clipped, rt, previewPos, previewWidget.width() - 2, previewWidget.height() - 2))
                species->DrawPreview(clipped, clipped.width, clipped.height);

            auto ft = Formatter();
            ft.Add<StringId>(STR_STRING);
            ft.Add<const char*>(_selectedName.c_str());
            drawText(rt, infoPos, STR_WINDOW_COLOUR_2_STRINGID, ft);

            ft = Formatter();
            ft.Add<money64>(species->getSpecies().price);
            drawText(rt, infoPos + ScreenCoordsXY{ 0, kListRowHeight + 2 }, STR_ZOO_SPECIES_PRICE, ft);

            ft = Formatter();
            ft.Add<uint16_t>(species->getSpecies().appeal);
            drawText(rt, infoPos + ScreenCoordsXY{ 0, (kListRowHeight + 2) * 2 }, STR_ZOO_SPECIES_APPEAL, ft);

            // The rows are clipped to the area reserved for them, as a last guard: nothing the card draws can reach the hint.
            RenderTarget cardRt;
            if (ClipRenderTarget(cardRt, rt, windowPos + ScreenCoordsXY{ 4, kCardTop }, width - 8, kCardHeight))
            {
                ScreenCoordsXY cardPos{ 0, 0 };
                for (const auto& line : _card)
                    cardPos.y += ZooDrawHabitatLine(cardRt, cardPos, width - 8, line, true);
            }

            const auto hintPos = windowPos + ScreenCoordsXY{ 4, kCardTop + kCardHeight };
            const auto hintHeight = drawTextWrapped(rt, hintPos, width - 8, STR_ZOO_PLACE_HINT, {}, { colours[1] });
            if (_hoverNotice != kStringIdNone)
            {
                auto notice = Formatter();
                notice.Add<StringId>(_hoverNotice);
                drawTextWrapped(
                    rt, hintPos + ScreenCoordsXY{ 0, hintHeight + 2 }, width - 8, STR_ZOO_PLACEMENT_NOTICE, notice,
                    { colours[1] });
            }
        }

        std::string _selectedName;

    public:
        void onOpen() override
        {
            setWidgets(_zooAnimalPlaceWidgets);
            WindowInitScrollWidgets(*this);
            _selected = _lastSpecies;
            RefreshSpecies();
            ToolSet(*this, WIDX_BACKGROUND, Tool::crosshair);
        }

        void onClose() override
        {
            ClearHighlight();
            if (isToolActive(classification, WIDX_BACKGROUND))
                ToolCancel();
        }

        void onMouseUp(WidgetIndex widgetIndex) override
        {
            if (widgetIndex == WIDX_CLOSE)
                close();
        }

        void onUpdate() override
        {
            // Another tool took over (e.g. the footpath window): this window's job is done.
            if (!isToolActive(classification, WIDX_BACKGROUND))
            {
                close();
                return;
            }
            // Research may have just made a species available.
            const auto previous = _species;
            RefreshSpecies();
            if (_species != previous)
                invalidate();
        }

        void onPrepareDraw() override
        {
            const auto* species = GetSpecies(_selected);
            _selectedName = species != nullptr ? std::string(species->GetName()) : std::string();
        }

        void onDraw(RenderTarget& rt) override
        {
            drawWidgets(rt);
            DrawSelectedSpecies(rt);
        }

        ScreenSize onScrollGetSize(int32_t) override
        {
            return { widgets[WIDX_SPECIES_LIST].width() - 16, static_cast<int32_t>(_species.size()) * kScrollableRowHeight };
        }

        void onScrollMouseOver(int32_t, const ScreenCoordsXY& screenCoords) override
        {
            const auto row = static_cast<size_t>(screenCoords.y / kScrollableRowHeight);
            if (row != _highlightedRow)
            {
                _highlightedRow = row;
                invalidate();
            }
        }

        void onScrollMouseDown(int32_t, const ScreenCoordsXY& screenCoords) override
        {
            const auto row = static_cast<size_t>(screenCoords.y / kScrollableRowHeight);
            if (row >= _species.size())
                return;
            selectSpecies(_species[row]);
        }

        void onScrollDraw(int32_t, RenderTarget& rt) override
        {
            Rectangle::fill(
                rt, { { rt.x, rt.y }, { rt.x + rt.width - 1, rt.y + rt.height - 1 } }, getColourMap(colours[1].colour).midLight);

            const auto listWidth = widgets[WIDX_SPECIES_LIST].width() - 16;
            for (size_t row = 0; row < _species.size(); row++)
            {
                const int32_t y = static_cast<int32_t>(row) * kScrollableRowHeight;
                const auto* species = GetSpecies(_species[row]);
                if (species == nullptr)
                    continue;

                StringId format = STR_BLACK_STRING;
                if (_species[row] == _selected)
                {
                    Rectangle::fill(rt, { { 0, y }, { listWidth, y + kScrollableRowHeight - 1 } }, getColourMap(colours[1].colour).light);
                    format = STR_WINDOW_COLOUR_2_STRINGID;
                }
                else if (row == _highlightedRow)
                {
                    Rectangle::filter(rt, { 0, y, listWidth, y + kScrollableRowHeight - 1 }, FilterPaletteID::paletteDarken1);
                }

                const auto name = std::string(species->GetName());
                auto ft = Formatter();
                ft.Add<StringId>(STR_STRING);
                ft.Add<const char*>(name.c_str());
                drawTextEllipsised(rt, { 2, y }, listWidth - kPriceColumnWidth, format, ft);

                ft = Formatter();
                ft.Add<money64>(species->getSpecies().price);
                drawText(rt, { listWidth - kPriceColumnWidth, y }, STR_ZOO_PRICE_ROW, ft);
            }
        }

        void onToolUpdate(WidgetIndex, const ScreenCoordsXY& screenCoords) override
        {
            const auto tile = TileUnderCursor(screenCoords);
            if (!tile.has_value())
            {
                ClearHighlight();
                return;
            }
            HighlightPlacement(*tile);
        }

        void onToolDown(WidgetIndex, const ScreenCoordsXY& screenCoords) override
        {
            const auto tile = TileUnderCursor(screenCoords);
            if (!tile.has_value() || _selected == kObjectEntryIndexNull)
                return;
            placeAt(*tile);
        }

        void onToolAbort(WidgetIndex) override
        {
            close();
        }

        // Public for the scripted showcase: what a click on `tile` does.
        void selectSpecies(ObjectEntryIndex species)
        {
            _selected = species;
            _lastSpecies = species;
            RefreshCard();
            invalidate();
        }

        // The species card's rows as text, for the walks.
        std::vector<std::string> cardText() const
        {
            std::vector<std::string> out;
            for (const auto& line : _card)
                out.push_back(ZooHabitatLineText(line));
            return out;
        }

        void previewAt(const TileCoordsXY& tile)
        {
            HighlightPlacement(tile);
        }

        void placeAt(const TileCoordsXY& tile)
        {
            auto action = OpenRCT2::Zoo::AnimalPlaceAction(tile.toCoordsXY(), _selected);
            action.SetCallback([](const GameActions::GameAction*, const GameActions::Result* result) {
                if (result->error == GameActions::Status::ok)
                    Audio::Play3D(Audio::SoundId::placeItem, result->position);
            });
            GameActions::Execute(&action, getGameState());
            // The enclosure may have just been created: refresh the highlight on the next hover.
            _hoverTile.reset();
        }
    };

    WindowBase* ZooAnimalPlaceOpen()
    {
        auto* windowMgr = GetWindowManager();
        return windowMgr->FocusOrCreate<ZooAnimalPlaceWindow>(WindowClass::zooAnimalPlace, kWindowSize, {});
    }

    std::vector<std::string> ZooAnimalPlaceCardText(WindowBase& window)
    {
        if (window.classification != WindowClass::zooAnimalPlace)
            return {};
        return static_cast<ZooAnimalPlaceWindow&>(window).cardText();
    }

    void ZooAnimalPlaceSelect(WindowBase& window, ObjectEntryIndex species)
    {
        if (window.classification == WindowClass::zooAnimalPlace)
            static_cast<ZooAnimalPlaceWindow&>(window).selectSpecies(species);
    }

    void ZooAnimalPlaceToggle()
    {
        auto* windowMgr = GetWindowManager();
        if (windowMgr->FindByClass(WindowClass::zooAnimalPlace) != nullptr)
        {
            windowMgr->CloseByClass(WindowClass::zooAnimalPlace);
            return;
        }
        ZooAnimalPlaceOpen();
    }

    void ZooDrawToolbarIcon(RenderTarget& rt, const ScreenCoordsXY& topLeft, const ScreenSize& size)
    {
        const auto count = getObjectEntryGroupCount(ObjectType::animal);
        for (size_t i = 0; i < count; i++)
        {
            const auto* species = GetContext()->GetObjectManager().GetLoadedObject<OpenRCT2::Zoo::AnimalObject>(i);
            // A tank species has no walking frames to preview (M24, D-3423).
            if (species == nullptr || species->getSpecies().aquarium.has_value())
                continue;
            RenderTarget clipped;
            if (ClipRenderTarget(clipped, rt, topLeft + ScreenCoordsXY{ 2, 2 }, size.width - 4, size.height - 4))
                species->DrawPreview(clipped, clipped.width, clipped.height);
            return;
        }
    }

    void ZooAnimalPlacePreview(const TileCoordsXY& tile)
    {
        auto* w = GetWindowManager()->FindByClass(WindowClass::zooAnimalPlace);
        if (w != nullptr)
            static_cast<ZooAnimalPlaceWindow*>(w)->previewAt(tile);
    }

    void ZooAnimalPlaceClick(const TileCoordsXY& tile)
    {
        auto* w = GetWindowManager()->FindByClass(WindowClass::zooAnimalPlace);
        if (w != nullptr)
            static_cast<ZooAnimalPlaceWindow*>(w)->placeAt(tile);
    }
} // namespace OpenRCT2::Ui::Windows
