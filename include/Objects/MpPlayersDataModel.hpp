#pragma once

#include "System/Object.hpp"
#include "custom-types/macros.hpp"
#include "GlobalNamespace/LobbyPlayersDataModel.hpp"
#include "GlobalNamespace/BeatmapKeyNetSerializable.hpp"
#include "System/IDisposable.hpp"

#include "Networking/MpPacketSerializer.hpp"
#include "Beatmaps/Providers/MpBeatmapLevelProvider.hpp"
#include "Beatmaps/Packets/MpBeatmapPacket.hpp"

DECLARE_CLASS_CODEGEN(MultiplayerCore::Objects, MpPlayersDataModel, GlobalNamespace::LobbyPlayersDataModel) {
    DECLARE_INSTANCE_FIELD_PRIVATE(Networking::MpPacketSerializer*, _packetSerializer);
    DECLARE_INSTANCE_FIELD(Beatmaps::Providers::MpBeatmapLevelProvider*, _beatmapLevelProvider);
    using PacketDict = System::Collections::Generic::Dictionary_2<StringW, Beatmaps::Packets::MpBeatmapPacket*>;
    DECLARE_INSTANCE_FIELD_PRIVATE(PacketDict*, _lastPlayerBeatmapPackets);

    DECLARE_INSTANCE_METHOD(void, HandleMpCoreBeatmapPacket, Beatmaps::Packets::MpBeatmapPacket* packet, GlobalNamespace::IBeatSaberConnectedPlayer* player);
    DECLARE_OVERRIDE_METHOD_MATCH(void, Dispose, &System::IDisposable::Dispose);
    DECLARE_CTOR(ctor, Networking::MpPacketSerializer* packetSerializer, Beatmaps::Providers::MpBeatmapLevelProvider* beatmapLevelProvider);

    public:
        Beatmaps::Packets::MpBeatmapPacket* GetPlayerPacket(StringW playerId);
        Beatmaps::Packets::MpBeatmapPacket* FindLevelPacket(std::string_view levelHash);
        Beatmaps::Packets::MpBeatmapPacket* FindLevelPacket(std::string_view levelHash, StringW characteristic);

        __declspec(property(get=GetPlayerPacket, put=PutPlayerPacket)) Beatmaps::Packets::MpBeatmapPacket* PlayerPacket[];

        using Base = GlobalNamespace::LobbyPlayersDataModel;
        void Activate_override();
        void Deactivate_override();
        void HandlePlayerConnected(GlobalNamespace::IConnectedPlayer* connectedPlayer);
        void HandleMenuRpcManagerGetRecommendedBeatmap_override(StringW userId);
        void HandleMenuRpcManagerRecommendBeatmap_override(StringW userId, GlobalNamespace::BeatmapKeyNetSerializable* beatmapKey);
        void SetLocalPlayerBeatmapLevel_override(const GlobalNamespace::BeatmapKey& beatmapKey);
        void SendMpBeatmapPacket(GlobalNamespace::BeatmapKey beatmapKey, GlobalNamespace::IBeatSaberConnectedPlayer* player = nullptr);
    private:
        void PutPlayerPacket(StringW playerId, Beatmaps::Packets::MpBeatmapPacket* packet);
};
