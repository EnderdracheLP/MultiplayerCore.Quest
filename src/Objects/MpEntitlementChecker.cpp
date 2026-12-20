#include "Networking/MultiplayerTypes.hpp"
#include "Objects/MpEntitlementChecker.hpp"
#include "Utils/ExtraSongData.hpp"
#include "Utils/EnumUtils.hpp"
#include "logging.hpp"
#include "tasks.hpp"
#include "Utilities.hpp"

#include "lapiz/utilities/MainThreadScheduler.hpp"
#include "bsml/Helpers/delegates.hpp"
#include "beatsaverplusplus/BeatSaver.hpp"
#include "songcore/SongLoader/RuntimeSongLoader.hpp"

#include "GlobalNamespace/IMenuRpcManager.hpp"
#include "GlobalNamespace/IBeatSaberConnectedPlayer.hpp"

DEFINE_TYPE(MultiplayerCore::Objects, MpEntitlementChecker);

// Accessing "private" method from pinkcore
namespace RequirementUtils {
    bool GetRequirementInstalled(std::string requirement);
}

namespace MultiplayerCore::Objects {
    void MpEntitlementChecker::ctor() {
        INVOKE_CTOR();
        INVOKE_BASE_CTOR(i2c::class_of<GlobalNamespace::NetworkPlayerEntitlementChecker*>());
    }

    void MpEntitlementChecker::Inject(GlobalNamespace::IBeatSaberMultiplayerSessionManager* sessionManager) {
        _sessionManager = MultiplayerCore::Session(sessionManager);
    }

    void MpEntitlementChecker::Start_override() {
        GlobalNamespace::NetworkPlayerEntitlementChecker::Start();
        _entitlementDelegate = BSML::MakeSystemAction<StringW, StringW, GlobalNamespace::EntitlementsStatus>(this, ___HandleSetIsEntitledToLevel_MethodRegistrator.get());
        _rpcManager->add_setIsEntitledToLevelEvent(_entitlementDelegate);
    }

    void MpEntitlementChecker::OnDestroy_override() {
        _destroyed = true;
        if (_entitlementDelegate) _rpcManager->remove_setIsEntitledToLevelEvent(_entitlementDelegate);
        _entitlementDelegate = nullptr;
        _entitlementsTasks.clear();
        GlobalNamespace::NetworkPlayerEntitlementChecker::OnDestroy();
    }

    void MpEntitlementChecker::HandleGetIsEntitledToLevel_override(StringW userId, StringW levelId) {
        GlobalNamespace::NetworkPlayerEntitlementChecker::HandleGetIsEntitledToLevel(userId, levelId);
    }

    static inline std::string_view EntitlementName(GlobalNamespace::EntitlementsStatus entitlement) {
        switch (entitlement) {
            case GlobalNamespace::EntitlementsStatus::Unknown:
                return "Unknown";
            case GlobalNamespace::EntitlementsStatus::NotOwned:
                return "NotOwned";
            case GlobalNamespace::EntitlementsStatus::NotDownloaded:
                return "NotDownloaded";
            case GlobalNamespace::EntitlementsStatus::Ok:
                return "Ok";
            default:
                return "Null";
        }
    }

    void MpEntitlementChecker::HandleSetIsEntitledToLevel(StringW userId, StringW levelId, GlobalNamespace::EntitlementsStatus entitlement) {
        // operator[] auto inserts instances so we can just check like this,
        // and since this method shouldn't ever be called with Unknown, this is a nice way of doing this

        {
            std::lock_guard lock(_entitlementsMutex);
            if (_entitlementsDictionary[userId][levelId] != entitlement || entitlement == GlobalNamespace::EntitlementsStatus::Unknown)
                DEBUG("Entitlement from '{}' for '{}' is {}", userId, levelId, EntitlementName(entitlement));
            _entitlementsDictionary[userId][levelId] = entitlement;
        }

        receivedEntitlementEvent.invoke(userId, levelId, entitlement);
    }

