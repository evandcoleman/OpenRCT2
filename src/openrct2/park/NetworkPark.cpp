/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "NetworkPark.h"

#include "../Context.h"
#include "../Game.h"
#include "../GameState.h"
#include "../ParkImporter.h"
#include "../core/Console.hpp"
#include "../entity/EntityTweener.h"
#include "../object/ObjectManager.h"
#include "../object/ObjectRepository.h"
#include "../scenario/Scenario.h"
#include "../world/MapAnimation.h"
#include "ParkFile.h"

#include <exception>
#include <memory>

namespace OpenRCT2
{
    // Moved from NetworkBase::SaveMap unchanged.
    bool SaveParkForNetwork(GameState_t& gameState, IStream& stream, const std::vector<const ObjectRepositoryItem*>& objects)
    {
        bool result = false;
        PrepareMapForSave();
        try
        {
            auto exporter = std::make_unique<ParkFileExporter>();
            exporter->ExportObjectsList = objects;
            exporter->Export(gameState, stream, kParkFileNetCompressionLevel);
            result = true;
        }
        catch (const std::exception& e)
        {
            Console::Error::WriteLine("Unable to serialise map: %s", e.what());
        }
        return result;
    }

    // Moved from NetworkBase::LoadMap unchanged.
    bool LoadParkFromNetwork(IStream& stream, GameState_t& gameState)
    {
        bool result = false;
        try
        {
            auto* context = GetContext();
            auto& objManager = context->GetObjectManager();
            auto importer = ParkImporter::CreateParkFile(context->GetObjectRepository());
            auto loadResult = importer->LoadFromStream(&stream, false);
            objManager.LoadObjects(loadResult.RequiredObjects);

            MapAnimations::ClearAll();
            // TODO: Have a separate GameState and exchange once loaded.
            importer->Import(gameState);

            EntityTweener::get().reset();
            MapAnimations::MarkAllTiles();

            gLastAutoSaveUpdate = kAutosavePause;
            result = true;
        }
        catch (const std::exception& e)
        {
            Console::Error::WriteLine("Unable to read map from server: %s", e.what());
        }
        return result;
    }
} // namespace OpenRCT2
