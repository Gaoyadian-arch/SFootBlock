#include "Utils/SkeeUtils.h"

#include <cmath>
#include <cstdint>

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

namespace {
    using skee_u16 = std::uint16_t;
    using skee_u32 = std::uint32_t;

    class IPluginInterface {
    public:
        virtual ~IPluginInterface() = default;
        virtual skee_u32 GetVersion() = 0;
        virtual void Revert() = 0;
    };

    class IInterfaceMap {
    public:
        virtual IPluginInterface* QueryInterface(const char* name) = 0;
        virtual bool AddInterface(const char* name, IPluginInterface* pluginInterface) = 0;
        virtual IPluginInterface* RemoveInterface(const char* name) = 0;
    };

    struct InterfaceExchangeMessage {
        IInterfaceMap* interfaceMap = nullptr;
    };

    class INiTransformInterface : public IPluginInterface {
    public:
        struct Position {
            float x;
            float y;
            float z;
        };

        struct Rotation {
            float heading;
            float attitude;
            float bank;
        };

        class NodeVisitor {
        public:
            virtual ~NodeVisitor() = default;
            virtual bool VisitPosition(const char* node, const char* key, Position& position) = 0;
            virtual bool VisitRotation(const char* node, const char* key, Rotation& rotation) = 0;
            virtual bool VisitScale(const char* node, const char* key, float scale) = 0;
            virtual bool VisitScaleMode(const char* node, const char* key, skee_u32 scaleMode) = 0;
        };

        virtual bool HasNodeTransformPosition(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                              const char* node, const char* name) = 0;
        virtual bool HasNodeTransformRotation(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                              const char* node, const char* name) = 0;
        virtual bool HasNodeTransformScale(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                           const char* node, const char* name) = 0;
        virtual bool HasNodeTransformScaleMode(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                               const char* node, const char* name) = 0;

        virtual void AddNodeTransformPosition(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                              const char* node, const char* name, Position& position) = 0;
        virtual void AddNodeTransformRotation(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                              const char* node, const char* name, Rotation& rotation) = 0;
        virtual void AddNodeTransformScale(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                           const char* node, const char* name, float scale) = 0;
        virtual void AddNodeTransformScaleMode(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                               const char* node, const char* name, skee_u32 scaleMode) = 0;

        virtual Position GetNodeTransformPosition(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                                  const char* node, const char* name) = 0;
        virtual Rotation GetNodeTransformRotation(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                                  const char* node, const char* name) = 0;
        virtual float GetNodeTransformScale(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                            const char* node, const char* name) = 0;
        virtual skee_u32 GetNodeTransformScaleMode(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                                   const char* node, const char* name) = 0;

        virtual bool RemoveNodeTransformPosition(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                                 const char* node, const char* name) = 0;
        virtual bool RemoveNodeTransformRotation(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                                 const char* node, const char* name) = 0;
        virtual bool RemoveNodeTransformScale(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                              const char* node, const char* name) = 0;
        virtual bool RemoveNodeTransformScaleMode(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                                  const char* node, const char* name) = 0;

        virtual bool RemoveNodeTransform(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                         const char* node, const char* name) = 0;
        virtual void RemoveAllReferenceTransforms(RE::TESObjectREFR* ref) = 0;

        virtual bool GetOverrideNodeTransform(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                              const char* node, const char* name, skee_u16 key,
                                              RE::NiTransform* result) = 0;

        virtual void UpdateNodeAllTransforms(RE::TESObjectREFR* ref) = 0;

        virtual void VisitNodes(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                NodeVisitor& visitor) = 0;
        virtual void UpdateNodeTransforms(RE::TESObjectREFR* ref, bool firstPerson, bool isFemale,
                                          const char* node) = 0;
    };

    constexpr std::uint32_t kMessageExchangeInterface = 0x9E3779B9;
    constexpr const char* kSkeePluginName = "skee";
    constexpr const char* kNiTransformInterfaceName = "NiTransform";
    constexpr const char* kRootNodeName = "NPC";
    constexpr const char* kHeelHeightKey = "internal";

    INiTransformInterface* g_niTransform = nullptr;
}

namespace Utils::SkeeUtils {
    bool Initialize() {
        if (g_niTransform) {
            return true;
        }

        auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging) {
            SKSE::log::error("[SFootRestrictor] SKSE messaging interface is unavailable");
            return false;
        }

        InterfaceExchangeMessage message{};
        if (!messaging->Dispatch(kMessageExchangeInterface, &message, sizeof(message), kSkeePluginName) ||
            !message.interfaceMap) {
            SKSE::log::warn("[SFootRestrictor] SKEE interface not available; heel heights will read as 0");
            return false;
        }

        auto* base = message.interfaceMap->QueryInterface(kNiTransformInterfaceName);
        if (!base) {
            SKSE::log::warn("[SFootRestrictor] SKEE NiTransform interface not available");
            return false;
        }

        auto* niTransform = static_cast<INiTransformInterface*>(base);
        g_niTransform = niTransform;
        SKSE::log::info("[SFootRestrictor] SKEE NiTransform interface connected (version {})",
                        niTransform->GetVersion());
        return true;
    }

    float GetHeelHeight(RE::Actor* actor) {
        if (!actor || !g_niTransform) {
            return 0.0f;
        }

        auto* actorBase = actor->GetActorBase();
        const bool isFemale = actorBase && actorBase->IsFemale();
        if (!g_niTransform->HasNodeTransformPosition(actor, false, isFemale, kRootNodeName, kHeelHeightKey)) {
            return 0.0f;
        }

        const auto position =
            g_niTransform->GetNodeTransformPosition(actor, false, isFemale, kRootNodeName, kHeelHeightKey);
        return std::isfinite(position.z) ? position.z : 0.0f;
    }
}  // namespace Utils::SkeeUtils
