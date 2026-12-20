#include "hooking.hpp"
#include "GlobalNamespace/MultiplayerLobbyConnectionController.hpp"
#include "GlobalNamespace/IMultiplayerSessionManager.hpp"
#include "GlobalNamespace/INetworkPlayer.hpp"
#include "GlobalNamespace/CreateServerFormData.hpp"
#include "GlobalNamespace/SelectMultiplayerLobbyDestination.hpp"
#include "GlobalNamespace/BeatmapDifficultyMask.hpp"
#include "GlobalNamespace/SongPackMask.hpp"

using namespace GlobalNamespace;

namespace {
    // The session manager can outlive the room. Clear the last round's flags
    // before sending a new identity, without changing spectator preference.
    void ClearPreviousLevelState(MultiplayerLobbyConnectionController* controller) {
        auto* session = controller->_multiplayerSessionManager;
        if (!session || session->get_isConnected()) return;
        session->SetLocalPlayerState("finished_level", false);
        session->SetLocalPlayerState("was_active_at_level_start", false);
        session->SetLocalPlayerState("is_active", false);
    }
}

MAKE_AUTO_HOOK_MATCH(
    Lobby_CreateParty,
    &MultiplayerLobbyConnectionController::CreateParty,
    void,
    MultiplayerLobbyConnectionController* self,
    CreateServerFormData data
) {
    ClearPreviousLevelState(self);
    Lobby_CreateParty(self, data);
}

MAKE_AUTO_HOOK_MATCH(
    Lobby_ConnectToParty,
    &MultiplayerLobbyConnectionController::ConnectToParty,
    void,
    MultiplayerLobbyConnectionController* self,
    StringW serverCode
) {
    ClearPreviousLevelState(self);
    Lobby_ConnectToParty(self, serverCode);
}

MAKE_AUTO_HOOK_MATCH(
    Lobby_ConnectToServer,
    &MultiplayerLobbyConnectionController::ConnectToServer,
    void,
    MultiplayerLobbyConnectionController* self,
    INetworkPlayer* server, StringW password
) {
    ClearPreviousLevelState(self);
    Lobby_ConnectToServer(self, server, password);
}

MAKE_AUTO_HOOK_MATCH(
    Lobby_ConnectToMatchmaking,
    &MultiplayerLobbyConnectionController::ConnectToMatchmaking,
    void,
    MultiplayerLobbyConnectionController* self,
    BeatmapDifficultyMask difficulties, SongPackMask packs, bool allowSongSelection
) {
    ClearPreviousLevelState(self);
    Lobby_ConnectToMatchmaking(self, difficulties, packs, allowSongSelection);
}

MAKE_AUTO_HOOK_MATCH(
    Lobby_CreateOrConnectToDestinationParty,
    &MultiplayerLobbyConnectionController::CreateOrConnectToDestinationParty,
    void,
    MultiplayerLobbyConnectionController* self,
    SelectMultiplayerLobbyDestination* destination
) {
    ClearPreviousLevelState(self);
    Lobby_CreateOrConnectToDestinationParty(self, destination);
}
