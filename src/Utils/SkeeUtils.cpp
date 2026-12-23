#include "Utils/SkeeUtils.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>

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

    // RaceMenu 0.4.16 and earlier expose NiTransform interface v2, whose ABI uses
    // this by-value SKEEFixedString (std::string + FNV-1a hash) and a different vtable.
    class SkeeFixedString {
    public:
        explicit SkeeFixedString(const char* a_str) : _internal(a_str), _hash(HashLower(a_str)) {}

        std::string _internal;
        std::size_t _hash;

    private:
        static std::size_t HashLower(const char* a_str) {
            constexpr std::size_t offsetBasis = 14695981039346656037ULL;
            constexpr std::size_t prime = 1099511628211ULL;

            std::size_t hash = offsetBasis;
            for (const unsigned char* p = reinterpret_cast<const unsigned char*>(a_str); *p; ++p) {
                hash ^= static_cast<std::size_t>(std::tolower(*p));
                hash *= prime;
            }
            return hash;
        }
    };

    static_assert(sizeof(SkeeFixedString) == 0x28,
                  "SKEEFixedString must match SKEE's release MSVC ABI (debug STL is incompatible)");

    class INiTransformInterfaceV2 : public IPluginInterface {
    public:
        // Only the position lookup is called; the remaining slots preserve the v2 vtable order.
        virtual void Save(void* a_serialization, skee_u32 a_version) = 0;
        virtual bool Load(void* a_serialization, skee_u32 a_version, const void* a_stringTable) = 0;
        virtual bool AddNodeTransform(RE::TESObjectREFR* a_ref, bool a_firstPerson, bool a_isFemale,
                                      SkeeFixedString a_node, SkeeFixedString a_name, void* a_value) = 0;
        virtual bool RemoveNodeTransformComponent(RE::TESObjectREFR* a_ref, bool a_firstPerson, bool a_isFemale,
                                                  SkeeFixedString a_node, SkeeFixedString a_name, skee_u16 a_key,
                                                  skee_u16 a_index) = 0;
        virtual bool RemoveNodeTransform(RE::TESObjectREFR* a_ref, bool a_firstPerson, bool a_isFemale,
                                         SkeeFixedString a_node, SkeeFixedString a_name) = 0;
        virtual void RemoveAllReferenceTransforms(RE::TESObjectREFR* a_ref) = 0;
        virtual void GetOverrideNodeValue(RE::TESObjectREFR* a_ref, bool a_firstPerson, bool a_isFemale,
                                          SkeeFixedString a_node, SkeeFixedString a_name, skee_u16 a_key,
                                          std::int8_t a_index) = 0;
        virtual bool GetOverrideNodeTransform(RE::TESObjectREFR* a_ref, bool a_firstPerson, bool a_isFemale,
                                              SkeeFixedString a_node, SkeeFixedString a_name, skee_u16 a_key,
                                              RE::NiTransform* a_result) = 0;
        virtual void GetOverrideTransform(void* a_set, skee_u16 a_key, RE::NiTransform* a_result) = 0;
        virtual SkeeFixedString GetRootModelPath(RE::TESObjectREFR* a_ref, bool a_firstPerson,
                                                 bool a_isFemale) = 0;
        virtual void UpdateNodeAllTransforms(RE::TESObjectREFR* a_ref) = 0;
        virtual void VisitNodes(RE::TESObjectREFR* a_ref, bool a_firstPerson, bool a_isFemale,
                                void* a_visitor) = 0;
        virtual bool VisitNodeTransforms(RE::TESObjectREFR* a_ref, bool a_firstPerson, bool a_isFemale,
                                         void* a_node, void* a_eachKey, void* a_finalize) = 0;
        virtual void UpdateNodeTransforms(RE::TESObjectREFR* a_ref, bool a_firstPerson, bool a_isFemale,
                                          SkeeFixedString a_node) = 0;
        virtual void VisitStrings(void* a_functor) = 0;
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
    constexpr skee_u16 kNodeTransformPositionKey = 31;
    constexpr skee_u32 kNiTransformVersionLegacy = 2;
    constexpr skee_u32 kNiTransformVersionCurrent = 3;

    INiTransformInterface* g_niTransform = nullptr;
    INiTransformInterfaceV2* g_niTransformV2 = nullptr;
}

namespace Utils::SkeeUtils {
    bool Initialize() {
        if (g_niTransform || g_niTransformV2) {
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

        const auto version = base->GetVersion();
        if (version == kNiTransformVersionLegacy) {
            g_niTransformV2 = static_cast<INiTransformInterfaceV2*>(base);
            SKSE::log::info("[SFootRestrictor] SKEE NiTransform interface connected (version {}, legacy ABI)",
                            version);
            return true;
        }
        if (version < kNiTransformVersionCurrent) {
            SKSE::log::warn("[SFootRestrictor] Unsupported SKEE NiTransform interface version {}; heel heights "
                            "will read as 0",
                            version);
            return false;
        }

        g_niTransform = static_cast<INiTransformInterface*>(base);
        SKSE::log::info("[SFootRestrictor] SKEE NiTransform interface connected (version {})", version);
        return true;
    }

    float GetHeelHeight(RE::Actor* actor) {
        if (!actor) {
            return 0.0f;
        }

        auto* actorBase = actor->GetActorBase();
        const bool isFemale = actorBase && actorBase->IsFemale();
        if (g_niTransformV2) {
            auto query = [&](bool a_firstPerson, bool a_isFemale) {
                RE::NiTransform result;
                const bool found = g_niTransformV2->GetOverrideNodeTransform(
                    actor, a_firstPerson, a_isFemale, SkeeFixedString(kRootNodeName), SkeeFixedString(kHeelHeightKey),
                    kNodeTransformPositionKey, &result);
                logger::info("[SFootRestrictor] SKEE v2 query actor={} formID={:08X} female={} fp={} found={} x={:.4f} "
                             "y={:.4f} z={:.4f}",
                             actor->GetName(), actor->GetFormID(), a_isFemale, a_firstPerson, found, result.translate.x,
                             result.translate.y, result.translate.z);
                return found ? result : RE::NiTransform{};
            };

            logger::info("[SFootRestrictor] SKEE v2 heel query for {} (formID {:08X}), actor female={}",
                         actor->GetName(), actor->GetFormID(), isFemale);
            RE::NiTransform transform;
            const bool found = g_niTransformV2->GetOverrideNodeTransform(
                actor, false, isFemale, SkeeFixedString(kRootNodeName), SkeeFixedString(kHeelHeightKey),
                kNodeTransformPositionKey, &transform);
            logger::info("[SFootRestrictor] SKEE v2 primary query found={} x={:.4f} y={:.4f} z={:.4f}", found,
                         transform.translate.x, transform.translate.y, transform.translate.z);
            query(false, !isFemale);
            query(true, isFemale);
            query(true, !isFemale);
            if (!found) {
                return 0.0f;
            }
            return std::isfinite(transform.translate.z) ? transform.translate.z : 0.0f;
        }

        if (!g_niTransform) {
            return 0.0f;
        }

        if (!g_niTransform->HasNodeTransformPosition(actor, false, isFemale, kRootNodeName, kHeelHeightKey)) {
            return 0.0f;
        }

        const auto position =
            g_niTransform->GetNodeTransformPosition(actor, false, isFemale, kRootNodeName, kHeelHeightKey);
        return std::isfinite(position.z) ? position.z : 0.0f;
    }
}  // namespace Utils::SkeeUtils
