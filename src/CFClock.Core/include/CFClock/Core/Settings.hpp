// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cfclock::core {

enum class ThemePreference {
    system,
    light,
    dark,
};

enum class InteractionTrigger {
    double_click,
    middle_click,
};

enum class InteractionAction {
    open_uri,
    launch_application,
};

struct ClockSettings final {
    std::wstring format{L"{time}\n{date}"};
    bool show_seconds{false};
    ThemePreference theme{ThemePreference::system};

    [[nodiscard]] bool operator==(const ClockSettings&) const = default;
};

struct InteractionSettings final {
    InteractionTrigger trigger{InteractionTrigger::double_click};
    InteractionAction action{InteractionAction::open_uri};
    std::wstring target{L"https://www.timeanddate.com/calendar/"};
    std::wstring arguments{};

    [[nodiscard]] bool operator==(const InteractionSettings&) const = default;
};

struct AppSettings final {
    static constexpr std::uint32_t current_schema_version = 2;

    std::uint32_t schema_version{current_schema_version};
    ClockSettings clock{};
    InteractionSettings interactions{};

    [[nodiscard]] bool operator==(const AppSettings&) const = default;
};

enum class SettingsDiagnosticSeverity {
    warning,
    error,
};

enum class SettingsDiagnosticCode {
    invalid_json,
    missing_property,
    duplicate_property,
    invalid_type,
    invalid_value,
    unsupported_schema,
    migrated_schema,
    recovered_from_backup,
    storage_error,
};

struct SettingsDiagnostic final {
    SettingsDiagnosticSeverity severity;
    SettingsDiagnosticCode code;
    std::size_t position;
    std::wstring path;
    std::wstring message;
};

struct SettingsDecodeResult final {
    std::optional<AppSettings> settings;
    std::vector<SettingsDiagnostic> diagnostics;

    [[nodiscard]] bool succeeded() const noexcept { return settings.has_value(); }
};

class SettingsJson final {
public:
    static constexpr std::size_t maximum_document_length = 65'536;

    [[nodiscard]] static std::wstring encode(const AppSettings& settings);
    [[nodiscard]] static SettingsDecodeResult decode(std::wstring_view document);
};

} // namespace cfclock::core
