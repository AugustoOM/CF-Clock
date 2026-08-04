// SPDX-License-Identifier: GPL-3.0-only
#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "CFClock/Core/FormatTemplate.hpp"
#include "CFClock/Core/TaskbarPreviewLayout.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <ctime>
#include <cwchar>
#include <filesystem>
#include <string>
#include <optional>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;

namespace winrt::CFClock::implementation {
namespace {

hstring localized(const wchar_t* key, const wchar_t* fallback) {
    try {
        static const Microsoft::Windows::ApplicationModel::Resources::ResourceLoader loader;
        const auto value = loader.GetString(key);
        return value.empty() ? hstring{fallback} : value;
    } catch (...) {
        return hstring{fallback};
    }
}

std::wstring locale_value(const wchar_t* locale, const LCTYPE type) {
    const int required = GetLocaleInfoEx(locale, type, nullptr, 0);
    if (required <= 1) return {};
    std::wstring value(static_cast<std::size_t>(required), L'\0');
    GetLocaleInfoEx(locale, type, value.data(), required);
    value.resize(static_cast<std::size_t>(required - 1));
    return value;
}

cfclock::core::FormatEvaluationContext current_context(const bool show_seconds) {
    std::time_t timestamp = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &timestamp);

    wchar_t locale_name[LOCALE_NAME_MAX_LENGTH]{};
    GetUserDefaultLocaleName(locale_name, LOCALE_NAME_MAX_LENGTH);
    const auto date_order_value = locale_value(locale_name, LOCALE_IDATE);
    const auto time_mode = locale_value(locale_name, LOCALE_ITIME);
    const auto date_separator = locale_value(locale_name, LOCALE_SDATE);
    const auto time_separator = locale_value(locale_name, LOCALE_STIME);

    cfclock::core::DateOrder date_order = cfclock::core::DateOrder::month_day_year;
    if (date_order_value == L"1") date_order = cfclock::core::DateOrder::day_month_year;
    else if (date_order_value == L"2") date_order = cfclock::core::DateOrder::year_month_day;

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

    const int month_index = (std::max)(0, (std::min)(11, local.tm_mon));
    const int iso_weekday = local.tm_wday == 0 ? 7 : local.tm_wday;
    const int weekday_index = iso_weekday - 1;
    TIME_ZONE_INFORMATION timezone{};
    const DWORD timezone_state = GetTimeZoneInformation(&timezone);

    cfclock::core::FormatEvaluationContext context;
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
    context.weekday_long = locale_value(locale_name, weekday_long_types[static_cast<std::size_t>(weekday_index)]);
    context.weekday_short = locale_value(locale_name, weekday_short_types[static_cast<std::size_t>(weekday_index)]);
    context.am_designator = locale_value(locale_name, LOCALE_S1159);
    context.pm_designator = locale_value(locale_name, LOCALE_S2359);
    context.timezone_name = timezone_state == TIME_ZONE_ID_DAYLIGHT ? timezone.DaylightName : timezone.StandardName;
    return context;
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

std::wstring duration_text(const std::int64_t total_seconds) {
    const auto safe = (std::max)(std::int64_t{0}, total_seconds);
    const auto hours = safe / 3600;
    const auto minutes = (safe / 60) % 60;
    const auto seconds = safe % 60;
    wchar_t buffer[32]{};
    swprintf_s(buffer, L"%02lld:%02lld:%02lld", hours, minutes, seconds);
    return buffer;
}

std::optional<std::filesystem::path> choose_settings_file(const bool save) {
    com_ptr<IFileDialog> dialog;
    const CLSID dialog_class = save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog;
    check_hresult(CoCreateInstance(dialog_class, nullptr, CLSCTX_INPROC_SERVER,
                                   __uuidof(IFileDialog), dialog.put_void()));
    constexpr COMDLG_FILTERSPEC filters[]{{L"CF-Clock settings", L"*.json"}, {L"All files", L"*.*"}};
    check_hresult(dialog->SetFileTypes(static_cast<UINT>(std::size(filters)), filters));
    check_hresult(dialog->SetDefaultExtension(L"json"));
    if (save) check_hresult(dialog->SetFileName(L"CF-Clock-settings.json"));
    const HRESULT shown = dialog->Show(nullptr);
    if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    check_hresult(shown);
    com_ptr<IShellItem> item;
    check_hresult(dialog->GetResult(item.put()));
    wchar_t* raw_path{};
    check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &raw_path));
    std::filesystem::path path(raw_path);
    CoTaskMemFree(raw_path);
    return path;
}

std::wstring xml_escape(const std::wstring_view value) {
    std::wstring escaped;
    for (const wchar_t character : value) {
        switch (character) {
        case L'&': escaped.append(L"&amp;"); break;
        case L'<': escaped.append(L"&lt;"); break;
        case L'>': escaped.append(L"&gt;"); break;
        case L'\"': escaped.append(L"&quot;"); break;
        case L'\'': escaped.append(L"&apos;"); break;
        default: escaped.push_back(character); break;
        }
    }
    return escaped;
}

} // namespace

MainWindow::MainWindow() {
}

MainWindow::~MainWindow() {
    try {
        if (notification_manager_ && notifications_registered_) notification_manager_.Unregister();
    } catch (...) {
    }
}

