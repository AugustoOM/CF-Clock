// SPDX-License-Identifier: GPL-3.0-only
#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::CFClock::implementation {

App::App() {
#if defined _DEBUG
    UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& event) {
        wchar_t temporary_path[MAX_PATH + 1]{};
        if (GetTempPathW(MAX_PATH, temporary_path) == 0) return;
        std::wstring log_path(temporary_path);
        log_path.append(L"CFClock-UnhandledException.txt");
        const HANDLE log = CreateFileW(log_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (log == INVALID_HANDLE_VALUE) return;
        constexpr wchar_t byte_order_mark = 0xFEFF;
        DWORD written = 0;
        WriteFile(log, &byte_order_mark, sizeof(byte_order_mark), &written, nullptr);
        const auto message = event.Message();
        WriteFile(log, message.c_str(), static_cast<DWORD>(message.size() * sizeof(wchar_t)), &written, nullptr);
        CloseHandle(log);
    });
#endif
}

void App::OnLaunched(LaunchActivatedEventArgs const&) {
    window_ = make<MainWindow>();
    window_.Activate();
}

} // namespace winrt::CFClock::implementation
