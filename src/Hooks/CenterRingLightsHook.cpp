#include "hooking.hpp"
#include "GlobalNamespace/BeatmapObjectSpawnCenter.hpp"
#include "GlobalNamespace/MultiplayerCenterResizeController.hpp"
#include "GlobalNamespace/MultiplayerLayoutProvider.hpp"
#include "GlobalNamespace/MultiplayerLocalActiveCenterRingLightsController.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector3.hpp"
#include <cstddef>

MAKE_AUTO_HOOK_MATCH(
    CenterRingLights_Resize,
    &GlobalNamespace::MultiplayerLocalActiveCenterRingLightsController::Resize,
    void,
    GlobalNamespace::MultiplayerLocalActiveCenterRingLightsController* self
) {
    auto rows = self->_verticalLinePositions;
    auto lines = self->_horizontalLines;
    if (!rows || !lines) return;
    const auto spots = self->_layoutProvider->activePlayerSpotsCount;
    if (spots <= 1 || rows.size() == 0 || static_cast<std::size_t>(spots) <= lines.size() / rows.size()) {
        CenterRingLights_Resize(self);
        return;
    }

    // Vanilla indexes by spot starting at one, leaving the first group idle.
    // On overflow reuse it last and sample the midpoints of equal bands of
    // non-local spots. Never create or re-register additional lights.
    const auto groups = static_cast<int>(lines.size() / rows.size());
    if (!groups) return;
    using UnityEngine::Quaternion;
    using UnityEngine::Vector3;
    const auto edge = self->_centerResizeController->edgeDistanceFromCenter;
    const Vector3 center(0.0f, 0.0f, self->_beatmapObjectSpawnCenter->spawnCenterDistance);
    const auto roll = Quaternion::Euler(0.0f, 0.0f, 90.0f);
    const float step = 360.0f / static_cast<float>(spots);
    for (int i = 0; i < groups; ++i) {
        const auto spot = 1 + ((2LL * i + 1) * (spots - 1)) / (2LL * groups);
        const auto yaw = Quaternion::Euler(0.0f, step * static_cast<float>(spot), 0.0f);
        const auto rotation = Quaternion::op_Multiply(yaw, roll);
        const auto firstLine = ((i + 1) % groups) * rows.size();
        for (std::size_t row = 0; row < rows.size(); ++row) {
            auto line = lines[firstLine + row];
            if (!line) continue;
            const Vector3 offset(0.0f, rows[row], -edge);
            line->get_gameObject()->SetActive(true);
            line->set_position(Vector3::op_Addition(Quaternion::op_Multiply(yaw, offset), center));
            line->set_rotation(rotation);
        }
    }
}