void MainWindow::RootGrid_Loaded(IInspectable const&, RoutedEventArgs const&) {
    if (loaded_) return;
    loaded_ = true;
    const auto path = settings_path();
    if (!path.empty()) {
        storage_ = std::make_unique<cfclock::platform::windows::AtomicSettingsStorage>(path);
        settings_repository_ = std::make_unique<cfclock::core::SettingsRepository>(*storage_);
        const auto loaded = settings_repository_->load();
        FormatTextBox().Text(loaded.settings.clock.format);
        ShowSecondsToggle().IsOn(loaded.settings.clock.show_seconds);
        switch (loaded.settings.clock.theme) {
        case cfclock::core::ThemePreference::light: ThemeComboBox().SelectedIndex(1); break;
        case cfclock::core::ThemePreference::dark: ThemeComboBox().SelectedIndex(2); break;
        default: ThemeComboBox().SelectedIndex(0); break;
        }
        InteractionTriggerComboBox().SelectedIndex(
            loaded.settings.interactions.trigger == cfclock::core::InteractionTrigger::middle_click ? 1 : 0);
        InteractionActionComboBox().SelectedIndex(
            loaded.settings.interactions.action == cfclock::core::InteractionAction::launch_application ? 1 : 0);
        InteractionTargetTextBox().Text(loaded.settings.interactions.target);
        InteractionArgumentsTextBox().Text(loaded.settings.interactions.arguments);
    }
    loading_settings_ = false;

    accessibility_settings_ = Windows::UI::ViewManagement::AccessibilitySettings();
    ui_settings_ = Windows::UI::ViewManagement::UISettings();
    RegisterNotifications();
    const auto weak = get_weak();

    try {
        xaml_root_ = RootGrid().XamlRoot();
        if (xaml_root_) {
            xaml_root_token_ = xaml_root_.Changed([weak](auto&&, auto&&) {
                if (const auto self = weak.get()) self->UpdatePreviewLayout();
            });
        }
    } catch (hresult_error const& error) {
        throw hresult_error(error.code(), L"DPI event initialization: " + std::wstring(error.message()));
    }

    timer_ = DispatcherTimer();
    timer_.Interval(std::chrono::seconds(1));
    timer_.Tick([this](auto&&, auto&&) {
        UpdatePreview();
        UpdateProductivityState();
        UpdateNativeCompanionStatus();
    });
    timer_.Start();
    ApplyAccessibilitySettings();
    UpdatePreview();
    UpdateStartupRegistration(false);
}

void MainWindow::PresetComboBox_SelectionChanged(IInspectable const&, SelectionChangedEventArgs const&) {
    if (!PresetComboBox() || !FormatTextBox()) return;
    const auto item = PresetComboBox().SelectedItem().try_as<ComboBoxItem>();
    if (!item) return;
    const auto tag = unbox_value_or<hstring>(item.Tag(), L"");
    if (!tag.empty()) FormatTextBox().Text(tag);
    ShowSecondsToggle().IsOn(PresetComboBox().SelectedIndex() == 1);
    UpdatePreview();
}

void MainWindow::ShowSecondsToggle_Toggled(IInspectable const&, RoutedEventArgs const&) {
    UpdatePreview();
    SaveSettings();
}

void MainWindow::FormatTextBox_TextChanged(IInspectable const&, TextChangedEventArgs const&) {
    UpdatePreview();
    SaveSettings();
}

void MainWindow::InsertToken_Click(IInspectable const& sender, RoutedEventArgs const&) {
    const auto button = sender.try_as<Button>();
    if (!button || !FormatTextBox()) return;
    const auto token = unbox_value_or<hstring>(button.Tag(), L"");
    const auto text = FormatTextBox().Text();
    const int selection = FormatTextBox().SelectionStart();
    std::wstring updated(text);
    updated.insert(static_cast<std::size_t>(selection), token.c_str());
    FormatTextBox().Text(updated);
    FormatTextBox().SelectionStart(selection + static_cast<int>(token.size()));
    FormatTextBox().Focus(FocusState::Programmatic);
}

void MainWindow::ThemeComboBox_SelectionChanged(IInspectable const&, SelectionChangedEventArgs const&) {
    if (!ThemeComboBox() || !RootGrid()) return;
    switch (ThemeComboBox().SelectedIndex()) {
    case 1: RootGrid().RequestedTheme(ElementTheme::Light); break;
    case 2: RootGrid().RequestedTheme(ElementTheme::Dark); break;
    default: RootGrid().RequestedTheme(ElementTheme::Default); break;
    }
    SaveSettings();
}

void MainWindow::PreviewDpiComboBox_SelectionChanged(IInspectable const&, SelectionChangedEventArgs const&) {
    if (!loaded_) return;
    UpdatePreviewLayout();
}

