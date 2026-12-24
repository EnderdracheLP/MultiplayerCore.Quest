#include "../Networking/MultiplayerTypes.hpp"
#pragma once

#include "beatsaber-hook/callback.hpp"
#include "System/Object.hpp"
#include "custom-types/macros.hpp"
#include "MpLevelDownloader.hpp"
#include "MpEntitlementChecker.hpp"
#include "songcore/Capabilities.hpp"
#include "songcore/SongLoader/RuntimeSongLoader.hpp"

#include "GlobalNamespace/MultiplayerLevelLoader.hpp"
#include "GlobalNamespace/NetworkPlayerEntitlementChecker.hpp"
#include "GlobalNamespace/IBeatSaberMultiplayerSessionManager.hpp"
#include "GlobalNamespace/ILevelGameplaySetupData.hpp"
#include "GlobalNamespace/IMenuRpcManager.hpp"
#include "System/Threading/Tasks/Task_1.hpp"
#include "System/Threading/CancellationToken.hpp"

#include <cstdarg>

DECLARE_CLASS_CODEGEN(MultiplayerCore::Objects, MpLevelLoader, GlobalNamespace::MultiplayerLevelLoader) {
    DECLARE_INSTANCE_FIELD_PRIVATE(SongCore::SongLoader::RuntimeSongLoader*, _runtimeSongLoader);
    DECLARE_INSTANCE_FIELD_PRIVATE(SongCore::Capabilities*, _capabilities);
    DECLARE_INSTANCE_FIELD_PRIVATE(MultiplayerCore::SessionManager*, _sessionManager);
    DECLARE_INSTANCE_FIELD_PRIVATE(MpLevelDownloader*, _levelDownloader);
    DECLARE_INSTANCE_FIELD_PRIVATE(MpEntitlementChecker*, _entitlementChecker);
    DECLARE_INSTANCE_FIELD_PRIVATE(GlobalNamespace::IMenuRpcManager*, _rpcManager);

    DECLARE_INSTANCE_METHOD(void, LoadLevel_override, GlobalNamespace::ILevelGameplaySetupData* gameplaySetupData, long initialStartTime);
    DECLARE_INSTANCE_METHOD(void, Tick_override);
    DECLARE_CTOR(ctor, SongCore::SongLoader::RuntimeSongLoader* runtimeSongLoader, SongCore::Capabilities* capabilities, GlobalNamespace::IBeatSaberMultiplayerSessionManager* sessionManager, MpLevelDownloader* levelDownloader, GlobalNamespace::NetworkPlayerEntitlementChecker* entitlementChecker, GlobalNamespace::IMenuRpcManager* rpcManager);

    public:
        System::Threading::Tasks::Task_1<GlobalNamespace::LoadBeatmapLevelDataResult>* StartDownloadBeatmapLevelAsyncTask(std::string levelId, System::Threading::CancellationToken cancellationToken);
        unordered_event_callback<double> progressUpdated;
    private:
        void UnloadLevelIfRequirementsNotMet();
        void Report(double progress);
};
