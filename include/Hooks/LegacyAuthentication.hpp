#pragma once
#include <string>
namespace MultiplayerCore::Hooks {
// 1.47 requires a session handle of at least 64 characters before building the
// HTTP request. This local marker is removed before transport, never a proof.
inline constexpr char GuestSessionMarker[] =
    "MultiplayerCore.Quest.EntitledGuest.Session.NoPlatformCredentials";
static_assert(sizeof(GuestSessionMarker) - 1 >= 64);

enum class LegacyLogin { Platform, EntitledGuest };
struct LegacyCredentials {
    std::string graphUrl, userId;
    LegacyLogin login = LegacyLogin::Platform;
};
LegacyCredentials GetLegacyCredentials();
}