void MainWindow::NavigationRoot_SelectionChanged(
    NavigationView const&, NavigationViewSelectionChangedEventArgs const& args) {
    if (!loaded_ || !ClockPage() || !CalendarPage() || !InteractionsPage() || !AlarmsPage() ||
        !TimersPage() || !SettingsPage() || !NativeIntegrationPage() || !PlaceholderPage()) return;
    const auto item = args.SelectedItemContainer();
    const auto tag = item ? unbox_value_or<hstring>(item.Tag(), L"") : hstring{};
    const bool show_clock = tag == L"clock";
    const bool show_calendar = tag == L"calendar";
    const bool show_interactions = tag == L"interactions";
    const bool show_alarms = tag == L"alarms";
    const bool show_timers = tag == L"timers";
    const bool show_settings = args.IsSettingsSelected();
    const bool show_native = tag == L"advanced";
    ClockPage().Visibility(show_clock ? Visibility::Visible : Visibility::Collapsed);
    CalendarPage().Visibility(show_calendar ? Visibility::Visible : Visibility::Collapsed);
    InteractionsPage().Visibility(show_interactions ? Visibility::Visible : Visibility::Collapsed);
    AlarmsPage().Visibility(show_alarms ? Visibility::Visible : Visibility::Collapsed);
    TimersPage().Visibility(show_timers ? Visibility::Visible : Visibility::Collapsed);
    SettingsPage().Visibility(show_settings ? Visibility::Visible : Visibility::Collapsed);
    NativeIntegrationPage().Visibility(show_native ? Visibility::Visible : Visibility::Collapsed);
    PlaceholderPage().Visibility(!show_clock && !show_calendar && !show_interactions && !show_alarms && !show_timers && !show_settings && !show_native
        ? Visibility::Visible : Visibility::Collapsed);

    hstring title = show_calendar ? localized(L"NavCalendar.Content", L"Calendar") : localized(L"NavClock.Content", L"Clock");
    if (show_interactions) title = localized(L"NavInteractions.Content", L"Interactions");
    if (show_alarms) title = localized(L"NavAlarms.Content", L"Alarms");
    if (show_timers) title = localized(L"NavTimers.Content", L"Timers");
    if (show_settings) title = localized(L"SettingsTitle.Text", L"Settings");
    if (show_native) title = localized(L"NativeIntegrationTitle.Text", L"Native integration");
    if (!show_clock && !show_calendar && !show_interactions && !show_alarms && !show_timers && !show_settings && !show_native) {
        title = args.IsSettingsSelected() ? localized(L"SettingsTitle.Text", L"Settings") : localized(L"PlaceholderTitle.Text", L"Coming next");
        if (const auto navigation_item = item.try_as<NavigationViewItem>()) {
            title = unbox_value_or<hstring>(navigation_item.Content(), title);
        }
        PlaceholderTitle().Text(title);
    }
    NavigationRoot().Header(box_value(title));
}

void MainWindow::NativeCompanionToggle_Toggled(IInspectable const&, RoutedEventArgs const&) {
    if (!loaded_ || !NativeCompanionToggle()) return;
    constexpr wchar_t broker_class[] = L"CFClock.Broker.Window";
    if (NativeCompanionToggle().IsOn()) {
        if (!FindWindowW(broker_class, L"CF-Clock Broker")) {
            std::array<wchar_t, 32'768> path{};
            const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            if (length != 0 && length < path.size()) {
                const auto broker = std::filesystem::path(path.data()).parent_path() / L"CFClock.Broker.exe";
                ShellExecuteW(nullptr, L"open", broker.c_str(), nullptr, broker.parent_path().c_str(), SW_HIDE);
            }
        }
    } else if (const HWND broker = FindWindowW(broker_class, L"CF-Clock Broker")) {
        PostMessageW(broker, WM_CLOSE, 0, 0);
    }
    UpdateNativeCompanionStatus();
}

void MainWindow::UpdateNativeCompanionStatus() {
    if (!NativeCompanionStatus()) return;
    const bool running = FindWindowW(L"CFClock.Broker.Window", L"CF-Clock Broker") != nullptr;
    NativeCompanionStatus().Severity(running ? InfoBarSeverity::Success : InfoBarSeverity::Informational);
    NativeCompanionStatus().Title(running
        ? localized(L"RuntimeBrokerHealthy", L"Broker healthy")
        : localized(L"RuntimeBrokerStopped", L"Broker stopped"));
    NativeCompanionStatus().Message(running
        ? localized(L"RuntimeBrokerHealthyMessage", L"The native companion is running out of process and will recreate its icon after Explorer restarts.")
        : localized(L"RuntimeBrokerStoppedMessage", L"Enable the companion to expose CF-Clock in the notification area."));
}

void MainWindow::StartupRegistrationToggle_Toggled(IInspectable const&, RoutedEventArgs const&) {
    if (!loaded_ || updating_startup_registration_ || !StartupRegistrationToggle()) return;
    UpdateStartupRegistration(true);
}

