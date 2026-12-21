#include "Beatmaps/BeatSaverPreviewMediaData.hpp"
#include "Beatmaps/PreviewVersion.hpp"
#include "logging.hpp"
#include "tasks.hpp"

#include "UnityEngine/Networking/UnityWebRequestMultimedia.hpp"
#include "UnityEngine/Networking/UnityWebRequest.hpp"
#include "UnityEngine/Networking/UnityWebRequestAsyncOperation.hpp"
#include "UnityEngine/Networking/DownloadHandlerAudioClip.hpp"
#include "beatsaber-hook/shared/utils/typedefs-wrappers.hpp"
#include "UnityEngine/AudioType.hpp"
#include "bsml/shared/Helpers/utilities.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "beatsaverplusplus/shared/BeatSaver.hpp"
#include <chrono>
#include <cstddef>

DEFINE_TYPE(MultiplayerCore::Beatmaps, BeatSaverPreviewMediaData);

using namespace System::Threading;
using namespace System::Threading::Tasks;

namespace MultiplayerCore::Beatmaps {
    void BeatSaverPreviewMediaData::ctor(StringW levelHash) {
        _levelHash = static_cast<std::string>(levelHash);
    }

    Task_1<UnityEngine::Sprite*>* BeatSaverPreviewMediaData::GetCoverSpriteAsync() {
        // Both lobby bars can be waiting on the same task before cover art arrives.
        ++_coverUsers;
        if (_cachedCoverImage && !_cachedCoverImage->m_CachedPtr.IsNull()) {
            return Task_1<UnityEngine::Sprite*>::FromResult(_cachedCoverImage);
        } else {
            _cachedCoverImage = nullptr;
        }

        if (!_coverImageTask || _coverImageTask->IsCancellationRequested) {
            _coverImageTask = StartTask<UnityEngine::Sprite*>([levelHash = _levelHash]() -> UnityEngine::Sprite* {
                auto beatmapRes = BeatSaver::API::GetBeatmapByHash(levelHash);
                if (beatmapRes.DataParsedSuccessful()) {
                    auto versions = beatmapRes.responseData->GetVersions();
                    auto v = FindPreviewVersion(versions, levelHash, PreviewKind::Cover);
                    if (v == versions.end()) return (UnityEngine::Sprite*)nullptr;
                    
                    auto coverOpt = v->GetCoverImage();
                    if (coverOpt.has_value()) {
                        std::atomic<bool> done = false;
                        std::atomic<UnityEngine::Sprite*> result = nullptr;
                        BSML::MainThreadScheduler::Schedule([bytes = std::move(*coverOpt), &result, &done]() mutable {
                            try {
                                result = BSML::Utilities::LoadSpriteRaw(ArrayW(bytes));
                                done = true;
                            } catch (...) {
                                ERROR("Exception while loading cover image");
                                result = nullptr;
                                done = true;
                            }
                        });

                        while(!done) std::this_thread::sleep_for(std::chrono::milliseconds(100));
                        return (UnityEngine::Sprite*)result;
                    }
                }
                return (UnityEngine::Sprite*)nullptr;
            });
        }
        return _coverImageTask;
    }

    Task_1<UnityEngine::AudioClip*>* BeatSaverPreviewMediaData::GetPreviewAudioClip() {
        if (_cachedAudioClip && !_cachedAudioClip->m_CachedPtr.IsNull()) {
            return Task_1<UnityEngine::AudioClip*>::New_ctor(_cachedAudioClip);
        } else {
            _cachedAudioClip = nullptr;
        }

        if (!_audioClipTask || _audioClipTask->IsCancellationRequested) {
            _audioClipTask = StartTask<UnityEngine::AudioClip*>([levelHash = _levelHash]() -> UnityEngine::AudioClip* {
                auto beatmapRes = BeatSaver::API::GetBeatmapByHash(levelHash);

                if (beatmapRes.DataParsedSuccessful()) {
                    const auto& versions = beatmapRes.responseData->GetVersions();
                    auto v = FindPreviewVersion(versions, levelHash, PreviewKind::Audio);
                    if (v == versions.end()) return (UnityEngine::AudioClip*)nullptr;

                    auto webRequest = UnityEngine::Networking::UnityWebRequestMultimedia::GetAudioClip(v->GetPreviewURL(), UnityEngine::AudioType::MPEG);
                    auto www = webRequest->SendWebRequest();
                    while (!www->get_isDone()) std::this_thread::sleep_for(std::chrono::milliseconds(100));

                    std::atomic<bool> done = false;
                    std::atomic<UnityEngine::AudioClip*> result = nullptr;
                    // The scheduler stores native callbacks, which do not keep managed requests alive.
                    BSML::MainThreadScheduler::Schedule([request = SafePtr<UnityEngine::Networking::UnityWebRequest>(webRequest), &result, &done]() {
                        try {
                            result = UnityEngine::Networking::DownloadHandlerAudioClip::GetContent(request.ptr());
                        } catch (...) {
                            ERROR("Exception while loading preview audio");
                        }
                        done = true;
                    });
                    while (!done) std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    return (UnityEngine::AudioClip*)result;
                }

                return nullptr;
            });
        }

        return _audioClipTask;
    }

    void BeatSaverPreviewMediaData::UnloadCoverSprite() {
        if (!_coverUsers || --_coverUsers != 0) return;
        if (_cachedCoverImage && !_cachedCoverImage->m_CachedPtr.IsNull()) {
            if (_cachedCoverImage->texture && !_cachedCoverImage->texture->m_CachedPtr.IsNull())
                UnityEngine::Object::Destroy(_cachedCoverImage->texture);
            UnityEngine::Object::Destroy(_cachedCoverImage);
        }
        _cachedCoverImage = nullptr;
        _coverImageTask = nullptr;
    }

    void BeatSaverPreviewMediaData::UnloadPreviewAudioClip() {
        if (_cachedAudioClip && !_cachedAudioClip->m_CachedPtr.IsNull()) {
            UnityEngine::Object::Destroy(_cachedAudioClip);
        }
        _cachedAudioClip = nullptr;
        _audioClipTask = nullptr;
    }
}
