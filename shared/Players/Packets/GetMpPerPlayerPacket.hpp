#include "../../Networking/Abstractions/MpPacket.hpp"

#include "System/Object.hpp"
#include "custom-types/macros.hpp"

DECLARE_CLASS_CUSTOM(MultiplayerCore::Players::Packets, GetMpPerPlayerPacket, MultiplayerCore::Networking::Abstractions::MpPacket) {
    public:
        DECLARE_DEFAULT_CTOR();
};
