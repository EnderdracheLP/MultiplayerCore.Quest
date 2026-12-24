#pragma once

#include "custom-types/shared/macros.hpp"
#include "lapiz/shared/macros.hpp"
#include "GlobalNamespace/NetworkPlayerEntitlementChecker.hpp"
#include "GlobalNamespace/ILobbyGameStateController.hpp"
#include "GlobalNamespace/ILobbyPlayersDataModel.hpp"
#include "GlobalNamespace/MultiplayerLevelLoader.hpp"
#include "GlobalNamespace/IMultiplayerSessionManager.hpp"
#include "GlobalNamespace/EntitlementsStatus.hpp"
#include "System/Collections/Concurrent/ConcurrentDictionary_2.hpp"
#include "System/Threading/Tasks/Task_1.hpp"
#include "System/Threading/Tasks/TaskCompletionSource_1.hpp"

#include <future>
#include <functional>
#include <span>
#include <unordered_map>
#include <string>
#include <mutex>
#include <atomic>
#include "System/Action_3.hpp"
namespace SongCore::SongLoader { class CustomBeatmapLevel; }
using EntitlementAction = System::Action_3<StringW, StringW, GlobalNamespace::EntitlementsStatus>;

using EntitlementsStatusTask = ::System::Threading::Tasks::Task_1<::GlobalNamespace::EntitlementsStatus>;

DECLARE_CLASS_CODEGEN(MultiplayerCore::Objects, MpEntitlementChecker, GlobalNamespace::NetworkPlayerEntitlementChecker) {
    DECLARE_INSTANCE_FIELD_PRIVATE(GlobalNamespace::IMultiplayerSessionManager*, _sessionManager);
    DECLARE_INSTANCE_FIELD_PRIVATE(EntitlementAction*, _entitlementDelegate);
    DECLARE_INSTANCE_FIELD_PRIVATE(GlobalNamespace::ILobbyGameStateController*, _lobby);
    DECLARE_INSTANCE_FIELD_PRIVATE(GlobalNamespace::MultiplayerLevelLoader*, _loader);

    DECLARE_INJECT_METHOD(void, Inject, GlobalNamespace::IMultiplayerSessionManager* sessionManager);

    DECLARE_INSTANCE_METHOD(void, Start_override);
    DECLARE_INSTANCE_METHOD(void, OnDestroy_override);
    DECLARE_INSTANCE_METHOD(void, HandleGetIsEntitledToLevel_override, StringW userId, StringW levelId);
    DECLARE_INSTANCE_METHOD(EntitlementsStatusTask*, GetEntitlementStatus_override, StringW levelId);

    DECLARE_INSTANCE_METHOD(void, HandleSetIsEntitledToLevel, StringW userId, StringW levelId, GlobalNamespace::EntitlementsStatus entitlement);
    DECLARE_INSTANCE_METHOD(GlobalNamespace::EntitlementsStatus, GetKnownEntitlement, StringW userId, StringW levelId);

    DECLARE_CTOR(ctor);
    DECLARE_SIMPLE_DTOR();
    public:
        void BindLobby(GlobalNamespace::ILobbyGameStateController* lobby, GlobalNamespace::MultiplayerLevelLoader* loader);
        void BindLobby(GlobalNamespace::ILobbyGameStateController* lobby, GlobalNamespace::MultiplayerLevelLoader* loader,
                       GlobalNamespace::ILobbyPlayersDataModel* players);
        void UnbindLobby(GlobalNamespace::MultiplayerLevelLoader* loader);
        UnorderedEventCallback<std::string, std::string, GlobalNamespace::EntitlementsStatus> receivedEntitlementEvent;

    private:
        void OnSongsLoaded();
        // The callback wrapper uses the stored function address to unsubscribe.
        std::function<void(std::span<SongCore::SongLoader::CustomBeatmapLevel* const>)> _songsLoaded;
        std::unordered_map<std::string, bool> _installedByHash;
        std::mutex _entitlementsMutex;
        std::atomic<bool> _destroyed{false};
        GlobalNamespace::BeatmapKey CurrentChart(std::string_view levelId);
        std::unordered_map<std::string, std::unordered_map<std::string, GlobalNamespace::EntitlementsStatus>> _entitlementsDictionary;
        std::unordered_map<std::string, SafePtr<EntitlementsStatusTask>> _entitlementsTasks;
        // Append to preserve the offsets of existing fields used by other mods.
        DECLARE_INSTANCE_FIELD_PRIVATE(GlobalNamespace::ILobbyPlayersDataModel*, _players);
};
