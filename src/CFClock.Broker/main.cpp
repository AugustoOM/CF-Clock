// SPDX-License-Identifier: GPL-3.0-only
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <objbase.h>

#include "CFClock/Core/BrokerProtocol.hpp"
#include "CFClock/Core/SupportPolicy.hpp"
#include "TaskbarClockWindow.hpp"

#include <string_view>

namespace {
constexpr wchar_t mutex_name[] = L"Local\\CFClock.Broker.Singleton";

DWORD windows_build_number() {
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    const auto ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto rtl_get_version = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
    RTL_OSVERSIONINFOW version{sizeof(version)};
    return rtl_get_version && rtl_get_version(&version) == 0 ? version.dwBuildNumber : 0;
}

bool protocol_self_test() {
    cfclock::core::BrokerMessage message;
    message.command = cfclock::core::BrokerCommand::heartbeat;
    message.request_id = 1;
    const auto frame = cfclock::core::BrokerProtocol::encode(message);
    return cfclock::core::BrokerProtocol::decode(frame).succeeded;
}
} // namespace

int WINAPI wWinMain(const HINSTANCE instance, HINSTANCE, const PWSTR command_line, int) {
#if !defined(_M_X64) && !defined(_M_ARM64)
    return ERROR_NOT_SUPPORTED;
#endif
    if (!cfclock::core::SupportPolicy::is_supported(windows_build_number())) return ERROR_OLD_WIN_VERSION;
    if (std::wstring_view(command_line).find(L"--protocol-self-test") != std::wstring_view::npos) {
        return protocol_self_test() ? 0 : ERROR_INVALID_DATA;
    }

    const HANDLE singleton = CreateMutexW(nullptr, TRUE, mutex_name);
    if (!singleton) return static_cast<int>(GetLastError());
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(singleton);
        return ERROR_ALREADY_EXISTS;
    }

    const HRESULT com_result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninitialize_com = SUCCEEDED(com_result);
    cfclock::broker::TaskbarClockWindow clock;
    if (!clock.create(instance)) {
        const DWORD error = GetLastError();
        if (uninitialize_com) CoUninitialize();
        CloseHandle(singleton);
        return static_cast<int>(error);
    }

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (uninitialize_com) CoUninitialize();
    CloseHandle(singleton);
    return static_cast<int>(message.wParam);
}
