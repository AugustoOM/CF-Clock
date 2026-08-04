// SPDX-License-Identifier: GPL-3.0-only
#include "CFClock/Core/FormatTemplate.hpp"
#include "CFClock/Core/BrokerProtocol.hpp"
#include "CFClock/Core/Settings.hpp"
#include "CFClock/Core/SettingsRepository.hpp"
#include "CFClock/Core/SupportPolicy.hpp"
#include "CFClock/Core/TaskbarPreviewLayout.hpp"
#include "CFClock/Platform/Windows/AtomicSettingsStorage.hpp"

#include <Windows.h>

#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <iostream>

namespace {

class MemorySettingsStorage final : public cfclock::core::ISettingsStorage {
public:
    std::optional<std::wstring> primary;
    std::optional<std::wstring> backup;
    bool fail_write{false};

    [[nodiscard]] cfclock::core::SettingsStorageRead read_primary() const override { return {primary, {}}; }
    [[nodiscard]] cfclock::core::SettingsStorageRead read_backup() const override { return {backup, {}}; }
    [[nodiscard]] cfclock::core::SettingsStorageWrite write_atomically(const std::wstring_view document) override {
        if (fail_write) return {false, L"simulated write failure"};
        backup = primary;
        primary = std::wstring(document);
        return {true, {}};
    }
};

bool expect(const bool condition, const char* const message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
    }
    return condition;
}

bool test_atomic_file_storage() {
    wchar_t temporary_root[MAX_PATH + 1]{};
    const DWORD length = GetTempPathW(MAX_PATH, temporary_root);
    if (length == 0 || length > MAX_PATH) return false;

    const auto directory = std::filesystem::path(temporary_root) /
        (L"CFClock.SettingsStorageTests." + std::to_wstring(GetCurrentProcessId()));
    const auto primary_path = directory / L"settings.json";
    cfclock::platform::windows::AtomicSettingsStorage storage(primary_path);
    cfclock::core::SettingsRepository repository(storage);

    cfclock::core::AppSettings first;
    first.clock.format = L"first";
    if (!repository.save(first).empty()) return false;

    cfclock::core::AppSettings second;
    second.clock.format = L"second";
    second.clock.show_seconds = true;
    if (!repository.save(second).empty()) return false;

    const auto primary = storage.read_primary();
    const auto backup = storage.read_backup();
    const auto primary_settings = primary.document ? cfclock::core::SettingsJson::decode(*primary.document) : cfclock::core::SettingsDecodeResult{};
    const auto backup_settings = backup.document ? cfclock::core::SettingsJson::decode(*backup.document) : cfclock::core::SettingsDecodeResult{};
    const bool passed = primary_settings.settings == second && backup_settings.settings == first;

    DeleteFileW(storage.primary_path().c_str());
    DeleteFileW(storage.backup_path().c_str());
    std::filesystem::path temporary_path = storage.primary_path().wstring() + L".tmp";
    DeleteFileW(temporary_path.c_str());
    RemoveDirectoryW(directory.c_str());
    return passed;
}

} // namespace