fire_and_forget MainWindow::UpdateStartupRegistration(const bool apply_toggle_state) {
    auto lifetime = get_strong();
    (void)lifetime;
    if (!StartupRegistrationToggle() || !StartupRegistrationStatus()) co_return;

    try {
        using Windows::ApplicationModel::StartupTask;
        using Windows::ApplicationModel::StartupTaskState;
        const auto task = co_await StartupTask::GetAsync(L"CFClockBrokerStartup");
        auto state = task.State();
        if (apply_toggle_state) {
            if (StartupRegistrationToggle().IsOn() && state == StartupTaskState::Disabled) {
                state = co_await task.RequestEnableAsync();
            } else if (!StartupRegistrationToggle().IsOn() && state == StartupTaskState::Enabled) {
                task.Disable();
                state = task.State();
            }
        }

        const bool enabled = state == StartupTaskState::Enabled || state == StartupTaskState::EnabledByPolicy;
        const bool blocked = state == StartupTaskState::DisabledByUser ||
                             state == StartupTaskState::DisabledByPolicy ||
                             state == StartupTaskState::EnabledByPolicy;
        updating_startup_registration_ = true;
        StartupRegistrationToggle().IsOn(enabled);
        StartupRegistrationToggle().IsEnabled(!blocked);
        updating_startup_registration_ = false;

        if (blocked) {
            StartupRegistrationStatus().Severity(InfoBarSeverity::Warning);
            StartupRegistrationStatus().Title(localized(L"RuntimeStartupBlocked", L"Startup permission is blocked"));
            StartupRegistrationStatus().Message(localized(
                L"RuntimeStartupBlockedMessage",
                L"Windows or your administrator controls this startup task. Check Startup apps in Settings."));
        } else if (enabled) {
            StartupRegistrationStatus().Severity(InfoBarSeverity::Success);
            StartupRegistrationStatus().Title(localized(L"RuntimeStartupEnabled", L"Startup enabled"));
            StartupRegistrationStatus().Message(localized(
                L"RuntimeStartupEnabledMessage",
                L"The notification-area companion will start after you sign in."));
        } else {
            StartupRegistrationStatus().Severity(InfoBarSeverity::Informational);
            StartupRegistrationStatus().Title(localized(L"RuntimeStartupDisabled", L"Startup disabled"));
            StartupRegistrationStatus().Message(localized(
                L"RuntimeStartupDisabledMessage", L"The companion will not start automatically."));
        }
    } catch (...) {
        updating_startup_registration_ = true;
        StartupRegistrationToggle().IsOn(false);
        StartupRegistrationToggle().IsEnabled(false);
        updating_startup_registration_ = false;
        StartupRegistrationStatus().Severity(InfoBarSeverity::Informational);
        StartupRegistrationStatus().Title(localized(L"RuntimeStartupPortable", L"Portable startup is manual"));
        StartupRegistrationStatus().Message(localized(
            L"RuntimeStartupPortableMessage",
            L"Create a shortcut to CFClock.Broker.exe in shell:startup. No registry entry is written automatically."));
    }
}

void MainWindow::ExportSettings_Click(IInspectable const&, RoutedEventArgs const&) {
    if (!storage_ || !DataManagementStatus()) return;
    SaveSettings();
    try {
        const auto destination = choose_settings_file(true);
        if (!destination) return;
        const auto source = storage_->read_primary();
        if (!source.document) throw hresult_error(E_FAIL, source.error.empty() ? L"No settings are available to export." : source.error);
        cfclock::platform::windows::AtomicSettingsStorage export_storage(*destination);
        const auto result = export_storage.write_atomically(*source.document);
        if (!result.succeeded) throw hresult_error(E_FAIL, result.error);
        DataManagementStatus().Severity(InfoBarSeverity::Success);
        DataManagementStatus().Title(localized(L"RuntimeSettingsExported", L"Settings exported"));
        DataManagementStatus().Message(destination->wstring());
    } catch (hresult_error const& error) {
        DataManagementStatus().Severity(InfoBarSeverity::Error);
        DataManagementStatus().Title(localized(L"RuntimeExportFailed", L"Export failed"));
        DataManagementStatus().Message(error.message());
    }
}

void MainWindow::ImportSettings_Click(IInspectable const&, RoutedEventArgs const&) {
    if (!settings_repository_ || !DataManagementStatus()) return;
    try {
        const auto source_path = choose_settings_file(false);
        if (!source_path) return;
        cfclock::platform::windows::AtomicSettingsStorage import_storage(*source_path);
        const auto source = import_storage.read_primary();
        if (!source.document) throw hresult_error(E_FAIL, source.error.empty() ? L"The selected file could not be read." : source.error);
        const auto decoded = cfclock::core::SettingsJson::decode(*source.document);
        if (!decoded.settings) throw hresult_error(E_INVALIDARG, decoded.diagnostics.front().message);
        const auto diagnostics = settings_repository_->save(*decoded.settings);
        if (!diagnostics.empty()) throw hresult_error(E_FAIL, diagnostics.front().message);
        DataManagementStatus().Severity(InfoBarSeverity::Success);
        DataManagementStatus().Title(localized(L"RuntimeSettingsImported", L"Settings imported"));
        DataManagementStatus().Message(localized(L"RuntimeImportComplete", L"The import was validated and saved. Restart CF-Clock to apply every setting."));
    } catch (hresult_error const& error) {
        DataManagementStatus().Severity(InfoBarSeverity::Error);
        DataManagementStatus().Title(localized(L"RuntimeImportFailed", L"Import failed"));
        DataManagementStatus().Message(error.message());
    }
}

void MainWindow::ResetSettings_Click(IInspectable const&, RoutedEventArgs const&) {
    if (!settings_repository_ || !DataManagementStatus()) return;
    const auto diagnostics = settings_repository_->save(cfclock::core::AppSettings{});
    DataManagementStatus().Severity(diagnostics.empty() ? InfoBarSeverity::Success : InfoBarSeverity::Error);
    DataManagementStatus().Title(diagnostics.empty()
        ? localized(L"RuntimeSettingsReset", L"Settings reset")
        : localized(L"RuntimeResetFailed", L"Reset failed"));
    DataManagementStatus().Message(diagnostics.empty()
        ? localized(L"RuntimeResetComplete", L"Defaults were saved and the previous configuration was retained as a backup. Restart CF-Clock to apply every setting.")
        : hstring{diagnostics.front().message});
}

