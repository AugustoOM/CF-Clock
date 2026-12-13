// SPDX-License-Identifier: GPL-3.0-only
#include "TaskbarClockWindow.hpp"

#include "CFClock/Core/SettingsRepository.hpp"
#include "CFClock/Platform/Windows/AtomicSettingsStorage.hpp"

#include <dwmapi.h>
#include <ole2.h>
#include <shellapi.h>
#include <UIAutomation.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <ctime>
#include <cwchar>

namespace cfclock::broker {
namespace {
using Microsoft::WRL::ComPtr;
constexpr UINT_PTR clock_timer = 1;
constexpr UINT_PTR single_click_timer = 2;
constexpr UINT tray_callback = WM_APP + 1;
constexpr UINT command_open = 1001;
constexpr UINT command_exit = 1002;
constexpr DWORD dark_mode_attribute = 20;
constexpr DWORD corner_preference_attribute = 33;
constexpr int rounded_corner_preference = 2;

int scaled(const int value, const UINT dpi) {
    return MulDiv(value, static_cast<int>(dpi), 96);
}

std::filesystem::path settings_path() {
    const DWORD required = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (required <= 1) return {};
    std::wstring local_app_data(static_cast<std::size_t>(required), L'\0');
    const DWORD written = GetEnvironmentVariableW(L"LOCALAPPDATA", local_app_data.data(), required);
    if (written == 0 || written >= required) return {};
    local_app_data.resize(written);
    return std::filesystem::path(local_app_data) / L"CF-Clock" / L"settings.json";
}

std::wstring locale_value(const wchar_t* locale, const LCTYPE type) {
    const int required = GetLocaleInfoEx(locale, type, nullptr, 0);
    if (required <= 1) return {};
    std::wstring value(static_cast<std::size_t>(required), L'\0');
    if (GetLocaleInfoEx(locale, type, value.data(), required) == 0) return {};
    value.resize(static_cast<std::size_t>(required - 1));
    return value;
}

core::FormatEvaluationContext current_context(const bool show_seconds) {
    std::time_t timestamp = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &timestamp);

    wchar_t locale_name[LOCALE_NAME_MAX_LENGTH]{};
    GetUserDefaultLocaleName(locale_name, LOCALE_NAME_MAX_LENGTH);
    const auto date_order_value = locale_value(locale_name, LOCALE_IDATE);
    const auto time_mode = locale_value(locale_name, LOCALE_ITIME);
    const auto date_separator = locale_value(locale_name, LOCALE_SDATE);
    const auto time_separator = locale_value(locale_name, LOCALE_STIME);
    core::DateOrder date_order = core::DateOrder::month_day_year;
    if (date_order_value == L"1") date_order = core::DateOrder::day_month_year;
    else if (date_order_value == L"2") date_order = core::DateOrder::year_month_day;

    constexpr std::array<LCTYPE, 12> month_long_types{
        LOCALE_SMONTHNAME1, LOCALE_SMONTHNAME2, LOCALE_SMONTHNAME3, LOCALE_SMONTHNAME4,
        LOCALE_SMONTHNAME5, LOCALE_SMONTHNAME6, LOCALE_SMONTHNAME7, LOCALE_SMONTHNAME8,
        LOCALE_SMONTHNAME9, LOCALE_SMONTHNAME10, LOCALE_SMONTHNAME11, LOCALE_SMONTHNAME12};
    constexpr std::array<LCTYPE, 12> month_short_types{
        LOCALE_SABBREVMONTHNAME1, LOCALE_SABBREVMONTHNAME2, LOCALE_SABBREVMONTHNAME3, LOCALE_SABBREVMONTHNAME4,
        LOCALE_SABBREVMONTHNAME5, LOCALE_SABBREVMONTHNAME6, LOCALE_SABBREVMONTHNAME7, LOCALE_SABBREVMONTHNAME8,
        LOCALE_SABBREVMONTHNAME9, LOCALE_SABBREVMONTHNAME10, LOCALE_SABBREVMONTHNAME11, LOCALE_SABBREVMONTHNAME12};
    constexpr std::array<LCTYPE, 7> weekday_long_types{
        LOCALE_SDAYNAME1, LOCALE_SDAYNAME2, LOCALE_SDAYNAME3, LOCALE_SDAYNAME4,
        LOCALE_SDAYNAME5, LOCALE_SDAYNAME6, LOCALE_SDAYNAME7};
    constexpr std::array<LCTYPE, 7> weekday_short_types{
        LOCALE_SABBREVDAYNAME1, LOCALE_SABBREVDAYNAME2, LOCALE_SABBREVDAYNAME3, LOCALE_SABBREVDAYNAME4,
        LOCALE_SABBREVDAYNAME5, LOCALE_SABBREVDAYNAME6, LOCALE_SABBREVDAYNAME7};

