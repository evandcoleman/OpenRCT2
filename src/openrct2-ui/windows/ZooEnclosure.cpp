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
#include <openrct2/GameState.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/ColourMap.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/entity/EntityRegistry.h>
#include <openrct2/interface/Viewport.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/zoo/ZooState.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/zoo/actions/EnclosureSetBreedingAction.h>
#include <openrct2/zoo/entity/Animal.h>
#include <openrct2/zoo/presentation/EnclosureSummary.h>
#include <openrct2/zoo/presentation/HabitatNeeds.h>
#include <openrct2/zoo/presentation/HabitatStringIds.h>
#include <openrct2/zoo/presentation/HabitatText.h>

using namespace OpenRCT2::Drawing;
using OpenRCT2::Zoo::Animal;
using OpenRCT2::Zoo::EnclosureId;

namespace OpenRCT2::Ui::Windows
{
    enum WindowZooEnclosureWidgetIdx : WidgetIndex
    {
        WIDX_BACKGROUND,
        WIDX_TITLE,
        WIDX_CLOSE,
        WIDX_VIEWPORT,
        WIDX_LOCATE,
        WIDX_ANIMAL_LIST,
        WIDX_BREEDING,
        WIDX_TAB_OVERVIEW,
        WIDX_TAB_HABITAT,
        WIDX_HABITAT_LIST,
    };

    // The scroll widgets in widget order: the animal list (0), then the habitat tab's list.
    constexpr int32_t kHabitatListScroll = 1;

    // 342 plus the tab row (habitat info, D-3490), and wide enough for the habitat rows ("Water: wants a trough or pond,
    // has a trough") to fit beside their tick.
    static constexpr ScreenSize kWindowSize = { 300, 358 };
    static constexpr ScreenSize kButtonSize = { 24, 24 };
    static constexpr int32_t kViewportHeight = 96;
    static constexpr int32_t kTabTop = 17 + kViewportHeight + 3;
    static constexpr int32_t kTabHeight = 14;
    static constexpr int32_t kInfoTop = kTabTop + kTabHeight + 3;
    static constexpr int32_t kHabitatSpeciesGap = 4;
    static constexpr int32_t kLineHeight = kListRowHeight + 1;
    // Nine summary lines, the encounters line (only for a pen with a hatch, M23, D-3318), then the breeding checkbox
    // (M9, D-1910).
    static constexpr int32_t kInfoLines = 11;
    static constexpr int32_t kBreedingLine = 10;
    static constexpr int32_t kListTop = kInfoTop + kLineHeight * kInfoLines + 2;
    static constexpr int32_t kStateColumnWidth = 110;

    // clang-format off
    static constexpr auto _zooEnclosureWidgets = makeWidgets(
        makeWindowShim(STR_ZOO_THEME_ENCLOSURE, kWindowSize),
        makeWidget({ 3, 17 },                      { kWindowSize.width - 32, kViewportHeight },         WidgetType::viewport, WindowColour::secondary),
        makeWidget({ kWindowSize.width - 26, 17 }, kButtonSize,                                         WidgetType::flatBtn,  WindowColour::secondary, ImageId(SPR_LOCATE), STR_ZOO_LOCATE_ENCLOSURE_TIP),
        makeWidget({ 3, kListTop },                { kWindowSize.width - 6, kWindowSize.height - kListTop - 3 }, WidgetType::scroll, WindowColour::secondary, SCROLL_VERTICAL),
        makeWidget({ 6, kInfoTop + kLineHeight * kBreedingLine }, { kWindowSize.width - 12, 12 },  WidgetType::checkbox, WindowColour::secondary, STR_ZOO_ENCLOSURE_BREEDING, STR_ZOO_ENCLOSURE_BREEDING_TIP),
        makeWidget({ 3, kTabTop },                 { (kWindowSize.width - 9) / 2, kTabHeight },         WidgetType::button,   WindowColour::secondary, Zoo::STR_ZOO_HABITAT_TAB_OVERVIEW),
        makeWidget({ 6 + (kWindowSize.width - 9) / 2, kTabTop }, { (kWindowSize.width - 9) / 2, kTabHeight }, WidgetType::button, WindowColour::secondary, Zoo::STR_ZOO_HABITAT_TAB_HABITAT),
        makeWidget({ 3, kInfoTop },                { kWindowSize.width - 6, kWindowSize.height - kInfoTop - 3 }, WidgetType::scroll, WindowColour::secondary, SCROLL_VERTICAL)
    );
    // clang-format on

