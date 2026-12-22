#include "Networking/MultiplayerTypes.hpp"
#include "GlobalNamespace/LocalMultiplayerSyncState_3.hpp"
#include "GlobalNamespace/LocalStateBuffer_3.hpp"
#include "ScoreSyncState/MpScoreSyncStateManager.hpp"

DEFINE_TYPE(MultiplayerCore::ScoreSyncState, MpScoreSyncStateManager);

namespace MultiplayerCore::ScoreSyncState {
    void MpScoreSyncStateManager::ctor() {
        INVOKE_CTOR();
        INVOKE_BASE_CTOR(i2c::class_of<GlobalNamespace::ScoreSyncStateManager*>());
        deltaUpdateFrequencyMs = 10;
        fullStateUpdateFrequencyMs = 100;
    }

    void MpScoreSyncStateManager::Inject(Networking::MpPacketSerializer* packetSerializer) {
        _packetSerializer = packetSerializer;
    }

    void MpScoreSyncStateManager::Initialize() {
        _packetSerializer->RegisterCallback<MpScoreSyncStatePacket*>(
            std::bind(&MpScoreSyncStateManager::HandleScoreSyncUpdateReceived, this, std::placeholders::_1, std::placeholders::_2)
        );
    }

    void MpScoreSyncStateManager::Dispose() {
        _packetSerializer->UnregisterCallback<MpScoreSyncStatePacket*>();
    }

    void MpScoreSyncStateManager::HandleScoreSyncUpdateReceived(MpScoreSyncStatePacket* data, GlobalNamespace::IBeatSaberConnectedPlayer* player) {
        auto sender = MultiplayerCore::ConnectedPlayer(player);
        if (!sender || !sender->get_isConnectionOwner() || !data) return;
        const auto delta = data->deltaUpdateFrequencyMs;
        const auto full = data->fullStateUpdateFrequencyMs;
        if (delta <= 0 || full <= 0) return;

        // Keep the next buffer's defaults and the current send cadence in sync.
        // Recreating the state would reset IDs, delta history and the current sample.
        deltaUpdateFrequencyMs = delta;
        fullStateUpdateFrequencyMs = full;
        if (auto buffer = _localState ? _localState->_stateBuffer : nullptr) {
            buffer->_deltaUpdateFrequency = delta;
            buffer->_fullStateUpdateFrequency = full;
        }
    }

    long MpScoreSyncStateManager::get_deltaUpdateFrequencyMs() { 
        DEBUG("Returning delta update frequency: {}ms", deltaUpdateFrequencyMs);
        return deltaUpdateFrequencyMs; 
    }
    long MpScoreSyncStateManager::get_fullStateUpdateFrequencyMs() { 
        DEBUG("Returning full state update frequency: {}ms", fullStateUpdateFrequencyMs);
        return fullStateUpdateFrequencyMs; 
    }
}