void MainWindow::AlarmSave_Click(IInspectable const&, RoutedEventArgs const&) {
    if (!AlarmTimePicker() || !AlarmLabelTextBox() || !AlarmStatus()) return;
    const auto selected = AlarmTimePicker().Time();
    const auto total_minutes = std::chrono::duration_cast<std::chrono::minutes>(selected).count();
    alarm_hour_ = static_cast<int>((total_minutes / 60) % 24);
    alarm_minute_ = static_cast<int>(total_minutes % 60);
    alarm_label_ = AlarmLabelTextBox().Text().empty()
        ? std::wstring(localized(L"RuntimeAlarm", L"Alarm"))
        : std::wstring(AlarmLabelTextBox().Text());
    alarm_saved_ = true;
    last_alarm_day_ = -1;
    wchar_t time[16]{};
    swprintf_s(time, L"%02d:%02d", alarm_hour_, alarm_minute_);
    const bool scheduled = ScheduleAlarmNotifications();
    AlarmStatus().Severity(scheduled ? InfoBarSeverity::Success : InfoBarSeverity::Warning);
    AlarmStatus().Title(localized(L"RuntimeAlarmSaved", L"Alarm saved"));
    AlarmStatus().Message(alarm_label_ + L" · " + time + (scheduled
        ? L" · " + std::wstring(localized(L"RuntimeAlarmScheduled", L"Windows notifications scheduled for the next 365 occurrences"))
        : L" · " + std::wstring(localized(L"RuntimeAlarmForeground", L"foreground fallback active while CF-Clock is running"))));
}

void MainWindow::AlarmTestNotification_Click(IInspectable const&, RoutedEventArgs const&) {
    if (!AlarmStatus()) return;
    const bool shown = ShowSystemNotification(
        localized(L"RuntimeTestNotificationTitle", L"CF-Clock test"),
        localized(L"RuntimeTestNotificationMessage", L"Windows app notifications are working."));
    AlarmStatus().Severity(shown ? InfoBarSeverity::Success : InfoBarSeverity::Warning);
    AlarmStatus().Title(shown
        ? localized(L"RuntimeTestNotificationSent", L"Test notification sent")
        : localized(L"RuntimeNotificationsUnavailable", L"System notifications unavailable"));
    AlarmStatus().Message(shown
        ? localized(L"RuntimeCheckNotificationCenter", L"Check notification center if the banner is hidden.")
        : localized(L"RuntimeForegroundFallback", L"The foreground alarm fallback remains available."));
}

void MainWindow::AlarmEnabledToggle_Toggled(IInspectable const&, RoutedEventArgs const&) {
    if (loaded_ && alarm_saved_) ScheduleAlarmNotifications();
}

void MainWindow::RegisterNotifications() {
    try {
        using Microsoft::Windows::AppNotifications::AppNotificationManager;
        if (!AppNotificationManager::IsSupported()) return;
        notification_manager_ = AppNotificationManager::Default();
        notification_manager_.Register();
        notifications_registered_ = true;
    } catch (...) {
        notification_manager_ = nullptr;
        notifications_registered_ = false;
    }
}

bool MainWindow::ShowSystemNotification(const std::wstring_view title, const std::wstring_view message) {
    if (!notifications_registered_ || !notification_manager_) return false;
    try {
        using Microsoft::Windows::AppNotifications::Builder::AppNotificationBuilder;
        AppNotificationBuilder builder;
        builder.AddText(title);
        builder.AddText(message);
        notification_manager_.Show(builder.BuildNotification());
        return true;
    } catch (...) {
        return false;
    }
}

bool MainWindow::ScheduleAlarmNotifications() {
    if (!notifications_registered_) return false;
    try {
        using namespace Windows::Data::Xml::Dom;
        using namespace Windows::UI::Notifications;
        const auto notifier = ToastNotificationManager::CreateToastNotifier();
        for (const auto& existing : notifier.GetScheduledToastNotifications()) {
            if (existing.Tag() == L"cfclock.alarm") notifier.RemoveFromSchedule(existing);
        }
        if (!AlarmEnabledToggle() || !AlarmEnabledToggle().IsOn()) return true;

        const auto now = std::time(nullptr);
        int scheduled_count = 0;
        for (int day_offset = 0; day_offset < 366 && scheduled_count < 365; ++day_offset) {
            const auto candidate_base = now + static_cast<std::time_t>(day_offset) * 24 * 60 * 60;
            std::tm local{};
            localtime_s(&local, &candidate_base);
            local.tm_hour = alarm_hour_;
            local.tm_min = alarm_minute_;
            local.tm_sec = 0;
            local.tm_isdst = -1;
            const auto delivery = std::mktime(&local);
            if (delivery <= now) continue;

            const auto alarm_title = xml_escape(localized(L"RuntimeAlarmNotificationTitle", L"CF-Clock alarm"));
            const auto dismiss = xml_escape(localized(L"RuntimeDismiss", L"Dismiss"));
            const std::wstring payload =
                L"<toast scenario='alarm'><visual><binding template='ToastGeneric'><text>" + alarm_title + L"</text><text>" +
                xml_escape(alarm_label_) +
                L"</text></binding></visual><actions><action content='" + dismiss + L"' arguments='action=dismiss' activationType='foreground'/></actions>"
                L"<audio src='ms-winsoundevent:Notification.Looping.Alarm' loop='true'/></toast>";
            XmlDocument document;
            document.LoadXml(payload);
            ScheduledToastNotification scheduled(document, winrt::clock::from_time_t(delivery));
            scheduled.Tag(L"cfclock.alarm");
            scheduled.Group(L"alarms");
            notifier.AddToSchedule(scheduled);
            ++scheduled_count;
        }
        return scheduled_count > 0;
    } catch (...) {
        return false;
    }
}

