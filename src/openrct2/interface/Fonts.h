/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

namespace OpenRCT2::Localisation
{
    class LocalisationService;
}

#include "../drawing/Font.h"

#ifndef DISABLE_TTF
extern TTFFontSetDescriptor TTFFontMSGothic;
extern TTFFontSetDescriptor TTFFontNotoSansMono;
extern TTFFontSetDescriptor TTFFontHiragano;
extern TTFFontSetDescriptor TTFFontMingLiu;
extern TTFFontSetDescriptor TTFFontHeiti;
extern TTFFontSetDescriptor TTFFontSimSun;
extern TTFFontSetDescriptor TTFFontLiHeiPro;
extern TTFFontSetDescriptor TTFFontGulim;
extern TTFFontSetDescriptor TTFFontMalgun;
extern TTFFontSetDescriptor TTFFontNanum;
extern TTFFontSetDescriptor TTFFontArial;
extern TTFFontSetDescriptor TTFFontArialUnicode;
extern TTFFontSetDescriptor TTFFontMicroHei;
extern TTFFontSetDescriptor TTFFontRoboto;
extern TTFFontSetDescriptor TTFFontNotoSansCJK;
extern TTFFontSetDescriptor TTFFontNotoNaskhArabic;
#endif // DISABLE_TTF

#ifndef DISABLE_TTF
    #include "FontFamilies.h"

    #include <string_view>
// The font family to load for a language: its own, except in ZOO_NO_RCT2 mode, where a sprite-font language the
// open font does not cover uses TrueType (D-2518).
TTFontFamily const* FontFamilyForLanguage(TTFontFamily const* family, std::string_view locale);
#endif // DISABLE_TTF

void TryLoadFonts(OpenRCT2::Localisation::LocalisationService& localisationService);
