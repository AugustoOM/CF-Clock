// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CFClock/Core/SettingsRepository.hpp"

#include <filesystem>

namespace cfclock::platform::windows {

class AtomicSettingsStorage final : public core::ISettingsStorage {
public:
    explicit AtomicSettingsStorage(std::filesystem::path primary_path);

    [[nodiscard]] core::SettingsStorageRead read_primary() const override;
    [[nodiscard]] core::SettingsStorageRead read_backup() const override;
    [[nodiscard]] core::SettingsStorageWrite write_atomically(std::wstring_view document) override;

    [[nodiscard]] const std::filesystem::path& primary_path() const noexcept { return primary_path_; }
    [[nodiscard]] const std::filesystem::path& backup_path() const noexcept { return backup_path_; }

private:
    [[nodiscard]] static core::SettingsStorageRead read_file(const std::filesystem::path& path);

    std::filesystem::path primary_path_;
    std::filesystem::path backup_path_;
    std::filesystem::path temporary_path_;
};

} // namespace cfclock::platform::windows
