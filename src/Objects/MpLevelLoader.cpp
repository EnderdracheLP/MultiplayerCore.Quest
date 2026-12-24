#include "Objects/MpLevelLoader.hpp"
#include "Utils/ExtraSongData.hpp"
#include "lapiz/shared/utilities/MainThreadScheduler.hpp"
#include "songcore/shared/SongLoader/RuntimeSongLoader.hpp"
#include "logging.hpp"
#include "tasks.hpp"
#include "Utilities.hpp"

#include "GlobalNamespace/IConnectedPlayer.hpp"
#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "GlobalNamespace/IBeatmapLevelData.hpp"
#include "System/Threading/CancellationTokenSource.hpp"
#include "System/Collections/Generic/IReadOnlyList_1.hpp"
#include "System/Collections/Generic/IReadOnlyCollection_1.hpp"
#include "System/Action_2.hpp"
#include <atomic>
#include <memory>
#include <type_traits>

DEFINE_TYPE(MultiplayerCore::Objects, MpLevelLoader);

namespace MultiplayerCore::Objects {
    void MpLevelLoader::ctor(SongCore::SongLoader::RuntimeSongLoader* runtimeSongLoader, SongCore::Capabilities* capabilities, GlobalNamespace::IMultiplayerSessionManager* sessionManager, MpLevelDownloader* levelDownloader, GlobalNamespace::NetworkPlayerEntitlementChecker* entitlementChecker, GlobalNamespace::IMenuRpcManager* rpcManager) {
        INVOKE_CTOR();
        GlobalNamespace::MultiplayerLevelLoader::_ctor();

        _runtimeSongLoader = runtimeSongLoader;
        _capabilities = capabilities;
        _sessionManager = sessionManager;
        _levelDownloader = levelDownloader;
        _entitlementChecker = il2cpp_utils::try_cast<MpEntitlementChecker>(entitlementChecker).value_or(nullptr);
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
            if (_startTime > _multiplayerSessionManager->syncTime) return;

            // we are past countdown, now check all players
            auto allPlayersReady = All(_multiplayerSessionManager->connectedPlayers, [this, levelId](auto p){
                return
                _entitlementChecker->GetKnownEntitlement(p->userId, levelId) == GlobalNamespace::EntitlementsStatus::Ok || // has level
                p->HasState("in_gameplay") || // already playing
                p->HasState("backgrounded") || // not actively in game
                !p->HasState("wants_to_play_next_level"); // doesn't want to play (spectator)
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
        if (!_beatmapLevelData->ContainsBeatmapData(byref(beatmapKey))) {
            _beatmapLevelData = nullptr;
            return;
        }

        auto level = _runtimeSongLoader->GetLevelByHash(levelHash);
        if (!level || !level->CustomSaveDataInfo) return;
        auto diffDataOpt = level->CustomSaveDataInfo->get().TryGetCharacteristicAndDifficulty(
            beatmapKey.beatmapCharacteristic->serializedName, beatmapKey.difficulty);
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
        SafePtr<MpLevelLoader> owner(this);
        SafePtr<System::Threading::CancellationTokenSource> source(cancellationToken._source);
        return StartTask<GlobalNamespace::LoadBeatmapLevelDataResult>([owner, source, levelId](CancellationToken token) -> GlobalNamespace::LoadBeatmapLevelDataResult {
            auto self = owner.ptr();
            try {
                // Lapiz can drain progress more slowly than the network produces it.
                // Keep one notification per download. -1 means no notification is queued.
                auto pending = std::make_shared<std::atomic<double>>(-1.0);
                auto success = self->_levelDownloader->TryDownloadLevelAsync(levelId, [owner, source, token, pending](double value) {
                    if (pending->exchange(value) != -1.0) return;
                    Lapiz::Utilities::MainThreadScheduler::Schedule([owner, source, token, pending]() mutable {
                        auto latest = pending->exchange(-1.0);
                        if (!token.IsCancellationRequested && owner->_getBeatmapCancellationTokenSource == source.ptr())
                            owner->Report(latest);
                    });
                }).get();
                if (token.IsCancellationRequested) return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_Error();
                if (!success) {
                    DEBUG("Failed to download level");
                    return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_Error();
                }
                auto level = self->_runtimeSongLoader->GetLevelByLevelID(levelId);
                if (!level) {
                    DEBUG("Couldn't get level by id");
                    return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_Error();
                }
                if (!level->beatmapLevelData) {
                    DEBUG("level data is null!");
                    return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_Error();
                }
                DEBUG("Got level data for level {}: {}", levelId, fmt::ptr(level->beatmapLevelData));
                return GlobalNamespace::LoadBeatmapLevelDataResult(false, level->beatmapLevelData);
            } catch(std::exception const& e) {
                ERROR("Caught error during beatmap level download: {}, what: {}", typeid(e).name(), e.what());
            }
            return ::GlobalNamespace::LoadBeatmapLevelDataResult::getStaticF_Error();
        }, std::forward<CancellationToken>(cancellationToken));
    }

    void MpLevelLoader::Report(double progress) {
        progressUpdated.invoke(progress);
    }
}