    const int month_index = (std::clamp)(local.tm_mon, 0, 11);
    const int iso_weekday = local.tm_wday == 0 ? 7 : local.tm_wday;
    TIME_ZONE_INFORMATION timezone{};
    const DWORD timezone_state = GetTimeZoneInformation(&timezone);

    core::FormatEvaluationContext context;
    context.year = local.tm_year + 1900;
    context.month = local.tm_mon + 1;
    context.day = local.tm_mday;
    context.weekday = iso_weekday;
    context.hour = local.tm_hour;
    context.minute = local.tm_min;
    context.second = local.tm_sec;
    context.show_seconds = show_seconds;
    context.locale = {
        locale_name,
        date_order,
        date_separator.empty() ? L'/' : date_separator.front(),
        time_separator.empty() ? L':' : time_separator.front(),
        time_mode == L"1"};
    context.month_long = locale_value(locale_name, month_long_types[static_cast<std::size_t>(month_index)]);
    context.month_short = locale_value(locale_name, month_short_types[static_cast<std::size_t>(month_index)]);
    context.weekday_long = locale_value(locale_name, weekday_long_types[static_cast<std::size_t>(iso_weekday - 1)]);
    context.weekday_short = locale_value(locale_name, weekday_short_types[static_cast<std::size_t>(iso_weekday - 1)]);
    context.am_designator = locale_value(locale_name, LOCALE_S1159);
    context.pm_designator = locale_value(locale_name, LOCALE_S2359);
    context.timezone_name = timezone_state == TIME_ZONE_ID_DAYLIGHT ? timezone.DaylightName : timezone.StandardName;
    return context;
}

bool file_state_equal(const WIN32_FILE_ATTRIBUTE_DATA& state, const FILETIME& write_time,
                      const DWORD size_high, const DWORD size_low) {
    return CompareFileTime(&state.ftLastWriteTime, &write_time) == 0 &&
           state.nFileSizeHigh == size_high && state.nFileSizeLow == size_low;
}

BOOL CALLBACK find_legacy_clock_window(const HWND window, const LPARAM parameter) {
    wchar_t class_name[64]{};
    GetClassNameW(window, class_name, static_cast<int>(std::size(class_name)));
    if (wcscmp(class_name, L"TrayClockWClass") != 0) return TRUE;
    *reinterpret_cast<HWND*>(parameter) = window;
    return FALSE;
}

} // namespace

TaskbarClockWindow::~TaskbarClockWindow() {
    if (font_) DeleteObject(font_);
}

bool TaskbarClockWindow::create(const HINSTANCE instance) {
    instance_ = instance;
    settings_path_ = settings_path();
    taskbar_created_ = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.hInstance = instance;
    window_class.lpfnWndProc = window_proc;
    window_class.lpszClassName = class_name;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.style = CS_DBLCLKS;
    if (!RegisterClassExW(&window_class)) return false;

    window_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
        class_name,
        window_title,
        WS_POPUP,
        0,
        0,
        0,
        0,
        nullptr,
        nullptr,
        instance,
        this);
    if (!window_) return false;

    update_content(true);
    add_tray_icon();
    SetTimer(window_, clock_timer, 1'000, nullptr);
    position_surface();
    return true;
}

