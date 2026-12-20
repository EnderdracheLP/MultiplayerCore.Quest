#include "../include/Beatmaps/PreviewVersion.hpp"
#include <cassert>
#include <vector>

using namespace MultiplayerCore::Beatmaps;

struct Version {
    std::string_view hash, state, cover;
    auto GetHash() const { return hash; }
    auto GetState() const { return state; }
    auto GetCoverURL() const { return cover; }
};

int main() {
    // MP-033: the BeatSaver lookup for Antidote 4eea8 using the PC copy's hash.
    constexpr auto old = "0BC490EE98956040816B109A908E8F7782E4D133";
    constexpr auto current = "007605b50065ec15f67c9accbaf323d77f552fc8";
    using enum PreviewKind;
    std::vector<Version> versions;
    auto find = [&](PreviewKind kind) { return FindPreviewVersion(versions, old, kind); };
    assert(find(Cover) == versions.end());
    versions.push_back({current, "Testplay", "draft.jpg"});
    versions.push_back({current, "Published", ""});
    assert(find(Cover) == versions.end());
    versions.push_back({current, "Published", "current.jpg"});
    assert(find(Cover) == versions.cbegin() + 2);
    assert(find(Audio) == versions.end());
    versions.push_back({"0bc490ee98956040816b109a908e8f7782e4d133", "Published", "original.jpg"});
    assert(find(Cover) == versions.cbegin() + 3);
    assert(find(Audio) == versions.cbegin() + 3);
}
