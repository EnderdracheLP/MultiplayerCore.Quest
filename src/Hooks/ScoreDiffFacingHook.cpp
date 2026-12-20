#include "hooking.hpp"
#include "Networking/MultiplayerTypes.hpp"
#include "GlobalNamespace/MultiplayerScoreDiffText.hpp"
#include "UnityEngine/Camera.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector3.hpp"
#include <cmath>
#include <numbers>

MAKE_AUTO_HOOK_MATCH(
    RemoteScoreDiff_FaceCamera,
    &GlobalNamespace::MultiplayerScoreDiffText::AnimateScoreDiff,
    void,
    GlobalNamespace::MultiplayerScoreDiffText* self,
    int scoreDiff
) {
    RemoteScoreDiff_FaceCamera(self, scoreDiff);
    // The local duel label shares the animation but owns its own orientation.
    if (!self->_useAutomaticLeadPlayerSelection || !self->get_isActiveAndEnabled()) return;
    auto player = MultiplayerCore::ConnectedPlayer(self->_connectedPlayer);
    if (!player || player->get_isMe()) return;
    auto camera = UnityEngine::Camera::get_main();
    if (!camera) return;

    auto panel = self->get_transform();
    auto position = panel->get_position();
    auto eye = camera->get_transform()->get_position();
    const float dx = position.x - eye.x;
    const float dz = position.z - eye.z;
    const float distanceSquared = dx * dx + dz * dz;
    if (!std::isfinite(distanceSquared) || distanceSquared <= 1e-6f) return;

    // Both children face local -Z with a +90 degree yaw on the panel.
    const float yaw = std::atan2(dx, dz) * (180.0f / std::numbers::pi_v<float>) - 90.0f;
    panel->set_rotation(UnityEngine::Quaternion::Euler(0.0f, yaw, 0.0f));
}
