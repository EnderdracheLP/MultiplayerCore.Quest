#include "hooking.hpp"
#include "Networking/MultiplayerTypes.hpp"
#include "GlobalNamespace/MultiplayerLobbyConnectionController.hpp"
#include "GlobalNamespace/UnifiedNetworkPlayerModel.hpp"
#include "GlobalNamespace/INetworkPlayer.hpp"

namespace {
    // The game can reuse a session manager across rooms. Clear participation
    // before each connection sends its identity, leaving the previous results
    // and the player's spectator preference untouched.
    void ClearPreviousLevelState(GlobalNamespace::MultiplayerLobbyConnectionController* controller) {
        auto* session = MultiplayerCore::Session(controller->_multiplayerSessionManager);
        if (!session || session->isConnected) return;
        session->SetLocalPlayerState("finished_level", false);
        session->SetLocalPlayerState("was_active_at_level_start", false);
        session->SetLocalPlayerState("is_active", false);
    }
}

MAKE_AUTO_HOOK_MATCH(
    Lobby_ResetPartyLevelState,
    &GlobalNamespace::MultiplayerLobbyConnectionController::TryCreatePartyConnection,
    bool,
    GlobalNamespace::MultiplayerLobbyConnectionController* self,
    GlobalNamespace::UnifiedNetworkPlayerModel_JoinMatchmakingPartyConfig* config
) {
    ClearPreviousLevelState(self);
    return Lobby_ResetPartyLevelState(self, config);
}

MAKE_AUTO_HOOK_MATCH(
    Lobby_ResetDirectLevelState,
    &GlobalNamespace::MultiplayerLobbyConnectionController::ConnectToServer,
    void,
    GlobalNamespace::MultiplayerLobbyConnectionController* self,
    GlobalNamespace::INetworkPlayer* server,
    ::StringW password
) {
    ClearPreviousLevelState(self);
    Lobby_ResetDirectLevelState(self, server, password);
}
