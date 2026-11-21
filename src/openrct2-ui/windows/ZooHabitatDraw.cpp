/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ZooHabitatDraw.h"

#include <openrct2/Context.h>
#include <openrct2/drawing/ColourMap.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/Line.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/interface/Widget.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/zoo/object/AnimalObject.h>

using namespace OpenRCT2::Drawing;

namespace OpenRCT2::Ui::Windows
{
    namespace
    {
        constexpr int32_t kMarkTop = 1;

        // A 2 px thick segment: the line and the same line one pixel to the right.
        void Stroke(RenderTarget& rt, const ScreenCoordsXY& from, const ScreenCoordsXY& to, PaletteIndex colour)
        {
            GfxDrawLine(rt, ScreenLine(from, to), colour);
            GfxDrawLine(rt, ScreenLine(from + ScreenCoordsXY{ 1, 0 }, to + ScreenCoordsXY{ 1, 0 }), colour);
        }

        // A green tick or a red cross, drawn from lines so they need no RCT2 sprite and read in every palette.
        void DrawMark(RenderTarget& rt, const ScreenCoordsXY& topLeft, bool isMet)
        {
            const auto origin = topLeft + ScreenCoordsXY{ 0, kMarkTop };
            if (isMet)
            {
                const auto green = getColourMap(Colour::brightGreen).midLight;
                Stroke(rt, origin + ScreenCoordsXY{ 0, 4 }, origin + ScreenCoordsXY{ 3, 7 }, green);
                Stroke(rt, origin + ScreenCoordsXY{ 3, 7 }, origin + ScreenCoordsXY{ 7, 0 }, green);
                return;
            }
            const auto red = getColourMap(Colour::brightRed).midLight;
            Stroke(rt, origin + ScreenCoordsXY{ 0, 0 }, origin + ScreenCoordsXY{ 6, 6 }, red);
            Stroke(rt, origin + ScreenCoordsXY{ 0, 6 }, origin + ScreenCoordsXY{ 6, 0 }, red);
        }

        std::string SurfaceName(const std::string& identifier)
        {
            // The surface may not be loaded in this park (a pen of grass for a sand species), so the repository's name for
            // it is the fallback before the raw identifier.
            auto& objects = GetContext()->GetObjectManager();
            const auto index = objects.GetLoadedObjectEntryIndex(identifier);
            const auto* object = index == kObjectEntryIndexNull ? nullptr : objects.GetLoadedObject(ObjectType::terrainSurface, index);
            if (object != nullptr)
                return std::string(object->GetName());
            const auto* item = GetContext()->GetObjectRepository().FindObject(identifier);
            return item != nullptr && !item->Name.empty() ? item->Name : identifier;
        }

        std::string SpeciesName(ObjectEntryIndex index)
        {
            const auto* object = GetContext()->GetObjectManager().GetLoadedObject<Zoo::AnimalObject>(index);
            return object != nullptr ? std::string(object->GetName()) : std::string();
        }
    } // namespace

    Zoo::HabitatTextNames LoadedHabitatNames()
    {
        return { SpeciesName, SurfaceName, [](StringId id) { return FormatStringID(id); } };
    }

    int32_t ZooDrawHabitatLine(
        RenderTarget& rt, const ScreenCoordsXY& pos, int32_t width, const Zoo::HabitatLine& line, bool isWrapped)
    {
        const bool hasMark = line.mark != Zoo::NeedMark::target;
        if (hasMark)
            DrawMark(rt, pos, line.mark == Zoo::NeedMark::met);
        const auto textPos = pos + ScreenCoordsXY{ hasMark ? kHabitatMarkColumn : 0, 0 };
        const auto textWidth = width - (hasMark ? kHabitatMarkColumn : 0);
        const auto ft = line.formatter();
        if (isWrapped)
            return drawTextWrapped(rt, textPos, textWidth, line.format, ft);
        drawTextEllipsised(rt, textPos, textWidth, line.format, ft);
        return kScrollableRowHeight;
    }

    std::string ZooHabitatLineText(const Zoo::HabitatLine& line)
    {
        const auto ft = line.formatter();
        const auto text = FormatStringIDLegacy(line.format, ft.Data());
        switch (line.mark)
        {
            case Zoo::NeedMark::met:
                return "[ok] " + text;
            case Zoo::NeedMark::unmet:
                return "[no] " + text;
            default:
                return text;
        }
    }
} // namespace OpenRCT2::Ui::Windows
