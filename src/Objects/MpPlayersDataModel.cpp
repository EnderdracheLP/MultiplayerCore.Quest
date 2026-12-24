#include "Objects/MpPlayersDataModel.hpp"
#include <algorithm>
#include <cctype>
#include "Beatmaps/Packets/MpBeatmapPacket.hpp"
#include "Beatmaps/NetworkBeatmapLevel.hpp"
#include "logging.hpp"
#include "Utilities.hpp"

#include "System/Collections/Generic/Dictionary_2.hpp"
#include "GlobalNamespace/BeatmapCharacteristicCollectionSO.hpp"
#include "GlobalNamespace/BeatmapCharacteristicCollection.hpp"
#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#include "GlobalNamespace/LobbyPlayerData.hpp"
#include "GlobalNamespace/IMultiplayerSessionManager.hpp"

DEFINE_TYPE(MultiplayerCore::Objects, MpPlayersDataModel);

using namespace MultiplayerCore::Beatmaps::Packets;

namespace MultiplayerCore::Objects {
    void MpPlayersDataModel::ctor(Networking::MpPacketSerializer* packetSerializer, Beatmaps::Providers::MpBeatmapLevelProvider* beatmapLevelProvider) {
        INVOKE_CTOR();
        Base::_ctor();

        _packetSerializer = packetSerializer;
        _beatmapLevelProvider = beatmapLevelProvider;
        _lastPlayerBeatmapPackets = PacketDict::New_ctor();
    }

    void MpPlayersDataModel::Activate_override() {
        DEBUG("Activate");
        _packetSerializer->RegisterCallback<MpBeatmapPacket*>(std::bind(&MpPlayersDataModel::HandleMpCoreBeatmapPacket, this, std::placeholders::_1, std::placeholders::_2));
        Base::Activate();
    }

    void MpPlayersDataModel::Deactivate_override() {
        DEBUG("Deactivate");
        _packetSerializer->UnregisterCallback<MpBeatmapPacket*>();
        Base::Deactivate();
    }

    void MpPlayersDataModel::Dispose() {
        Deactivate();
    }

    void MpPlayersDataModel::HandlePlayerConnected(GlobalNamespace::IConnectedPlayer* connectedPlayer) {
        Base::HandleMultiplayerSessionManagerPlayerConnected(connectedPlayer);
        GlobalNamespace::LobbyPlayerData* localPlayerData = nullptr;
        if (_playersData->TryGetValue(localUserId, byref(localPlayerData)) && localPlayerData) {
            SendMpBeatmapPacket(localPlayerData->beatmapKey, connectedPlayer);
        }
    }

    void MpPlayersDataModel::HandleMpCoreBeatmapPacket(MpBeatmapPacket* packet, GlobalNamespace::IConnectedPlayer* player) {
        DEBUG("'{}' selected song '{}'", player->get_userId(), packet->levelHash);
        DEBUG("Looking for characteristic {} on {}", packet->characteristic, fmt::ptr(_beatmapCharacteristicCollection));
        auto ch = _beatmapCharacteristicCollection->GetBeatmapCharacteristicBySerializedName(packet->characteristic);
        auto beatmapKey = GlobalNamespace::BeatmapKey(ch, packet->difficulty, fmt::format("custom_level_{}", packet->levelHash));

        PutPlayerPacket(player->userId, packet);
        SetPlayerBeatmapLevel(player->userId, beatmapKey);
    }

    void MpPlayersDataModel::HandleMenuRpcManagerGetRecommendedBeatmap_override(StringW userId) {
        GlobalNamespace::LobbyPlayerData* localPlayerData = nullptr;
        if (_playersData->TryGetValue(localUserId, byref(localPlayerData)) && localPlayerData) {
            SendMpBeatmapPacket(localPlayerData->beatmapKey, nullptr);
        }

        Base::HandleMenuRpcManagerGetRecommendedBeatmap(userId);
    }

    void MpPlayersDataModel::HandleMenuRpcManagerRecommendBeatmap_override(StringW userId, GlobalNamespace::BeatmapKeyNetSerializable* beatmapKey) {
        auto hash = HashFromLevelID(beatmapKey->levelID);
        if (!hash.empty()) return; // if this is a custom level return

        Base::HandleMenuRpcManagerRecommendBeatmap(userId, beatmapKey);
    }

    void MpPlayersDataModel::SetLocalPlayerBeatmapLevel_override(GlobalNamespace::BeatmapKey& beatmapKey) {
        DEBUG("Setting local player beatmap level id '{}'\r\nCheck difficulty '{}'\r\nCheck characteristic '{}'\r\nCheck BeatmapKey Valid '{}'", beatmapKey.levelId, (int)beatmapKey.difficulty, beatmapKey.beatmapCharacteristic ? beatmapKey.beatmapCharacteristic->serializedName : "null", beatmapKey.IsValid());
        SendMpBeatmapPacket(beatmapKey, nullptr);

        Base::SetLocalPlayerBeatmapLevel(byref(beatmapKey));
    }