LRESULT CALLBACK TaskbarClockWindow::window_proc(
    const HWND window, const UINT message, const WPARAM wparam, const LPARAM lparam) {
    TaskbarClockWindow* self = reinterpret_cast<TaskbarClockWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto creation = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<TaskbarClockWindow*>(creation->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->handle_message(message, wparam, lparam) : DefWindowProcW(window, message, wparam, lparam);
}

LRESULT TaskbarClockWindow::handle_message(const UINT message, const WPARAM wparam, const LPARAM lparam) {
    if (message == taskbar_created_) {
        tray_added_ = false;
        add_tray_icon();
        update_tray_tooltip();
        position_surface();
        return 0;
    }

    switch (message) {
    case WM_TIMER:
        if (wparam == clock_timer) {
            update_content();
            position_surface();
        } else if (wparam == single_click_timer) {
            KillTimer(window_, single_click_timer);
            invoke_system_clock();
        }
        return 0;
    case WM_PAINT: paint(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONUP:
        if (suppress_next_left_up_) {
            suppress_next_left_up_ = false;
        } else if (settings_.interactions.trigger == core::InteractionTrigger::double_click) {
            SetTimer(window_, single_click_timer, GetDoubleClickTime(), nullptr);
        } else {
            invoke_system_clock();
        }
        return 0;
    case WM_LBUTTONDBLCLK:
        KillTimer(window_, single_click_timer);
        suppress_next_left_up_ = true;
        if (settings_.interactions.trigger == core::InteractionTrigger::double_click) execute_configured_interaction();
        return 0;
    case WM_MBUTTONUP:
        if (settings_.interactions.trigger == core::InteractionTrigger::middle_click) execute_configured_interaction();
        return 0;
    case WM_CONTEXTMENU: show_context_menu(); return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
        update_content(true);
        position_surface();
        return 0;
    case WM_DPICHANGED:
        recreate_font(HIWORD(wparam));
        position_surface();
        return 0;
    case WM_COMMAND:
        if (LOWORD(wparam) == command_open) open_settings();
        else if (LOWORD(wparam) == command_exit) DestroyWindow(window_);
        return 0;
    case tray_callback:
        if (LOWORD(lparam) == NIN_SELECT || LOWORD(lparam) == WM_LBUTTONDBLCLK) open_settings();
        else if (LOWORD(lparam) == WM_CONTEXTMENU || LOWORD(lparam) == WM_RBUTTONUP) show_context_menu();
        return 0;
    case WM_CLOSE: DestroyWindow(window_); return 0;
    case WM_DESTROY:
        KillTimer(window_, clock_timer);
        KillTimer(window_, single_click_timer);
        remove_tray_icon();
        PostQuitMessage(0);
        return 0;
    default: return DefWindowProcW(window_, message, wparam, lparam);
    }
}

void TaskbarClockWindow::reload_settings(const bool force) {
    WIN32_FILE_ATTRIBUTE_DATA file_state{};
    const bool exists = !settings_path_.empty() &&
        GetFileAttributesExW(settings_path_.c_str(), GetFileExInfoStandard, &file_state) != FALSE;
    if (!force && settings_initialized_ && exists == settings_file_exists_ &&
        (!exists || file_state_equal(file_state, settings_write_time_, settings_size_high_, settings_size_low_))) return;

    settings_initialized_ = true;
    settings_file_exists_ = exists;
    if (exists) {
        settings_write_time_ = file_state.ftLastWriteTime;
        settings_size_high_ = file_state.nFileSizeHigh;
        settings_size_low_ = file_state.nFileSizeLow;
        platform::windows::AtomicSettingsStorage storage(settings_path_);
        core::SettingsRepository repository(storage);
        settings_ = repository.load().settings;
    } else {
        settings_ = {};
    }
    parsed_format_ = core::FormatTemplate::parse(settings_.clock.format);
    if (!parsed_format_.succeeded()) {
        settings_ = {};
        parsed_format_ = core::FormatTemplate::parse(settings_.clock.format);
    }
}

void TaskbarClockWindow::update_content(const bool force_settings_reload) {
    reload_settings(force_settings_reload);
    const auto evaluated = core::FormatTemplate::evaluate(parsed_format_.nodes, current_context(settings_.clock.show_seconds));
    const std::wstring next_text = evaluated.succeeded() && !evaluated.text.empty() ? evaluated.text : L"CF-Clock";
    if (next_text != text_) {
        text_ = next_text;
    }
    update_tray_tooltip();
    InvalidateRect(window_, nullptr, FALSE);
}

void TaskbarClockWindow::recreate_font(const UINT dpi) {
    if (font_ && font_dpi_ == dpi) return;
    if (font_) DeleteObject(font_);
    font_dpi_ = dpi;
    const int point_size = overlay_system_clock_ ? 9 : 12;
    font_ = CreateFontW(
        -MulDiv(point_size, static_cast<int>(dpi), 72), 0, 0, 0, overlay_system_clock_ ? FW_NORMAL : FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");
}

void TaskbarClockWindow::position_surface() {
    if (!window_) return;
    if (notifications_suppressed()) {
        ShowWindow(window_, SW_HIDE);
        return;
    }

    const DWORD now = GetTickCount();
    if (system_clock_rect_.right <= system_clock_rect_.left || now - last_clock_probe_tick_ >= 5'000) {
        RECT clock_bounds{};
        if (find_system_clock_rect(clock_bounds)) system_clock_rect_ = clock_bounds;
        else system_clock_rect_ = {};
        last_clock_probe_tick_ = now;
    }

    const bool next_overlay_mode = system_clock_rect_.right > system_clock_rect_.left &&
        system_clock_rect_.bottom > system_clock_rect_.top;
    if (next_overlay_mode != overlay_system_clock_) {
        overlay_system_clock_ = next_overlay_mode;
        font_dpi_ = 0;
    }
    const UINT dpi = GetDpiForWindow(window_);
    recreate_font(dpi);
    const int padding = scaled(overlay_system_clock_ ? 6 : 12, dpi);
    const int max_text_width = scaled(overlay_system_clock_ ? 304 : 440, dpi);
    HDC device = GetDC(window_);
    const HGDIOBJ old_font = SelectObject(device, font_);
    RECT measured{0, 0, max_text_width, 0};
    DrawTextW(device, text_.c_str(), -1, &measured, DT_CALCRECT | DT_NOPREFIX | DT_WORDBREAK | DT_EDITCONTROL);
    SelectObject(device, old_font);
    ReleaseDC(window_, device);

    int width = (std::clamp)(static_cast<int>(measured.right) + padding * 2, scaled(112, dpi), scaled(480, dpi));
    int height = (std::clamp)(static_cast<int>(measured.bottom) + padding * 2, scaled(44, dpi), scaled(180, dpi));
    if (overlay_system_clock_) {
        const int clock_width = system_clock_rect_.right - system_clock_rect_.left;
        width = (std::clamp)(static_cast<int>(measured.right) + padding * 2, clock_width, scaled(320, dpi));
        height = system_clock_rect_.bottom - system_clock_rect_.top;

        HDC screen = GetDC(nullptr);
        const int sample_x = system_clock_rect_.right + 2;
        const int sample_y = system_clock_rect_.top + 2;
        const COLORREF sampled = GetPixel(screen, sample_x, sample_y);
        ReleaseDC(nullptr, screen);
        if (sampled != CLR_INVALID) taskbar_background_ = sampled;

        SetWindowRgn(window_, nullptr, TRUE);
        SetWindowPos(window_, HWND_TOPMOST, system_clock_rect_.right - width, system_clock_rect_.top,
                     width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        return;
    }
    APPBARDATA taskbar{sizeof(taskbar)};
    if (!SHAppBarMessage(ABM_GETTASKBARPOS, &taskbar)) {
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTOPRIMARY), &monitor);
        taskbar.uEdge = ABE_BOTTOM;
        taskbar.rc = {monitor.rcMonitor.left, monitor.rcWork.bottom, monitor.rcMonitor.right, monitor.rcMonitor.bottom};
    }

    const int gap = scaled(8, dpi);
    const int edge_margin = scaled(12, dpi);
    int x{};
    int y{};
    switch (taskbar.uEdge) {
    case ABE_TOP:
        x = taskbar.rc.right - width - edge_margin;
        y = taskbar.rc.bottom + gap;
        break;
    case ABE_LEFT:
        x = taskbar.rc.right + gap;
        y = taskbar.rc.bottom - height - edge_margin;
        break;
    case ABE_RIGHT:
        x = taskbar.rc.left - width - gap;
        y = taskbar.rc.bottom - height - edge_margin;
        break;
    default:
        x = taskbar.rc.right - width - edge_margin;
        y = taskbar.rc.top - height - gap;
        break;
    }

    const BOOL dark = settings_.clock.theme != core::ThemePreference::light;
    DwmSetWindowAttribute(window_, dark_mode_attribute, &dark, sizeof(dark));
    DwmSetWindowAttribute(window_, corner_preference_attribute, &rounded_corner_preference, sizeof(rounded_corner_preference));
    const int radius = scaled(9, dpi);
    const HRGN region = CreateRoundRectRgn(0, 0, width + 1, height + 1, radius, radius);
    if (!SetWindowRgn(window_, region, TRUE)) DeleteObject(region);
    SetWindowPos(window_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void TaskbarClockWindow::paint() {
    PAINTSTRUCT paint_state{};
    HDC target = BeginPaint(window_, &paint_state);
    RECT client{};
    GetClientRect(window_, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    HDC buffer = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(target, width, height);
    const HGDIOBJ old_bitmap = SelectObject(buffer, bitmap);

    HIGHCONTRASTW high_contrast{sizeof(high_contrast)};
    const bool use_high_contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(high_contrast), &high_contrast, 0) &&
        (high_contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    const bool light = settings_.clock.theme == core::ThemePreference::light;
    const COLORREF background = use_high_contrast ? GetSysColor(COLOR_WINDOW) :
        overlay_system_clock_ ? taskbar_background_ : light ? RGB(249, 249, 249) : RGB(32, 32, 32);
    const COLORREF foreground = use_high_contrast ? GetSysColor(COLOR_WINDOWTEXT) : light ? RGB(26, 26, 26) : RGB(255, 255, 255);
    const COLORREF border = use_high_contrast ? GetSysColor(COLOR_WINDOWTEXT) : light ? RGB(220, 220, 220) : RGB(62, 62, 62);
    HBRUSH background_brush = CreateSolidBrush(background);
    FillRect(buffer, &client, background_brush);
    DeleteObject(background_brush);

    const UINT dpi = GetDpiForWindow(window_);
    recreate_font(dpi);
    const HGDIOBJ old_font = SelectObject(buffer, font_);
    SetBkMode(buffer, TRANSPARENT);
    SetTextColor(buffer, foreground);
    const int padding = scaled(overlay_system_clock_ ? 6 : 12, dpi);
    RECT text_area{padding, padding, width - padding, height - padding};
    RECT measured{0, 0, text_area.right - text_area.left, 0};
    DrawTextW(buffer, text_.c_str(), -1, &measured, DT_CALCRECT | DT_NOPREFIX | DT_WORDBREAK | DT_EDITCONTROL);
    const int available_height = text_area.bottom - text_area.top;
    text_area.top += (std::max)(0, (available_height - static_cast<int>(measured.bottom)) / 2);
    DrawTextW(buffer, text_.c_str(), -1, &text_area, DT_CENTER | DT_NOPREFIX | DT_WORDBREAK | DT_EDITCONTROL);
    SelectObject(buffer, old_font);

    if (!overlay_system_clock_) {
        HPEN border_pen = CreatePen(PS_SOLID, 1, border);
        const HGDIOBJ old_pen = SelectObject(buffer, border_pen);
        const HGDIOBJ old_brush = SelectObject(buffer, GetStockObject(NULL_BRUSH));
        const int radius = scaled(9, dpi);
        RoundRect(buffer, 0, 0, width, height, radius, radius);
        SelectObject(buffer, old_brush);
        SelectObject(buffer, old_pen);
        DeleteObject(border_pen);
    }

    BitBlt(target, 0, 0, width, height, buffer, 0, 0, SRCCOPY);
    SelectObject(buffer, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(buffer);
    EndPaint(window_, &paint_state);
}

bool TaskbarClockWindow::find_system_clock_rect(RECT& bounds) const {
    const HWND taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!taskbar) return false;

    ComPtr<IUIAutomation> automation;
    if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)))) {
        ComPtr<IUIAutomationElement> taskbar_element;
        if (SUCCEEDED(automation->ElementFromHandle(taskbar, &taskbar_element))) {
            VARIANT property{};
            VariantInit(&property);
            property.vt = VT_BSTR;
            property.bstrVal = SysAllocString(L"SystemTray.OmniButtonLeft");
            ComPtr<IUIAutomationCondition> condition;
            const HRESULT condition_result = automation->CreatePropertyCondition(UIA_ClassNamePropertyId, property, &condition);
            VariantClear(&property);
            if (SUCCEEDED(condition_result)) {
                ComPtr<IUIAutomationElement> clock_element;
                if (SUCCEEDED(taskbar_element->FindFirst(TreeScope_Descendants, condition.Get(), &clock_element)) &&
                    clock_element && SUCCEEDED(clock_element->get_CurrentBoundingRectangle(&bounds)) &&
                    bounds.right > bounds.left && bounds.bottom > bounds.top) return true;
            }
        }
    }

    HWND legacy_clock{};
    EnumChildWindows(taskbar, find_legacy_clock_window, reinterpret_cast<LPARAM>(&legacy_clock));
    return legacy_clock && GetWindowRect(legacy_clock, &bounds) != FALSE;
}

void TaskbarClockWindow::invoke_system_clock() const {
    const HWND taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!taskbar) return;

    ComPtr<IUIAutomation> automation;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)))) return;
    ComPtr<IUIAutomationElement> taskbar_element;
    if (FAILED(automation->ElementFromHandle(taskbar, &taskbar_element))) return;

    VARIANT property{};
    VariantInit(&property);
    property.vt = VT_BSTR;
    property.bstrVal = SysAllocString(L"SystemTray.OmniButtonLeft");
    ComPtr<IUIAutomationCondition> condition;
    const HRESULT condition_result = automation->CreatePropertyCondition(UIA_ClassNamePropertyId, property, &condition);
    VariantClear(&property);
    if (FAILED(condition_result)) return;

    ComPtr<IUIAutomationElement> clock_element;
    if (FAILED(taskbar_element->FindFirst(TreeScope_Descendants, condition.Get(), &clock_element)) || !clock_element) return;
    ComPtr<IUIAutomationInvokePattern> invoke;
    if (SUCCEEDED(clock_element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke))) && invoke) {
        invoke->Invoke();
    }
}

