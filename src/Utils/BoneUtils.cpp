#include "Utils/BoneUtils.h"

#include "RE/N/NiTransform.h"

using namespace SKSE;
using namespace SKSE::log;

namespace Utils::BoneUtils {
    bool BoneTransformManager::CaptureFootBones(RE::Actor* actor) {
        if (!actor) {
            log::warn("[SFootRestrictor] Cannot capture foot bones - actor is null");
            return false;
        }

        const RE::FormID formID = actor->GetFormID();
        auto* root = actor->Get3D();
        if (!root) {
            log::warn("[SFootRestrictor] Cannot capture foot bones - 3D model is null Actor:{}", actor->GetName());
            std::unique_lock lock(m_mutex);
            m_actorBones.erase(formID);
            return false;
        }

        std::unordered_map<std::string, BoneTransform> bones;
        for (const auto& boneName : m_footBoneNames) {
            auto* bone = root->GetObjectByName(boneName);
            if (bone) {
                BoneTransform transform;
                transform.rotation = bone->local.rotate;
                bones[boneName] = transform;
            } else {
                log::info("[SFootRestrictor] Could not find bone: {} for {}", boneName, actor->GetName());
            }
        }

        const auto count = bones.size();
        {
            std::unique_lock lock(m_mutex);
            if (count > 0) {
                m_actorBones[formID] = std::move(bones);
            } else {
                m_actorBones.erase(formID);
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

        auto* root = actor->Get3D();
        if (!root) {
            return;
        }

        const RE::FormID formID = actor->GetFormID();
        std::shared_lock lock(m_mutex);
        auto it = m_actorBones.find(formID);
        if (it == m_actorBones.end()) {
            return;
        }

        for (const auto& [boneName, transform] : it->second) {
            auto* bone = root->GetObjectByName(boneName);
            if (bone) {
                bone->local.rotate = transform.rotation;
            }
        }
    }

    void BoneTransformManager::MarkFootBones(RE::Actor* actor) {
        if (!actor) {
            return;
        }

        auto* root = actor->Get3D();
        if (!root) {
            return;
        }

        const RE::FormID formID = actor->GetFormID();
        auto* boneCache = BoneCache::GetSingleton();

        std::shared_lock lock(m_mutex);
        auto it = m_actorBones.find(formID);
        if (it == m_actorBones.end()) {
            return;
        }

        for (const auto& [boneName, transform] : it->second) {
            auto* bone = root->GetObjectByName(boneName);
            if (bone) {
                boneCache->RegisterBone(bone, transform.rotation, formID);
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

    void BoneCache::RegisterBone(RE::NiAVObject* a_node, const RE::NiMatrix3& a_rotation, RE::FormID a_owner) {
        if (!a_node) {
            return;
        }

        std::unique_lock lock(m_mutex);
        m_targetBones[reinterpret_cast<uintptr_t>(a_node)] = Entry{a_rotation, a_owner};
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

        a_node->local.rotate = it->second.rotation;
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
