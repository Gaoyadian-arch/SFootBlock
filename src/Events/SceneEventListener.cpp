#include "SceneEventListener.h"
#include "Hook.h"
#include "Utils/ActorUtils.h"
#include "Utils/BoneUtils.h"
#include "Utils/SkeeUtils.h"

#include <charconv>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

namespace {
    std::optional<std::string_view> FindField(std::string_view payload, std::string_view key) {
        size_t pos = 0;
        while (pos <= payload.size()) {
            const size_t end = payload.find('|', pos);
            const std::string_view field =
                payload.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos);
            if (field.starts_with(key)) {
                return field.substr(key.size());
            }
            if (end == std::string_view::npos) {
                break;
            }
            pos = end + 1;
        }
        return std::nullopt;
    }

    bool ParseThreadID(std::string_view text, int& out) {
        if (text.empty()) {
            return false;
        }
        const auto result = std::from_chars(text.data(), text.data() + text.size(), out);
        return result.ec == std::errc() && result.ptr == text.data() + text.size() && out >= 0;
    }

    bool ParseFormID(std::string_view token, RE::FormID& out) {
        if (token.size() > 2 && token[1] == ':') {
            token.remove_prefix(2);
        }
        if (token.empty()) {
            return false;
        }

        // Papyrus GetFormID() returns a signed int, so FormIDs >= 0x80000000 arrive negative.
        std::int64_t value = 0;
        const auto parseResult = std::from_chars(token.data(), token.data() + token.size(), value, 10);
        if (parseResult.ec != std::errc() || parseResult.ptr != token.data() + token.size() || value < INT32_MIN ||
            value > static_cast<std::int64_t>(UINT32_MAX)) {
            return false;
        }
        out = static_cast<RE::FormID>(value);
        return true;
    }

    std::vector<RE::FormID> ParseActorIDs(std::string_view actorsView) {
        std::vector<RE::FormID> result;
        size_t start = 0;

        while (start < actorsView.size()) {
            const size_t comma = actorsView.find(',', start);
            const std::string_view token =
                actorsView.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);

            RE::FormID formID = 0;
            if (!token.empty()) {
                if (ParseFormID(token, formID)) {
                    result.push_back(formID);
                } else {
                    logger::error("[SFootRestrictor] Failed to parse actor id: {}", token);
                }
            }

            if (comma == std::string_view::npos) {
                break;
            }
            start = comma + 1;
        }

        return result;
    }

}  // namespace

namespace Events {
    SceneEventListener* SceneEventListener::GetSingleton() {
        static SceneEventListener instance;
        return std::addressof(instance);
    }

    void SceneEventListener::Register() {
        auto* modEventSource = SKSE::GetModCallbackEventSource();
        if (modEventSource) {
            modEventSource->AddEventSink(this);
            logger::info("SFootRestrictor ModEvent listener registered");
        }
    }

    void SceneEventListener::Unregister() {
        auto* modEventSource = SKSE::GetModCallbackEventSource();
        if (modEventSource) {
            modEventSource->RemoveEventSink(this);
            logger::info("SFootRestrictor ModEvent listener unregistered");
        }
    }

    RE::BSEventNotifyControl SceneEventListener::ProcessEvent(
        const SKSE::ModCallbackEvent* a_event, RE::BSTEventSource<SKSE::ModCallbackEvent>* /*a_eventSource*/) {
        if (!a_event || a_event->eventName.empty()) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const std::string_view eventName{a_event->eventName};
        const std::string payload{a_event->strArg.c_str()};

        if (eventName == "sfr_scene_start") {
            logger::info("[SFootRestrictor] SFR_SceneStart Event received: {}", payload);

            const auto threadView = FindField(payload, "Thread=");
            int threadID = 0;
            if (!threadView || !ParseThreadID(*threadView, threadID)) {
                logger::warn("[SFootRestrictor] Invalid or missing Thread field");
                return RE::BSEventNotifyControl::kContinue;
            }

            const auto actorsView = FindField(payload, "Actors=");
            if (!actorsView || actorsView->empty()) {
                logger::warn("[SFootRestrictor] Actors field not found or empty");
                return RE::BSEventNotifyControl::kContinue;
            }

            HandleSceneStart(threadID, *actorsView);
        } else if (eventName == "sfr_scene_end") {
            logger::info("[SFootRestrictor] SFR_SceneEnd Event received: {}", payload);

            const auto threadView = FindField(payload, "Thread=");
            int threadID = 0;
            if (!threadView || !ParseThreadID(*threadView, threadID)) {
                logger::warn("[SFootRestrictor] Invalid or missing Thread field");
                return RE::BSEventNotifyControl::kContinue;
            }

            HandleSceneEnd(threadID);
        }

        return RE::BSEventNotifyControl::kContinue;
    }

