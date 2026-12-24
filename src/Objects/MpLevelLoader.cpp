#include "Networking/MultiplayerTypes.hpp"
#include "GlobalNamespace/BeatmapCharacteristicExtensions.hpp"
#include "Objects/MpLevelLoader.hpp"
#include "Utils/ExtraSongData.hpp"
#include "lapiz/utilities/MainThreadScheduler.hpp"
#include "songcore/SongLoader/RuntimeSongLoader.hpp"
#include "logging.hpp"
#include "tasks.hpp"
#include "Utilities.hpp"

#include "GlobalNamespace/IBeatSaberConnectedPlayer.hpp"
#include "GlobalNamespace/IBeatmapLevelData.hpp"
#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "GlobalNamespace/BeatmapLevelsModel.hpp"
#include "System/Threading/CancellationTokenSource.hpp"
#include "System/Collections/Generic/IReadOnlyList_1.hpp"
#include "System/Collections/Generic/IReadOnlyCollection_1.hpp"
#include "System/Action_2.hpp"
#include <type_traits>

DEFINE_TYPE(MultiplayerCore::Objects, MpLevelLoader);

namespace MultiplayerCore::Objects {
    void MpLevelLoader::ctor(SongCore::SongLoader::RuntimeSongLoader* runtimeSongLoader, SongCore::Capabilities* capabilities, GlobalNamespace::IBeatSaberMultiplayerSessionManager* sessionManager, MpLevelDownloader* levelDownloader, GlobalNamespace::NetworkPlayerEntitlementChecker* entitlementChecker, GlobalNamespace::IMenuRpcManager* rpcManager) {
        INVOKE_CTOR();
        GlobalNamespace::MultiplayerLevelLoader::_ctor();

        _runtimeSongLoader = runtimeSongLoader;
        _capabilities = capabilities;
        _sessionManager = MultiplayerCore::Session(sessionManager);
        _levelDownloader = levelDownloader;
        _entitlementChecker = i2c::try_cast<MpEntitlementChecker*>(entitlementChecker);
        _rpcManager = rpcManager;
    }

    void MpLevelLoader::LoadLevel_override(GlobalNamespace::ILevelGameplaySetupData* gameplaySetupData, long initialStartTime) {
        using Base = GlobalNamespace::MultiplayerLevelLoader;
        auto key = gameplaySetupData->beatmapKey;
        std::string levelId(key.levelId);
        std::string levelHash(!levelId.empty() ? HashFromLevelID(std::string_view(levelId)) : "");

        DEBUG("Loading Level '{}'", levelHash.empty() ? levelId : levelHash);
        Base::LoadLevel(gameplaySetupData, initialStartTime);
        if (levelHash.empty()) {
            DEBUG("Ignoring level (not a custom level hash): {}", levelId);
            return;
        }

        bool downloadNeeded = _runtimeSongLoader->GetLevelByHash(levelHash) == nullptr;

        if (downloadNeeded) {
            _getBeatmapLevelResultTask = StartDownloadBeatmapLevelAsyncTask(levelId, _getBeatmapCancellationTokenSource->Token);
        }
    }

    template<typename T, typename U>
    requires(std::is_invocable_r_v<bool, U, T>)
    bool All(System::Collections::Generic::IReadOnlyList_1<T>* list, U predicate) {
        auto count = list->i___System__Collections__Generic__IReadOnlyCollection_1_T_()->Count;
        if (count == 0) WARNING("0 items checked!");
        for (int i = 0; i < count; i++) {
            auto item = list->get_Item(i);
            if (!predicate(item)) return false;
        }

        return true;
    }

    void MpLevelLoader::Tick_override() {
        using MultiplayerBeatmapLoaderState = GlobalNamespace::MultiplayerLevelLoader::MultiplayerBeatmapLoaderState;
        using Base = GlobalNamespace::MultiplayerLevelLoader;
        if (_loaderState == MultiplayerBeatmapLoaderState::NotLoading) return;

        auto beatmapKey = _gameplaySetupData->beatmapKey;
        if (!beatmapKey.IsValid()) return;

        auto levelId = beatmapKey.levelId;

        if (_loaderState == MultiplayerBeatmapLoaderState::WaitingForCountdown) {
            // if start time is greater than sync time we're still in countdown, don't try to do anything.
            if (_startTime > MultiplayerCore::Session(_multiplayerSessionManager)->syncTime) return;

            // we are past countdown, now check all players
            auto allPlayersReady = All(MultiplayerCore::Session(_multiplayerSessionManager)->connectedPlayers, [this, levelId](auto p){
                return
                _entitlementChecker->GetKnownEntitlement(MultiplayerCore::ConnectedPlayer(p)->get_userId(), levelId) == GlobalNamespace::EntitlementsStatus::Ok || // has level
                MultiplayerCore::ConnectedPlayer(p)->HasState("in_gameplay") || // already playing
                MultiplayerCore::ConnectedPlayer(p)->HasState("backgrounded") || // not actively in game
                !MultiplayerCore::ConnectedPlayer(p)->HasState("wants_to_play_next_level"); // doesn't want to play (spectator)
            });

            if (!allPlayersReady) return;
            DEBUG("All players finished loading");

            Base::Tick();
            return;
        }

        Base::Tick();

        auto loadDidFinish = (_loaderState == MultiplayerBeatmapLoaderState::WaitingForCountdown);
        if (!loadDidFinish) return;

        // The game enters WaitingForCountdown even on a failed load. Report
        // exactly once, after validating the data the countdown will receive.
        if (_beatmapLevelData) UnloadLevelIfRequirementsNotMet();
        auto status = _beatmapLevelData ? GlobalNamespace::EntitlementsStatus::Ok : GlobalNamespace::EntitlementsStatus::NotOwned;
        _rpcManager->SetIsEntitledToLevel(levelId, status);
    }