void MainWindow::StopwatchStartPause_Click(IInspectable const&, RoutedEventArgs const&) {
    if (stopwatch_running_) {
        stopwatch_elapsed_seconds_ += std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - stopwatch_started_).count();
        stopwatch_running_ = false;
        StopwatchStartButton().Content(box_value(localized(L"RuntimeResume", L"Resume")));
    } else {
        stopwatch_started_ = std::chrono::steady_clock::now();
        stopwatch_running_ = true;
        StopwatchStartButton().Content(box_value(localized(L"RuntimePause", L"Pause")));
    }
    UpdateProductivityState();
}

void MainWindow::StopwatchReset_Click(IInspectable const&, RoutedEventArgs const&) {
    stopwatch_running_ = false;
    stopwatch_elapsed_seconds_ = 0;
    StopwatchStartButton().Content(box_value(localized(L"RuntimeStart", L"Start")));
    UpdateProductivityState();
}

void MainWindow::CountdownStartPause_Click(IInspectable const&, RoutedEventArgs const&) {
    const auto now = std::chrono::steady_clock::now();
    if (countdown_running_) {
        countdown_remaining_seconds_ = (std::max)(std::int64_t{0},
            std::chrono::duration_cast<std::chrono::seconds>(countdown_ends_ - now).count());
        countdown_running_ = false;
        CountdownStartButton().Content(box_value(localized(L"RuntimeResume", L"Resume")));
    } else {
        const auto start_label = localized(L"RuntimeStart", L"Start");
        const auto button_label = unbox_value_or<hstring>(CountdownStartButton().Content(), start_label);
        if (button_label == start_label) {
            const double minutes = CountdownMinutesBox().Value();
            const double seconds = CountdownSecondsBox().Value();
            if (!std::isfinite(minutes) || !std::isfinite(seconds)) return;
            countdown_remaining_seconds_ = static_cast<std::int64_t>(minutes * 60.0 + seconds);
        }
        if (countdown_remaining_seconds_ <= 0) return;
        countdown_ends_ = now + std::chrono::seconds(countdown_remaining_seconds_);
        countdown_running_ = true;
        CountdownStartButton().Content(box_value(localized(L"RuntimePause", L"Pause")));
    }
    UpdateProductivityState();
}

void MainWindow::CountdownReset_Click(IInspectable const&, RoutedEventArgs const&) {
    countdown_running_ = false;
    const double minutes = CountdownMinutesBox().Value();
    const double seconds = CountdownSecondsBox().Value();
    if (!std::isfinite(minutes) || !std::isfinite(seconds)) return;
    countdown_remaining_seconds_ = static_cast<std::int64_t>(minutes * 60.0 + seconds);
    CountdownStartButton().Content(box_value(localized(L"RuntimeStart", L"Start")));
    UpdateProductivityState();
}

void MainWindow::UpdateProductivityState() {
    const auto now = std::chrono::steady_clock::now();
    auto stopwatch_seconds = stopwatch_elapsed_seconds_;
    if (stopwatch_running_) {
        stopwatch_seconds += std::chrono::duration_cast<std::chrono::seconds>(now - stopwatch_started_).count();
    }
    if (StopwatchText()) StopwatchText().Text(duration_text(stopwatch_seconds));

    if (countdown_running_) {
        countdown_remaining_seconds_ = (std::max)(std::int64_t{0},
            std::chrono::duration_cast<std::chrono::seconds>(countdown_ends_ - now).count());
        if (countdown_remaining_seconds_ == 0) {
            countdown_running_ = false;
            CountdownStartButton().Content(box_value(localized(L"RuntimeStart", L"Start")));
            MessageBeep(MB_ICONINFORMATION);
            ShowSystemNotification(localized(L"RuntimeTimerComplete", L"Timer complete"),
                                   localized(L"RuntimeTimerCompleteMessage", L"Your CF-Clock countdown has finished."));
        }
    }
    if (CountdownText()) CountdownText().Text(duration_text(countdown_remaining_seconds_));

    if (!alarm_saved_ || !AlarmEnabledToggle() || !AlarmEnabledToggle().IsOn()) return;
    const auto timestamp = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &timestamp);
    const int day_key = (local.tm_year + 1900) * 366 + local.tm_yday;
    if (local.tm_hour == alarm_hour_ && local.tm_min == alarm_minute_ && day_key != last_alarm_day_) {
        last_alarm_day_ = day_key;
        MessageBeep(MB_ICONINFORMATION);
        ShowSystemNotification(localized(L"RuntimeAlarmNotificationTitle", L"CF-Clock alarm"), alarm_label_);
        AlarmStatus().Severity(InfoBarSeverity::Warning);
        AlarmStatus().Title(alarm_label_);
        AlarmStatus().Message(localized(L"RuntimeAlarmReached", L"Alarm time reached. Disable the alarm or leave it enabled for tomorrow."));
    }
}

void MainWindow::InteractionActionComboBox_SelectionChanged(IInspectable const&, SelectionChangedEventArgs const&) {
    if (!InteractionActionComboBox() || !InteractionArgumentsTextBox()) return;
    InteractionArgumentsTextBox().IsEnabled(InteractionActionComboBox().SelectedIndex() == 1);
}