    // What the Habitat tab lists: a header per species, then one row per need.
    struct HabitatEntry
    {
        int32_t y{};
        bool isHeader{};
        std::string speciesName;
        uint16_t animals{};
        Zoo::HabitatLine line;
    };

    class ZooEnclosureWindow final : public Window
    {
    private:
        bool _isHabitatTab{};
        std::vector<HabitatEntry> _habitat;
        int32_t _habitatHeight{};
        std::optional<OpenRCT2::Zoo::EnclosureSummary> _summary;
        std::string _title;
        std::optional<size_t> _highlightedRow;
        CoordsXYZ _viewCentre{};

        EnclosureId GetId() const
        {
            return EnclosureId::FromUnderlying(static_cast<uint16_t>(number));
        }

        void Refresh()
        {
            _summary = OpenRCT2::Zoo::SummariseEnclosure(getGameState(), GetId());
            RefreshHabitat();
        }

        // Each species in the pen with its needs, from the same functions the welfare scoring calls.
        void RefreshHabitat()
        {
            _habitat.clear();
            _habitatHeight = 0;
            const auto names = LoadedHabitatNames();
            for (const auto& species : Zoo::DescribeEnclosureNeeds(getGameState(), GetId()))
            {
                if (!_habitat.empty())
                    _habitatHeight += kHabitatSpeciesGap;
                _habitat.push_back({ _habitatHeight, true, names.species(species.species), species.animals, {} });
                _habitatHeight += kScrollableRowHeight;
                for (const auto& row : species.rows)
                {
                    _habitat.push_back({ _habitatHeight, false, {}, 0, Zoo::DescribeLine(row, names) });
                    _habitatHeight += kScrollableRowHeight;
                }
            }
        }

        void CreateViewport()
        {
            const auto& viewportWidget = widgets[WIDX_VIEWPORT];
            ViewportCreate(
                *this, windowPos + ScreenCoordsXY{ viewportWidget.left + 1, viewportWidget.top + 1 },
                viewportWidget.width() - 2, viewportWidget.height() - 2, Focus(_viewCentre));
            flags |= WindowFlag::noScrolling;
            invalidate();
        }

        bool HasFeedPoint() const
        {
            const auto* enclosure = OpenRCT2::Zoo::GetZooState(getGameState()).enclosures.get(GetId());
            return enclosure != nullptr && enclosure->feedPoint.has_value();
        }

        struct InfoLine
        {
            StringId format{};
            Formatter ft;
        };

        void DrawHabitatList(RenderTarget& rt)
        {
            const auto listWidth = widgets[WIDX_HABITAT_LIST].width() - 16;
            Rectangle::fill(
                rt, { { rt.x, rt.y }, { rt.x + rt.width - 1, rt.y + rt.height - 1 } }, getColourMap(colours[1].colour).midLight);
            if (_habitat.empty())
            {
                drawTextWrapped(rt, { 4, 4 }, listWidth - 8, Zoo::STR_ZOO_HABITAT_NO_ANIMALS, {}, { colours[1] });
                return;
            }
            for (const auto& entry : _habitat)
            {
                if (entry.isHeader)
                {
                    auto ft = Formatter();
                    ft.Add<const char*>(entry.speciesName.c_str());
                    ft.Add<uint16_t>(entry.animals);
                    drawTextEllipsised(rt, { 2, entry.y }, listWidth - 2, Zoo::STR_ZOO_HABITAT_SPECIES_HEADER, ft);
                }
                else
                {
                    ZooDrawHabitatLine(rt, { 2, entry.y }, listWidth - 2, entry.line);
                }
            }
        }

        void DrawSummary(RenderTarget& rt)
        {
            int32_t row = 0;
            for (const auto& line : summaryLines())
            {
                const auto pos = windowPos + ScreenCoordsXY{ 6, kInfoTop + kLineHeight * row++ };
                drawTextEllipsised(rt, pos, width - 12, line.format, line.ft);
            }
        }

