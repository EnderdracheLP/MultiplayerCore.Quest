#pragma once

#include "System/Object.hpp"
#include "custom-types/macros.hpp"
#include "custom-types/coroutine.hpp"
#include "lapiz/macros.hpp"

#include "Objects/MpPlayersDataModel.hpp"
#include "UI/MpRequirementsUI.hpp"
#include "Beatmaps/Providers/MpBeatmapLevelProvider.hpp"
#include "GlobalNamespace/EditableBeatmapSelectionView.hpp"

DECLARE_CLASS_CODEGEN(MultiplayerCore::UI, CustomEditableBeatmapSelectionView, GlobalNamespace::EditableBeatmapSelectionView) {
    DECLARE_INSTANCE_FIELD_PRIVATE(Objects::MpPlayersDataModel*, _mpPlayersDataModel);
    DECLARE_INSTANCE_FIELD_PRIVATE(Beatmaps::Providers::MpBeatmapLevelProvider*, _mpBeatmapLevelProvider);

    DECLARE_OVERRIDE_METHOD_MATCH(void, SetBeatmap, &GlobalNamespace::BeatmapSelectionView::SetBeatmap, by_ref<const GlobalNamespace::BeatmapKey> beatmapKey);

    DECLARE_INJECT_METHOD(void, Inject, MultiplayerCore::Objects::MpPlayersDataModel* mpPlayersDataModel, Beatmaps::Providers::MpBeatmapLevelProvider* mpBeatmapLevelProvider);

    DECLARE_INSTANCE_FIELD_PRIVATE(uint32_t, _selectionRevision);

    public:
    custom_types::Helpers::Coroutine SetBeatmapCoroutine(GlobalNamespace::BeatmapKey beatmapKey, std::string levelHash);
};