    void SceneEventListener::HandleSceneStart(int threadID, std::string_view actorsView) {
        const auto formIDs = ParseActorIDs(actorsView);
        if (formIDs.empty()) {
            logger::warn("[SFootRestrictor] Actor list is empty (thread {})", threadID);
            return;
        }

        auto* actorCheck = Utils::ActorUtils::ActorCheckUtils::GetSingleton();
        auto* boneManager = Utils::BoneUtils::BoneTransformManager::GetSingleton();

        std::unique_lock lock(_sceneMutex);
        if (auto it = _threadActors.find(threadID); it != _threadActors.end()) {
            logger::warn("[SFootRestrictor] Scene thread {} already active; replacing its actors", threadID);
            ReleaseActors(it->second);
            _threadActors.erase(it);
        }

        std::unordered_set<RE::FormID> actors;
        for (const RE::FormID formID : formIDs) {
            if (actors.contains(formID)) {
                continue;
            }

            auto* actor = RE::TESForm::LookupByID<RE::Actor>(formID);
            if (!actor) {
                logger::warn("[SFootRestrictor] Actor not found for FormID {}", formID);
                continue;
            }

            const float heelHeight = Utils::SkeeUtils::GetHeelHeight(actor);
            const bool wasActive = actorCheck->IsSceneActor(formID);
            if (!actorCheck->RegisterSceneActor(actor, heelHeight)) {
                logger::info("[SFootRestrictor] Skipping actor {} (only female actors are tracked)", actor->GetName());
                continue;
            }

            actors.insert(formID);
            if (actor->IsPlayerRef()) {
                const float minPitchDegrees =
                    Utils::BoneUtils::ComputeMinimumFootPitch(heelHeight) * 180.0f / std::numbers::pi_v<float>;
                RE::ConsoleLog::GetSingleton()->Print(
                    "SFootRestrictor: player added to actor track (thread %d), heelHeight=%.2f, minPitch=%.2f deg",
                    threadID, heelHeight, minPitchDegrees);
            }
            if (!wasActive) {
                boneManager->CaptureFootBones(actor);
                logger::info("[SFootRestrictor] Scene start register actor {} (thread {}) heelHeight={:.2f}",
                             actor->GetName(), threadID, heelHeight);
            } else {
                logger::info("[SFootRestrictor] Actor {} already active in another scene (thread {})", actor->GetName(),
                             threadID);
            }
        }

        if (!actors.empty()) {
            _threadActors.emplace(threadID, std::move(actors));
        }
        Hook::CharacterHook::SetActiveThreads(static_cast<std::uint32_t>(_threadActors.size()));
    }

    void SceneEventListener::HandleSceneEnd(int threadID) {
        std::unique_lock lock(_sceneMutex);
        auto it = _threadActors.find(threadID);
        if (it == _threadActors.end()) {
            logger::warn("[SFootRestrictor] Scene thread {} is not active", threadID);
            return;
        }

        ReleaseActors(it->second);
        _threadActors.erase(it);
        Hook::CharacterHook::SetActiveThreads(static_cast<std::uint32_t>(_threadActors.size()));
    }

    void SceneEventListener::ReleaseActors(const std::unordered_set<RE::FormID>& actors) {
        auto* actorCheck = Utils::ActorUtils::ActorCheckUtils::GetSingleton();
        auto* boneManager = Utils::BoneUtils::BoneTransformManager::GetSingleton();

        for (RE::FormID formID : actors) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(formID);
            const auto remaining = actorCheck->UnregisterSceneActor(formID);

            if (remaining == 0) {
                boneManager->RestoreFootBones(actor);
                boneManager->ReleaseActor(formID);
                logger::info("[SFootRestrictor] Scene end unregister actor {} (formID {})",
                             actor ? actor->GetName() : "<missing>", formID);
                if (actor && actor->IsPlayerRef()) {
                    RE::ConsoleLog::GetSingleton()->Print(
                        "SFootRestrictor: player removed from actor track (formID %u)", formID);
                }
            } else {
                logger::info("[SFootRestrictor] Actor {} remains active in {} other scene(s)",
                             actor ? actor->GetName() : "<missing>", remaining);
            }
        }
    }

    void SceneEventListener::ClearAll() {
        std::unique_lock lock(_sceneMutex);
        _threadActors.clear();
        Hook::CharacterHook::SetActiveThreads(0);
        Utils::ActorUtils::ActorCheckUtils::GetSingleton()->Clear();
        Utils::BoneUtils::BoneTransformManager::GetSingleton()->Clear();
    }
}  // namespace Events