    EntitlementsStatusTask* MpEntitlementChecker::GetEntitlementStatus_override(StringW levelId) {
        if (auto existingTask = _entitlementsTasks.find(levelId); existingTask != _entitlementsTasks.end()) {
            return existingTask->second.ptr();
        }

        // because we cache tasks, we need to be in the sync execution to get the correct base task instead of the overridden (this method) task
        // therefore we get the base task before we enter our own new task which will await things, and is the one that we will return
        auto baseTask = NetworkPlayerEntitlementChecker::GetEntitlementStatus(levelId);

        safe_ptr<MpEntitlementChecker*> owner(this);
        safe_ptr<EntitlementsStatusTask*> rootedBaseTask(baseTask);
        const std::string localUserId(MultiplayerCore::ConnectedPlayer(_sessionManager->localPlayer)->get_userId());
        auto task = StartTask<GlobalNamespace::EntitlementsStatus>([owner, rootedBaseTask, localUserId, levelId = std::string(levelId)](){
            auto self = owner.ptr();
            auto baseTask = rootedBaseTask.ptr();
            using namespace std::chrono_literals;

            std::string levelHash(HashFromLevelID(std::string_view(levelId)));
            GlobalNamespace::EntitlementsStatus entitlement = GlobalNamespace::EntitlementsStatus::Unknown;
            if (levelHash.empty()) { // not custom level
                while (!baseTask->IsCompleted) std::this_thread::sleep_for(10ms);

                if (baseTask->IsFaulted || baseTask->IsCanceled) {
                    entitlement = GlobalNamespace::EntitlementsStatus::NotOwned;
                } else {
                    entitlement = baseTask->Result;
                }
            } else { // custom level
                entitlement = self->GetEntitlementStatus(levelHash);
            }

            DEBUG("Entitlement found for level {}: {}", levelId, EntitlementName(entitlement));
            if (!self->_destroyed) {
                std::lock_guard lock(self->_entitlementsMutex);
                self->_entitlementsDictionary[localUserId][levelId] = entitlement;
            }
            return entitlement;
        });

        _entitlementsTasks[levelId] = task; // Saves as SafePtr
        return task;
    }

    GlobalNamespace::EntitlementsStatus MpEntitlementChecker::GetEntitlementStatus(std::string_view levelHash) {
        if (levelHash.empty()) return GlobalNamespace::EntitlementsStatus::Unknown;
        DEBUG("Custom level levelhash: {}", levelHash);
        // Check if this custom song exists locally
        auto level = SongCore::API::Loading::GetLevelByHash(levelHash);
        if (level) {
            auto extraSongData = Utils::ExtraSongData::FromSaveData(level->standardLevelInfoSaveDataV2.value_or(nullptr));
            if (!extraSongData.has_value()) return GlobalNamespace::EntitlementsStatus::Ok;

            std::list<std::string> requirements;
            for (const auto& diff : extraSongData->difficulties) {
                if (diff.additionalDifficultyData.has_value()) {
                    for (const auto& req : diff.additionalDifficultyData->requirements) {
                        requirements.emplace_back(req);
                    }
                }
            }

            for (const auto& req : requirements) {
                if (!SongCore::API::Capabilities::IsCapabilityRegistered(req)) {
                    DEBUG("Missing requirement {}", req);
                    return GlobalNamespace::EntitlementsStatus::NotOwned;
                }
            }

            return GlobalNamespace::EntitlementsStatus::Ok;
        }

        // TODO: Check packet for the map

        // Check beatsaver for the map
        auto beatmapRes = BeatSaver::API::GetBeatmapByHash(std::string(levelHash));
        if (beatmapRes.DataParsedSuccessful()) {
            const auto& versions = beatmapRes.responseData->GetVersions();
            const auto& beatmapVersion = std::find_if(versions.begin(), versions.end(),
                [&levelHash](const auto& bv){ return bv.GetHash().size() == levelHash.size() && std::ranges::equal(bv.GetHash(), levelHash,
                    [](char a, char b){
                        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                    });
                }
            );

            if (beatmapVersion == versions.end()) {
                WARNING("Level hash {} was not found in map versions provided by beatsaver!", levelHash);
                return GlobalNamespace::EntitlementsStatus::NotOwned;
            }

            std::list<std::string> requirements;
            for (const auto& diff : beatmapVersion->GetDiffs()) {
                // if (diff.GetChroma()) requirements.emplace_back("Chroma"); //  Ignore as BeatSaver marks Suggestions and Requirements, we only need requirements
                if (diff.GetME()) requirements.emplace_back("Mapping Extensions");
                if (diff.GetNE()) requirements.emplace_back("Noodle Extensions");
            }

            // TODO: Also check packet for Chroma requirement
            for (const auto& req : requirements) {
                if (!SongCore::API::Capabilities::IsCapabilityRegistered(req)) {
                    DEBUG("Missing requirement {}", req);
                    return GlobalNamespace::EntitlementsStatus::NotOwned;
                }
            }

            return GlobalNamespace::EntitlementsStatus::NotDownloaded;
        }

        WARNING("Level hash {} was not found locally or on beatsaver", levelHash);
        // map didn't exist anywhere, must be WIP or something...
        // either way we don't have it and can't get it
        return GlobalNamespace::EntitlementsStatus::NotOwned;
    }

    GlobalNamespace::EntitlementsStatus MpEntitlementChecker::GetKnownEntitlement(StringW userId, StringW levelId) {
        std::lock_guard lock(_entitlementsMutex);
        auto userDict = _entitlementsDictionary.find(userId);
        if (userDict != _entitlementsDictionary.end()) {
            auto currentEntitlement = userDict->second.find(levelId);
            if (currentEntitlement != userDict->second.end())
                return currentEntitlement->second;
        }

        return GlobalNamespace::EntitlementsStatus::Unknown;
    }

}
