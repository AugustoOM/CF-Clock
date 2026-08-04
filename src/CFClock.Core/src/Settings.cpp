// SPDX-License-Identifier: GPL-3.0-only
#include "CFClock/Core/Settings.hpp"

#include <limits>

namespace cfclock::core {
namespace {

constexpr std::size_t maximum_nesting_depth = 32;

void append_escaped(std::wstring& output, const std::wstring_view value) {
    constexpr wchar_t hex[] = L"0123456789abcdef";
    output.push_back(L'"');
    for (const wchar_t character : value) {
        switch (character) {
        case L'"': output.append(L"\\\""); break;
        case L'\\': output.append(L"\\\\"); break;
        case L'\b': output.append(L"\\b"); break;
        case L'\f': output.append(L"\\f"); break;
        case L'\n': output.append(L"\\n"); break;
        case L'\r': output.append(L"\\r"); break;
        case L'\t': output.append(L"\\t"); break;
        default:
            if (character < 0x20) {
                const auto code = static_cast<unsigned int>(character);
                output.append(L"\\u");
                output.push_back(hex[(code >> 12U) & 0xFU]);
                output.push_back(hex[(code >> 8U) & 0xFU]);
                output.push_back(hex[(code >> 4U) & 0xFU]);
                output.push_back(hex[code & 0xFU]);
            } else {
                output.push_back(character);
            }
        }
    }
    output.push_back(L'"');
}

std::wstring_view theme_name(const ThemePreference theme) {
    switch (theme) {
    case ThemePreference::system: return L"system";
    case ThemePreference::light: return L"light";
    case ThemePreference::dark: return L"dark";
    }
    return L"system";
}

std::wstring_view trigger_name(const InteractionTrigger trigger) {
    return trigger == InteractionTrigger::middle_click ? L"middleClick" : L"doubleClick";
}

std::wstring_view action_name(const InteractionAction action) {
    return action == InteractionAction::launch_application ? L"launchApplication" : L"openUri";
}

class JsonReader final {
public:
    explicit JsonReader(const std::wstring_view input) : input_(input) {}

