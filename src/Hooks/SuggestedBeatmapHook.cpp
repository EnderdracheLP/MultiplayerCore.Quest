#include "hooking.hpp"

#include "GlobalNamespace/BeatmapKey.hpp"
#include "GlobalNamespace/BeatmapLevelsModel.hpp"
#include "GlobalNamespace/GameServerLobbyFlowCoordinator.hpp"
#include "GlobalNamespace/ILobbyPlayersDataModel.hpp"
#include "GlobalNamespace/LevelSelectionFlowCoordinator.hpp"
#include "GlobalNamespace/SelectLevelCategoryViewController.hpp"
#include "System/Nullable_1.hpp"

using namespace GlobalNamespace;

MAKE_AUTO_HOOK_MATCH(
    Lobby_SelectSuggestedBeatmap,
    &GameServerLobbyFlowCoordinator::HandleServerPlayerListViewControllerSelectSuggestedBeatmap,
    void,
    GameServerLobbyFlowCoordinator* self,
    BeatmapKey key
) {
    // Publish even when the suggested level or pack is not installed.
    self->_lobbyPlayersDataModel->SetLocalPlayerBeatmapLevel(byref(key));
    auto* level = self->_beatmapLevelsModel->GetBeatmapLevel(key.levelId);
    auto* pack = self->_beatmapLevelsModel->GetLevelPackForLevelId(key.levelId);
    if (level && pack) {
        // SetLocalPlayerSelectedLevel would publish the key a second time.
        self->_lastSimpleLevelSelectionFlowCoordinatorState =
            LevelSelectionFlowCoordinator::State::New_ctor({}, pack, byref(key), level);
    }
}