        // The info rows, top to bottom, from the cached summary.
        std::vector<InfoLine> summaryLines() const
        {
            if (!_summary.has_value())
                return {};
            const auto& s = *_summary;
            std::vector<InfoLine> lines;

            auto ft = Formatter();
            ft.Add<uint16_t>(static_cast<uint16_t>(s.tileCount));
            lines.push_back({ STR_ZOO_ENCLOSURE_SIZE, ft });

            // "Animals: 5 of 9 (2 young)": headcount against capacity (D-1905).
            ft = Formatter();
            ft.Add<uint16_t>(static_cast<uint16_t>(s.animals.size()));
            ft.Add<uint16_t>(static_cast<uint16_t>(s.capacity));
            ft.Add<uint16_t>(static_cast<uint16_t>(s.juveniles));
            lines.push_back({ STR_ZOO_ENCLOSURE_ANIMALS_CAPACITY, ft });

            ft = Formatter();
            if (HasFeedPoint())
            {
                ft.Add<uint16_t>(s.foodStock);
                lines.push_back({ STR_ZOO_ENCLOSURE_FOOD, ft });
            }
            else
            {
                lines.push_back({ STR_ZOO_ENCLOSURE_NO_FEED_POINT, ft });
            }

            ft = Formatter();
            ft.Add<uint32_t>(s.views);
            lines.push_back({ STR_ZOO_ENCLOSURE_VIEWS, ft });

            ft = Formatter();
            if (s.meanViewSatisfaction.has_value())
            {
                ft.Add<int16_t>(static_cast<int16_t>(*s.meanViewSatisfaction));
                lines.push_back({ STR_ZOO_ENCLOSURE_SATISFACTION, ft });
            }
            else
            {
                lines.push_back({ STR_ZOO_ENCLOSURE_SATISFACTION_NONE, ft });
            }

            ft = Formatter();
            if (s.meanWelfare.has_value())
            {
                ft.Add<uint16_t>(static_cast<uint16_t>((*s.meanWelfare * 100) / Animal::kMaxNeed));
                lines.push_back({ STR_ZOO_ENCLOSURE_WELFARE, ft });
            }
            else
            {
                lines.push_back({ STR_ZOO_ENCLOSURE_WELFARE_NONE, ft });
            }

            AddHabitatLines(lines);
            if (s.hasKiosk)
            {
                ft = Formatter();
                ft.Add<uint16_t>(static_cast<uint16_t>(std::min<uint32_t>(s.encountersToday, UINT16_MAX)));
                ft.Add<uint16_t>(static_cast<uint16_t>(std::min<uint32_t>(s.encountersComfortable, UINT16_MAX)));
                lines.push_back({ STR_ZOO_ENCOUNTERS_TODAY, ft });
            }
            return lines;
        }

        // Water, space and enrichment against what the housed animals want (D-1011).
        void AddHabitatLines(std::vector<InfoLine>& lines) const
        {
            const auto& s = *_summary;
            auto ft = Formatter();
            if (s.troughs > 0 && s.lowestTroughPercent.has_value())
            {
                // "Water: 2 trough(s), lowest 40%", red once one is dry (M11, D-2115).
                ft.Add<uint16_t>(static_cast<uint16_t>(s.troughs));
                ft.Add<uint16_t>(*s.lowestTroughPercent);
                lines.push_back({ *s.lowestTroughPercent == 0 ? STR_ZOO_ENCLOSURE_TROUGHS_DRY : STR_ZOO_ENCLOSURE_TROUGHS, ft });
            }
            else
            {
                ft.Add<uint16_t>(static_cast<uint16_t>(s.waterSources));
                lines.push_back({ s.waterSources > 0 ? STR_ZOO_ENCLOSURE_WATER : STR_ZOO_ENCLOSURE_WATER_NONE, ft });
            }

            ft = Formatter();
            if (s.animals.empty())
            {
                lines.push_back({ STR_ZOO_ENCLOSURE_SPACE_NONE, ft });
            }
            else
            {
                const auto tilesPerAnimal = s.tileCount / s.animals.size();
                ft.Add<uint16_t>(static_cast<uint16_t>(tilesPerAnimal));
                ft.Add<uint16_t>(s.spacePerAnimalWanted);
                const bool isCramped = s.tileCount < s.animals.size() * s.spacePerAnimalWanted;
                lines.push_back({ isCramped ? STR_ZOO_ENCLOSURE_SPACE_LOW : STR_ZOO_ENCLOSURE_SPACE, ft });
            }

            ft = Formatter();
            ft.Add<uint16_t>(static_cast<uint16_t>(s.enrichmentItems));
            ft.Add<uint16_t>(s.enrichmentWanted);
            const bool isBare = s.enrichmentItems < s.enrichmentWanted;
            lines.push_back({ isBare ? STR_ZOO_ENCLOSURE_ENRICHMENT_LOW : STR_ZOO_ENCLOSURE_ENRICHMENT, ft });
        }

