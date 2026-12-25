#include "hooking.hpp"
#include "logging.hpp"
#include "tasks.hpp"
#include "System/String.hpp"
#include "Hooks/NetworkConfigHooks.hpp"
#include "Hooks/LegacyAuthentication.hpp"
#include "GlobalNamespace/PlatformAuthenticationTokenProvider.hpp"
#include "GlobalNamespace/XPlatformAccessTokenData.hpp"
#include "GlobalNamespace/PlatformEnvironment.hpp"
#include "Oculus/Platform/Users.hpp"
#include "Oculus/Platform/Request.hpp"
#include "Oculus/Platform/Message.hpp"
#include "Oculus/Platform/CAPI.hpp"
#include "Oculus/Platform/Request_1.hpp"
#include "Oculus/Platform/Message_1.hpp"
#include "Oculus/Platform/Models/UserProof.hpp"
#include "custom-types/delegate.hpp"
#include <mutex>

namespace MultiplayerCore::Hooks {
static std::mutex credentialsMutex;
static LegacyCredentials credentials;
LegacyCredentials GetLegacyCredentials() {
    std::lock_guard lock(credentialsMutex);
    return credentials;
}
}
using namespace MultiplayerCore;
using namespace MultiplayerCore::Hooks;
using GlobalNamespace::XPlatformAccessTokenData;
using Proof = Oculus::Platform::Models::UserProof;
using ProofMessage = Oculus::Platform::Message_1<Proof*>;
MAKE_AUTO_HOOK_ORIG_MATCH(PlatformAuthenticationTokenProvider_GetXPlatformAccessToken,
    &GlobalNamespace::PlatformAuthenticationTokenProvider::GetXPlatformAccessToken,
    Task<XPlatformAccessTokenData>*, GlobalNamespace::PlatformAuthenticationTokenProvider* self,
    CancellationToken cancellationToken, bool skipCacheRead) {
    if (!NetworkConfigHooks::IsOverridingAPI())
        return PlatformAuthenticationTokenProvider_GetXPlatformAccessToken(self, cancellationToken, skipCacheRead);
    safe_ptr<Task<XPlatformAccessTokenData>*> task(Task<XPlatformAccessTokenData>::New_ctor());
    safe_ptr<System::Threading::CancellationTokenSource*> cancellationSource(cancellationToken._source);
    const std::string userId(self->_userId);
    const std::string graphUrl(NetworkConfigHooks::GetCurrentServer()->graphUrl);
    { std::lock_guard lock(credentialsMutex); credentials = {}; }
    if (cancellationToken.IsCancellationRequested) {
        task->TrySetCanceled(cancellationToken);
        return task.ptr();
    }
    if (userId.empty()) {
        ERROR("Missing multiplayer player identity");
        task->TrySetResult(XPlatformAccessTokenData::getStaticF_invalid());
        return task.ptr();
    }

    // Only a local proof failure can start the legacy ownership check.
    // A rejected matchmaking request never retries as a guest.
    auto finish = [task, userId, graphUrl, cancellationSource, cancellationToken](StringW proof, bool entitled) mutable {
        if (task->IsCompleted) return;
        if (cancellationToken.IsCancellationRequested) {
            task->TrySetCanceled(cancellationToken);
            return;
        }
        const bool hasProof = proof && proof->get_Length() > 0;
        if (!hasProof && !entitled) {
            ERROR("Quest application entitlement could not be confirmed");
            task->TrySetResult(XPlatformAccessTokenData::getStaticF_invalid());
            return;
        }
        const auto login = hasProof ? LegacyLogin::Platform : LegacyLogin::EntitledGuest;
        if (!hasProof) INFO("Quest ownership confirmed, using legacy guest login");
        { std::lock_guard lock(credentialsMutex); credentials = {graphUrl, userId, login}; }
        task->TrySetResult(XPlatformAccessTokenData(hasProof ? proof : StringW(GuestSessionMarker),
            GlobalNamespace::PlatformEnvironment::Production));
    };
    auto onProof = [task, finish, cancellationToken](ProofMessage* message) mutable {
        if (task->IsCompleted) return;
        if (message && !message->IsError && message->Data && message->Data->Value &&
            message->Data->Value->get_Length() > 0) {
            finish(message->Data->Value, false);
            return;
        }
        if (cancellationToken.IsCancellationRequested) {
            task->TrySetCanceled(cancellationToken);
            return;
        }
        INFO("Oculus proof unavailable, checking Quest application entitlement");
        const auto id = Oculus::Platform::CAPI::ovr_Entitlement_GetIsViewerEntitled();
        if (!id) {
            finish(nullptr, false);
            return;
        }
        Oculus::Platform::Request::New_ctor(id)->OnComplete(
            custom_types::MakeDelegate<Oculus::Platform::Message::Callback*>(
                std::function<void(Oculus::Platform::Message*)>([finish](Oculus::Platform::Message* result) mutable {
                    finish(nullptr, result && !result->IsError);
                })));
    };
    if (auto request = Oculus::Platform::Users::GetUserProof()) {
        request->OnComplete(custom_types::MakeDelegate<Oculus::Platform::Message_1_Callback<Proof*>*>(
            std::function<void(ProofMessage*)>(onProof)));
    } else {
        onProof(nullptr);
    }
    il2cpp_thread([task, cancellationSource, cancellationToken]() mutable {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!task->IsCompleted && !cancellationToken.IsCancellationRequested && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        if (cancellationToken.IsCancellationRequested) task->TrySetCanceled(cancellationToken);
        else if (!task->IsCompleted) task->TrySetResult(XPlatformAccessTokenData::getStaticF_invalid());
    }).detach();
    return task.ptr();
}
