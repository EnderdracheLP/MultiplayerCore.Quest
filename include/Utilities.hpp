#pragma once

#include <future>
#include <string>
#include "paper2_scotland2/shared/utfcpp/source/utf8.h"
#include "beatsaber-hook/shared/utils/typedefs-string.hpp"

namespace MultiplayerCore {
    // PC SongCore appends "_<folder>" when more than one folder has the
    // same map hash. Only remove a suffix after a complete hexadecimal hash.
    template<class Char>
    static constexpr std::basic_string_view<Char> MapHash(std::basic_string_view<Char> value) {
        if (value.size() <= 41 || value[40] != '_') return value;
        for (auto c : value.substr(0, 40)) {
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return value;
        }
        return value.substr(0, 40);
    }

    static std::string HashFromLevelID(StringW levelId) {
        if (!levelId.starts_with(u"custom_level_")) return "";
        std::u16string_view hash(levelId);
        hash = hash.substr(13);
        if (hash.ends_with(u" WIP")) hash = hash.substr(0, hash.size() - 4);
        return utf8::utf16to8(MapHash(hash));
    }

    static std::string HashFromLevelID(std::string_view levelId) {
        if (!levelId.starts_with("custom_level_")) return "";
        auto hash(levelId.substr(13));
        if (hash.ends_with(" WIP")) hash = hash.substr(0, hash.size() - 4);
        return std::string(MapHash(hash));
    }

    template<typename T>
    std::future<T> finished_future(T& value) {
        std::promise<T> p;
        p.set_value(std::forward<T>(value));
        return p.get_future();
    }
}
