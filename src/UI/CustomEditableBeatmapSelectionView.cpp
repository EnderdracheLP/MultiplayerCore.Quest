#include "GlobalNamespace/BeatmapCharacteristicExtensions.hpp"
#include "UI/CustomEditableBeatmapSelectionView.hpp"
#include "Beatmaps/Packets/MpBeatmapPacket.hpp"
#include "Beatmaps/Providers/MpBeatmapLevelProvider.hpp"
#include "GlobalNamespace/LevelBar.hpp"
#include "UI/MpRequirementsUI.hpp"
#include "UnityEngine/GameObject.hpp"
#include "Utilities.hpp"
#include "logging.hpp"
#include "songcore/SongCore.hpp"
#include "beatsaber-hook/safeptr.hpp"

DEFINE_TYPE(MultiplayerCore::UI, CustomEditableBeatmapSelectionView);

namespace MultiplayerCore::UI {

    void CustomEditableBeatmapSelectionView::Inject(Objects::MpPlayersDataModel* mpPlayersDataModel, Beatmaps::Providers::MpBeatmapLevelProvider* mpBeatmapLevelProvider) {
        _mpPlayersDataModel = mpPlayersDataModel;
        _mpBeatmapLevelProvider = mpBeatmapLevelProvider;
    }

    void CustomEditableBeatmapSelectionView::SetBeatmap(by_ref<const GlobalNamespace::BeatmapKey> beatmapKey) {
        ++_selectionRevision;
        // The generated virtual wrapper dispatches back to this override, even
        // with C++ base qualification. Invoke the base MethodInfo explicitly.
        static auto method = i2c::metadata_getter<&GlobalNamespace::EditableBeatmapSelectionView::SetBeatmap>::method_info();
        if (!GlobalNamespace::BeatmapKey(*beatmapKey).IsValid()) {
            DEBUG("beatmapkey was invalid");
            return cordl_internals::RunMethodRethrow<void>(this, method, beatmapKey);
        }

        auto levelHash = HashFromLevelID(beatmapKey->levelId);
        if (levelHash.empty()) { // level wasn't custom
            DEBUG("Level {} wasn't custom", beatmapKey->levelId);
            return cordl_internals::RunMethodRethrow<void>(this, method, beatmapKey);
        }

        StartCoroutine(custom_types::Helpers::CoroutineHelper::New(SetBeatmapCoroutine((*beatmapKey), levelHash)));
    }

    custom_types::Helpers::Coroutine CustomEditableBeatmapSelectionView::SetBeatmapCoroutine(GlobalNamespace::BeatmapKey beatmapKey, std::string levelHash) {
        // A recommendation describes the chart, not its artwork. Prefer the
        // installed level and its SongCore preview, even if a packet arrived.
        GlobalNamespace::BeatmapLevel* level = SongCore::API::Loading::GetLevelByHash(levelHash);
        if (!level) {
            auto packet = _mpPlayersDataModel->FindLevelPacket(levelHash, GlobalNamespace::BeatmapCharacteristicExtensions::SerializedName(beatmapKey.characteristic));
            if (packet) {
                level = _mpBeatmapLevelProvider->GetBeatmapFromPacket(packet);
            } else {
                const auto revision = _selectionRevision;
                safe_ptr<CustomEditableBeatmapSelectionView*> owner(this);
                safe_ptr<StringW> id(beatmapKey.levelId);
                auto fut = _mpBeatmapLevelProvider->GetBeatmapFromBeatSaverAsync(levelHash);
                while (fut.wait_for(std::chrono::seconds(0)) != std::future_status::ready) co_yield nullptr;
                if (!owner || revision != owner->_selectionRevision) co_return;
                beatmapKey.levelId = id.ptr();
                try {
                    level = fut.get();
                } catch (...) {
                    WARNING("Preview lookup failed for {}", levelHash);
                }
            }
            if (!level) {
                _noLevelText->enabled = true;
                _levelBar->hide = true;
                co_return;
            }
            level = _mpBeatmapLevelProvider->AddBasicBeatmapDataToLevel(level, beatmapKey, packet);
        }

        _clearButton->gameObject->SetActive(showClearButton);
        _noLevelText->enabled = false;
        _levelBar->hide = false;
        _levelBar->Setup(level, beatmapKey.difficulty, beatmapKey.characteristic);
        co_return;
    }
}
