// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>

namespace cfclock::core {

struct SupportPolicy final {
    static constexpr std::uint32_t minimum_windows_build = 17763;

    [[nodiscard]] static constexpr bool is_supported(const std::uint32_t build) noexcept {
        return build >= minimum_windows_build;
    }
};

} // namespace cfclock::core

