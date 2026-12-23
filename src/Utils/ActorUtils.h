#pragma once

#include <cstdint>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "RE/A/Actor.h"
#include "RE/N/NiNode.h"

namespace Utils::ActorUtils {
    struct ActorData {
        bool hasHeels{false};
        float heelHeight{0.0f};
        std::uint32_t activeThreads{0};
    };

    class ActorCheckUtils {
    public:
        static ActorCheckUtils* GetSingleton() {
            static ActorCheckUtils singleton;
            return &singleton;
        }

        bool IsEquippedHeels(RE::Actor* actor);
        bool IsSceneActor(RE::FormID formID) const;
        bool IsHeels(RE::FormID formid);
        float GetHeelHeight(RE::FormID formID) const;
        bool ShouldFreeze(RE::FormID id);
        void SetHeelsForActor(RE::Actor* actor, bool equipped);
        void SetHeelHeightForActor(RE::Actor* actor, float heelHeight);
        std::uint32_t UnregisterSceneActor(RE::FormID formID);
        bool RegisterSceneActor(RE::Actor* actor, float heelHeight);
        void Clear();

        RE::Actor* GetActorFromNode(RE::NiAVObject* a_node);
    private:
        mutable std::shared_mutex _actor_mutex;
        std::unordered_map<RE::FormID, ActorData> _actorFrozenMap;
    };

}  // namespace Utils
