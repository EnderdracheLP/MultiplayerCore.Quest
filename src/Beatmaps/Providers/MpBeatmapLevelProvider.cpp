#include "beatsaber-hook/threading.hpp"
#include "beatsaber-hook/safeptr.hpp"
#include <mutex>
#include "Beatmaps/Providers/MpBeatmapLevelProvider.hpp"
#include "Beatmaps/NetworkBeatmapLevel.hpp"
#include "Beatmaps/LocalBeatmapLevel.hpp"
#include "Beatmaps/BeatSaverBeatmapLevel.hpp"
#include "Beatmaps/BeatSaverPreviewMediaData.hpp"

#include "beatsaber-hook/api.hpp"
#include "beatsaber-hook/members.hpp"
#include "beatsaber-hook/types.hpp"
#include "beatsaber-hook/utils.hpp"
#include "songcore/SongCore.hpp"
#include "beatsaverplusplus/BeatSaver.hpp"

#include "GlobalNamespace/EnvironmentName.hpp"
#include "GlobalNamespace/BeatmapBasicData.hpp"
#include "System/ValueTuple_2.hpp"

#include "Utilities.hpp"
#include "logging.hpp"
#include "System/ValueTuple_3.hpp"

DEFINE_TYPE(MultiplayerCore::Beatmaps::Providers, MpBeatmapLevelProvider);

namespace MultiplayerCore::Beatmaps::Providers {
    static std::mutex beatsaverCacheMutex;
    void MpBeatmapLevelProvider::ctor() {
        INVOKE_CTOR();
        _hashToNetworkLevels = HashToLevelDict::New_ctor();
        _hashToBeatsaverLevels = HashToLevelDict::New_ctor();
    }

    std::future<GlobalNamespace::BeatmapLevel*> MpBeatmapLevelProvider::GetBeatmapAsync(const std::string& levelHash) {
        auto map = GetBeatmapFromLocalBeatmaps(levelHash);
        if (map) return finished_future(map);
        return GetBeatmapFromBeatSaverAsync(levelHash);
    }

    std::future<GlobalNamespace::BeatmapLevel*> MpBeatmapLevelProvider::GetBeatmapFromBeatSaverAsync(const std::string& levelHash) {
        safe_ptr<MpBeatmapLevelProvider*> owner(this);
        return il2cpp_async(std::launch::async, [owner, levelHash]() mutable {
            auto liveOwner = std::move(owner);
            return liveOwner->GetBeatmapFromBeatSaver(levelHash);
        });
    }

    GlobalNamespace::BeatmapLevel* MpBeatmapLevelProvider::GetBeatmapFromBeatSaver(std::string levelHash) {
        GlobalNamespace::BeatmapLevel* level = nullptr;
        {
            std::lock_guard lock(beatsaverCacheMutex);
            if (_hashToBeatsaverLevels->TryGetValue(levelHash, by_ref(level))) return level;
        }

        auto beatmapRes = BeatSaver::API::GetBeatmapByHash(static_cast<std::string>(levelHash));
        if (beatmapRes.DataParsedSuccessful()) {
            auto result  = beatmapRes.responseData.value();

            if (result.GetVersions().empty()) {
                DEBUG("BeatSaver returned level '{}' did not contain any versions!!!", levelHash);
                return nullptr;
            }
            // Test check Diffs
            auto diffs = result.GetVersions().front().GetDiffs();
            if (diffs.empty()) {
                DEBUG("BPP returned level '{}' did not contain diffs!!!", levelHash);
            } else {
                for (auto& diff : diffs) {
                    DEBUG("Diff: {}", diff.GetDifficulty());
                }
            }
            try {
                std::lock_guard lock(beatsaverCacheMutex);
                if (_hashToBeatsaverLevels->TryGetValue(levelHash, by_ref(level))) return level;
                level = BeatSaverBeatmapLevel::Make(levelHash, result);
                _hashToBeatsaverLevels->Add(levelHash, level);
                return level;
            }
            catch (const std::exception& e) {
                // Fuck, had this happen a few times and then not, so idk what's going on there
                CRITICAL("IMPORTANT FORWARD TO MpCore DEVS IF YOU SEE THIS!!! - Failed to create BeatSaverBeatmapLevel: {}", e.what());
                Paper::Logger::Backtrace(MOD_ID, 20);
                return nullptr;
            }
        }

        return nullptr;
    }

