#pragma once

#include <cstdint>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "RE/A/Actor.h"
#include "RE/N/NiNode.h"

namespace Utils::BoneUtils {
    float ComputeMinimumFootPitch(float heelHeight);

    struct BoneTransform {
        RE::NiPoint3 position{};
        RE::NiMatrix3 rotation{};
        float pitch{0.0f};
        float scale{1.0f};
        bool pitchOnly{false};
    };

    // Store original bone transforms per actor so concurrent scenes stay independent.
    class BoneTransformManager {
    public:
        static BoneTransformManager* GetSingleton() {
            static BoneTransformManager singleton;
            return &singleton;
        }

        bool CaptureFootBones(RE::Actor* a_actor);
        void RestoreFootBones(RE::Actor* a_actor);
        void MarkFootBones(RE::Actor* a_actor);
        void ReleaseActor(RE::FormID formID);
        bool HasCapturedBones(RE::FormID formID) const;
        std::vector<std::string> GetFootBoneNames() const { return m_footBoneNames; }
        void Clear();

    private:
        BoneTransformManager() = default;

        mutable std::shared_mutex m_mutex;
        std::unordered_map<RE::FormID, std::unordered_map<std::string, BoneTransform>> m_actorBones;

        // Foot bone names (commonly used in Skyrim skeletons)
        const std::vector<std::string> m_footBoneNames = {"NPC L Foot [Lft ]", "NPC R Foot [Rft ]", "NPC L Toe0 [LToe]",
                                                          "NPC R Toe0 [RToe]"};
    };

    class BoneCache {
    public:
        static BoneCache* GetSingleton() {
            static BoneCache singleton;
            return &singleton;
        }

        BoneCache(const BoneCache&) = delete;
        void operator=(const BoneCache&) = delete;

        BoneCache() = default;

        // Register a bone node and the constraint that should be restored on it.
        void RegisterBone(RE::NiAVObject* a_node, const BoneTransform& a_transform, RE::FormID a_owner);

        // Restore the node if it is one of the tracked target bones.
        bool RestoreNode(RE::NiAVObject* a_node);

        // Drop all tracked bones belonging to one actor.
        void RemoveActor(RE::FormID a_owner);

        void Clear();

        // Reset cache and re-enable capture
        void Reset();
    private:
        struct Entry {
            BoneTransform transform;
            RE::FormID owner{0};
        };

        mutable std::shared_mutex m_mutex;
        std::unordered_map<std::uintptr_t, Entry> m_targetBones;
    };
}  // namespace Utils::BoneUtils