    void MpLevelLoader::UnloadLevelIfRequirementsNotMet() {
        auto beatmapKey = _gameplaySetupData->beatmapKey;
        auto levelId = beatmapKey.levelId;
        auto levelHash = HashFromLevelID(levelId);
        // not a custom level
        if (levelHash.empty()) return;

        // SongCore metadata may omit charts with no custom data. The actual
        // loaded data is authoritative for the player's requested chart.
        const auto& requested = beatmapKey;
        if (!_beatmapLevelData->ContainsBeatmapData(by_ref(requested))) {
            _beatmapLevelData = nullptr;
            return;
        }

        auto level = _runtimeSongLoader->GetLevelByHash(levelHash);
        if (!level || !level->CustomSaveDataInfo) return;
        auto diffDataOpt = level->CustomSaveDataInfo->get().TryGetCharacteristicAndDifficulty(
            std::string(GlobalNamespace::BeatmapCharacteristicExtensions::SerializedName(beatmapKey.characteristic)), beatmapKey.difficulty);
        if (!diffDataOpt.has_value()) return;

        auto& diffData = diffDataOpt->get();
        bool requirementsMet = true;
        for (auto& requirement : diffData.requirements) {
            if (_capabilities->IsCapabilityRegistered(requirement)) continue;
            WARNING("Level requirements not met: {}", requirement);
            requirementsMet = false;
        }

        if (requirementsMet) return;

        DEBUG("Level will be unloaded due to unmet requirements");
        _beatmapLevelData = nullptr;
    }

    System::Threading::Tasks::Task_1<GlobalNamespace::LoadBeatmapLevelDataResult>* MpLevelLoader::StartDownloadBeatmapLevelAsyncTask(std::string levelId, System::Threading::CancellationToken cancellationToken) {
        safe_ptr<MpLevelLoader*> owner(this);
        safe_ptr<System::Threading::CancellationTokenSource*> source(cancellationToken._source);
        return StartTask<GlobalNamespace::LoadBeatmapLevelDataResult>([owner, source, levelId](CancellationToken token) -> GlobalNamespace::LoadBeatmapLevelDataResult {
            auto self = owner.ptr();
            try {
                auto success = self->_levelDownloader->TryDownloadLevelAsync(levelId, [owner, source, token](double value) {
                    Lapiz::Utilities::MainThreadScheduler::Schedule([owner, source, token, value]() mutable {
                        if (!token.IsCancellationRequested) owner->Report(value);
                    });
                }).get();
                if (token.IsCancellationRequested) return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_BeatmapLevelDataNotFound();
                if (!success) {
                    DEBUG("Failed to download level");
                    return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_BeatmapLevelDataNotFound();
                }
                auto level = self->_runtimeSongLoader->GetLevelByLevelID(levelId);
                if (!level) {
                    DEBUG("Couldn't get level by id");
                    return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_BeatmapLevelDataNotFound();
                }
                if (!level->beatmapLevelData) {
                    DEBUG("level data is null!");
                    return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_BeatmapLevelDataNotFound();
                }
                DEBUG("Got level data for level {}: {}", levelId, fmt::ptr(level->beatmapLevelData));
                return GlobalNamespace::LoadBeatmapLevelDataResult::Success(level->beatmapLevelData);
            } catch(std::exception const& e) {
                ERROR("Caught error during beatmap level download: {}, what: {}", typeid(e).name(), e.what());
            }
            return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_BeatmapLevelDataNotFound();
        }, std::forward<CancellationToken>(cancellationToken));
    }

    void MpLevelLoader::Report(double progress) {
        progressUpdated.invoke(progress);
    }
}