    void MpPlayersDataModel::SendMpBeatmapPacket(GlobalNamespace::BeatmapKey beatmapKey, GlobalNamespace::IConnectedPlayer* player) {
        DEBUG("Sending mp beatmap packet for level '{}'", beatmapKey.levelId);

        auto levelId = beatmapKey.levelId;
        auto hash = HashFromLevelID(levelId);
        if (hash.empty()) {
            _lastPlayerBeatmapPackets->Remove(localUserId);
            DEBUG("not a custom level, returning...");
            return;
        }

        auto levelData = _beatmapLevelProvider->GetBeatmapFromLocalBeatmaps(hash);
        MpBeatmapPacket* packet = nullptr;
        if (levelData) {
            _lastPlayerBeatmapPackets->Remove(localUserId);
            packet = MpBeatmapPacket::New_1(levelData, beatmapKey);
        } else if (beatmapKey.beatmapCharacteristic) {
            // A suggestion may outlive the player who originally shared it.
            StringW characteristic = beatmapKey.beatmapCharacteristic->serializedName;
            packet = GetPlayerPacket(localUserId);
            if (!packet || std::string(packet->levelHash) != hash || packet->characteristic != characteristic)
                packet = FindLevelPacket(hash, characteristic);

            if (packet && packet->difficulty.value__ != beatmapKey.difficulty.value__)
                packet = MpBeatmapPacket::New_1(Beatmaps::NetworkBeatmapLevel::New_ctor(packet), beatmapKey);
            if (packet) PutPlayerPacket(localUserId, packet);
            else _lastPlayerBeatmapPackets->Remove(localUserId);
        }
        if (!packet) {
            WARNING("Could not get level data for beatmap '{}', returning!", hash);
            return;
        }

        // Check we have a value here, otherwise per player difficulty will break, 
        // honestly should just add difficulties to the packet, instead of relying on the requirements
        if (packet->requirements.empty() || !packet->requirements.contains(beatmapKey.difficulty.value__)) {
            ERROR("Could not determine difficulties for level, things may break or not work as expected");
        }


        if (player) {
            _packetSerializer->SendToPlayer(packet, player);
        } else {
            _packetSerializer->Send(packet);
        }
    }

    Beatmaps::Packets::MpBeatmapPacket* MpPlayersDataModel::GetPlayerPacket(StringW playerId) {
        Beatmaps::Packets::MpBeatmapPacket* value = nullptr;
        _lastPlayerBeatmapPackets->TryGetValue(playerId, byref(value));
        return value;
    }

    void MpPlayersDataModel::AddChartRequirements(std::string_view hash, std::string_view style, uint32_t difficulty,
                                                 std::vector<std::string>& requirements) {
        // A client without the map may have forwarded only a partial preview.
        auto packets = _lastPlayerBeatmapPackets->GetEnumerator();
        while (packets.MoveNext()) {
            auto [user, packet] = packets.Current;
            if (!_playersData->ContainsKey(user) || !packet || std::string(packet->characteristic) != style) continue;
            if (!std::ranges::equal(std::string(packet->levelHash), hash, [](unsigned char a, unsigned char b) {
                return std::tolower(a) == std::tolower(b);
            })) continue;
            auto it = packet->requirements.find(difficulty);
            if (it == packet->requirements.end()) continue;
            for (const auto& name : it->second)
                if (!name.empty() && std::ranges::find(requirements, name) == requirements.end())
                    requirements.push_back(name);
        }
        packets.Dispose();
    }

    void MpPlayersDataModel::PutPlayerPacket(StringW playerId, Beatmaps::Packets::MpBeatmapPacket* packet) {
        _lastPlayerBeatmapPackets->set_Item(playerId, packet);
    }

    Beatmaps::Packets::MpBeatmapPacket* MpPlayersDataModel::FindLevelPacket(std::string_view levelHash) {
        return FindLevelPacket(levelHash, nullptr);
    }

    Beatmaps::Packets::MpBeatmapPacket* MpPlayersDataModel::FindLevelPacket(std::string_view levelHash, StringW characteristic) {
        // Each packet describes one characteristic of the song.
        auto upperHash = std::string(levelHash);
        std::transform(upperHash.begin(), upperHash.end(), upperHash.begin(), toupper);

        Beatmaps::Packets::MpBeatmapPacket* packet = nullptr;
        auto enumerator = _lastPlayerBeatmapPackets->GetEnumerator();
        while (enumerator.MoveNext()) {
            auto [_, p] = enumerator.Current;
            std::string packetHash(p->levelHash);
            DEBUG("Found packetHash {}", packetHash);
            std::transform(packetHash.begin(), packetHash.end(), packetHash.begin(), toupper);
            if (packetHash == upperHash && (!characteristic || p->characteristic == characteristic)) {
                packet = p;
                break;
            }
        }
        enumerator.Dispose();
        return packet;
    }
}
