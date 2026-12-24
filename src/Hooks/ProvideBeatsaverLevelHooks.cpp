#include "logging.hpp"
#include "hooking.hpp"
#include "tasks.hpp"
#include "Utilities.hpp"
#include "System/Threading/CancellationTokenSource.hpp"
#include <algorithm>
#include <cctype>

#include "beatsaverplusplus/BeatSaver.hpp"
#include "songcore/SongCore.hpp"

#include "GlobalNamespace/BeatmapLevelsModel.hpp"
#include "GlobalNamespace/LoadBeatmapLevelDataResult.hpp"

MAKE_AUTO_HOOK_MATCH(BeatmapLevelsModel_CheckBeatmapLevelDataExistsAsync, &GlobalNamespace::BeatmapLevelsModel::CheckBeatmapLevelDataExistsAsync, 
    System::Threading::Tasks::Task_1<bool>*, 
    GlobalNamespace::BeatmapLevelsModel* self, 
    ::StringW levelID,
    ::GlobalNamespace::BeatmapLevelDataVersion beatmapLevelDataVersion,
    ::System::Threading::CancellationToken cancelToken) {

        auto t = BeatmapLevelsModel_CheckBeatmapLevelDataExistsAsync(self, levelID, beatmapLevelDataVersion, cancelToken);
        // check for levelhash -> no hash means base game, return orig
        auto levelHash = MultiplayerCore::HashFromLevelID(levelID);
        if (levelHash.empty()) return t;

        // check if locally available, if so return orig
        if (SongCore::API::Loading::GetLevelByHash(levelHash)) return t;

        safe_ptr<MultiplayerCore::Task<bool>*> original(t);
        safe_ptr<System::Threading::CancellationTokenSource*> source(cancelToken._source);
        return MultiplayerCore::StartTask<bool>([original, source, levelHash = std::string(levelHash)](System::Threading::CancellationToken token) {
            try {
                using namespace std::chrono_literals;
                while (!original->IsCompleted && !token.IsCancellationRequested)
                    std::this_thread::sleep_for(50ms);
                if (token.IsCancellationRequested || original->IsCanceled || original->IsFaulted) return false;
                if (original->Result) return true;

                auto beatmapRes = BeatSaver::API::GetBeatmapByHash(levelHash);
                if (!beatmapRes.DataParsedSuccessful() || token.IsCancellationRequested) return false;

                for (auto const& version : beatmapRes.responseData->GetVersions()) {
                    if (!std::ranges::equal(version.GetHash(), levelHash, [](unsigned char a, unsigned char b) {
                        return std::tolower(a) == std::tolower(b);
                    })) continue;

                    // The two-argument async overload reports progress. Only the returned path confirms completion.
                    auto path = version.DownloadBeatmap(*beatmapRes.responseData, nullptr);
                    if (!path || path->empty() || token.IsCancellationRequested) return false;
                    SongCore::API::Loading::RefreshSongs().wait();
                    return !token.IsCancellationRequested && SongCore::API::Loading::GetLevelByHash(levelHash) != nullptr;
                }
                return false;
            } catch (std::exception const& e) {
                ERROR("Could not check or download beatmap {}: {}", levelHash, e.what());
                return false;
            }
        }, std::move(cancelToken));
}
