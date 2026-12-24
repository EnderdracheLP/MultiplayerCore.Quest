#include "hooking.hpp"
#include "Networking/MultiplayerTypes.hpp"
#include "GlobalNamespace/MultiplayerConnectedPlayerFacade.hpp"
#include "GlobalNamespace/MultiplayerConnectedPlayerIntroAnimator.hpp"
#include "GlobalNamespace/MultiplayerIntroAnimationController.hpp"
#include "GlobalNamespace/MultiplayerPlayersManager.hpp"
#include "System/Collections/Generic/IReadOnlyCollection_1.hpp"
#include "System/Collections/Generic/IReadOnlyList_1.hpp"
#include "UnityEngine/Playables/PlayableDirector.hpp"

MAKE_AUTO_HOOK_MATCH(
    SkippedIntro_FinishAdditionalPlayers,
    &GlobalNamespace::MultiplayerIntroAnimationController::TransitionToAfterIntroAnimationState,
    void,
    GlobalNamespace::MultiplayerIntroAnimationController* self
) {
    SkippedIntro_FinishAdditionalPlayers(self);

    // BindTimeline handles four remotes at a time. Skipping the intro evaluates
    // only its first batch, leaving later avatars at their initial zero scale.
    auto manager = self->_multiplayerPlayersManager;
    auto players = manager->get_allActiveAtGameStartPlayers();
    if (!players) return;
    using Players = System::Collections::Generic::IReadOnlyCollection_1<GlobalNamespace::IBeatSaberConnectedPlayer*>;
    const auto count = static_cast<Players*>(*players)->get_Count();
    int remotes = 0;
    for (int i = 0; i < count; ++i) {
        auto player = MultiplayerCore::ConnectedPlayer(players->Item[i]);
        if (!player || player->get_isMe() || ++remotes <= 4) continue;

        GlobalNamespace::MultiplayerConnectedPlayerFacade* facade = nullptr;
        if (!manager->TryGetConnectedPlayerController(player->get_userId(), by_ref(facade)) ||
            !facade || facade->m_CachedPtr.IsNull()) continue;
        auto animator = facade->get_introAnimator();
        if (!animator) continue;
        auto director = animator->_introPlayableDirector;
        if (!director) continue;
        director->set_time(director->get_duration());
        director->Evaluate();
    }
}
