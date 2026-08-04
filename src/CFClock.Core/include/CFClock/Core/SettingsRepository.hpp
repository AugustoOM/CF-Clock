// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CFClock/Core/Settings.hpp"

#include <optional>
#include <string>
#include <vector>

namespace cfclock::core {

struct SettingsStorageRead final {
    std::optional<std::wstring> document;
    std::wstring error;
};

struct SettingsStorageWrite final {
    bool succeeded{false};
    std::wstring error;
};

class ISettingsStorage {
public:
    virtual ~ISettingsStorage() = default;
    [[nodiscard]] virtual SettingsStorageRead read_primary() const = 0;
    [[nodiscard]] virtual SettingsStorageRead read_backup() const = 0;
    [[nodiscard]] virtual SettingsStorageWrite write_atomically(std::wstring_view document) = 0;
};

enum class SettingsSource {
    defaults,
    primary,
    backup,
};

struct SettingsLoadResult final {
    AppSettings settings{};
    SettingsSource source{SettingsSource::defaults};
    std::vector<SettingsDiagnostic> diagnostics;
};

class SettingsRepository final {
public:
    explicit SettingsRepository(ISettingsStorage& storage) : storage_(storage) {}

    [[nodiscard]] SettingsLoadResult load() const;
    [[nodiscard]] std::vector<SettingsDiagnostic> save(const AppSettings& settings);

private:
    ISettingsStorage& storage_;
};

} // namespace cfclock::core
