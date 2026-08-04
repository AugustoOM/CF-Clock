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

private:
    void UpdatePreview();
    void SaveSettings();
    Microsoft::UI::Xaml::DispatcherTimer timer_;
    std::unique_ptr<cfclock::platform::windows::AtomicSettingsStorage> storage_;
    std::unique_ptr<cfclock::core::SettingsRepository> settings_repository_;
    bool loading_settings_{true};
    bool loaded_{false};
};

} // namespace winrt::CFClock::implementation

namespace winrt::CFClock::factory_implementation {

struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow> {};

} // namespace winrt::CFClock::factory_implementation
