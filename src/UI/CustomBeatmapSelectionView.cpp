#include "UI/CustomBeatmapSelectionView.hpp"
#include "Beatmaps/Packets/MpBeatmapPacket.hpp"
#include "Beatmaps/Providers/MpBeatmapLevelProvider.hpp"
#include "GlobalNamespace/LevelBar.hpp"
#include "UI/MpRequirementsUI.hpp"
#include "UnityEngine/GameObject.hpp"
#include "Utilities.hpp"
#include "logging.hpp"
#include "songcore/shared/SongCore.hpp"
#include "beatsaber-hook/shared/utils/typedefs-wrappers.hpp"
#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"

DEFINE_TYPE(MultiplayerCore::UI, CustomBeatmapSelectionView);

namespace MultiplayerCore::UI {

    void CustomBeatmapSelectionView::Inject(Objects::MpPlayersDataModel* mpPlayersDataModel, Beatmaps::Providers::MpBeatmapLevelProvider* mpBeatmapLevelProvider) {
        _mpPlayersDataModel = mpPlayersDataModel;
        _mpBeatmapLevelProvider = mpBeatmapLevelProvider;
    }

    void CustomBeatmapSelectionView::SetBeatmap(ByRef<GlobalNamespace::BeatmapKey> beatmapKey) {
        static auto method = il2cpp_utils::il2cpp_type_check::MetadataGetter<&GlobalNamespace::BeatmapSelectionView::SetBeatmap>::methodInfo();
        static auto base = [](GlobalNamespace::BeatmapSelectionView* self, ByRef<GlobalNamespace::BeatmapKey> beatmapKey){ return il2cpp_utils::RunMethodRethrow<void, false>(self, method, beatmapKey); };
        ++_selectionRevision;
        if (!beatmapKey->IsValid()) {
            WARNING("beatmapkey was invalid, {} {} {}", beatmapKey->levelId, (int)beatmapKey->difficulty, beatmapKey->beatmapCharacteristic ? beatmapKey->beatmapCharacteristic->get_serializedName() : "null");
            return base(this, beatmapKey);
        }

        auto levelHash = HashFromLevelID(beatmapKey->levelId);
        if (levelHash.empty()) { // level wasn't custom
            DEBUG("Level {} wasn't custom", beatmapKey->levelId);
            return base(this, beatmapKey);
        }

        StartCoroutine(custom_types::Helpers::CoroutineHelper::New(SetBeatmapCoroutine(beatmapKey.heldRef, levelHash)));
    }

    custom_types::Helpers::Coroutine CustomBeatmapSelectionView::SetBeatmapCoroutine(GlobalNamespace::BeatmapKey beatmapKey, std::string levelHash) {
        // A remote suggestion can also be installed locally. Keep SongCore's own preview.
        GlobalNamespace::BeatmapLevel* level = SongCore::API::Loading::GetLevelByHash(levelHash);
        if (!level) {
            auto packet = _mpPlayersDataModel->FindLevelPacket(levelHash, beatmapKey.beatmapCharacteristic->serializedName);
            if (packet) {
                level = _mpBeatmapLevelProvider->GetBeatmapFromPacket(packet);
            } else {
                const auto revision = _selectionRevision;
                SafePtrUnity<CustomBeatmapSelectionView> owner(this);
                SafePtrUnity<GlobalNamespace::BeatmapCharacteristicSO> characteristic(beatmapKey.beatmapCharacteristic);
                const std::string levelId(beatmapKey.levelId);
                auto future = _mpBeatmapLevelProvider->GetBeatmapFromBeatSaverAsync(levelHash);
                while (future.wait_for(std::chrono::seconds(0)) != std::future_status::ready) co_yield nullptr;
                if (!owner || revision != owner->_selectionRevision || !characteristic) co_return;
                beatmapKey.levelId = levelId;
                beatmapKey.beatmapCharacteristic = characteristic.ptr();
                try {
                    level = future.get();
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

        _noLevelText->enabled = false;
        _levelBar->hide = false;
        _levelBar->Setup(level, beatmapKey.difficulty, beatmapKey.beatmapCharacteristic);
        co_return;
    }
}
