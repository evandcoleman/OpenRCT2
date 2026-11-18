/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef ENABLE_SCRIPTING

    #include "ScAnimal.hpp"

    #include "../../Context.h"
    #include "../../GameState.h"
    #include "../../object/ObjectManager.h"
    #include "../../scripting/ScriptEntityBindings.h"
    #include "../care/Care.h"
    #include "../entity/Animal.h"
    #include "../object/AnimalObject.h"

namespace OpenRCT2::Zoo
{
    using namespace OpenRCT2::Scripting;

    namespace
    {
        ScAnimal gScAnimal;

        const AnimalObject* SpeciesOf(const Animal& animal)
        {
            return GetContext()->GetObjectManager().GetLoadedObject<AnimalObject>(animal.speciesIndex);
        }

        // Sex and age mean nothing for a species without a lifecycle, or before the animal's is set (M9).
        bool HasLifecycle(const Animal& animal)
        {
            const auto* species = SpeciesOf(animal);
            return species != nullptr && species->getSpecies().lifecycle.has_value() && animal.lifespanDays > 0;
        }
    } // namespace

    JSValue ScAnimal::New(JSContext* ctx, EntityId entityId)
    {
        return gScEntity.NewDerivedInstance(ctx, entityId, gScAnimal.GetProto());
    }

    void ScAnimal::Register(JSContext* ctx)
    {
        static constexpr JSCFunctionListEntry funcs[] = {
            JS_CGETSET_DEF("species", &ScAnimal::species_get, nullptr),
            JS_CGETSET_DEF("enclosure", &ScAnimal::enclosure_get, nullptr),
            JS_CGETSET_DEF("state", &ScAnimal::state_get, nullptr),
            JS_CGETSET_DEF("housed", &ScAnimal::housed_get, nullptr),
            JS_CGETSET_DEF("welfare", &ScAnimal::welfare_get, nullptr),
            JS_CGETSET_DEF("needs", &ScAnimal::needs_get, nullptr),
            JS_CGETSET_DEF("sex", &ScAnimal::sex_get, nullptr),
            JS_CGETSET_DEF("age", &ScAnimal::age_get, nullptr),
            JS_CGETSET_DEF("stage", &ScAnimal::stage_get, nullptr),
            JS_CGETSET_DEF("pregnant", &ScAnimal::pregnant_get, nullptr),
            JS_CGETSET_DEF("condition", &ScAnimal::condition_get, nullptr),
            JS_CGETSET_DEF("escapedDays", &ScAnimal::escapedDays_get, nullptr),
        };
        gScAnimal.RegisterDerived(ctx, gScEntity, funcs);
    }

    Animal* ScAnimal::GetAnimal(JSValue thisVal)
    {
        return getGameState().entities.getEntity<Animal>(GetEntityId(thisVal));
    }

    JSValue ScAnimal::species_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        if (animal == nullptr)
            return JS_NULL;
        const auto* species = SpeciesOf(*animal);
        return species == nullptr ? JS_NULL : JSFromStdString(ctx, species->GetIdentifier());
    }

    JSValue ScAnimal::enclosure_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        if (animal == nullptr || animal->enclosure.IsNull())
            return JS_NULL;
        return JS_NewInt32(ctx, animal->enclosure.ToUnderlying());
    }

    JSValue ScAnimal::state_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        return animal == nullptr ? JS_UNDEFINED : JSFromStdString(ctx, AnimalStateName(animal->state));
    }

    JSValue ScAnimal::housed_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        return animal == nullptr ? JS_UNDEFINED : JS_NewBool(ctx, animal->isHoused());
    }

    JSValue ScAnimal::welfare_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        return animal == nullptr ? JS_UNDEFINED : JS_NewInt32(ctx, animal->welfare);
    }

    JSValue ScAnimal::needs_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        if (animal == nullptr)
            return JS_UNDEFINED;
        const auto needs = animal->needs();
        JSValue obj = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, obj, "food", JS_NewInt32(ctx, needs.food));
        JS_SetPropertyStr(ctx, obj, "water", JS_NewInt32(ctx, needs.water));
        JS_SetPropertyStr(ctx, obj, "space", JS_NewInt32(ctx, needs.space));
        JS_SetPropertyStr(ctx, obj, "enrichment", JS_NewInt32(ctx, needs.enrichment));
        JS_SetPropertyStr(ctx, obj, "health", JS_NewInt32(ctx, needs.health));
        return obj;
    }

    JSValue ScAnimal::sex_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        if (animal == nullptr)
            return JS_UNDEFINED;
        return HasLifecycle(*animal) ? JSFromStdString(ctx, AnimalSexName(animal->sex)) : JS_NULL;
    }

    JSValue ScAnimal::age_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        if (animal == nullptr)
            return JS_UNDEFINED;
        return HasLifecycle(*animal) ? JS_NewInt32(ctx, animal->ageDays) : JS_NULL;
    }

    JSValue ScAnimal::stage_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        return animal == nullptr ? JS_UNDEFINED : JSFromStdString(ctx, LifeStageName(animal->lifeStage(SpeciesOf(*animal))));
    }

    JSValue ScAnimal::pregnant_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        return animal == nullptr ? JS_UNDEFINED : JS_NewBool(ctx, animal->isPregnant());
    }

    JSValue ScAnimal::condition_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        return animal == nullptr ? JS_UNDEFINED : JSFromStdString(ctx, AnimalConditionName(animal->condition));
    }

    JSValue ScAnimal::escapedDays_get(JSContext* ctx, JSValue thisVal)
    {
        const auto* animal = GetAnimal(thisVal);
        return animal == nullptr ? JS_UNDEFINED : JS_NewInt32(ctx, animal->escapedDays);
    }

    const ScriptEntityBinding& GetAnimalScriptBinding()
    {
        static constexpr ScriptEntityBinding kBinding{
            .type = EntityType::animal,
            .registerClass = [](JSContext* ctx) { gScAnimal.Register(ctx); },
            .unregisterClass = [] { gScAnimal.Unregister(); },
            .wrap = &ScAnimal::New,
        };
        return kBinding;
    }
} // namespace OpenRCT2::Zoo

#endif
