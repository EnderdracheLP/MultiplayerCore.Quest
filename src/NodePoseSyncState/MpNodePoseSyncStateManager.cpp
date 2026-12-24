#include "Networking/MultiplayerTypes.hpp"
#include "GlobalNamespace/LocalMultiplayerSyncState_3.hpp"
#include "GlobalNamespace/LocalStateBuffer_3.hpp"
#include "NodePoseSyncState/MpNodePoseSyncStateManager.hpp"
#include "logging.hpp"
DEFINE_TYPE(MultiplayerCore::NodePoseSyncState, MpNodePoseSyncStateManager);

namespace MultiplayerCore::NodePoseSyncState {
    void MpNodePoseSyncStateManager::ctor() {
        INVOKE_CTOR();
        INVOKE_BASE_CTOR(i2c::class_of<GlobalNamespace::NodePoseSyncStateManager*>());
        deltaUpdateFrequencyMs = 10L;
        fullStateUpdateFrequencyMs = 100L;
    }

    void MpNodePoseSyncStateManager::Inject(Networking::MpPacketSerializer* packetSerializer) {
        _packetSerializer = packetSerializer;
    }

    void MpNodePoseSyncStateManager::Initialize() {
        _packetSerializer->RegisterCallback<MpNodePoseSyncStatePacket*>(
            std::bind(&MpNodePoseSyncStateManager::HandleNodePoseSyncUpdateReceived, this, std::placeholders::_1, std::placeholders::_2)
        );
    }

    void MpNodePoseSyncStateManager::Dispose() {
        _packetSerializer->UnregisterCallback<MpNodePoseSyncStatePacket*>();
    }

    void MpNodePoseSyncStateManager::HandleNodePoseSyncUpdateReceived(MpNodePoseSyncStatePacket* data, GlobalNamespace::IBeatSaberConnectedPlayer* player) {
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

    long MpNodePoseSyncStateManager::get_deltaUpdateFrequencyMs() { 
        DEBUG("Returning delta update frequency: {}ms", deltaUpdateFrequencyMs);
        return deltaUpdateFrequencyMs; 
    }
    long MpNodePoseSyncStateManager::get_fullStateUpdateFrequencyMs() { 
        DEBUG("Returning full state update frequency: {}ms", fullStateUpdateFrequencyMs);
        return fullStateUpdateFrequencyMs; 
    }
}
