#include "Objects/MpEntitlementChecker.hpp"
#include "Objects/MpPlayersDataModel.hpp"
#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "GlobalNamespace/BeatmapKey.hpp"
#include "GlobalNamespace/ILevelGameplaySetupData.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include "logging.hpp"
#include "tasks.hpp"
#include "Utilities.hpp"

#include "lapiz/shared/utilities/MainThreadScheduler.hpp"
#include "bsml/shared/Helpers/delegates.hpp"
#include "beatsaverplusplus/shared/BeatSaver.hpp"
#include "songcore/shared/SongCore.hpp"

#include "GlobalNamespace/IMenuRpcManager.hpp"
#include "GlobalNamespace/IConnectedPlayer.hpp"

DEFINE_TYPE(MultiplayerCore::Objects, MpEntitlementChecker);

namespace MultiplayerCore::Objects {
    namespace {
        using Status = GlobalNamespace::EntitlementsStatus;
        using Key = GlobalNamespace::BeatmapKey;

        constexpr std::array<std::string_view, 5> difficultyNames{"Easy", "Normal", "Hard", "Expert", "ExpertPlus"};

        struct RemoteChart {
            std::string characteristic, difficulty;
            std::vector<std::string> requirements;
        };

        // An initial vote may precede SetSelectedBeatmap. Until a chart is
        // selected, at least one individual chart must satisfy every requirement.
        Status LocalStatus(SongCore::SongLoader::CustomBeatmapLevel* level, Key key) {
            auto info = level->CustomSaveDataInfo;
            if (!info) return Status::Ok;
            auto details = info->get().TryGetBasicLevelDetails();
            if (!details) return Status::Ok;
            bool found = false;
            const bool exact = key.IsValid();
            const auto characteristic = exact ? std::string(key.beatmapCharacteristic->serializedName) : std::string{};
            for (const auto& [name, set] : details->get().characteristicNameToBeatmapDetailsSet) {
                if (exact && name != characteristic) continue;
                for (const auto& [difficulty, chart] : set.difficultyToDifficultyBeatmapDetails) {
                    if (exact && static_cast<int>(difficulty) != key.difficulty.value__) continue;
                    found = true;
                    if (std::ranges::all_of(chart.requirements, [](const auto& requirement) {
                        return SongCore::API::Capabilities::IsCapabilityRegistered(requirement);
                    })) return Status::Ok;
                }
            }
            // Missing custom metadata alone cannot prove a chart is absent.
            return found ? Status::NotOwned : Status::Ok;
        }

        Status RemoteStatus(const std::vector<RemoteChart>& charts, Key key) {
            const bool exact = key.IsValid();
            if (exact && static_cast<size_t>(key.difficulty.value__) >= difficultyNames.size()) return Status::NotOwned;
            const auto characteristic = exact ? std::string(key.beatmapCharacteristic->serializedName) : std::string{};
            for (const auto& chart : charts) {
                if (exact && (chart.characteristic != characteristic || chart.difficulty != difficultyNames[key.difficulty.value__])) continue;
                if (std::ranges::all_of(chart.requirements, [](const auto& name) {
                    return SongCore::API::Capabilities::IsCapabilityRegistered(name);
                })) return Status::NotDownloaded;
            }
            return Status::NotOwned;
        }

        std::vector<RemoteChart> FetchCharts(const std::string& hash) {
            std::vector<RemoteChart> charts;
            auto response = BeatSaver::API::GetBeatmapByHash(hash);
            if (!response.DataParsedSuccessful()) return charts;
            for (const auto& version : response.responseData->GetVersions()) {
                if (!std::ranges::equal(version.GetHash(), hash, [](unsigned char a, unsigned char b) {
                    return std::tolower(a) == std::tolower(b);
                })) continue;
                for (const auto& diff : version.GetDiffs()) {
                    auto& chart = charts.emplace_back(RemoteChart{diff.GetCharacteristic(), diff.GetDifficulty(), {}});
                    // Only these BeatSaver flags imply requirements. Chroma can be a suggestion.
                    if (diff.GetME()) chart.requirements.emplace_back("Mapping Extensions");
                    if (diff.GetNE()) chart.requirements.emplace_back("Noodle Extensions");
                }
                break;
            }
            return charts;
        }
    }

    void MpEntitlementChecker::BindLobby(GlobalNamespace::ILobbyGameStateController* lobby, GlobalNamespace::MultiplayerLevelLoader* loader) {
        BindLobby(lobby, loader, nullptr);
    }

    void MpEntitlementChecker::BindLobby(GlobalNamespace::ILobbyGameStateController* lobby, GlobalNamespace::MultiplayerLevelLoader* loader,
                                        GlobalNamespace::ILobbyPlayersDataModel* players) {
        if (_loader != loader) UnbindLobby(_loader);
        _lobby = lobby;
        _players = players;
        _loader = loader;
        if (!_songsLoaded) {
            _songsLoaded = [owner = SafePtrUnity<MpEntitlementChecker>(this)](auto) {
                if (owner && !owner->_destroyed) owner->OnSongsLoaded();
            };
            SongCore::API::Loading::GetSongsLoadedEvent() += _songsLoaded;
        }
    }

    void MpEntitlementChecker::UnbindLobby(GlobalNamespace::MultiplayerLevelLoader* loader) {
        if (_loader != loader) return;
        if (_songsLoaded) {
            SongCore::API::Loading::GetSongsLoadedEvent() -= _songsLoaded;
            _songsLoaded = {};
        }
        _installedByHash.clear();
        _lobby = nullptr;
        _players = nullptr;
        _loader = nullptr;
    }