void MainWindow::InteractionSave_Click(IInspectable const&, RoutedEventArgs const&) {
    if (!InteractionTargetTextBox() || !InteractionArgumentsTextBox() || !InteractionActionComboBox() ||
        !InteractionStatus()) return;
    const std::wstring target(InteractionTargetTextBox().Text());
    const std::wstring arguments(InteractionArgumentsTextBox().Text());
    if (target.empty() || target.size() > 2048 || arguments.size() > 2048) {
        InteractionStatus().Severity(InfoBarSeverity::Error);
        InteractionStatus().Title(localized(L"RuntimeInteractionAttention", L"Interaction needs attention"));
        InteractionStatus().Message(localized(L"RuntimeInteractionLimits", L"A target is required and each field is limited to 2048 characters."));
        return;
    }
    if (InteractionActionComboBox().SelectedIndex() == 0 &&
        !(target.starts_with(L"https://") || target.starts_with(L"http://") || target.starts_with(L"mailto:"))) {
        InteractionStatus().Severity(InfoBarSeverity::Error);
        InteractionStatus().Title(localized(L"RuntimeSupportedUri", L"Use a supported URI"));
        InteractionStatus().Message(localized(L"RuntimeUriSchemes", L"URI actions must begin with https://, http://, or mailto:."));
        return;
    }
    SaveSettings();
    InteractionStatus().Severity(InfoBarSeverity::Success);
    InteractionStatus().Title(localized(L"RuntimeInteractionSaved", L"Interaction saved"));
    InteractionStatus().Message(localized(L"RuntimeInteractionSavedMessage", L"The command definition is ready for the version-gated native broker."));
}

void MainWindow::ProductivityCalendar_SelectedDatesChanged(
    CalendarView const& sender, CalendarViewSelectedDatesChangedEventArgs const&) {
    if (!CalendarSelectionStatus()) return;
    if (sender.SelectedDates().Size() == 0) {
        CalendarSelectionStatus().Title(localized(L"RuntimeChooseDate", L"Choose a date"));
        CalendarSelectionStatus().Message(localized(L"RuntimeCalendarLocale", L"The calendar follows the current Windows locale."));
        return;
    }
    const Windows::Globalization::DateTimeFormatting::DateTimeFormatter formatter{L"longdate"};
    CalendarSelectionStatus().Title(localized(L"RuntimeSelectedDate", L"Selected date"));
    CalendarSelectionStatus().Message(formatter.Format(sender.SelectedDates().GetAt(0)));
}

void MainWindow::CalendarToday_Click(IInspectable const&, RoutedEventArgs const&) {
    if (!ProductivityCalendar()) return;
    const auto today = winrt::clock::now();
    ProductivityCalendar().SetDisplayDate(today);
    ProductivityCalendar().SelectedDates().Clear();
    ProductivityCalendar().SelectedDates().Append(today);
}

void MainWindow::ApplyAccessibilitySettings() {
    if (!PreviewSurface() || !PreviewText() || !AccessibilityStatusText() ||
        !accessibility_settings_ || !ui_settings_) return;

    const bool high_contrast = accessibility_settings_.HighContrast();
    const bool animations_enabled = ui_settings_.AnimationsEnabled();
    if (accessibility_state_initialized_ && high_contrast == last_high_contrast_ &&
        animations_enabled == last_animations_enabled_) return;
    accessibility_state_initialized_ = true;
    last_high_contrast_ = high_contrast;
    last_animations_enabled_ = animations_enabled;
    if (high_contrast) {
        const auto background = ui_settings_.GetColorValue(Windows::UI::ViewManagement::UIColorType::Background);
        const auto foreground = ui_settings_.GetColorValue(Windows::UI::ViewManagement::UIColorType::Foreground);
        PreviewSurface().Background(SolidColorBrush(background));
        PreviewText().Foreground(SolidColorBrush(foreground));
    } else {
        PreviewSurface().Background(SolidColorBrush(Windows::UI::Color{255, 32, 32, 32}));
        PreviewText().Foreground(SolidColorBrush(Windows::UI::Color{255, 255, 255, 255}));
    }

    std::wstring status = high_contrast
        ? std::wstring(localized(L"RuntimeHighContrast", L"High-contrast system colors are active. "))
        : std::wstring(localized(L"RuntimeThemePreview", L"The preview follows the selected light or dark theme. "));
    status += animations_enabled
        ? std::wstring(localized(L"RuntimeMotionEnabled", L"System motion is enabled; this screen uses no decorative animation."))
        : std::wstring(localized(L"RuntimeReducedMotion", L"Reduced motion is active; decorative animation remains disabled."));
    AccessibilityStatusText().Text(status);
}

