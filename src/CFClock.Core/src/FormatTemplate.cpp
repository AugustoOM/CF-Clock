// SPDX-License-Identifier: GPL-3.0-only
#include "CFClock/Core/FormatTemplate.hpp"

#include <optional>

namespace cfclock::core {
namespace {

struct FieldDefinition final {
    FormatField field;
    FormatPresentation presentation;
};

std::optional<FieldDefinition> field_definition(
    const std::wstring_view name,
    const std::wstring_view presentation) {
    FormatField field{};
    if (name == L"time") field = FormatField::time;
    else if (name == L"date") field = FormatField::date;
    else if (name == L"hour") field = FormatField::hour;
    else if (name == L"hour24") field = FormatField::hour24;
    else if (name == L"hour12") field = FormatField::hour12;
    else if (name == L"minute") field = FormatField::minute;
    else if (name == L"second") field = FormatField::second;
    else if (name == L"day") field = FormatField::day;
    else if (name == L"month") field = FormatField::month;
    else if (name == L"year") field = FormatField::year;
    else if (name == L"weekday") field = FormatField::weekday;
    else if (name == L"ampm") field = FormatField::ampm;
    else if (name == L"timezone") field = FormatField::timezone;
    else return std::nullopt;

    FormatPresentation style = FormatPresentation::automatic;
    if (!presentation.empty()) {
        if (presentation == L"2") style = FormatPresentation::two_digit;
        else if (presentation == L"4") style = FormatPresentation::four_digit;
        else if (presentation == L"short") style = FormatPresentation::short_name;
        else if (presentation == L"long") style = FormatPresentation::long_name;
        else return std::nullopt;
    }

    const bool valid = [&] {
        switch (field) {
        case FormatField::hour:
        case FormatField::hour24:
        case FormatField::hour12:
        case FormatField::minute:
        case FormatField::second:
        case FormatField::day:
            return style == FormatPresentation::automatic || style == FormatPresentation::two_digit;
        case FormatField::month:
            return style == FormatPresentation::automatic || style == FormatPresentation::two_digit ||
                style == FormatPresentation::short_name || style == FormatPresentation::long_name;
        case FormatField::year:
            return style == FormatPresentation::automatic || style == FormatPresentation::two_digit || style == FormatPresentation::four_digit;
        case FormatField::weekday:
            return style == FormatPresentation::automatic || style == FormatPresentation::short_name || style == FormatPresentation::long_name;
        case FormatField::time:
        case FormatField::date:
        case FormatField::ampm:
        case FormatField::timezone:
            return style == FormatPresentation::automatic;
        }
        return false;
    }();
    if (!valid) return std::nullopt;
    return FieldDefinition{field, style};
}

void add_diagnostic(
    FormatParseResult& result,
    const FormatDiagnosticCode code,
    const std::size_t position,
    const std::size_t length,
    std::wstring message) {
    result.diagnostics.push_back({FormatDiagnosticSeverity::error, code, position, length, std::move(message)});
}

void flush_literal(FormatParseResult& result, std::wstring& literal, const std::size_t position) {
    if (literal.empty()) return;
    result.nodes.push_back({FormatNodeKind::literal, position, std::move(literal), FormatField::time, FormatPresentation::automatic});
    literal.clear();
}

std::wstring number(const int value, const bool two_digits) {
    auto text = std::to_wstring(value);
    if (two_digits && text.size() < 2) text.insert(text.begin(), L'0');
    return text;
}

std::wstring date_text(const FormatEvaluationContext& context) {
    const auto month = number(context.month, true);
    const auto day = number(context.day, true);
    const auto year = number(context.year, false);
    const wchar_t separator = context.locale.date_separator;
    switch (context.locale.short_date_order) {
    case DateOrder::month_day_year: return month + separator + day + separator + year;
    case DateOrder::day_month_year: return day + separator + month + separator + year;
    case DateOrder::year_month_day: return year + separator + month + separator + day;
    }
    return year + separator + month + separator + day;
}

std::wstring time_text(const FormatEvaluationContext& context) {
    const int display_hour = context.locale.uses_24_hour_clock ? context.hour : (context.hour % 12 == 0 ? 12 : context.hour % 12);
    std::wstring value = number(display_hour, true);
    value.push_back(context.locale.time_separator);
    value.append(number(context.minute, true));
    if (context.show_seconds) {
        value.push_back(context.locale.time_separator);
        value.append(number(context.second, true));
    }
    if (!context.locale.uses_24_hour_clock) {
        value.push_back(L' ');
        value.append(context.hour < 12 ? context.am_designator : context.pm_designator);
    }
    return value;
}

std::wstring evaluate_field(const FormatNode& node, const FormatEvaluationContext& context) {
    const bool two_digits = node.presentation == FormatPresentation::two_digit;
    switch (node.field) {
    case FormatField::time: return time_text(context);
    case FormatField::date: return date_text(context);
    case FormatField::hour: {
        const int value = context.locale.uses_24_hour_clock ? context.hour : (context.hour % 12 == 0 ? 12 : context.hour % 12);
        return number(value, two_digits);
    }
    case FormatField::hour24: return number(context.hour, two_digits);
    case FormatField::hour12: return number(context.hour % 12 == 0 ? 12 : context.hour % 12, two_digits);
    case FormatField::minute: return number(context.minute, two_digits);
    case FormatField::second: return number(context.second, two_digits);
    case FormatField::day: return number(context.day, two_digits);
    case FormatField::month:
        if (node.presentation == FormatPresentation::short_name) return context.month_short;
        if (node.presentation == FormatPresentation::long_name) return context.month_long;
        return number(context.month, two_digits);
    case FormatField::year:
        if (node.presentation == FormatPresentation::two_digit) return number(context.year % 100, true);
        return number(context.year, false);
    case FormatField::weekday:
        return node.presentation == FormatPresentation::long_name ? context.weekday_long : context.weekday_short;
    case FormatField::ampm: return context.hour < 12 ? context.am_designator : context.pm_designator;
    case FormatField::timezone: return context.timezone_name;
    }
    return {};
}

} // namespace

FormatParseResult FormatTemplate::parse(const std::wstring_view value) {
    FormatParseResult result;
    if (value.empty()) {
        add_diagnostic(result, FormatDiagnosticCode::empty_template, 0, 0, L"A clock format cannot be empty.");
        return result;
    }
    if (value.size() > maximum_template_length) {
        add_diagnostic(result, FormatDiagnosticCode::template_too_long, maximum_template_length, value.size() - maximum_template_length,
                       L"The clock format exceeds the 4096-character safety limit.");
        return result;
    }

    std::wstring literal;
    std::size_t literal_position = 0;
    for (std::size_t position = 0; position < value.size();) {
        const wchar_t character = value[position];
        if (character == L'{' && position + 1 < value.size() && value[position + 1] == L'{') {
            if (literal.empty()) literal_position = position;
            literal.push_back(L'{');
            position += 2;
            continue;
        }
        if (character == L'}' && position + 1 < value.size() && value[position + 1] == L'}') {
            if (literal.empty()) literal_position = position;
            literal.push_back(L'}');
            position += 2;
            continue;
        }
        if (character == L'}') {
            add_diagnostic(result, FormatDiagnosticCode::unmatched_closing_brace, position, 1, L"Escape a literal closing brace as '}}'.");
            return result;
        }
        if (character != L'{') {
            if (literal.empty()) literal_position = position;
            literal.push_back(character);
            ++position;
            continue;
        }

        flush_literal(result, literal, literal_position);
        const auto closing = value.find(L'}', position + 1);
        if (closing == std::wstring_view::npos) {
            add_diagnostic(result, FormatDiagnosticCode::unmatched_opening_brace, position, value.size() - position,
                           L"The field is missing a closing brace.");
            return result;
        }
        const auto token = value.substr(position + 1, closing - position - 1);
        if (token.empty()) {
            add_diagnostic(result, FormatDiagnosticCode::empty_field, position, 2, L"A field name is required between the braces.");
            return result;
        }
        const auto colon = token.find(L':');
        const auto name = token.substr(0, colon);
        const auto presentation = colon == std::wstring_view::npos ? std::wstring_view{} : token.substr(colon + 1);
        const auto definition = field_definition(name, presentation);
        if (!definition) {
            const auto code = name == L"time" || name == L"date" || name == L"hour" || name == L"hour24" || name == L"hour12" ||
                name == L"minute" || name == L"second" || name == L"day" || name == L"month" || name == L"year" ||
                name == L"weekday" || name == L"ampm" || name == L"timezone"
                ? FormatDiagnosticCode::invalid_presentation : FormatDiagnosticCode::unknown_field;
            add_diagnostic(result, code, position, closing - position + 1,
                           code == FormatDiagnosticCode::unknown_field ? L"The format field is not recognized." : L"The field presentation is not supported.");
            return result;
        }
        result.nodes.push_back({FormatNodeKind::field, position, {}, definition->field, definition->presentation});
        if (result.nodes.size() > maximum_node_count) {
            add_diagnostic(result, FormatDiagnosticCode::too_many_nodes, position, closing - position + 1,
                           L"The format contains more than 512 nodes.");
            return result;
        }
        position = closing + 1;
    }
    flush_literal(result, literal, literal_position);
    return result;
}

std::vector<FormatDiagnostic> FormatTemplate::validate(const std::wstring_view value) {
    return parse(value).diagnostics;
}

FormatEvaluationResult FormatTemplate::evaluate(
    const std::vector<FormatNode>& nodes,
    const FormatEvaluationContext& context) {
    FormatEvaluationResult result;
    for (const auto& node : nodes) {
        if (node.kind == FormatNodeKind::literal) result.text.append(node.literal);
        else result.text.append(evaluate_field(node, context));
        if (result.text.size() > maximum_output_length) {
            result.text.resize(maximum_output_length);
            result.diagnostics.push_back({
                FormatDiagnosticSeverity::error,
                FormatDiagnosticCode::output_too_long,
                node.position,
                0,
                L"The formatted clock output exceeds the 16384-character safety limit.",
            });
            break;
        }
    }
    return result;
}

} // namespace cfclock::core
