#include "GlobalNamespace/BeatmapCharacteristicExtensions.hpp"
#include "Beatmaps/Packets/MpBeatmapPacket.hpp"
#include "Beatmaps/Abstractions/MpBeatmapLevel.hpp"

#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "songcore/SongLoader/RuntimeSongLoader.hpp"
#include "Utilities.hpp"
#include "logging.hpp"

DEFINE_TYPE(MultiplayerCore::Beatmaps::Packets, MpBeatmapPacket);

namespace MultiplayerCore::Beatmaps::Packets {
    void MpBeatmapPacket::New() {
        INVOKE_CTOR();
        INVOKE_BASE_CTOR(i2c::class_of<MultiplayerCore::Networking::Abstractions::MpPacket*>());
    }

    MpBeatmapPacket* MpBeatmapPacket::New_1(GlobalNamespace::BeatmapLevel* beatmapLevel, GlobalNamespace::BeatmapKey beatmapKey) {
        auto packet = MpBeatmapPacket::New_ctor();

        packet->levelHash = HashFromLevelID(beatmapLevel->levelID);
        packet->songName = beatmapLevel->songName;
        packet->songSubName = beatmapLevel->songSubName;
        packet->songAuthorName = beatmapLevel->songAuthorName;
        packet->levelAuthorName = beatmapLevel->allMappers && !beatmapLevel->allMappers.empty() ? beatmapLevel->allMappers.front() : StringW("");
        packet->beatsPerMinute = beatmapLevel->beatsPerMinute;
        packet->songDuration = beatmapLevel->songDuration;

        packet->characteristic = std::string(::GlobalNamespace::BeatmapCharacteristicExtensions::SerializedName(beatmapKey.characteristic));
        packet->difficulty = beatmapKey.difficulty;

        auto mpBeatmapLevel = i2c::try_cast<Abstractions::MpBeatmapLevel*>(beatmapLevel);
        if (mpBeatmapLevel) {
            auto req = mpBeatmapLevel->requirements.find(packet->characteristic);
            if (req != mpBeatmapLevel->requirements.end()) packet->requirements = req->second;
            else {
                DEBUG("Found no requirements for level {}", packet->levelHash);
                packet->requirements.emplace(beatmapKey.difficulty.value__, std::list<std::string>());
            }
            auto colors = mpBeatmapLevel->difficultyColors.find(packet->characteristic);
            if (colors != mpBeatmapLevel->difficultyColors.end())
                packet->mapColors = colors->second;
            packet->contributors.clear();
            packet->contributors.reserve(mpBeatmapLevel->contributors.size());
            for (const auto& c : mpBeatmapLevel->contributors) packet->contributors.emplace_back(c);
        } else {
            WARNING("BeatmapLevel not MpCore type: {}", packet->levelHash);
            packet->requirements.emplace(beatmapKey.difficulty.value__, std::list<std::string>());
        }

        return packet;
    }

    void MpBeatmapPacket::Serialize(LiteNetLib::Utils::NetDataWriter* writer) {
        writer->Put(levelHash);
        writer->Put(songName);
        writer->Put(songSubName);
        writer->Put(songAuthorName);
        writer->Put(levelAuthorName);
        writer->Put(beatsPerMinute);
        writer->Put(songDuration);

        writer->Put(characteristic);
        writer->Put((uint32_t)difficulty.value__);

        writer->Put((uint8_t)requirements.size());
        for (const auto& [key, value] : requirements) {
            writer->Put(uint8_t(key));
            writer->Put(uint8_t(value.size()));
            for (const auto& req : value)
                writer->Put(StringW(req));
        }

        // The wire format puts role before name, unlike Contributor.
        writer->Put(uint8_t(contributors.size()));
        for (const auto& contributor : contributors) {
            writer->Put(StringW(contributor.role));
            writer->Put(StringW(contributor.name));
            writer->Put(StringW(contributor.iconPath));
        }

        writer->Put(uint8_t(mapColors.size()));
        for (const auto& [key, value] : mapColors) {
            writer->Put(uint8_t(key));
            value.Serialize(writer);
        }
    }

    void MpBeatmapPacket::Deserialize(LiteNetLib::Utils::NetDataReader* reader) {
        levelHash = reader->GetString();
        songName = reader->GetString();
        songSubName = reader->GetString();
        songAuthorName = reader->GetString();
        levelAuthorName = reader->GetString();
        beatsPerMinute = reader->GetFloat();
        songDuration = reader->GetFloat();

        characteristic = reader->GetString();
        difficulty = reader->GetUInt();

        auto difficultyCount = reader->GetByte();
        for (std::size_t i = 0; i < difficultyCount; i++) {
            auto difficulty = reader->GetByte();
            auto reqCount = reader->GetByte();
            auto& reqsForDifficulty = requirements[difficulty];
            for (std::size_t j = 0; j < reqCount; j++)
                reqsForDifficulty.emplace_back(reader->GetString());
        }

        auto contributorCount = reader->GetByte();
        for (std::size_t i = 0; i < contributorCount; i++) {
            // Advance the reader in wire order before calling the constructor.
            const std::string role(reader->GetString());
            const std::string name(reader->GetString());
            const std::string iconPath(reader->GetString());
            contributors.emplace_back(name, role, iconPath);
        }

        auto colorCount = reader->GetByte();
        for (std::size_t i = 0; i < colorCount; i++) {
            auto difficulty = reader->GetByte();
            mapColors[difficulty].Deserialize(reader);
        }
    }
}