    public:
        void onOpen() override
        {
            setWidgets(_zooEnclosureWidgets);
            WindowInitScrollWidgets(*this);
        }

        void initialise(EnclosureId id)
        {
            number = id.ToUnderlying();
            Refresh();
            if (_summary.has_value())
                _viewCentre = _summary->viewCentre;
            CreateViewport();
        }

        void onMouseUp(WidgetIndex widgetIndex) override
        {
            switch (widgetIndex)
            {
                case WIDX_CLOSE:
                    close();
                    break;
                case WIDX_TAB_OVERVIEW:
                case WIDX_TAB_HABITAT:
                    showTab(widgetIndex == WIDX_TAB_HABITAT);
                    break;
                case WIDX_LOCATE:
                {
                    auto* main = WindowGetMain();
                    if (main != nullptr && _summary.has_value())
                        WindowScrollToLocation(*main, _summary->viewCentre);
                    break;
                }
                case WIDX_BREEDING:
                    if (_summary.has_value())
                    {
                        auto action = OpenRCT2::Zoo::EnclosureSetBreedingAction(GetId(), !_summary->breedingAllowed);
                        GameActions::Execute(&action, getGameState());
                        Refresh();
                        invalidate();
                    }
                    break;
            }
        }

        void onUpdate() override
        {
            // Animals move and eat continuously; the summary is cheap (one pass over animals).
            if (currentFrame++ % 16 != 0)
                return;
            Refresh();
            if (!_summary.has_value())
            {
                // Dissolved: its last animal left or its fence opened.
                close();
                return;
            }
            if (_summary->viewCentre != _viewCentre)
            {
                // The enclosure was rebuilt (merged, split or resized): re-aim the camera.
                _viewCentre = _summary->viewCentre;
                removeViewport();
                CreateViewport();
            }
            invalidate();
        }

        void onViewportRotate() override
        {
            removeViewport();
            CreateViewport();
        }

        void onPrepareDraw() override
        {
            _title = FormatStringID(STR_ZOO_ENCLOSURE_NAME, ZooEnclosureDisplayNumber(GetId()));
            widgets[WIDX_TITLE].setString(_title.c_str());
            setCheckboxValue(WIDX_BREEDING, _summary.has_value() && _summary->breedingAllowed);
            setWidgetPressed(WIDX_TAB_OVERVIEW, !_isHabitatTab);
            setWidgetPressed(WIDX_TAB_HABITAT, _isHabitatTab);
            widgets[WIDX_ANIMAL_LIST].setHidden(_isHabitatTab);
            widgets[WIDX_BREEDING].setHidden(_isHabitatTab);
            widgets[WIDX_HABITAT_LIST].setHidden(!_isHabitatTab);
        }

        void onDraw(RenderTarget& rt) override
        {
            drawWidgets(rt);
            if (viewport != nullptr)
                WindowDrawViewport(rt, *this);
            if (_summary.has_value() && !_isHabitatTab)
                DrawSummary(rt);
        }

        // For the scripted walks and the tab buttons.
        void showTab(bool isHabitat)
        {
            _isHabitatTab = isHabitat;
            invalidate();
        }

        // The Habitat tab's rows as text ("[ok] ..." or "[no] ..." for a verdict), species headers first.
        std::vector<std::string> habitatText() const
        {
            if (_habitat.empty())
                return { FormatStringID(Zoo::STR_ZOO_HABITAT_NO_ANIMALS) };
            std::vector<std::string> out;
            for (const auto& entry : _habitat)
            {
                if (entry.isHeader)
                    out.push_back(FormatStringID(Zoo::STR_ZOO_HABITAT_SPECIES_HEADER, entry.speciesName.c_str(), entry.animals));
                else
                    out.push_back(ZooHabitatLineText(entry.line));
            }
            return out;
        }

