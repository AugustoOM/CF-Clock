// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <cstdint>

namespace cfclock::core {

struct TaskbarPreviewMetrics {
    std::uint32_t target_dpi{};
    double target_scale{};
    int physical_height_pixels{};
    double display_height_dips{};
    double font_size_dips{};
    double horizontal_padding_dips{};
};

class TaskbarPreviewLayout final {
public:
    static constexpr std::uint32_t base_dpi = 96;

    [[nodiscard]] static TaskbarPreviewMetrics calculate(
        std::uint32_t target_dpi,
        double host_rasterization_scale,
        std::size_t line_count) noexcept;
};

} // namespace cfclock::core
