#include "beatsaber-hook/safeptr.hpp"
#include "GlobalNamespace/EnvironmentsListModel.hpp"
#include "GlobalNamespace/BeatmapCharacteristicExtensions.hpp"
#include "hooking.hpp"
#include "logging.hpp"

#include "Utilities.hpp"
#include "Objects/MpPlayersDataModel.hpp"
#include "Beatmaps/NoInfoBeatmapLevel.hpp"
using namespace MultiplayerCore;

#include "bsml/BSML/MainThreadScheduler.hpp"
#include "custom-types/delegate.hpp"

#include "songcore/SongCore.hpp"

#include "GlobalNamespace/LobbyGameStateController.hpp"
#include "GlobalNamespace/ILevelGameplaySetupData.hpp"
#include "GlobalNamespace/IBeatmapLevelData.hpp"
#include "GlobalNamespace/MultiplayerLevelScenesTransitionSetupData.hpp"
#include "GlobalNamespace/PlayerDataModel.hpp"
#include "GlobalNamespace/PlayerData.hpp"
#include "GlobalNamespace/MenuTransitionsHelper.hpp"
#include "GlobalNamespace/ColorSchemesSettings.hpp"
#include "GlobalNamespace/LevelBar.hpp"
#include "GlobalNamespace/MultiplayerResultsViewController.hpp"
#include "BGLib/Polyglot/Localization.hpp"
#include "System/Action.hpp"
#include "System/Action_2.hpp"
#include "System/Action_1.hpp"

#include "Utilities.hpp"

static Objects::MpPlayersDataModel* _mpPlayersDataModel = nullptr;
static Beatmaps::Providers::MpBeatmapLevelProvider* _mpLevelProvider = nullptr;

static std::shared_future<GlobalNamespace::BeatmapLevel*> GetLevelForChart(const std::string& hash, GlobalNamespace::BeatmapKey key) {
    if (_mpPlayersDataModel && key.IsValid()) {
        auto packet = _mpPlayersDataModel->FindLevelPacket(hash, GlobalNamespace::BeatmapCharacteristicExtensions::SerializedName(key.characteristic));
        if (packet) {
            auto level = _mpLevelProvider->GetBeatmapFromPacket(packet);
            if (level) return finished_future(level);
        }
    }
    return _mpLevelProvider->GetBeatmapAsync(hash);
}

