#include "Objects/MpLevelDownloader.hpp"
#include "beatsaber-hook/shared/utils/typedefs-wrappers.hpp"
#include "beatsaverplusplus/shared/BeatSaver.hpp"
#include "songcore/shared/SongLoader/RuntimeSongLoader.hpp"
#include "songcore/shared/SongCore.hpp"
#include "logging.hpp"
#include "Utilities.hpp"

#include "lapiz/shared/utilities/MainThreadScheduler.hpp"
#include <chrono>
#include <cctype>      // std::tolower
#include <algorithm>   // std::equal

DEFINE_TYPE(MultiplayerCore::Objects, MpLevelDownloader);

namespace MultiplayerCore::Objects {
    void MpLevelDownloader::ctor() {
        INVOKE_CTOR();
    }

    std::shared_future<bool> MpLevelDownloader::TryDownloadLevelAsync(std::string levelId, std::function<void(double)> progress) {
        std::lock_guard lock(downloadsMutex);
        if (auto it = downloads.find(levelId); it != downloads.end()) {
            auto const& pending = it->second;
            if (pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return pending;

            // A completed download can outlive the installed song.
            try {
                if (pending.get() && SongCore::API::Loading::GetLevelByLevelID(levelId))
                    return pending;
            } catch (std::exception const& e) {
                WARNING("Previous download failed for {}: {}", levelId, e.what());
            }
        }

        DEBUG("Starting download: {}", levelId);
        SafePtr<MpLevelDownloader> owner(this);
        auto task = il2cpp_utils::il2cpp_async(std::launch::async, [owner = std::move(owner), levelId, progress = std::move(progress)]() mutable {
            // Release managed references when the work ends, even if the future is cached.
            auto liveOwner = std::move(owner);
            return liveOwner->TryDownloadLevelInternal(levelId, std::move(progress));
        }).share();
        downloads[levelId] = task;
        return task;
    }

    bool MpLevelDownloader::TryDownloadLevelInternal(std::string levelId, std::function<void(double)> progress) {
        DEBUG("Called TryDownloadLevelInternal: {}", levelId);
        auto hash = HashFromLevelID(std::string_view(levelId));
        if (hash.empty()) {
            ERROR("Could not parse hash from id {}", levelId);
            return false;
        }

        auto bmRes = BeatSaver::API::GetBeatmapByHash(hash);
        if (bmRes.DataParsedSuccessful()) {
            const auto& versions = bmRes.responseData->GetVersions();
            const auto& v = std::find_if(versions.begin(), versions.end(),
                [hash = std::string_view(hash)](const auto& bv){ return bv.GetHash().size() == hash.size() && std::ranges::equal(bv.GetHash(), hash,
                    [](char a, char b){
                        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                    });
                }
            );
            if (v == versions.end()) {
                ERROR("Could not find version for hash {}", hash);
                return false;
            }
            std::optional<std::string> downloadPath;
            DEBUG("Starting download of beatmap: {}", hash);
            v->DownloadBeatmapAsync(*bmRes.responseData, [&downloadPath](const std::optional<std::filesystem::path>& path){
                downloadPath = path.has_value() ? path->string() : std::string();
            }, progress);

            while(!downloadPath.has_value()) std::this_thread::sleep_for(std::chrono::milliseconds(50));
            if (downloadPath.value().empty()) {
                WARNING("Download failed for {}", bmRes.responseData->GetId());
                return false;
            }

            DEBUG("Download finished succesfully to '{}', refreshing songs now", downloadPath.value());
            SongCore::API::Loading::RefreshSongs(false).wait();

            auto level = SongCore::API::Loading::GetLevelByHash(hash);
            DEBUG("Got level: {}", fmt::ptr(level));
            return level != nullptr;
        } else {
            ERROR("Couldn't get beatmap by hash: {}", hash);
            return false;
        }
    }
}
