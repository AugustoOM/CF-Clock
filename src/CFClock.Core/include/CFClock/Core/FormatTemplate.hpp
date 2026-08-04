// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CFClock/Core/DeterministicContext.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace cfclock::core {

enum class FormatDiagnosticSeverity {
    warning,
    error,
};

enum class FormatDiagnosticCode {
    empty_template,
    template_too_long,
    unmatched_opening_brace,
    unmatched_closing_brace,
    empty_field,
    unknown_field,
    invalid_presentation,
    too_many_nodes,
    output_too_long,
};

struct FormatDiagnostic final {
    FormatDiagnosticSeverity severity;
    FormatDiagnosticCode code;
    std::size_t position;
    std::size_t length;
    std::wstring message;
};

enum class FormatField {
    time,
    date,
    hour,
    hour24,
    hour12,
    minute,
    second,
    day,
    month,
    year,
    weekday,
    ampm,
    timezone,
};

enum class FormatPresentation {
    automatic,
    two_digit,
    four_digit,
    short_name,
    long_name,
};

enum class FormatNodeKind {
    literal,
    field,
};

struct FormatNode final {
    FormatNodeKind kind{FormatNodeKind::literal};
    std::size_t position{0};
    std::wstring literal;
    FormatField field{FormatField::time};
    FormatPresentation presentation{FormatPresentation::automatic};
};

struct FormatParseResult final {
    std::vector<FormatNode> nodes;
    std::vector<FormatDiagnostic> diagnostics;

    [[nodiscard]] bool succeeded() const noexcept { return diagnostics.empty(); }
};

struct FormatEvaluationContext final {
    int year{1970};
    int month{1};
    int day{1};
    int weekday{4}; // ISO: Monday=1, Sunday=7.
    int hour{0};
    int minute{0};
    int second{0};
    bool show_seconds{false};
    LocaleSnapshot locale{};
    std::wstring month_short;
    std::wstring month_long;
    std::wstring weekday_short;
    std::wstring weekday_long;
    std::wstring am_designator{L"AM"};
    std::wstring pm_designator{L"PM"};
    std::wstring timezone_name;
};

struct FormatEvaluationResult final {
    std::wstring text;
    std::vector<FormatDiagnostic> diagnostics;

    [[nodiscard]] bool succeeded() const noexcept { return diagnostics.empty(); }
};

class FormatTemplate final {
public:
    static constexpr std::size_t maximum_template_length = 4096;
    static constexpr std::size_t maximum_node_count = 512;
    static constexpr std::size_t maximum_output_length = 16'384;

    [[nodiscard]] static FormatParseResult parse(std::wstring_view value);
    [[nodiscard]] static std::vector<FormatDiagnostic> validate(std::wstring_view value);
    [[nodiscard]] static FormatEvaluationResult evaluate(
        const std::vector<FormatNode>& nodes,
        const FormatEvaluationContext& context);
};

} // namespace cfclock::core
