// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "CFClock/Core/FormatTemplate.hpp"
#include "CFClock/Core/Settings.hpp"

#include <filesystem>
#include <string>

namespace cfclock::broker {

class TaskbarClockWindow final {
public:
    static constexpr wchar_t class_name[] = L"CFClock.Broker.Window";
    static constexpr wchar_t window_title[] = L"CF-Clock Broker";

    TaskbarClockWindow() = default;
    ~TaskbarClockWindow();
    TaskbarClockWindow(const TaskbarClockWindow&) = delete;
    TaskbarClockWindow& operator=(const TaskbarClockWindow&) = delete;

    [[nodiscard]] bool create(HINSTANCE instance);

private:
    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle_message(UINT message, WPARAM wparam, LPARAM lparam);

    void add_tray_icon();
    void remove_tray_icon();
    void update_tray_tooltip();
    void update_content(bool force_settings_reload = false);
    void reload_settings(bool force);
    void recreate_font(UINT dpi);
    void position_surface();
    void paint();
    [[nodiscard]] bool find_system_clock_rect(RECT& bounds) const;
    void invoke_system_clock() const;
    void open_settings() const;
    void execute_configured_interaction() const;
    void show_context_menu() const;
    [[nodiscard]] bool notifications_suppressed() const;

    HINSTANCE instance_{};
    HWND window_{};
    HFONT font_{};
    UINT font_dpi_{};
    UINT taskbar_created_{};
    bool tray_added_{};
    bool settings_initialized_{};
    bool settings_file_exists_{};
    FILETIME settings_write_time_{};
    DWORD settings_size_high_{};
    DWORD settings_size_low_{};
    DWORD last_clock_probe_tick_{};
    RECT system_clock_rect_{};
    bool overlay_system_clock_{};
    bool suppress_next_left_up_{};
    COLORREF taskbar_background_{RGB(32, 32, 32)};
    std::filesystem::path settings_path_;
    core::AppSettings settings_{};
    core::FormatParseResult parsed_format_{};
    std::wstring text_;
};

} // namespace cfclock::broker