void MainWindow::SaveSettings() {
    if (loading_settings_ || !settings_repository_ || !FormatTextBox() || !ShowSecondsToggle() || !ThemeComboBox() ||
        !InteractionTriggerComboBox() || !InteractionActionComboBox() || !InteractionTargetTextBox() ||
        !InteractionArgumentsTextBox()) return;
    const std::wstring format(FormatTextBox().Text());
    if (!cfclock::core::FormatTemplate::parse(format).succeeded()) return;

    cfclock::core::AppSettings settings;
    settings.clock.format = format;
    settings.clock.show_seconds = ShowSecondsToggle().IsOn();
    switch (ThemeComboBox().SelectedIndex()) {
    case 1: settings.clock.theme = cfclock::core::ThemePreference::light; break;
    case 2: settings.clock.theme = cfclock::core::ThemePreference::dark; break;
    default: settings.clock.theme = cfclock::core::ThemePreference::system; break;
    }
    settings.interactions.trigger = InteractionTriggerComboBox().SelectedIndex() == 1
        ? cfclock::core::InteractionTrigger::middle_click
        : cfclock::core::InteractionTrigger::double_click;
    settings.interactions.action = InteractionActionComboBox().SelectedIndex() == 1
        ? cfclock::core::InteractionAction::launch_application
        : cfclock::core::InteractionAction::open_uri;
    settings.interactions.target = InteractionTargetTextBox().Text();
    settings.interactions.arguments = InteractionArgumentsTextBox().Text();
    if (settings.interactions.target.empty() || settings.interactions.target.size() > 2048 ||
        settings.interactions.arguments.size() > 2048) return;
    const auto diagnostics = settings_repository_->save(settings);
    if (!diagnostics.empty() && FormatStatus()) {
        FormatStatus().Severity(InfoBarSeverity::Error);
        FormatStatus().Title(localized(L"RuntimeSettingsNotSaved", L"Settings were not saved"));
        FormatStatus().Message(diagnostics.front().message);
    }
}

void MainWindow::UpdatePreview() {
    if (!FormatTextBox() || !PreviewText() || !FormatStatus() || !ShowSecondsToggle()) return;
    ApplyAccessibilitySettings();
    const std::wstring format(FormatTextBox().Text());
    const auto parsed = cfclock::core::FormatTemplate::parse(format);
    if (!parsed.succeeded()) {
        const auto& diagnostic = parsed.diagnostics.front();
        FormatStatus().Severity(InfoBarSeverity::Error);
        FormatStatus().Title(localized(L"RuntimeFormatAttention", L"Format needs attention"));
        FormatStatus().Message(diagnostic.message + L" " +
            std::wstring(localized(L"RuntimePosition", L"Position")) + L" " +
            std::to_wstring(diagnostic.position + 1) + L".");
        return;
    }
    const auto evaluated = cfclock::core::FormatTemplate::evaluate(parsed.nodes, current_context(ShowSecondsToggle().IsOn()));
    if (!evaluated.succeeded()) {
        FormatStatus().Severity(InfoBarSeverity::Error);
        FormatStatus().Title(localized(L"RuntimePreviewFailed", L"Preview could not be generated"));
        FormatStatus().Message(evaluated.diagnostics.front().message);
        return;
    }
    PreviewText().Text(evaluated.text);
    UpdatePreviewLayout();
    FormatStatus().Severity(InfoBarSeverity::Success);
    FormatStatus().Title(localized(L"RuntimeFormatValid", L"Format is valid"));
    FormatStatus().Message(localized(L"RuntimePreviewUpdates", L"The preview updates once per second."));
}

void MainWindow::UpdatePreviewLayout() {
    if (!PreviewDpiComboBox() || !PreviewSurface() || !PreviewText() ||
        !PreviewScaleBadge() || !PreviewMetricsText()) return;

    std::uint32_t target_dpi = cfclock::core::TaskbarPreviewLayout::base_dpi;
    if (const auto item = PreviewDpiComboBox().SelectedItem().try_as<ComboBoxItem>()) {
        const auto tag = unbox_value_or<hstring>(item.Tag(), L"96");
        wchar_t* end{};
        const auto parsed = std::wcstoul(tag.c_str(), &end, 10);
        if (end != tag.c_str() && parsed <= UINT32_MAX) target_dpi = static_cast<std::uint32_t>(parsed);
    }

    const auto preview_text = PreviewText().Text();
    const auto text = std::wstring_view(preview_text);
    const auto line_count = 1U + static_cast<unsigned>(std::count(text.begin(), text.end(), L'\n'));
    const double host_scale = xaml_root_ ? xaml_root_.RasterizationScale() : 1.0;
    const auto metrics = cfclock::core::TaskbarPreviewLayout::calculate(target_dpi, host_scale, line_count);

    PreviewSurface().Height(metrics.display_height_dips);
    PreviewSurface().Padding(Thickness{metrics.horizontal_padding_dips, 4.0,
                                       metrics.horizontal_padding_dips, 4.0});
    PreviewText().FontSize(metrics.font_size_dips);
    const auto percent = static_cast<int>(std::lround(metrics.target_scale * 100.0));
    PreviewScaleBadge().Text(std::to_wstring(percent) + L"% · " +
                             std::to_wstring(metrics.target_dpi) + L" DPI");
    PreviewMetricsText().Text(
        std::wstring(localized(L"RuntimeTaskbarModel", L"Models a")) + L" " +
        std::to_wstring(metrics.physical_height_pixels) + L" " +
        std::wstring(localized(L"RuntimeTaskbarAt", L"px taskbar at")) + L" " +
        std::to_wstring(metrics.target_dpi) + L" " +
        std::wstring(localized(L"RuntimeAdjustedForMonitor", L"DPI; adjusted for this monitor's")) + L" " +
        std::to_wstring(static_cast<int>(std::lround(host_scale * 100.0))) + L"% " +
        std::wstring(localized(L"RuntimeScale", L"scale.")));
}

} // namespace winrt::CFClock::implementation