    void MpEntitlementChecker::OnSongsLoaded() {
        // SongCore publishes this event on the main thread after replacing its
        // hash index. The stock DLC invalidation event does not cover it.
        bool changed = false;
        for (auto& [hash, installed] : _installedByHash) {
            bool now = SongCore::API::Loading::GetLevelByHash(hash) != nullptr;
            if (now == installed) continue;
            installed = now;
            changed = true;
        }
        // The active loader sends its own terminal status. Do not clear the
        // server's readiness cache in the middle of a multiplayer download.
        if (!changed || !_loader || _loader->_gameplaySetupData || !_sessionManager->isConnected) return;
        auto* local = _sessionManager->get_localPlayer();
        if (local && local->HasState("in_menu")) _rpcManager->InvalidateLevelEntitlementStatuses();
    }

    GlobalNamespace::BeatmapKey MpEntitlementChecker::CurrentChart(std::string_view levelId) {
        // A per-player StartLevel overrides the lobby default.
        auto loading = _loader ? _loader->_gameplaySetupData : nullptr;
        auto selected = _lobby ? _lobby->selectedLevelGameplaySetupData : nullptr;
        for (auto data : {loading, selected}) {
            if (!data) continue;
            auto key = data->beatmapKey;
            if (key.IsValid() && std::string(key.levelId) == levelId) return key;
        }
        return {};
    }

    void MpEntitlementChecker::ctor() {
        INVOKE_CTOR();
        INVOKE_BASE_CTOR(classof(GlobalNamespace::NetworkPlayerEntitlementChecker*));
    }

    void MpEntitlementChecker::Inject(GlobalNamespace::IMultiplayerSessionManager* sessionManager) {
        _sessionManager = sessionManager;
    }

    void MpEntitlementChecker::Start_override() {
        GlobalNamespace::NetworkPlayerEntitlementChecker::Start();
        _entitlementDelegate = BSML::MakeSystemAction<StringW, StringW, GlobalNamespace::EntitlementsStatus>(this, ___HandleSetIsEntitledToLevel_MethodRegistrator.get());
        _rpcManager->add_setIsEntitledToLevelEvent(_entitlementDelegate);
    }

    void MpEntitlementChecker::OnDestroy_override() {
        _destroyed = true;
        UnbindLobby(_loader);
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
        // Share overlapping checks only. SongCore can install or remove a level
        // in this lobby, and a completed lookup no longer proves entitlement.
        if (auto existingTask = _entitlementsTasks.find(levelId); existingTask != _entitlementsTasks.end()) {
            if (!existingTask->second->IsCompleted) return existingTask->second.ptr();
            _entitlementsTasks.erase(existingTask);
        }

        const std::string id(levelId);
        const std::string hash = HashFromLevelID(levelId);
        auto* local = _sessionManager->get_localPlayer();
        const std::string localUserId = local ? std::string(local->get_userId()) : std::string{};
        SafePtrUnity<MpEntitlementChecker> owner(this);
        auto remember = [owner, localUserId, id](Status status) {
            if (!localUserId.empty() && owner && !owner->_destroyed) {
                std::lock_guard lock(owner->_entitlementsMutex);
                owner->_entitlementsDictionary[localUserId][id] = status;
            }
            return status;
        };

        if (hash.empty()) {
            // Invoke the base method while the original-method guard is active.
            SafePtr<EntitlementsStatusTask> base(NetworkPlayerEntitlementChecker::GetEntitlementStatus(levelId));
            auto task = StartTask<Status>([base, remember]() {
                using namespace std::chrono_literals;
                while (!base->IsCompleted) std::this_thread::sleep_for(10ms);
                return remember(base->IsFaulted || base->IsCanceled ? Status::NotOwned : base->Result);
            });
            _entitlementsTasks.emplace(id, task);
            return task;
        }

        auto installed = SongCore::API::Loading::GetLevelByHash(hash);
        _installedByHash[hash] = installed != nullptr;
        if (installed) {
            return EntitlementsStatusTask::New_ctor(remember(LocalStatus(installed, CurrentChart(id))));
        }

        // Only fetch metadata on the worker. Re-read the current chart and
        // installation state on the main thread when completing the request.
        SafePtr<EntitlementsStatusTask> task(EntitlementsStatusTask::New_ctor());
        _entitlementsTasks.emplace(id, task);
        il2cpp_utils::il2cpp_aware_thread([owner, task, remember, id, hash]() {
            std::vector<RemoteChart> charts;
            try {
                charts = FetchCharts(hash);
            } catch (...) {
                WARNING("Unable to fetch metadata for {}", hash);
            }
            Lapiz::Utilities::MainThreadScheduler::Schedule([owner, task, remember, id, hash, charts = std::move(charts)]() mutable {
                if (!owner || owner->_destroyed) {
                    task->TrySetResult(Status::NotOwned);
                    return;
                }
                auto key = owner->CurrentChart(id);
                auto level = SongCore::API::Loading::GetLevelByHash(hash);
                if (!level && owner->_players) {
                    auto players = il2cpp_utils::try_cast<MpPlayersDataModel>(owner->_players).value_or(nullptr);
                    if (players) {
                        for (auto& chart : charts) {
                            auto diff = std::ranges::find(difficultyNames, chart.difficulty);
                            if (diff != difficultyNames.end())
                                players->AddChartRequirements(hash, chart.characteristic, diff - difficultyNames.begin(), chart.requirements);
                        }
                    }
                }
                task->TrySetResult(remember(level ? LocalStatus(level, key) : RemoteStatus(charts, key)));
            });
        }).detach();
        return task.ptr();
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
