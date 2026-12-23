#include "Utils/BoneUtils.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "RE/N/NiTransform.h"
#include "Utils/ActorUtils.h"

using namespace SKSE;
using namespace SKSE::log;

namespace Utils::BoneUtils {
    namespace {
        // Local foot pitch is the X component of the XYZ Euler decomposition.
        bool IsFootBone(std::string_view boneName) {
            return boneName == "NPC L Foot [Lft ]" || boneName == "NPC R Foot [Rft ]";
        }

        bool GetFootPitch(const RE::NiMatrix3& rotation, float& outPitch) {
            RE::NiPoint3 euler;
            if (!rotation.ToEulerAnglesXYZ(euler)) {
                return false;
            }
            outPitch = euler.x;
            return true;
        }

        bool ApplyFootPitch(RE::NiMatrix3& rotation, float pitch) {
            RE::NiPoint3 euler;
            if (!rotation.ToEulerAnglesXYZ(euler)) {
                return false;
            }
            euler.x = pitch;
            rotation.SetEulerAnglesXYZ(euler);
            return true;
        }

        void ApplyBoneTransform(RE::NiAVObject* bone, const BoneTransform& transform, RE::FormID a_owner) {
            if (transform.pitchOnly) {
                float currentPitch = 0.0f;
                if (GetFootPitch(bone->local.rotate, currentPitch)) {
                    const float minPitch = ComputeMinimumFootPitch(
                        Utils::ActorUtils::ActorCheckUtils::GetSingleton()->GetHeelHeight(a_owner));
                    if (currentPitch < minPitch) {
                        ApplyFootPitch(bone->local.rotate, minPitch);
                    }
                    return;
                }
            }
            bone->local.rotate = transform.rotation;
        }
    }  // namespace

    float ComputeMinimumFootPitch(float heelHeight) {
        constexpr float kFootLength = 20.0f;
        constexpr float kPitchOffsetDegrees = 10.0f;

        const float safeHeight = std::isfinite(heelHeight) ? heelHeight : 0.0f;
        const float ratio = std::clamp(safeHeight / kFootLength, 0.0f, 1.0f);
        return std::asin(ratio) + kPitchOffsetDegrees * (std::numbers::pi_v<float> / 180.0f);
    }

    bool BoneTransformManager::CaptureFootBones(RE::Actor* actor) {
        if (!actor) {
            log::warn("[SFootRestrictor] Cannot capture foot bones - actor is null");
            return false;
        }

        const RE::FormID formID = actor->GetFormID();
        auto* root = actor->Get3D();
        if (!root) {
            log::warn("[SFootRestrictor] Cannot capture foot bones - 3D model is null Actor:{}", actor->GetName());
            return false;
        }

        std::unordered_map<std::string, BoneTransform> bones;
        for (const auto& boneName : m_footBoneNames) {
            auto* bone = root->GetObjectByName(boneName);
            if (bone) {
                BoneTransform transform;
                transform.rotation = bone->local.rotate;
                if (IsFootBone(boneName)) {
                    if (GetFootPitch(bone->local.rotate, transform.pitch)) {
                        transform.pitchOnly = true;
                        log::info("[SFootRestrictor] Captured local foot pitch X={:.4f} for {}", transform.pitch,
                                  boneName);
                    } else {
                        log::warn(
                            "[SFootRestrictor] Could not extract local pitch for {}; falling back to full rotation",
                            boneName);
                    }
                }
                bones[boneName] = transform;
            } else {
                log::info("[SFootRestrictor] Could not find bone: {} for {}", boneName, actor->GetName());
            }
        }

        const auto count = bones.size();
        if (count > 0) {
            {
                std::unique_lock lock(m_mutex);
                m_actorBones[formID] = std::move(bones);
            }
        }

        log::info("[SFootRestrictor] Captured {} foot bones for {}", count, actor->GetName());
        if (count == 0) {
            log::error("[SFootRestrictor] Failed to capture any foot bones for {}! Check skeleton bone names.",
                       actor->GetName());
            return false;
        }
        return true;
    }

