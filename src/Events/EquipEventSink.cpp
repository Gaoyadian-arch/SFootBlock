#include "EquipEventSink.h"
#include <numbers>

#include "RE/A/Actor.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESObjectARMO.h"

#include "Utils/ActorUtils.h"
#include "Utils/BoneUtils.h"
#include "Utils/SkeeUtils.h"
#include "Hook.h"

using namespace SKSE;
using namespace SKSE::log;

namespace Events {
    
    namespace {
        void LogHeelHeight(RE::Actor* actor, float heelHeight, bool equipped) {
            if (!equipped) {
                logger::info("[SFootRestrictor] Actor {} (formID {}): foot pitch restrain is removed", actor->GetName(),
                             actor->GetFormID());
                if (auto* console = RE::ConsoleLog::GetSingleton()) {
                    console->Print("SFootRestrictor: %s (formID %u): foot pitch restrain is removed", actor->GetName(),
                                   actor->GetFormID());
                }
                return;
            }

            const float minPitchDegrees =
                Utils::BoneUtils::ComputeMinimumFootPitch(heelHeight) * 180.0f / std::numbers::pi_v<float>;

            logger::info("[SFootRestrictor] {} heels for {} (formID {}): heelHeight={:.2f}, minPitch={:.2f} deg",
                         "Equipped", actor->GetName(), actor->GetFormID(), heelHeight, minPitchDegrees);

            if (auto* console = RE::ConsoleLog::GetSingleton()) {
                console->Print("SFootRestrictor: %s equipped heels, heelHeight=%.2f, minPitch=%.2f deg", actor->GetName(),
                               heelHeight, minPitchDegrees);
            }
        }
    }  // namespace

    EquipListener* EquipListener::GetSingleton() {
        static EquipListener singleton;
        return std::addressof(singleton);
    }

    void EquipListener::Register() {
        if (_registered) return;

        auto* holder = RE::ScriptEventSourceHolder::GetSingleton();
        if (holder) {
            holder->AddEventSink<RE::TESEquipEvent>(this);
            _registered = true;
            logger::info("SFootRestrictor TESEquipEvent listener registered");
        }
    }

    RE::BSEventNotifyControl EquipListener::ProcessEvent(const RE::TESEquipEvent* ev,
                                                         RE::BSTEventSource<RE::TESEquipEvent>*) {
        if (!ev || !ev->actor) return RE::BSEventNotifyControl::kContinue;

        auto* actor = ev->actor->As<RE::Actor>();
        if (!actor) return RE::BSEventNotifyControl::kContinue;

        auto acu = Utils::ActorUtils::ActorCheckUtils::GetSingleton();

        // Only handle scene characters
        if (!acu->IsSceneActor(actor->GetFormID())) return RE::BSEventNotifyControl::kContinue;

        // -------------------------------------
        // 🎯 Important: Determine if the item in the event is a high heel.
        // -------------------------------------
        auto obj = ev->baseObject;
        if (!obj) return RE::BSEventNotifyControl::kContinue;

        if (!acu->IsHeels(obj))  // ← 新函数：判断物品是否为高跟鞋
            return RE::BSEventNotifyControl::kContinue;

        // -------------------------------------
        // It is now safe to make a judgment. equip / unequip
        // -------------------------------------
        const bool equipped = ev->equipped;
        acu->SetHeelsForActor(actor, equipped);
        const RE::FormID formID = actor->GetFormID();
        auto* taskInterface = SKSE::GetTaskInterface();
        if (taskInterface) {
            taskInterface->AddTask([formID, equipped]() {
                auto* taskActor = RE::TESForm::LookupByID<RE::Actor>(formID);
                auto* actorCheck = Utils::ActorUtils::ActorCheckUtils::GetSingleton();
                if (!taskActor || !actorCheck->IsSceneActor(formID)) {
                    return;
                }
                const float heelHeight = Utils::SkeeUtils::GetHeelHeight(taskActor);
                actorCheck->SetHeelHeightForActor(taskActor, heelHeight);
                LogHeelHeight(taskActor, heelHeight, equipped);
            });
        } else {
            const float heelHeight = Utils::SkeeUtils::GetHeelHeight(actor);
            acu->SetHeelHeightForActor(actor, heelHeight);
            LogHeelHeight(actor, heelHeight, equipped);
        }
        logger::info("Actor {} {} heels", actor->GetName(), ev->equipped ? "equipped" : "unequipped");

        return RE::BSEventNotifyControl::kContinue;
    }

}