MAKE_AUTO_HOOK_ORIG_MATCH(LobbyGameStateController_StartMultiplayerLevel, &::GlobalNamespace::LobbyGameStateController::StartMultiplayerLevel, void, GlobalNamespace::LobbyGameStateController* self, GlobalNamespace::ILevelGameplaySetupData* gameplaySetupData, GlobalNamespace::IBeatmapLevelData* beatmapLevelData, System::Action* beforeSceneSwitchCallback) {
    INFO("LobbyGameStateController_StartMultiplayerLevel");
    _mpPlayersDataModel = i2c::try_cast<Objects::MpPlayersDataModel*>(self->_lobbyPlayersDataModel);
    _mpLevelProvider = _mpPlayersDataModel ? _mpPlayersDataModel->_beatmapLevelProvider : _mpLevelProvider;
    static GlobalNamespace::BeatmapKey key;
    key = gameplaySetupData ? gameplaySetupData->beatmapKey : GlobalNamespace::BeatmapKey();
    auto hash  = key.IsValid() ? HashFromLevelID(key.levelId) : "";

    DEBUG("Check gameplaySetupData ptr {}, beatmapLevelData ptr {}, mpPlayerDataModel ptr {}, mpLevelProvider ptr {}, hash {}", fmt::ptr(gameplaySetupData), fmt::ptr(beatmapLevelData), fmt::ptr(_mpPlayersDataModel), fmt::ptr(_mpLevelProvider), hash);

    if (gameplaySetupData && !beatmapLevelData && _mpLevelProvider && !hash.empty()) {
        WARNING("No beatmapLevelData, attempting to go into spectator with our level type");
        auto beatmapLevelFut = GetLevelForChart(hash, key);
        self->countdownStarted = false;
        self->StopListeningToGameStart(); // Ensure we stop listening for the start event while we run our start task

        BSML::MainThreadScheduler::AwaitFuture(beatmapLevelFut, [beatmapLevelFut, hash, self, gameplaySetupData, beatmapLevelData, beforeSceneSwitchCallback]() mutable -> void {
            if (self->countdownStarted) return; // Another countdown has started, don't start the level

            GlobalNamespace::BeatmapLevel* beatmapLevel = beatmapLevelFut.get();
            if (!beatmapLevel) {
                DEBUG("No beatmapLevel found, creating a NoInfoBeatmapLevel");
                beatmapLevel = Beatmaps::NoInfoBeatmapLevel::New_ctor(hash);
            }
            // GlobalNamespace::BeatmapLevel* beatmapLevel = Beatmaps::NoInfoBeatmapLevel::New_ctor(hash);
            _mpLevelProvider->AddBasicBeatmapDataToLevel(beatmapLevel, key);

            auto gameModeText = GlobalNamespace::GameMode::Multiplayer;
            self->_menuTransitionsHelper->StartMultiplayerLevel(gameModeText, by_ref(key), beatmapLevel, beatmapLevelData,
                self->_playerDataModel->playerData->colorSchemesSettings->GetOverrideColorScheme(), gameplaySetupData->gameplayModifiers,
                self->_playerDataModel->playerData->playerSpecificSettings, self->_environmentsListModel, nullptr, BGLib::Polyglot::Localization::Get("BUTTON_MENU"),
                false,
                beforeSceneSwitchCallback,
                custom_types::MakeDelegate<System::Action_2<GlobalNamespace::MultiplayerLevelScenesTransitionSetupData*, GlobalNamespace::MultiplayerResultsData*>*>(
                    self,
                    (std::function<void(GlobalNamespace::LobbyGameStateController*, GlobalNamespace::MultiplayerLevelScenesTransitionSetupData*, GlobalNamespace::MultiplayerResultsData*)>)&GlobalNamespace::LobbyGameStateController::HandleMultiplayerLevelDidFinish
                ),
                custom_types::MakeDelegate<System::Action_1<GlobalNamespace::DisconnectedReason>*>(
                    self,
                    (std::function<void(GlobalNamespace::LobbyGameStateController*, GlobalNamespace::DisconnectedReason)>)&GlobalNamespace::LobbyGameStateController::HandleMultiplayerLevelDidDisconnect
                )
            );
        });
        return;
    } // Safety check to avoid crashing the game, we leave the lobby then
    else if (!beatmapLevelData && !_mpLevelProvider && !hash.empty()) {
        WARNING("No beatmapLevelData and no MpBeatmapLevelProvider, cannot start level, disconnecting...");
        self->HandleMultiplayerLevelDidDisconnect(GlobalNamespace::DisconnectedReason::ClientConnectionClosed);
        return;
    }
    LobbyGameStateController_StartMultiplayerLevel(self, gameplaySetupData, beatmapLevelData, beforeSceneSwitchCallback);
}

MAKE_AUTO_HOOK_MATCH(MultiplayerResultsViewController_Init, &::GlobalNamespace::MultiplayerResultsViewController::Init, void, GlobalNamespace::MultiplayerResultsViewController* self, GlobalNamespace::MultiplayerResultsData* multiplayerResultsData, GlobalNamespace::BeatmapKey beatmapKey,  bool showBackToLobbyButton, bool showBackToMenuButton) {
    INFO("MultiplayerResultsViewController_Init");
    MultiplayerResultsViewController_Init(self, multiplayerResultsData, beatmapKey, showBackToLobbyButton, showBackToMenuButton);
    if (!_mpPlayersDataModel || !beatmapKey.IsValid() || !self->_levelBar) return;
    auto hash = HashFromLevelID(beatmapKey.levelId);
    if (_mpLevelProvider && !hash.empty() && !SongCore::API::Loading::GetLevelByHash(hash)) {
        auto beatmapLevelFut = GetLevelForChart(hash, beatmapKey);
        self->_levelBar->hide = true;
        BSML::MainThreadScheduler::AwaitFuture(beatmapLevelFut, [beatmapLevelFut, owner = safe_ptr<GlobalNamespace::MultiplayerResultsViewController*>(self), hash, beatmapKey]() mutable -> void {
            auto self = owner.ptr();
            if (!self || self->m_CachedPtr.IsNull() || !self->_levelBar) return;
            GlobalNamespace::BeatmapLevel* beatmapLevel = beatmapLevelFut.get();
            if (!beatmapLevel) {
                beatmapLevel = Beatmaps::NoInfoBeatmapLevel::New_ctor(hash);
            }
            self->_levelBar->Setup(beatmapLevel, beatmapKey.difficulty, beatmapKey.characteristic);
            self->_levelBar->hide = false;
        });
    }
}
