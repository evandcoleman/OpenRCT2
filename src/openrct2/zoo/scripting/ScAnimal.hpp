/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#ifdef ENABLE_SCRIPTING

    #include "../../scripting/bindings/entity/ScEntity.hpp"

namespace OpenRCT2::Scripting
{
    struct ScriptEntityBinding;
}

namespace OpenRCT2::Zoo
{
    struct Animal;

    /**
     * Plugin API view of an animal (entity type "animal"). Read-only: the animal's state is
     * changed by the simulation and by game actions (animalplace / animalremove / animalsell), never by a
     * property write, so a plugin cannot desync a network game through it.
     */
    class ScAnimal final : public Scripting::ScEntity
    {
    public:
        static JSValue New(JSContext* ctx, EntityId entityId);
        void Register(JSContext* ctx);

    private:
        static Animal* GetAnimal(JSValue thisVal);

        static JSValue species_get(JSContext* ctx, JSValue thisVal);
        static JSValue enclosure_get(JSContext* ctx, JSValue thisVal);
        static JSValue state_get(JSContext* ctx, JSValue thisVal);
        static JSValue housed_get(JSContext* ctx, JSValue thisVal);
        static JSValue welfare_get(JSContext* ctx, JSValue thisVal);
        static JSValue needs_get(JSContext* ctx, JSValue thisVal);
        // M9: "female"/"male" and age in days (null without a lifecycle), "juvenile"/"adult"/"elder", pregnant.
        static JSValue sex_get(JSContext* ctx, JSValue thisVal);
        static JSValue age_get(JSContext* ctx, JSValue thisVal);
        static JSValue stage_get(JSContext* ctx, JSValue thisVal);
        static JSValue pregnant_get(JSContext* ctx, JSValue thisVal);
        // M11 (D-2115): "none"/"ill"/"injured", and the days loose (0 while housed).
        static JSValue condition_get(JSContext* ctx, JSValue thisVal);
        static JSValue escapedDays_get(JSContext* ctx, JSValue thisVal);
    };

    // The binding ZooModule registers for EntityType::animal.
    const Scripting::ScriptEntityBinding& GetAnimalScriptBinding();
} // namespace OpenRCT2::Zoo

#endif
