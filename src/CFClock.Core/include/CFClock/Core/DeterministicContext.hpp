// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <chrono>
#include <string>

namespace cfclock::core {

using UtcTimePoint = std::chrono::sys_time<std::chrono::milliseconds>;

class IClock {
public:
    virtual ~IClock() = default;
    [[nodiscard]] virtual UtcTimePoint now_utc() const = 0;
};

struct TimeZoneSnapshot final {
    std::wstring id;
    std::chrono::minutes utc_offset{};
    bool is_daylight_time{false};

    [[nodiscard]] bool operator==(const TimeZoneSnapshot&) const = default;
};

class ITimeZoneProvider {
public:
    virtual ~ITimeZoneProvider() = default;
    [[nodiscard]] virtual TimeZoneSnapshot at(UtcTimePoint instant) const = 0;
};

enum class DateOrder {
    month_day_year,
    day_month_year,
    year_month_day,
};

struct LocaleSnapshot final {
    std::wstring name;
    DateOrder short_date_order{DateOrder::month_day_year};
    wchar_t date_separator{L'/'};
    wchar_t time_separator{L':'};
    bool uses_24_hour_clock{false};

    [[nodiscard]] bool operator==(const LocaleSnapshot&) const = default;
};

class ILocaleProvider {
public:
    virtual ~ILocaleProvider() = default;
    [[nodiscard]] virtual LocaleSnapshot current() const = 0;
};

} // namespace cfclock::core
