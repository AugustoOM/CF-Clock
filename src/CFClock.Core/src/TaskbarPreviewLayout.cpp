// SPDX-License-Identifier: GPL-3.0-only
#include "CFClock/Core/TaskbarPreviewLayout.hpp"

#include <algorithm>
#include <cmath>

namespace cfclock::core {

TaskbarPreviewMetrics TaskbarPreviewLayout::calculate(
    const std::uint32_t target_dpi,
    const double host_rasterization_scale,
    const std::size_t line_count) noexcept {
    const auto safe_dpi = std::clamp(target_dpi, base_dpi, 480U);
    const auto safe_host_scale = std::isfinite(host_rasterization_scale)
        ? std::clamp(host_rasterization_scale, 0.5, 8.0)
        : 1.0;
    const auto target_scale = static_cast<double>(safe_dpi) / base_dpi;
    constexpr double taskbar_height_dips = 48.0;
    const auto physical_height = static_cast<int>(std::lround(taskbar_height_dips * target_scale));
    const auto base_font_size = line_count > 1 ? 12.0 : 14.0;

    return {
        safe_dpi,
        target_scale,
        physical_height,
        static_cast<double>(physical_height) / safe_host_scale,
        std::clamp(base_font_size * target_scale / safe_host_scale, 9.0, 28.0),
        std::clamp(8.0 * target_scale / safe_host_scale, 4.0, 16.0)};
}

} // namespace cfclock::core
