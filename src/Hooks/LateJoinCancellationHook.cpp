#include "hooking.hpp"
#include "GlobalNamespace/IMultiplayerSessionManager.hpp"
#include "GlobalNamespace/IConnectedPlayer.hpp"

#include "GlobalNamespace/FadeInOutController.hpp"
#include "GlobalNamespace/GameServerLobbyFlowCoordinator.hpp"
#include "GlobalNamespace/LobbyGameStateController.hpp"
#include "GlobalNamespace/LobbyGameStateModel.hpp"
#include "GlobalNamespace/MultiplayerGameState.hpp"
#include "GlobalNamespace/MultiplayerLobbyController.hpp"
#include "GlobalNamespace/MultiplayerLobbyState.hpp"
#include "UnityEngine/Resources.hpp"

using namespace GlobalNamespace;

namespace {
    void RestoreCancelledLateJoin(LobbyGameStateController* controller, StringW userId) {
        if (!userId || controller->levelStartInitiated || controller->state != MultiplayerLobbyState::LobbySetup) return;
        auto* model = controller->_lobbyGameStateModel;
        if (!model || model->gameState != MultiplayerGameState::Game) return;

        auto* session = controller->_multiplayerSessionManager;
        auto* owner = session ? session->get_connectionOwner() : nullptr;
        if (!owner || !owner->get_userId() || owner->get_userId() != userId) return;

        // The song ended between the initial Game reply and GetStartedLevel.
        // Complete the lobby setup the active flow skipped on that first reply.
        for (auto* flow : UnityEngine::Resources::FindObjectsOfTypeAll<GameServerLobbyFlowCoordinator*>()) {
            if (!flow || flow->m_CachedPtr.IsNull() || !flow->isActivated ||
                flow->_lobbyGameStateController != controller->i___GlobalNamespace__ILobbyGameStateController()) continue;
            auto lobby = flow->_multiplayerLobbyController;
            auto fade = flow->_fadeInOutController;
            if (!lobby || !fade) return;

            model->SetGameState(MultiplayerGameState::Lobby);
            if (!lobby->lobbyActivated) lobby->ActivateMultiplayerLobby();
            fade->FadeIn();
            return;
        }
    }
}

MAKE_AUTO_HOOK_MATCH(
    Lobby_RestoreCancelledLateJoin,
    &LobbyGameStateController::HandleMenuRpcManagerCancelledLevelStart,
    void,
    LobbyGameStateController* self,
    StringW userId
) {
    // The original handler clears levelStartInitiated on ordinary cancellations.
    RestoreCancelledLateJoin(self, userId);
    Lobby_RestoreCancelledLateJoin(self, userId);
}
