// SPDX-License-Identifier: GPL-3.0-only
#include "CFClock/Core/SettingsRepository.hpp"

namespace cfclock::core {
namespace {

void append_storage_error(std::vector<SettingsDiagnostic>& diagnostics, const std::wstring& message) {
    if (message.empty()) return;
    diagnostics.push_back({
        SettingsDiagnosticSeverity::warning,
        SettingsDiagnosticCode::storage_error,
        0,
        L"$",
        message,
    });
}

void append_decode_as_warnings(
    std::vector<SettingsDiagnostic>& destination,
    std::vector<SettingsDiagnostic> source) {
    for (auto& diagnostic : source) {
        diagnostic.severity = SettingsDiagnosticSeverity::warning;
        destination.push_back(std::move(diagnostic));
    }
}

} // namespace

SettingsLoadResult SettingsRepository::load() const {
    SettingsLoadResult result;
    const auto primary = storage_.read_primary();
    append_storage_error(result.diagnostics, primary.error);

    if (primary.document) {
        auto decoded = SettingsJson::decode(*primary.document);
        if (decoded.settings) {
            result.settings = std::move(*decoded.settings);
            result.source = SettingsSource::primary;
            result.diagnostics.insert(
                result.diagnostics.end(),
                std::make_move_iterator(decoded.diagnostics.begin()),
                std::make_move_iterator(decoded.diagnostics.end()));
            return result;
        }
        append_decode_as_warnings(result.diagnostics, std::move(decoded.diagnostics));
    }

    const auto backup = storage_.read_backup();
    append_storage_error(result.diagnostics, backup.error);
    if (backup.document) {
        auto decoded = SettingsJson::decode(*backup.document);
        if (decoded.settings) {
            result.settings = std::move(*decoded.settings);
            result.source = SettingsSource::backup;
            result.diagnostics.push_back({
                SettingsDiagnosticSeverity::warning,
                SettingsDiagnosticCode::recovered_from_backup,
                0,
                L"$",
                L"The primary settings were unavailable or invalid; the backup was loaded.",
            });
            return result;
        }
        append_decode_as_warnings(result.diagnostics, std::move(decoded.diagnostics));
    }

    result.settings = AppSettings{};
    result.source = SettingsSource::defaults;
    return result;
}

std::vector<SettingsDiagnostic> SettingsRepository::save(const AppSettings& settings) {
    std::vector<SettingsDiagnostic> diagnostics;
    if (settings.schema_version != AppSettings::current_schema_version) {
        diagnostics.push_back({
            SettingsDiagnosticSeverity::error,
            SettingsDiagnosticCode::unsupported_schema,
            0,
            L"$.schemaVersion",
            L"Only the current settings schema can be saved.",
        });
        return diagnostics;
    }
    if (settings.clock.format.empty() || settings.clock.format.size() > 4096) {
        diagnostics.push_back({
            SettingsDiagnosticSeverity::error,
            SettingsDiagnosticCode::invalid_value,
            0,
            L"$.clock.format",
            L"format must contain between 1 and 4096 characters.",
        });
        return diagnostics;
    }

    const auto write = storage_.write_atomically(SettingsJson::encode(settings));
    if (!write.succeeded) {
        diagnostics.push_back({
            SettingsDiagnosticSeverity::error,
            SettingsDiagnosticCode::storage_error,
            0,
            L"$",
            write.error.empty() ? L"The settings could not be saved atomically." : write.error,
        });
    }
    return diagnostics;
}

} // namespace cfclock::core
