#pragma once
#include <charconv>
#include <string_view>

namespace MultiplayerCore::Hooks {
// Only literal private IPv4 endpoints with an explicit port can opt in.
// Reject names, alternate numeric spellings, paths, query strings and userinfo.
inline bool IsLanEndpoint(std::string_view url) {
    if (!url.starts_with("http://")) return false;
    url.remove_prefix(7);
    unsigned ip[4]{}, port{};
    auto number = [&](unsigned& value) {
        auto first = url.data();
        auto [end, ec] = std::from_chars(first, first + url.size(), value);
        if (ec != std::errc{} || (end - first > 1 && *first == '0')) return false;
        url.remove_prefix(end - first);
        return true;
    };
    for (int i = 0; i < 4; i++) {
        if (!number(ip[i]) || ip[i] > 255 || url.empty() || url.front() != (i == 3 ? ':' : '.')) return false;
        url.remove_prefix(1);
    }
    if (!number(port) || port == 0 || port > 65535 || !url.empty()) return false;
    return ip[0] == 10 || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) ||
        (ip[0] == 192 && ip[1] == 168);
}
}