        // The rows as text, then the breeding checkbox (ZooEnclosureWindowText).
        std::vector<std::string> text()
        {
            Refresh();
            onPrepareDraw();
            if (_isHabitatTab)
                return habitatText();
            std::vector<std::string> out;
            for (const auto& line : summaryLines())
                out.push_back(FormatStringIDLegacy(line.format, line.ft.Data()));
            out.push_back((isWidgetPressed(WIDX_BREEDING) ? "[x] " : "[ ] ") + ZooWidgetCaption(widgets[WIDX_BREEDING]));
            return out;
        }

        ScreenSize onScrollGetSize(int32_t scrollIndex) override
        {
            if (scrollIndex == kHabitatListScroll)
                return { widgets[WIDX_HABITAT_LIST].width() - 16, _habitatHeight };
            const auto rows = _summary.has_value() ? _summary->animals.size() : 0;
            return { widgets[WIDX_ANIMAL_LIST].width() - 16, static_cast<int32_t>(rows) * kScrollableRowHeight };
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
            if (_summary.has_value() && row < _summary->animals.size())
                ZooAnimalOpen(_summary->animals[row]);
        }

        void onScrollDraw(int32_t scrollIndex, RenderTarget& rt) override
        {
            if (scrollIndex == kHabitatListScroll)
            {
                DrawHabitatList(rt);
                return;
            }
            Rectangle::fill(
                rt, { { rt.x, rt.y }, { rt.x + rt.width - 1, rt.y + rt.height - 1 } }, getColourMap(colours[1].colour).midLight);
            if (!_summary.has_value())
                return;

            const auto listWidth = widgets[WIDX_ANIMAL_LIST].width() - 16;
            for (size_t row = 0; row < _summary->animals.size(); row++)
            {
                const auto* animal = getGameState().entities.getEntity<Animal>(_summary->animals[row]);
                if (animal == nullptr)
                    continue;

                const int32_t y = static_cast<int32_t>(row) * kScrollableRowHeight;
                StringId nameFormat = STR_BLACK_STRING;
                if (row == _highlightedRow)
                {
                    Rectangle::filter(rt, { 0, y, listWidth, y + kScrollableRowHeight - 1 }, FilterPaletteID::paletteDarken1);
                    nameFormat = STR_WINDOW_COLOUR_2_STRINGID;
                }

                const auto name = ZooAnimalDisplayName(*animal);
                auto ft = Formatter();
                ft.Add<StringId>(STR_STRING);
                ft.Add<const char*>(name.c_str());
                drawTextEllipsised(rt, { 2, y }, listWidth - kStateColumnWidth - 4, nameFormat, ft);

                ft = Formatter();
                ft.Add<StringId>(ZooAnimalStateString(animal->state));
                drawTextEllipsised(rt, { listWidth - kStateColumnWidth, y }, kStateColumnWidth, STR_BLACK_STRING, ft);
            }
        }
    };

    std::vector<std::string> ZooEnclosureWindowText(WindowBase& window)
    {
        if (window.classification != WindowClass::zooEnclosure)
            return {};
        return static_cast<ZooEnclosureWindow&>(window).text();
    }

    void ZooEnclosureShowTab(WindowBase& window, bool isHabitat)
    {
        if (window.classification == WindowClass::zooEnclosure)
            static_cast<ZooEnclosureWindow&>(window).showTab(isHabitat);
    }

    WindowBase* ZooEnclosureOpen(EnclosureId id)
    {
        auto* windowMgr = GetWindowManager();
        auto* existing = windowMgr->BringToFrontByNumber(WindowClass::zooEnclosure, id.ToUnderlying());
        if (existing != nullptr)
            return existing;

        if (!OpenRCT2::Zoo::SummariseEnclosure(getGameState(), id).has_value())
            return nullptr;

        auto* w = windowMgr->Create<ZooEnclosureWindow>(WindowClass::zooEnclosure, kWindowSize, {});
        if (w != nullptr)
            w->initialise(id);
        return w;
    }
} // namespace OpenRCT2::Ui::Windows
