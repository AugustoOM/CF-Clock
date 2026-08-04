// SPDX-License-Identifier: GPL-3.0-only
#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "CFClock/Core/FormatTemplate.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <string>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;

namespace winrt::CFClock::implementation {
namespace {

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

} // namespace

MainWindow::MainWindow() {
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
    }
    loading_settings_ = false;
    timer_ = DispatcherTimer();
    timer_.Interval(std::chrono::seconds(1));
    timer_.Tick([this](auto&&, auto&&) { UpdatePreview(); });
    timer_.Start();
    UpdatePreview();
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

void MainWindow::SaveSettings() {
    if (loading_settings_ || !settings_repository_ || !FormatTextBox() || !ShowSecondsToggle() || !ThemeComboBox()) return;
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
    const auto diagnostics = settings_repository_->save(settings);
    if (!diagnostics.empty() && FormatStatus()) {
        FormatStatus().Severity(InfoBarSeverity::Error);
        FormatStatus().Title(L"Settings were not saved");
        FormatStatus().Message(diagnostics.front().message);
    }
}

void MainWindow::UpdatePreview() {
    if (!FormatTextBox() || !PreviewText() || !FormatStatus() || !ShowSecondsToggle()) return;
    const std::wstring format(FormatTextBox().Text());
    const auto parsed = cfclock::core::FormatTemplate::parse(format);
    if (!parsed.succeeded()) {
        const auto& diagnostic = parsed.diagnostics.front();
        FormatStatus().Severity(InfoBarSeverity::Error);
        FormatStatus().Title(L"Format needs attention");
        FormatStatus().Message(diagnostic.message + L" Position " + std::to_wstring(diagnostic.position + 1) + L".");
        return;
    }
    const auto evaluated = cfclock::core::FormatTemplate::evaluate(parsed.nodes, current_context(ShowSecondsToggle().IsOn()));
    if (!evaluated.succeeded()) {
        FormatStatus().Severity(InfoBarSeverity::Error);
        FormatStatus().Title(L"Preview could not be generated");
        FormatStatus().Message(evaluated.diagnostics.front().message);
        return;
    }
    PreviewText().Text(evaluated.text);
    FormatStatus().Severity(InfoBarSeverity::Success);
    FormatStatus().Title(L"Format is valid");
    FormatStatus().Message(L"The preview updates once per second.");
}

} // namespace winrt::CFClock::implementation
