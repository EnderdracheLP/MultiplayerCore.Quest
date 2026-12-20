#pragma once
#include <string>
namespace MultiplayerCore::Hooks {
// 1.47 requires a session handle of at least 64 characters before building the
// HTTP request. This local marker is removed before transport, never a proof.
inline constexpr char LocalSessionMarker[] =
    "MultiplayerCore.Quest.LocalTest.OfflineSession.NoPlatformCredentials";
static_assert(sizeof(LocalSessionMarker) - 1 >= 64);

struct LegacyCredentials { std::string graphUrl, userId; bool localTest = false; };
LegacyCredentials GetLegacyCredentials();
}