    // Apply previously captured bone rotations to the actor.
    void BoneTransformManager::RestoreFootBones(RE::Actor* actor) {
        if (!actor) {
            return;
        }

        const RE::FormID formID = actor->GetFormID();
        if (!HasCapturedBones(formID) && !CaptureFootBones(actor)) {
            return;
        }

        auto* root = actor->Get3D();
        if (!root) {
            return;
        }

        std::shared_lock lock(m_mutex);
        auto it = m_actorBones.find(formID);
        if (it == m_actorBones.end()) {
            return;
        }

        for (const auto& [boneName, transform] : it->second) {
            auto* bone = root->GetObjectByName(boneName);
            if (bone) {
                ApplyBoneTransform(bone, transform, formID);
            }
        }
    }

    void BoneTransformManager::MarkFootBones(RE::Actor* actor) {
        if (!actor) {
            return;
        }

        const RE::FormID formID = actor->GetFormID();
        if (!HasCapturedBones(formID) && !CaptureFootBones(actor)) {
            return;
        }

        auto* root = actor->Get3D();
        if (!root) {
            return;
        }

        std::shared_lock lock(m_mutex);
        auto it = m_actorBones.find(formID);
        if (it == m_actorBones.end()) {
            return;
        }

        auto* boneCache = BoneCache::GetSingleton();
        // Rebuild this actor's node map from the current 3D so a reloaded model never keeps stale pointers.
        boneCache->RemoveActor(formID);
        for (const auto& [boneName, transform] : it->second) {
            auto* bone = root->GetObjectByName(boneName);
            if (bone) {
                boneCache->RegisterBone(bone, transform, formID);
            }
        }
    }

    void BoneTransformManager::ReleaseActor(RE::FormID formID) {
        {
            std::unique_lock lock(m_mutex);
            m_actorBones.erase(formID);
        }
        BoneCache::GetSingleton()->RemoveActor(formID);
    }

    bool BoneTransformManager::HasCapturedBones(RE::FormID formID) const {
        std::shared_lock lock(m_mutex);
        auto it = m_actorBones.find(formID);
        return it != m_actorBones.end() && !it->second.empty();
    }

    void BoneTransformManager::Clear() {
        {
            std::unique_lock lock(m_mutex);
            m_actorBones.clear();
        }
        BoneCache::GetSingleton()->Clear();
    }

    void BoneCache::RegisterBone(RE::NiAVObject* a_node, const BoneTransform& a_transform, RE::FormID a_owner) {
        if (!a_node) {
            return;
        }

        std::unique_lock lock(m_mutex);
        m_targetBones[reinterpret_cast<uintptr_t>(a_node)] = Entry{a_transform, a_owner};
    }

    bool BoneCache::RestoreNode(RE::NiAVObject* a_node) {
        if (!a_node) {
            return false;
        }

        std::shared_lock lock(m_mutex);
        auto it = m_targetBones.find(reinterpret_cast<uintptr_t>(a_node));
        if (it == m_targetBones.end()) {
            return false;
        }

        if (!Utils::ActorUtils::ActorCheckUtils::GetSingleton()->ShouldFreeze(it->second.owner)) {
            return false;
        }

        ApplyBoneTransform(a_node, it->second.transform, it->second.owner);
        return true;
    }

    void BoneCache::RemoveActor(RE::FormID a_owner) {
        std::unique_lock lock(m_mutex);
        std::erase_if(m_targetBones, [a_owner](const auto& item) { return item.second.owner == a_owner; });
    }

    void BoneCache::Clear() {
        std::unique_lock lock(m_mutex);
        m_targetBones.clear();
    }

    void BoneCache::Reset() {
        Clear();
    }
}  // namespace Utils::BoneUtils
