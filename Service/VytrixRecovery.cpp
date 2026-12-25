#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "ServiceEngine.h"
#include "../Core/System/Service/ServiceProtocol.h"

#include <cstdio>

namespace {
bool runningAsLocalSystem()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    BYTE sidBuffer[SECURITY_MAX_SID_SIZE]{};
    DWORD sidSize = sizeof(sidBuffer);
    PSID systemSid = sidBuffer;
    const bool created = CreateWellKnownSid(WinLocalSystemSid, nullptr, systemSid, &sidSize) == TRUE;
    DWORD bytes = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &bytes);
    BYTE userBuffer[SECURITY_MAX_SID_SIZE + sizeof(TOKEN_USER)]{};
    const bool got = bytes <= sizeof(userBuffer) &&
        GetTokenInformation(token, TokenUser, userBuffer, sizeof(userBuffer), &bytes) == TRUE;
    CloseHandle(token);
    if (!created || !got) return false;
    const auto *user = reinterpret_cast<const TOKEN_USER *>(userBuffer);
    return EqualSid(user->User.Sid, systemSid) == TRUE;
}
}

int wmain(int argc, wchar_t **argv)
{
    if (argc != 2 || _wcsicmp(argv[1], L"--recover") != 0) return 2;
    if (!runningAsLocalSystem()) return 5;

    vytrix::service::ServiceEngine engine;
    if (!engine.initialize()) return 10;
    vytrix::service::Response response{};
    if (!engine.restoreAll(&response)) return 20;
    if (!engine.markBootHealthy()) return 30;
    return 0;
}
