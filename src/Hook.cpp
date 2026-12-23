#include "Hook.h"

#include <atomic>
#include <cstdint>
#include <shared_mutex>

#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "REL/REL.h"
#include "RE/A/Actor.h"
#include "RE/B/BShkbAnimationGraph.h"
#include "RE/H/hkVector4.h"
#include "RE/H/hkbBehaviorGraph.h"
#include "RE/H/hkbClipGenerator.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include "REL/Relocation.h"
#include "SKSE/Trampoline.h"
#include "Utils/BoneUtils.h"
#include "Utils/ActorUtils.h"

using namespace SKSE;
using namespace SKSE::log;
using namespace SKSE::stl;

namespace Hook {
    using NiAVObject = RE::NiAVObject;
    using NiNode = RE::NiNode;
    static std::atomic_bool g_Enable{true};
    static std::atomic<std::uint32_t> g_ActiveThreads{0};

    void CharacterHook::EnableHook() {
        g_Enable.store(!g_Enable.load(std::memory_order_acquire), std::memory_order_release);
    }

    void CharacterHook::SetActiveThreads(std::uint32_t count) {
        g_ActiveThreads.store(count, std::memory_order_release);
    }

    // Hook PlayerCharacter::UpdateAnimation - called every frame to update animations
    void CharacterHook::UpdateAnimation(RE::Actor* a_this, float a_delta) {
        // Call original UpdateAnimation first - this updates all bone animations
        _UpdateAnimation(a_this, a_delta);

        // If plugin not enabled, skip additional processing
        if (g_Enable.load(std::memory_order_acquire)) {
            // Defensive: null pointer check (shouldn't normally happen, but be careful in hooks)
            if (!a_this) {
                return;
            }

            // Check whether this is a scene actor wearing heels
            auto actorManager = Utils::ActorUtils::ActorCheckUtils::GetSingleton();
            if (!actorManager->ShouldFreeze(a_this->formID)) {
                return;
            }

            // Restore the actor's captured foot bone rotations after the game updates the skeleton.
            Utils::BoneUtils::BoneTransformManager::GetSingleton()->RestoreFootBones(a_this);
        }
    }

    // NPC animation update logic differs from player animation. I tried using Character::UpdateAnimation,
    // but its call frequency was too low to cover skeletal animations. Therefore,
    // I switched to a combination of Character::Update and NiNode::UpdateDownwardPass. Character::Update is used to
    // mark pre-frozen bones, and NiNode::UpdateDownwardPass completes the final animation overlay.
    void CharacterHook::CharacterUpdate(RE::Actor* a_this, float a_delta) {
        // Call original Update first - this updates all bone animations
        _CharacterUpdate(a_this, a_delta);

        if (!a_this) {
            return;
        }

        // Check whether this is a scene actor wearing heels
        auto actorManager = Utils::ActorUtils::ActorCheckUtils::GetSingleton();
        if (!actorManager->ShouldFreeze(a_this->formID)) {
            return;
        }

        Utils::BoneUtils::BoneTransformManager::GetSingleton()->MarkFootBones(a_this);
    }

    // Hook NiNode::UpdateDownwardPass - called every frame to update animations
    void CharacterHook::UpdateDownwardPass(NiNode* a_this, RE::NiUpdateData& a_data, std::uint32_t a_arg2) {
        if (g_Enable.load(std::memory_order_acquire)) {
            if (g_ActiveThreads.load(std::memory_order_acquire) != 0) {
                Utils::BoneUtils::BoneCache::GetSingleton()->RestoreNode(a_this);
            }
        }
        _UpdateDownwardPass(a_this, a_data, a_arg2);
    }

    // ===== Install Hooks =====
    void CharacterHook::Install() {
        // auto& trampoline = SKSE::GetTrampoline();

        // Hook Character vtable
        REL::Relocation<std::uintptr_t> PlayerCharacterVtbl{RE::VTABLE_PlayerCharacter[0]};
        REL::Relocation<std::uintptr_t> CharacterVtbl{RE::VTABLE_Character[0]};
        REL::Relocation<std::uintptr_t> NiNodeVtbl{RE::VTABLE_NiNode[0]};

        // UpdateAnimation is at vtable slot index 0x7D (125 decimal)
        _UpdateAnimation = PlayerCharacterVtbl.write_vfunc(0x7D, UpdateAnimation);
        // Character::Update is at vtable slot index 0xAD (173 decimal)
        _CharacterUpdate = CharacterVtbl.write_vfunc(0xAD, CharacterUpdate);
        // UpdateDownwardPass is at vtable slot index 0x2C (44 decimal)
        _UpdateDownwardPass = NiNodeVtbl.write_vfunc(0x2C, UpdateDownwardPass);
    }
}
