#pragma once

#include <algorithm>
#include <cctype>
#include <string_view>

namespace MultiplayerCore::Beatmaps {
    enum class PreviewKind { Cover, Audio };

    // BeatSaver can resolve an old hash to its map but list only the replacement
    // revision. Artwork belongs to the map. Audio must match the requested chart.
    template<class Versions>
    auto FindPreviewVersion(const Versions& versions, std::string_view hash, PreviewKind kind) {
        auto published = versions.end();
        for (auto it = versions.begin(); it != versions.end(); ++it) {
            if (std::ranges::equal(it->GetHash(), hash, [](unsigned char a, unsigned char b) {
                return std::tolower(a) == std::tolower(b);
            })) return it;

            if (kind == PreviewKind::Cover && published == versions.end() &&
                it->GetState() == "Published" && !it->GetCoverURL().empty())
                published = it;
        }
        return published;
    }
}
