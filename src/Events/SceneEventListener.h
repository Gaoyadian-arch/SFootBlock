#pragma once

#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

namespace Events {
    class SceneEventListener final : public RE::BSTEventSink<SKSE::ModCallbackEvent> {
    public:
        static SceneEventListener* GetSingleton();

        void Register();
        void Unregister();
        void ClearAll();

        virtual RE::BSEventNotifyControl ProcessEvent(
            const SKSE::ModCallbackEvent* a_event, RE::BSTEventSource<SKSE::ModCallbackEvent>* a_eventSource) override;

    private:
        SceneEventListener() = default;

        void HandleSceneStart(int threadID, std::string_view actors);
        void HandleSceneEnd(int threadID);
        void ReleaseActors(const std::unordered_set<RE::FormID>& actors);

        std::unordered_map<int, std::unordered_set<RE::FormID>> _threadActors;
        mutable std::shared_mutex _sceneMutex;
    };
}  // namespace Events