    [[nodiscard]] SettingsDecodeResult read_settings() {
        AppSettings settings;
        bool has_schema = false;
        bool has_clock = false;
        bool has_interactions = false;
        std::uint32_t source_schema = AppSettings::current_schema_version;
        std::optional<std::wstring> legacy_format;
        std::optional<bool> legacy_show_seconds;
        std::optional<ThemePreference> legacy_theme;

        skip_space();
        if (!consume(L'{')) {
            return failure(SettingsDiagnosticCode::invalid_json, L"$", L"The settings document must be a JSON object.");
        }

        skip_space();
        if (!consume(L'}')) {
            while (true) {
                const auto key_position = position_;
                const auto key = read_string();
                if (!key) {
                    return failure(SettingsDiagnosticCode::invalid_json, L"$", L"Expected a quoted property name.");
                }
                skip_space();
                if (!consume(L':')) {
                    return failure(SettingsDiagnosticCode::invalid_json, L"$", L"Expected ':' after the property name.");
                }
                skip_space();

                if (*key == L"schemaVersion") {
                    if (has_schema) {
                        return failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.schemaVersion", L"The property appears more than once.");
                    }
                    has_schema = true;
                    const auto version = read_unsigned();
                    if (!version) {
                        return failure(SettingsDiagnosticCode::invalid_type, L"$.schemaVersion", L"schemaVersion must be an unsigned integer.");
                    }
                    if (*version > AppSettings::current_schema_version) {
                        return failure(SettingsDiagnosticCode::unsupported_schema, L"$.schemaVersion", L"This settings schema version is not supported.");
                    }
                    source_schema = *version;
                    settings.schema_version = AppSettings::current_schema_version;
                } else if (*key == L"clock") {
                    if (has_clock) {
                        return failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.clock", L"The property appears more than once.");
                    }
                    has_clock = true;
                    if (!read_clock(settings.clock)) {
                        return result_;
                    }
                } else if (*key == L"interactions") {
                    if (has_interactions) {
                        return failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.interactions", L"The property appears more than once.");
                    }
                    has_interactions = true;
                    if (!read_interactions(settings.interactions)) return result_;
                } else if (*key == L"format") {
                    if (legacy_format) {
                        return failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.format", L"The property appears more than once.");
                    }
                    legacy_format = read_string();
                    if (!legacy_format) return failure(SettingsDiagnosticCode::invalid_type, L"$.format", L"format must be a string.");
                } else if (*key == L"showSeconds") {
                    if (legacy_show_seconds) {
                        return failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.showSeconds", L"The property appears more than once.");
                    }
                    legacy_show_seconds = read_boolean();
                    if (!legacy_show_seconds) return failure(SettingsDiagnosticCode::invalid_type, L"$.showSeconds", L"showSeconds must be a Boolean.");
                } else if (*key == L"theme") {
                    if (legacy_theme) {
                        return failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.theme", L"The property appears more than once.");
                    }
                    const auto value = read_string();
                    if (!value) return failure(SettingsDiagnosticCode::invalid_type, L"$.theme", L"theme must be a string.");
                    if (*value == L"system") legacy_theme = ThemePreference::system;
                    else if (*value == L"light") legacy_theme = ThemePreference::light;
                    else if (*value == L"dark") legacy_theme = ThemePreference::dark;
                    else return failure(SettingsDiagnosticCode::invalid_value, L"$.theme", L"theme must be system, light, or dark.");
                } else if (!skip_value(0)) {
                    return failure(SettingsDiagnosticCode::invalid_json, L"$", L"The unknown property contains invalid JSON.");
                }

                skip_space();
                if (consume(L'}')) {
                    break;
                }
                if (!consume(L',')) {
                    return failure(SettingsDiagnosticCode::invalid_json, L"$", L"Expected ',' or '}' after a property value.");
                }
                skip_space();
            }
        }

        skip_space();
        if (position_ != input_.size()) {
            return failure(SettingsDiagnosticCode::invalid_json, L"$", L"Unexpected content follows the root object.");
        }
        if (!has_schema) {
            return failure_at(SettingsDiagnosticCode::missing_property, 0, L"$.schemaVersion", L"A schemaVersion property is required.");
        }
        if (source_schema == 0) {
            if (!legacy_format || legacy_format->empty() || legacy_format->size() > 4096) {
                return failure_at(SettingsDiagnosticCode::missing_property, 0, L"$.format", L"Schema 0 requires a valid format property.");
            }
            settings.clock.format = std::move(*legacy_format);
            settings.clock.show_seconds = legacy_show_seconds.value_or(false);
            settings.clock.theme = legacy_theme.value_or(ThemePreference::system);
            result_.diagnostics.push_back({
                SettingsDiagnosticSeverity::warning,
                SettingsDiagnosticCode::migrated_schema,
                0,
                L"$.schemaVersion",
                L"Settings schema 0 was migrated to schema 2.",
            });
        } else if (!has_clock) {
            return failure_at(SettingsDiagnosticCode::missing_property, 0, L"$.clock", L"A clock object is required.");
        }
        if (source_schema == 1) {
            result_.diagnostics.push_back({
                SettingsDiagnosticSeverity::warning,
                SettingsDiagnosticCode::migrated_schema,
                0,
                L"$.schemaVersion",
                L"Settings schema 1 was migrated to schema 2.",
            });
        } else if (source_schema >= 2 && !has_interactions) {
            return failure_at(SettingsDiagnosticCode::missing_property, 0, L"$.interactions", L"An interactions object is required.");
        }

        result_.settings = std::move(settings);
        return result_;
    }

private:
    [[nodiscard]] bool read_interactions(InteractionSettings& interactions) {
        if (!consume(L'{')) {
            set_failure(SettingsDiagnosticCode::invalid_type, L"$.interactions", L"interactions must be an object.");
            return false;
        }
        bool has_trigger = false;
        bool has_action = false;
        bool has_target = false;
        bool has_arguments = false;
        skip_space();
        while (!consume(L'}')) {
            const auto key_position = position_;
            const auto key = read_string();
            if (!key) {
                set_failure(SettingsDiagnosticCode::invalid_json, L"$.interactions", L"Expected a quoted interaction property name.");
                return false;
            }
            skip_space();
            if (!consume(L':')) {
                set_failure(SettingsDiagnosticCode::invalid_json, L"$.interactions", L"Expected ':' after the interaction property name.");
                return false;
            }
            skip_space();

            if (*key == L"trigger") {
                if (has_trigger) { set_failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.interactions.trigger", L"The property appears more than once."); return false; }
                has_trigger = true;
                const auto value = read_string();
                if (!value) { set_failure(SettingsDiagnosticCode::invalid_type, L"$.interactions.trigger", L"trigger must be a string."); return false; }
                if (*value == L"doubleClick") interactions.trigger = InteractionTrigger::double_click;
                else if (*value == L"middleClick") interactions.trigger = InteractionTrigger::middle_click;
                else { set_failure(SettingsDiagnosticCode::invalid_value, L"$.interactions.trigger", L"trigger must be doubleClick or middleClick."); return false; }
            } else if (*key == L"action") {
                if (has_action) { set_failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.interactions.action", L"The property appears more than once."); return false; }
                has_action = true;
                const auto value = read_string();
                if (!value) { set_failure(SettingsDiagnosticCode::invalid_type, L"$.interactions.action", L"action must be a string."); return false; }
                if (*value == L"openUri") interactions.action = InteractionAction::open_uri;
                else if (*value == L"launchApplication") interactions.action = InteractionAction::launch_application;
                else { set_failure(SettingsDiagnosticCode::invalid_value, L"$.interactions.action", L"action must be openUri or launchApplication."); return false; }
            } else if (*key == L"target" || *key == L"arguments") {
                bool& seen = *key == L"target" ? has_target : has_arguments;
                if (seen) { set_failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.interactions." + *key, L"The property appears more than once."); return false; }
                seen = true;
                const auto value = read_string();
                if (!value) { set_failure(SettingsDiagnosticCode::invalid_type, L"$.interactions." + *key, *key + L" must be a string."); return false; }
                if (value->size() > 2048 || (*key == L"target" && value->empty())) {
                    set_failure(SettingsDiagnosticCode::invalid_value, L"$.interactions." + *key, *key + L" has an invalid length.");
                    return false;
                }
                if (*key == L"target") interactions.target = *value;
                else interactions.arguments = *value;
            } else if (!skip_value(0)) {
                set_failure(SettingsDiagnosticCode::invalid_json, L"$.interactions", L"The unknown property contains invalid JSON.");
                return false;
            }
            skip_space();
            if (consume(L'}')) break;
            if (!consume(L',')) { set_failure(SettingsDiagnosticCode::invalid_json, L"$.interactions", L"Expected ',' or '}' after an interaction property."); return false; }
            skip_space();
        }
        if (!has_trigger || !has_action || !has_target || !has_arguments) {
            set_failure_at(SettingsDiagnosticCode::missing_property, 0, L"$.interactions", L"trigger, action, target, and arguments are required.");
            return false;
        }
        return true;
    }

    [[nodiscard]] bool read_clock(ClockSettings& clock) {
        if (!consume(L'{')) {
            set_failure(SettingsDiagnosticCode::invalid_type, L"$.clock", L"clock must be an object.");
            return false;
        }

        bool has_format = false;
        bool has_seconds = false;
        bool has_theme = false;
        skip_space();
        if (consume(L'}')) {
            set_failure(SettingsDiagnosticCode::missing_property, L"$.clock.format", L"A clock format is required.");
            return false;
        }

        while (true) {
            const auto key_position = position_;
            const auto key = read_string();
            if (!key) {
                set_failure(SettingsDiagnosticCode::invalid_json, L"$.clock", L"Expected a quoted clock property name.");
                return false;
            }
            skip_space();
            if (!consume(L':')) {
                set_failure(SettingsDiagnosticCode::invalid_json, L"$.clock", L"Expected ':' after the clock property name.");
                return false;
            }
            skip_space();

            if (*key == L"format") {
                if (has_format) {
                    set_failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.clock.format", L"The property appears more than once.");
                    return false;
                }
                has_format = true;
                const auto value = read_string();
                if (!value) {
                    set_failure(SettingsDiagnosticCode::invalid_type, L"$.clock.format", L"format must be a string.");
                    return false;
                }
                if (value->empty() || value->size() > 4096) {
                    set_failure(SettingsDiagnosticCode::invalid_value, L"$.clock.format", L"format must contain between 1 and 4096 characters.");
                    return false;
                }
                clock.format = *value;
            } else if (*key == L"showSeconds") {
                if (has_seconds) {
                    set_failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.clock.showSeconds", L"The property appears more than once.");
                    return false;
                }
                has_seconds = true;
                const auto value = read_boolean();
                if (!value) {
                    set_failure(SettingsDiagnosticCode::invalid_type, L"$.clock.showSeconds", L"showSeconds must be a Boolean.");
                    return false;
                }
                clock.show_seconds = *value;
            } else if (*key == L"theme") {
                if (has_theme) {
                    set_failure_at(SettingsDiagnosticCode::duplicate_property, key_position, L"$.clock.theme", L"The property appears more than once.");
                    return false;
                }
                has_theme = true;
                const auto value = read_string();
                if (!value) {
                    set_failure(SettingsDiagnosticCode::invalid_type, L"$.clock.theme", L"theme must be a string.");
                    return false;
                }
                if (*value == L"system") clock.theme = ThemePreference::system;
                else if (*value == L"light") clock.theme = ThemePreference::light;
                else if (*value == L"dark") clock.theme = ThemePreference::dark;
                else {
                    set_failure(SettingsDiagnosticCode::invalid_value, L"$.clock.theme", L"theme must be system, light, or dark.");
                    return false;
                }
            } else if (!skip_value(0)) {
                set_failure(SettingsDiagnosticCode::invalid_json, L"$.clock", L"The unknown property contains invalid JSON.");
                return false;
            }

            skip_space();
            if (consume(L'}')) break;
            if (!consume(L',')) {
                set_failure(SettingsDiagnosticCode::invalid_json, L"$.clock", L"Expected ',' or '}' after a clock property.");
                return false;
            }
            skip_space();
        }

        if (!has_format) {
            set_failure_at(SettingsDiagnosticCode::missing_property, 0, L"$.clock.format", L"A clock format is required.");
            return false;
        }
        return true;
    }

    [[nodiscard]] std::optional<std::wstring> read_string() {
        if (!consume(L'"')) return std::nullopt;
        std::wstring value;
        while (position_ < input_.size()) {
            const wchar_t character = input_[position_++];
            if (character == L'"') return value;
            if (character < 0x20) return std::nullopt;
            if (character != L'\\') {
                value.push_back(character);
                continue;
            }
            if (position_ >= input_.size()) return std::nullopt;
            const wchar_t escape = input_[position_++];
            switch (escape) {
            case L'"': value.push_back(L'"'); break;
            case L'\\': value.push_back(L'\\'); break;
            case L'/': value.push_back(L'/'); break;
            case L'b': value.push_back(L'\b'); break;
            case L'f': value.push_back(L'\f'); break;
            case L'n': value.push_back(L'\n'); break;
            case L'r': value.push_back(L'\r'); break;
            case L't': value.push_back(L'\t'); break;
            case L'u': {
                const auto code = read_hex_quad();
                if (!code) return std::nullopt;
                value.push_back(static_cast<wchar_t>(*code));
                break;
            }
            default: return std::nullopt;
            }
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<unsigned int> read_hex_quad() {
        if (input_.size() - position_ < 4) return std::nullopt;
        unsigned int value = 0;
        for (int index = 0; index < 4; ++index) {
            const wchar_t character = input_[position_++];
            value <<= 4U;
            if (character >= L'0' && character <= L'9') value += static_cast<unsigned int>(character - L'0');
            else if (character >= L'a' && character <= L'f') value += static_cast<unsigned int>(character - L'a' + 10);
            else if (character >= L'A' && character <= L'F') value += static_cast<unsigned int>(character - L'A' + 10);
            else return std::nullopt;
        }
        return value;
    }

    [[nodiscard]] std::optional<std::uint32_t> read_unsigned() {
        if (position_ >= input_.size() || input_[position_] < L'0' || input_[position_] > L'9') return std::nullopt;
        std::uint64_t value = 0;
        while (position_ < input_.size() && input_[position_] >= L'0' && input_[position_] <= L'9') {
            value = value * 10U + static_cast<unsigned int>(input_[position_] - L'0');
            ++position_;
            if (value > std::numeric_limits<std::uint32_t>::max()) return std::nullopt;
        }
        return static_cast<std::uint32_t>(value);
    }

    [[nodiscard]] std::optional<bool> read_boolean() {
        if (consume_literal(L"true")) return true;
        if (consume_literal(L"false")) return false;
        return std::nullopt;
    }

    [[nodiscard]] bool skip_value(const std::size_t depth) {
        if (depth > maximum_nesting_depth || position_ >= input_.size()) return false;
        if (input_[position_] == L'"') return read_string().has_value();
        if (consume_literal(L"true") || consume_literal(L"false") || consume_literal(L"null")) return true;
        if (input_[position_] == L'-' || (input_[position_] >= L'0' && input_[position_] <= L'9')) return skip_number();
        const wchar_t opening = input_[position_];
        if (opening != L'{' && opening != L'[') return false;
        ++position_;
        const wchar_t closing = opening == L'{' ? L'}' : L']';
        skip_space();
        if (consume(closing)) return true;
        while (true) {
            if (opening == L'{') {
                if (!read_string()) return false;
                skip_space();
                if (!consume(L':')) return false;
                skip_space();
            }
            if (!skip_value(depth + 1)) return false;
            skip_space();
            if (consume(closing)) return true;
            if (!consume(L',')) return false;
            skip_space();
        }
    }

    [[nodiscard]] bool skip_number() {
        const auto start = position_;
        if (consume(L'-') && position_ >= input_.size()) return false;
        if (consume(L'0')) {
        } else {
            if (position_ >= input_.size() || input_[position_] < L'1' || input_[position_] > L'9') return false;
            while (position_ < input_.size() && input_[position_] >= L'0' && input_[position_] <= L'9') ++position_;
        }
        if (consume(L'.')) {
            if (position_ >= input_.size() || input_[position_] < L'0' || input_[position_] > L'9') return false;
            while (position_ < input_.size() && input_[position_] >= L'0' && input_[position_] <= L'9') ++position_;
        }
        if (position_ < input_.size() && (input_[position_] == L'e' || input_[position_] == L'E')) {
            ++position_;
            if (position_ < input_.size() && (input_[position_] == L'+' || input_[position_] == L'-')) ++position_;
            if (position_ >= input_.size() || input_[position_] < L'0' || input_[position_] > L'9') return false;
            while (position_ < input_.size() && input_[position_] >= L'0' && input_[position_] <= L'9') ++position_;
        }
        return position_ > start;
    }

    void skip_space() {
        while (position_ < input_.size()) {
            const wchar_t character = input_[position_];
            if (character != L' ' && character != L'\t' && character != L'\r' && character != L'\n') break;
            ++position_;
        }
    }

    [[nodiscard]] bool consume(const wchar_t expected) {
        if (position_ >= input_.size() || input_[position_] != expected) return false;
        ++position_;
        return true;
    }

    [[nodiscard]] bool consume_literal(const std::wstring_view literal) {
        if (input_.substr(position_, literal.size()) != literal) return false;
        position_ += literal.size();
        return true;
    }

    void set_failure(const SettingsDiagnosticCode code, std::wstring path, std::wstring message) {
        set_failure_at(code, position_, std::move(path), std::move(message));
    }

    void set_failure_at(const SettingsDiagnosticCode code, const std::size_t position, std::wstring path, std::wstring message) {
        result_.settings.reset();
        result_.diagnostics.push_back({SettingsDiagnosticSeverity::error, code, position, std::move(path), std::move(message)});
    }

    [[nodiscard]] SettingsDecodeResult failure(const SettingsDiagnosticCode code, std::wstring path, std::wstring message) {
        set_failure(code, std::move(path), std::move(message));
        return result_;
    }

    [[nodiscard]] SettingsDecodeResult failure_at(const SettingsDiagnosticCode code, const std::size_t position, std::wstring path, std::wstring message) {
        set_failure_at(code, position, std::move(path), std::move(message));
        return result_;
    }

    std::wstring_view input_;
    std::size_t position_{0};
    SettingsDecodeResult result_{};
};

} // namespace

std::wstring SettingsJson::encode(const AppSettings& settings) {
    std::wstring output;
    output.reserve(settings.clock.format.size() + settings.interactions.target.size() + settings.interactions.arguments.size() + 256);
    output.append(L"{\n  \"schemaVersion\": ");
    output.append(std::to_wstring(settings.schema_version));
    output.append(L",\n  \"clock\": {\n    \"format\": ");
    append_escaped(output, settings.clock.format);
    output.append(L",\n    \"showSeconds\": ");
    output.append(settings.clock.show_seconds ? L"true" : L"false");
    output.append(L",\n    \"theme\": ");
    append_escaped(output, theme_name(settings.clock.theme));
    output.append(L"\n  },\n  \"interactions\": {\n    \"trigger\": ");
    append_escaped(output, trigger_name(settings.interactions.trigger));
    output.append(L",\n    \"action\": ");
    append_escaped(output, action_name(settings.interactions.action));
    output.append(L",\n    \"target\": ");
    append_escaped(output, settings.interactions.target);
    output.append(L",\n    \"arguments\": ");
    append_escaped(output, settings.interactions.arguments);
    output.append(L"\n  }\n}\n");
    return output;
}

SettingsDecodeResult SettingsJson::decode(const std::wstring_view document) {
    if (document.size() > maximum_document_length) {
        SettingsDecodeResult result;
        result.diagnostics.push_back({
            SettingsDiagnosticSeverity::error,
            SettingsDiagnosticCode::invalid_value,
            maximum_document_length,
            L"$",
            L"The settings document exceeds the 65536-character safety limit.",
        });
        return result;
    }
    return JsonReader(document).read_settings();
}

} // namespace cfclock::core
