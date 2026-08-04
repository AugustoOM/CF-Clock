// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "MainWindow.g.h"

#include "CFClock/Core/SettingsRepository.hpp"
#include "CFClock/Platform/Windows/AtomicSettingsStorage.hpp"

#include <memory>

namespace winrt::CFClock::implementation {

struct MainWindow : MainWindowT<MainWindow> {
    MainWindow();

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

private:
    void UpdatePreview();
    void UpdatePreviewLayout();
    void ApplyAccessibilitySettings();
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
    bool loading_settings_{true};
    bool loaded_{false};
};

} // namespace winrt::CFClock::implementation

namespace winrt::CFClock::factory_implementation {

struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow> {};

} // namespace winrt::CFClock::factory_implementation
