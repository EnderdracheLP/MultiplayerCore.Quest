#include "Beatmaps/LocalBeatmapLevel.hpp"
#include "Utils/ExtraSongData.hpp"
#include "logging.hpp"

DEFINE_TYPE(MultiplayerCore::Beatmaps, LocalBeatmapLevel);

using namespace MultiplayerCore::Utils;

namespace MultiplayerCore::Beatmaps {

    void LocalBeatmapLevel::ctor_2(StringW hash, GlobalNamespace::BeatmapLevel* localLevel) {
        INVOKE_CTOR();
        INVOKE_BASE_CTOR(i2c::class_of<Abstractions::MpBeatmapLevel*>());

        // invoke beatmaplevel ctor
        _ctor(
            localLevel->version,
            localLevel->hasPrecalculatedData,
            localLevel->levelID,
            localLevel->songName,
            localLevel->songSubName,
            localLevel->songAuthorName,
            localLevel->allMappers,
            localLevel->allLighters,
            localLevel->beatsPerMinute,
            localLevel->integratedLufs,
            localLevel->songTimeOffset,
            localLevel->previewStartTime,
            localLevel->previewDuration,
            localLevel->songDuration,
            localLevel->contentRating,
            localLevel->previewMediaData,
            localLevel->_gameplayTypeBeatmapBasicDatas // Use private field to avoid conversion problems
        );

        _localLevel = localLevel;
        set_levelHash(static_cast<std::string>(hash));

        auto custom = i2c::try_cast<SongCore::SongLoader::CustomBeatmapLevel*>(localLevel);
        if (!custom) return;
        auto info = custom->get_CustomSaveDataInfo();
        if (!info) return;
        auto details = info->get().TryGetBasicLevelDetails();
        if (!details) return;

        // Keep the optional color channels from SongCore. ExtraSongData fills
        // missing channels with white, which would advertise nonexistent colors.
        for (const auto& [characteristic, charts] : details->get().characteristicNameToBeatmapDetailsSet) {
            for (const auto& [difficulty, chart] : charts.difficultyToDifficultyBeatmapDetails) {
                auto index = static_cast<uint32_t>(difficulty);
                requirements[characteristic][index].assign(chart.requirements.begin(), chart.requirements.end());
                if (!chart.customColors) continue;
                const auto& colors = *chart.customColors;
                Abstractions::DifficultyColors entry;
                entry.colorLeft = colors.colorLeft;
                entry.colorRight = colors.colorRight;
                entry.envColorLeft = colors.envColorLeft;
                entry.envColorRight = colors.envColorRight;
                entry.envColorLeftBoost = colors.envColorLeftBoost;
                entry.envColorRightBoost = colors.envColorRightBoost;
                entry.obstacleColor = colors.obstacleColor;
                if (entry.AnyAreNotNull()) difficultyColors[characteristic][index] = entry;
            }
        }
        for (const auto& contributor : details->get().contributors)
            contributors.emplace_back(contributor.name, contributor.role, contributor.iconPath);
    }
}