int main() {
    bool passed = true;
    cfclock::core::BrokerMessage broker_message;
    broker_message.command = cfclock::core::BrokerCommand::update_clock;
    broker_message.request_id = 42;
    broker_message.payload_utf8 = R"({"text":"10:50"})";
    const auto broker_frame = cfclock::core::BrokerProtocol::encode(broker_message);
    const auto broker_round_trip = cfclock::core::BrokerProtocol::decode(broker_frame);
    passed &= expect(broker_round_trip.succeeded && broker_round_trip.message == broker_message,
                     "broker messages must survive a framed round trip");
    auto corrupted_frame = broker_frame;
    corrupted_frame.back() ^= 0x01U;
    passed &= expect(!cfclock::core::BrokerProtocol::decode(corrupted_frame).succeeded,
                     "broker messages with corrupted payloads must be rejected");
    auto future_frame = broker_frame;
    future_frame[4] = 2;
    passed &= expect(!cfclock::core::BrokerProtocol::decode(future_frame).succeeded,
                     "future broker protocol versions must be rejected");

    cfclock::core::BrokerHealthModel health;
    health.record(cfclock::core::BrokerHealthEvent::start_requested, 0);
    health.record(cfclock::core::BrokerHealthEvent::heartbeat_ok, 10);
    passed &= expect(health.snapshot().state == cfclock::core::BrokerHealthState::healthy,
                     "a broker heartbeat must establish healthy state");
    health.record(cfclock::core::BrokerHealthEvent::heartbeat_missed, 1'000);
    health.record(cfclock::core::BrokerHealthEvent::heartbeat_missed, 2'000);
    passed &= expect(health.snapshot().state == cfclock::core::BrokerHealthState::degraded,
                     "two missed heartbeats must degrade broker health");
    health.record(cfclock::core::BrokerHealthEvent::heartbeat_missed, 3'000);
    passed &= expect(health.snapshot().state == cfclock::core::BrokerHealthState::backoff && !health.retry_due(3'999) && health.retry_due(4'000),
                     "three missed heartbeats must enter bounded retry backoff");
    const auto scaled_preview = cfclock::core::TaskbarPreviewLayout::calculate(144, 1.25, 1);
    passed &= expect(scaled_preview.target_dpi == 144, "preview must preserve a supported target DPI");
    passed &= expect(scaled_preview.physical_height_pixels == 72, "144-DPI preview must model a 72-pixel taskbar");
    passed &= expect(std::abs(scaled_preview.display_height_dips - 57.6) < 0.001,
                     "preview height must compensate for the host monitor rasterization scale");
    const auto multiline_preview = cfclock::core::TaskbarPreviewLayout::calculate(144, 1.25, 2);
    passed &= expect(multiline_preview.font_size_dips < scaled_preview.font_size_dips,
                     "multiline previews must use a smaller taskbar font");
    const auto clamped_preview = cfclock::core::TaskbarPreviewLayout::calculate(12, 0.0, 1);
    passed &= expect(clamped_preview.target_dpi == 96 && clamped_preview.display_height_dips == 96.0,
                     "invalid preview inputs must be clamped to safe bounds");
    passed &= expect(!cfclock::core::SupportPolicy::is_supported(17762), "build 17762 must be rejected");
    passed &= expect(cfclock::core::SupportPolicy::is_supported(17763), "build 17763 must be supported");
    passed &= expect(cfclock::core::FormatTemplate::validate(L"").size() == 1, "empty format must be rejected");
    passed &= expect(cfclock::core::FormatTemplate::validate(L"{time}").empty(), "non-empty format must pass the initial validator");

    const auto parsed_format = cfclock::core::FormatTemplate::parse(
        L"{date} | {weekday:long} {day:2} {month:long} | {hour24:2}:{minute:2}:{second:2}");
    passed &= expect(parsed_format.succeeded(), "the documented field grammar must parse");
    cfclock::core::FormatEvaluationContext format_context;
    format_context.year = 2026;
    format_context.month = 8;
    format_context.day = 4;
    format_context.weekday = 2;
    format_context.hour = 10;
    format_context.minute = 50;
    format_context.second = 6;
    format_context.locale = {L"es-AR", cfclock::core::DateOrder::day_month_year, L'/', L':', true};
    format_context.month_short = L"ago";
    format_context.month_long = L"agosto";
    format_context.weekday_short = L"mar";
    format_context.weekday_long = L"martes";
    format_context.timezone_name = L"ART";
    const auto evaluated_format = cfclock::core::FormatTemplate::evaluate(parsed_format.nodes, format_context);
    passed &= expect(evaluated_format.succeeded(), "a parsed format must evaluate");
    passed &= expect(evaluated_format.text == L"04/08/2026 | martes 04 agosto | 10:50:06",
                     "format evaluation must be deterministic and locale-aware");

    const auto escaped_braces = cfclock::core::FormatTemplate::parse(L"{{{year:4}}}");
    passed &= expect(escaped_braces.succeeded(), "escaped braces around a field must parse");
    passed &= expect(cfclock::core::FormatTemplate::evaluate(escaped_braces.nodes, format_context).text == L"{2026}",
                     "escaped braces must evaluate as literals");
    passed &= expect(!cfclock::core::FormatTemplate::parse(L"{unknown}").succeeded(), "unknown fields must be rejected");
    passed &= expect(!cfclock::core::FormatTemplate::parse(L"{month:4}").succeeded(), "invalid field presentations must be rejected");
    passed &= expect(!cfclock::core::FormatTemplate::parse(L"unmatched }").succeeded(), "unmatched closing braces must be rejected");

    std::uint32_t fuzz_state = 0xCFC10C4U;
    constexpr std::wstring_view fuzz_alphabet = L"{}:timehour24monthweekdaylongshort0123456789 |-_/";
    bool fuzz_properties_hold = true;
    for (int test_case = 0; test_case < 5'000; ++test_case) {
        fuzz_state = fuzz_state * 1'664'525U + 1'013'904'223U;
        const std::size_t length = fuzz_state % 128U;
        std::wstring candidate;
        candidate.reserve(length);
        for (std::size_t index = 0; index < length; ++index) {
            fuzz_state = fuzz_state * 1'664'525U + 1'013'904'223U;
            candidate.push_back(fuzz_alphabet[fuzz_state % fuzz_alphabet.size()]);
        }
        const auto fuzz_parse = cfclock::core::FormatTemplate::parse(candidate);
        if (fuzz_parse.succeeded()) {
            const auto fuzz_evaluation = cfclock::core::FormatTemplate::evaluate(fuzz_parse.nodes, format_context);
            if (fuzz_evaluation.text.size() > cfclock::core::FormatTemplate::maximum_output_length) {
                fuzz_properties_hold = false;
                break;
            }
        }
    }
    passed &= expect(fuzz_properties_hold, "deterministic mutation fuzz cases must preserve parser and output bounds");

    cfclock::core::AppSettings settings;
    settings.clock.format = L"{time} — martes";
    settings.clock.show_seconds = true;
    settings.clock.theme = cfclock::core::ThemePreference::dark;
    settings.interactions.trigger = cfclock::core::InteractionTrigger::middle_click;
    settings.interactions.action = cfclock::core::InteractionAction::launch_application;
    settings.interactions.target = L"notepad.exe";
    settings.interactions.arguments = L"notes.txt";
    const auto encoded = cfclock::core::SettingsJson::encode(settings);
    const auto round_trip = cfclock::core::SettingsJson::decode(encoded);
    passed &= expect(round_trip.succeeded(), "encoded settings must decode");
    passed &= expect(round_trip.settings == settings, "settings must survive a JSON round trip");

    const auto unknown = cfclock::core::SettingsJson::decode(
        LR"({"schemaVersion":1,"clock":{"format":"{time}","showSeconds":false,"theme":"system","future":{"enabled":true}},"futureRoot":[1,2,3]})");
    passed &= expect(unknown.succeeded(), "unknown properties must be ignored within a supported schema");

    const auto future = cfclock::core::SettingsJson::decode(
        LR"({"schemaVersion":3,"clock":{"format":"{time}"}})");
    passed &= expect(!future.succeeded(), "future settings schemas must be rejected");
    passed &= expect(!future.diagnostics.empty() && future.diagnostics.front().code == cfclock::core::SettingsDiagnosticCode::unsupported_schema,
                     "future schema rejection must be structured");

    const auto migrated = cfclock::core::SettingsJson::decode(
        LR"({"schemaVersion":0,"format":"{time} {date}","showSeconds":true,"theme":"light"})");
    passed &= expect(migrated.succeeded(), "schema 0 settings must migrate");
    passed &= expect(migrated.settings && migrated.settings->schema_version == cfclock::core::AppSettings::current_schema_version,
                     "migrated settings must use the current schema");
    passed &= expect(migrated.settings && migrated.settings->clock.theme == cfclock::core::ThemePreference::light,
                     "schema migration must preserve theme settings");
    passed &= expect(!migrated.diagnostics.empty() && migrated.diagnostics.front().code == cfclock::core::SettingsDiagnosticCode::migrated_schema,
                     "schema migration must emit a structured warning");

    const auto migrated_schema_one = cfclock::core::SettingsJson::decode(
        LR"({"schemaVersion":1,"clock":{"format":"{time}","showSeconds":false,"theme":"system"}})");
    passed &= expect(migrated_schema_one.succeeded(), "schema 1 settings must migrate with default interactions");
    passed &= expect(migrated_schema_one.settings &&
                         migrated_schema_one.settings->interactions.action == cfclock::core::InteractionAction::open_uri,
                     "schema 1 migration must create safe default interactions");

    const auto invalid_interaction = cfclock::core::SettingsJson::decode(
        LR"({"schemaVersion":2,"clock":{"format":"{time}"},"interactions":{"trigger":"singleClick","action":"openUri","target":"https://example.com","arguments":""}})");
    passed &= expect(!invalid_interaction.succeeded(), "unsupported interaction triggers must be rejected");

    const auto duplicate = cfclock::core::SettingsJson::decode(
        LR"({"schemaVersion":1,"schemaVersion":1,"clock":{"format":"{time}"}})");
    passed &= expect(!duplicate.succeeded(), "duplicate known properties must be rejected");

    const auto missing = cfclock::core::SettingsJson::decode(LR"({"schemaVersion":1,"clock":{}})");
    passed &= expect(!missing.succeeded(), "missing clock format must be rejected");

    const auto malformed = cfclock::core::SettingsJson::decode(LR"({"schemaVersion":1,"clock":{"format":"bad\q"}})");
    passed &= expect(!malformed.succeeded(), "invalid JSON escapes must be rejected");

    const std::wstring oversized(cfclock::core::SettingsJson::maximum_document_length + 1, L' ');
    const auto too_large = cfclock::core::SettingsJson::decode(oversized);
    passed &= expect(!too_large.succeeded(), "oversized settings documents must be rejected");

    MemorySettingsStorage storage;
    cfclock::core::SettingsRepository repository(storage);
    passed &= expect(repository.save(settings).empty(), "valid settings must save atomically");
    const auto loaded_primary = repository.load();
    passed &= expect(loaded_primary.source == cfclock::core::SettingsSource::primary, "saved settings must load from primary storage");
    passed &= expect(loaded_primary.settings == settings, "loaded primary settings must match the saved settings");

    storage.backup = storage.primary;
    storage.primary = L"not json";
    const auto recovered = repository.load();
    passed &= expect(recovered.source == cfclock::core::SettingsSource::backup, "invalid primary settings must recover from backup");
    passed &= expect(recovered.settings == settings, "backup recovery must preserve settings");
    bool reported_recovery = false;
    for (const auto& diagnostic : recovered.diagnostics) {
        if (diagnostic.code == cfclock::core::SettingsDiagnosticCode::recovered_from_backup) reported_recovery = true;
    }
    passed &= expect(reported_recovery, "backup recovery must produce a structured warning");

    storage.fail_write = true;
    passed &= expect(!repository.save(settings).empty(), "storage write failures must be reported");
    passed &= expect(test_atomic_file_storage(), "Windows settings writes must atomically replace the primary and retain a backup");

    if (passed) {
        std::cout << "All CFClock.Core tests passed.\n";
        return EXIT_SUCCESS;
    }
    return EXIT_FAILURE;
}
