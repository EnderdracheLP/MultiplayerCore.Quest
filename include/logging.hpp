#pragma once
#include "paper2_scotland2/logger.hpp"
#include "beatsaber-hook/types.hpp"
#include "beatsaber-hook/arrayw.hpp"
#include "beatsaber-hook/stringw.hpp"
#include "beatsaber-hook/listw.hpp"
#include "beatsaber-hook/safeptr.hpp"
#include <string_view>

#include "paper2_scotland2/logger.hpp"

// template <> struct fmt::formatter<::StringW> : formatter<string_view> {
//     // parse is inherited from formatter<string_view>.
//     template <typename FormatContext>
//     auto format(StringW s, FormatContext& ctx) {
//         return formatter<string_view>::format(s ? static_cast<std::string>(s) : "NULL", ctx);
//     }
// };

#define INFO(str, ...) Paper::Logger::fmtLogTag<Paper::LogLevel::INF>(str, MOD_ID __VA_OPT__(, __VA_ARGS__))
#define ERROR(str, ...) Paper::Logger::fmtLogTag<Paper::LogLevel::ERR>(str, MOD_ID __VA_OPT__(, __VA_ARGS__))
#define CRITICAL(str, ...) Paper::Logger::fmtLogTag<Paper::LogLevel::ERR>(str, MOD_ID __VA_OPT__(, __VA_ARGS__))
#define DEBUG(str, ...) Paper::Logger::fmtLogTag<Paper::LogLevel::DBG>(str, MOD_ID __VA_OPT__(, __VA_ARGS__))
#define WARNING(str, ...) Paper::Logger::fmtLogTag<Paper::LogLevel::WRN>(str, MOD_ID __VA_OPT__(, __VA_ARGS__))
