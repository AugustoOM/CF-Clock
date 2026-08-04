// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "MainWindow.g.h"

#include "CFClock/Core/SettingsRepository.hpp"
#include "CFClock/Platform/Windows/AtomicSettingsStorage.hpp"

#include <memory>
#include <chrono>
#include <string>

namespace winrt::CFClock::implementation {

struct MainWindow : MainWindowT<MainWindow> {
    MainWindow();
    ~MainWindow();

    void RootGrid_Loaded(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::RoutedEventArgs const&);

    void PresetComboBox_SelectionChanged(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
    void ShowSecondsToggle_Toggled(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::RoutedEventArgs const&);
    void FormatTextBox_TextChanged(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::Controls::TextChangedEventArgs const&);
    void InsertToken_Click(
        Windows::Foundation::IInspectable const& sender,
        Microsoft::UI::Xaml::RoutedEventArgs const&);
    void ThemeComboBox_SelectionChanged(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
    void PreviewDpiComboBox_SelectionChanged(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
    void NavigationRoot_SelectionChanged(
        Microsoft::UI::Xaml::Controls::NavigationView const&,
        Microsoft::UI::Xaml::Controls::NavigationViewSelectionChangedEventArgs const& args);
    void ProductivityCalendar_SelectedDatesChanged(
        Microsoft::UI::Xaml::Controls::CalendarView const& sender,
        Microsoft::UI::Xaml::Controls::CalendarViewSelectedDatesChangedEventArgs const&);
    void CalendarToday_Click(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::RoutedEventArgs const&);
    void InteractionActionComboBox_SelectionChanged(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const&);
    void InteractionSave_Click(
        Windows::Foundation::IInspectable const&,
        Microsoft::UI::Xaml::RoutedEventArgs const&);
    void AlarmSave_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void AlarmTestNotification_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void AlarmEnabledToggle_Toggled(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void StopwatchStartPause_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void StopwatchReset_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void CountdownStartPause_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void CountdownReset_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void ExportSettings_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void ImportSettings_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void ResetSettings_Click(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void NativeCompanionToggle_Toggled(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
    void StartupRegistrationToggle_Toggled(Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

private:
    void UpdatePreview();
    void UpdatePreviewLayout();
    void ApplyAccessibilitySettings();
    void UpdateProductivityState();
    void RegisterNotifications();
    bool ScheduleAlarmNotifications();
    bool ShowSystemNotification(std::wstring_view title, std::wstring_view message);
    void UpdateNativeCompanionStatus();
    winrt::fire_and_forget UpdateStartupRegistration(bool apply_toggle_state);
    void SaveSettings();
    Microsoft::UI::Xaml::DispatcherTimer timer_;
    std::unique_ptr<cfclock::platform::windows::AtomicSettingsStorage> storage_;
    std::unique_ptr<cfclock::core::SettingsRepository> settings_repository_;
    Windows::UI::ViewManagement::AccessibilitySettings accessibility_settings_{nullptr};
    Windows::UI::ViewManagement::UISettings ui_settings_{nullptr};
    Microsoft::UI::Xaml::XamlRoot xaml_root_{nullptr};
    winrt::event_token xaml_root_token_{};
    bool accessibility_state_initialized_{false};
    bool last_high_contrast_{false};
    bool last_animations_enabled_{true};
    bool alarm_saved_{false};
    int alarm_hour_{0};
    int alarm_minute_{0};
    int last_alarm_day_{-1};
    std::wstring alarm_label_{L"Alarm"};
    Microsoft::Windows::AppNotifications::AppNotificationManager notification_manager_{nullptr};
    bool notifications_registered_{false};
    bool stopwatch_running_{false};
    std::chrono::steady_clock::time_point stopwatch_started_{};
    std::int64_t stopwatch_elapsed_seconds_{0};
    bool countdown_running_{false};
    std::chrono::steady_clock::time_point countdown_ends_{};
    std::int64_t countdown_remaining_seconds_{300};
    bool loading_settings_{true};
    bool loaded_{false};
    bool updating_startup_registration_{false};
};

} // namespace winrt::CFClock::implementation

namespace winrt::CFClock::factory_implementation {

struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow> {};

} // namespace winrt::CFClock::factory_implementation
