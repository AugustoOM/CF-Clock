// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "App.xaml.g.h"

namespace winrt::CFClock::implementation {

struct App : AppT<App> {
    App();
    void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs const&);

private:
    Microsoft::UI::Xaml::Window window_{nullptr};
};

} // namespace winrt::CFClock::implementation

