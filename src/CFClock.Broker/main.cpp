// SPDX-License-Identifier: GPL-3.0-only
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>

#include "CFClock/Core/BrokerProtocol.hpp"
#include "CFClock/Core/SupportPolicy.hpp"

#include <array>
#include <filesystem>
#include <string>
#include <string_view>

namespace {
constexpr wchar_t window_class[] = L"CFClock.Broker.Window";
constexpr wchar_t mutex_name[] = L"Local\\CFClock.Broker.Singleton";
constexpr UINT tray_callback = WM_APP + 1;
constexpr UINT_PTR clock_timer = 1;
constexpr UINT command_open = 1001;
constexpr UINT command_exit = 1002;
UINT taskbar_created{};

DWORD windows_build_number() {
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    const auto ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto rtl_get_version = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
    RTL_OSVERSIONINFOW version{sizeof(version)};
    return rtl_get_version && rtl_get_version(&version) == 0 ? version.dwBuildNumber : 0;
}

NOTIFYICONDATAW tray_data(const HWND window) {
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = window;
    data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = tray_callback;
    data.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(data.szTip, L"CF-Clock native companion");
    return data;
}

void add_tray_icon(const HWND window) {
    auto data = tray_data(window);
    if (Shell_NotifyIconW(NIM_ADD, &data)) {
        data.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &data);
    }
}

void remove_tray_icon(const HWND window) { auto data = tray_data(window); Shell_NotifyIconW(NIM_DELETE, &data); }

void update_tooltip(const HWND window) {
    SYSTEMTIME local{};
    GetLocalTime(&local);
    auto data = tray_data(window);
    data.uFlags = NIF_TIP | NIF_SHOWTIP;
    swprintf_s(data.szTip, L"CF-Clock · %02u:%02u:%02u · %04u-%02u-%02u",
               local.wHour, local.wMinute, local.wSecond, local.wYear, local.wMonth, local.wDay);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void open_settings() {
    std::array<wchar_t, 32'768> path{};
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) return;
    const auto executable = std::filesystem::path(path.data()).parent_path() / L"CFClock.exe";
    ShellExecuteW(nullptr, L"open", executable.c_str(), nullptr, executable.parent_path().c_str(), SW_SHOWNORMAL);
}

void show_menu(const HWND window) {
    POINT point{};
    GetCursorPos(&point);
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, command_open, L"Open CF-Clock");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, command_exit, L"Exit native companion");
    SetForegroundWindow(window);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    if (command) PostMessageW(window, WM_COMMAND, command, 0);
}

LRESULT CALLBACK window_proc(const HWND window, const UINT message, const WPARAM wparam, const LPARAM lparam) {
    if (message == taskbar_created) { add_tray_icon(window); update_tooltip(window); return 0; }
    switch (message) {
    case WM_CREATE: add_tray_icon(window); update_tooltip(window); SetTimer(window, clock_timer, 1'000, nullptr); return 0;
    case WM_TIMER: if (wparam == clock_timer) update_tooltip(window); return 0;
    case WM_COMMAND:
        if (LOWORD(wparam) == command_open) open_settings();
        else if (LOWORD(wparam) == command_exit) DestroyWindow(window);
        return 0;
    case tray_callback:
        if (LOWORD(lparam) == NIN_SELECT || LOWORD(lparam) == WM_LBUTTONDBLCLK) open_settings();
        else if (LOWORD(lparam) == WM_CONTEXTMENU || LOWORD(lparam) == WM_RBUTTONUP) show_menu(window);
        return 0;
    case WM_DESTROY: KillTimer(window, clock_timer); remove_tray_icon(window); PostQuitMessage(0); return 0;
    default: return DefWindowProcW(window, message, wparam, lparam);
    }
}

bool protocol_self_test() {
    cfclock::core::BrokerMessage message;
    message.command = cfclock::core::BrokerCommand::heartbeat;
    message.request_id = 1;
    const auto frame = cfclock::core::BrokerProtocol::encode(message);
    return cfclock::core::BrokerProtocol::decode(frame).succeeded;
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command_line, int) {
#if !defined(_M_X64) && !defined(_M_ARM64)
    return ERROR_NOT_SUPPORTED;
#endif
    if (!cfclock::core::SupportPolicy::is_supported(windows_build_number())) return ERROR_OLD_WIN_VERSION;
    if (std::wstring_view(command_line).find(L"--protocol-self-test") != std::wstring_view::npos) return protocol_self_test() ? 0 : ERROR_INVALID_DATA;

    const HANDLE singleton = CreateMutexW(nullptr, TRUE, mutex_name);
    if (!singleton) return static_cast<int>(GetLastError());
    if (GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(singleton); return ERROR_ALREADY_EXISTS; }

    taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW window_class_data{sizeof(window_class_data)};
    window_class_data.hInstance = instance;
    window_class_data.lpfnWndProc = window_proc;
    window_class_data.lpszClassName = window_class;
    window_class_data.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&window_class_data)) { CloseHandle(singleton); return static_cast<int>(GetLastError()); }
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, window_class, L"CF-Clock Broker",
                                        WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!window) { CloseHandle(singleton); return static_cast<int>(GetLastError()); }
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    CloseHandle(singleton);
    return static_cast<int>(message.wParam);
}