    GlobalNamespace::BeatmapLevel* MpBeatmapLevelProvider::GetBeatmapFromLocalBeatmaps(const std::string& levelHash) {
        auto customLevel = SongCore::API::Loading::GetLevelByHash(levelHash);
        if (!customLevel) return nullptr;
        return Beatmaps::LocalBeatmapLevel::New_ctor(levelHash, customLevel);
    }

    GlobalNamespace::BeatmapLevel* MpBeatmapLevelProvider::GetBeatmapFromPacket(Packets::MpBeatmapPacket* packet) {
        // Different characteristics of a song carry separate chart metadata.
        StringW key = fmt::format("{}:{}", packet->levelHash, packet->characteristic);
        GlobalNamespace::BeatmapLevel* level = nullptr;
        if (_hashToNetworkLevels->TryGetValue(key, by_ref(level))) {
            // A peer without full song data can send just its selected difficulty.
            // Fill gaps on the shared preview without changing either player's packet.
            auto cached = static_cast<NetworkBeatmapLevel*>(level);
            auto& requirements = cached->requirements.at(packet->characteristic);
            for (const auto& [difficulty, incoming] : packet->requirements) {
                auto& known = requirements[difficulty];
                if (known.empty()) known = incoming;
            }
            auto& colors = cached->difficultyColors.at(packet->characteristic);
            for (const auto& [difficulty, incoming] : packet->mapColors) {
                auto& known = colors[difficulty];
                if (incoming.colorLeft) known.colorLeft = incoming.colorLeft;
                if (incoming.colorRight) known.colorRight = incoming.colorRight;
                if (incoming.envColorLeft) known.envColorLeft = incoming.envColorLeft;
                if (incoming.envColorRight) known.envColorRight = incoming.envColorRight;
                if (incoming.envColorLeftBoost) known.envColorLeftBoost = incoming.envColorLeftBoost;
                if (incoming.envColorRightBoost) known.envColorRightBoost = incoming.envColorRightBoost;
                if (incoming.obstacleColor) known.obstacleColor = incoming.obstacleColor;
            }
            return level;
        }

        level = NetworkBeatmapLevel::New_ctor(packet);
        _hashToNetworkLevels->Add(key, level);
        _hashToNetworkLevels->set_Item(packet->levelHash, level); // Legacy song-only lookup.
        return level;
    }

    GlobalNamespace::BeatmapLevel* MpBeatmapLevelProvider::TryGetBeatmapFromPacketHash(std::string levelHash) {
        GlobalNamespace::BeatmapLevel* level = nullptr;
        if (_hashToNetworkLevels->TryGetValue(levelHash, by_ref(level))) {
            return level;
        }
        return nullptr;
    }

    GlobalNamespace::BeatmapLevel* MpBeatmapLevelProvider::AddBasicBeatmapDataToLevel(GlobalNamespace::BeatmapLevel* level, const GlobalNamespace::BeatmapKey& beatmapKey, Packets::MpBeatmapPacket* packet) {
        using BasicDataDict = System::Collections::Generic::Dictionary_2<System::ValueTuple_3<GlobalNamespace::GameplayType, GlobalNamespace::BeatmapCharacteristic, GlobalNamespace::BeatmapDifficulty>, GlobalNamespace::BeatmapBasicData*>;
        BasicDataDict* dict = reinterpret_cast<BasicDataDict*>(level->_gameplayTypeBeatmapBasicDatas);

        if (!dict) {
            dict = BasicDataDict::New_ctor();
            level->_gameplayTypeBeatmapBasicDatas = dict;
        }

        auto key = System::ValueTuple_3<GlobalNamespace::GameplayType, GlobalNamespace::BeatmapCharacteristic, GlobalNamespace::BeatmapDifficulty>(
            beatmapKey.gameplayType, beatmapKey.characteristic,
            beatmapKey.difficulty
        );

        // TODO: Figure out why when using BeatSaverBeatmapLevel, allMappers and allLighters cause a segfault
        if (!dict->ContainsKey(key)) {
            dict->Add(
                key,
                GlobalNamespace::BeatmapBasicData::New_ctor(
                    0, 0, GlobalNamespace::EnvironmentName::getStaticF_Empty(),
                    nullptr, 0, 0, 0, 0,
                    (level->allMappers.size() > 0 ? level->allMappers : std::initializer_list<StringW>{packet ? packet->levelAuthorName : ""}), level->allLighters

                )
            );
        }

        level->_gameplayTypeBeatmapBasicDatas = dict;
        return level;
    }
}