void TaskbarClockWindow::add_tray_icon() {
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = window_;
    data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = tray_callback;
    data.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(data.szTip, L"CF-Clock native companion");
    if (Shell_NotifyIconW(NIM_ADD, &data)) {
        data.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &data);
        tray_added_ = true;
    }
}

void TaskbarClockWindow::remove_tray_icon() {
    if (!tray_added_) return;
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = window_;
    data.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &data);
    tray_added_ = false;
}

void TaskbarClockWindow::update_tray_tooltip() {
    if (!tray_added_) return;
    std::wstring tooltip = text_;
    std::replace(tooltip.begin(), tooltip.end(), L'\n', L' ');
    std::replace(tooltip.begin(), tooltip.end(), L'\r', L' ');
    if (tooltip.size() >= 128) tooltip.resize(127);
    NOTIFYICONDATAW data{sizeof(data)};
    data.hWnd = window_;
    data.uID = 1;
    data.uFlags = NIF_TIP | NIF_SHOWTIP;
    wcscpy_s(data.szTip, tooltip.c_str());
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void TaskbarClockWindow::open_settings() const {
    std::array<wchar_t, 32'768> path{};
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length >= path.size()) return;
    const auto executable = std::filesystem::path(path.data()).parent_path() / L"CFClock.exe";
    ShellExecuteW(nullptr, L"open", executable.c_str(), nullptr, executable.parent_path().c_str(), SW_SHOWNORMAL);
}

void TaskbarClockWindow::execute_configured_interaction() const {
    if (settings_.interactions.action == core::InteractionAction::open_uri) {
        ShellExecuteW(nullptr, L"open", settings_.interactions.target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } else {
        ShellExecuteW(nullptr, L"open", settings_.interactions.target.c_str(),
                      settings_.interactions.arguments.empty() ? nullptr : settings_.interactions.arguments.c_str(),
                      nullptr, SW_SHOWNORMAL);
    }
}

void TaskbarClockWindow::show_context_menu() const {
    POINT point{};
    GetCursorPos(&point);
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, command_open, L"Open CF-Clock");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, command_exit, L"Exit taskbar clock");
    SetForegroundWindow(window_);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (command) PostMessageW(window_, WM_COMMAND, command, 0);
}

bool TaskbarClockWindow::notifications_suppressed() const {
    QUERY_USER_NOTIFICATION_STATE state{};
    if (FAILED(SHQueryUserNotificationState(&state))) return false;
    return state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE;
}

} // namespace cfclock::broker
