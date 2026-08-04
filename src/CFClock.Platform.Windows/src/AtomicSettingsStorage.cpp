// SPDX-License-Identifier: GPL-3.0-only
#include "CFClock/Platform/Windows/AtomicSettingsStorage.hpp"

#include <Windows.h>

#include <algorithm>
#include <limits>
#include <string>
#include <system_error>
#include <vector>

namespace cfclock::platform::windows {
namespace {

constexpr std::size_t maximum_utf8_file_size = core::SettingsJson::maximum_document_length * 4;

class UniqueHandle final {
public:
    explicit UniqueHandle(const HANDLE value) : value_(value) {}
    ~UniqueHandle() { if (value_ != INVALID_HANDLE_VALUE) CloseHandle(value_); }
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    [[nodiscard]] HANDLE get() const noexcept { return value_; }
    void close() noexcept {
        if (value_ != INVALID_HANDLE_VALUE) {
            CloseHandle(value_);
            value_ = INVALID_HANDLE_VALUE;
        }
    }
private:
    HANDLE value_{INVALID_HANDLE_VALUE};
};

std::wstring windows_error(const wchar_t* operation, const DWORD code) {
    wchar_t* system_message = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        code,
        0,
        reinterpret_cast<wchar_t*>(&system_message),
        0,
        nullptr);
    std::wstring message(operation);
    message.append(L" failed");
    if (length != 0 && system_message != nullptr) {
        message.append(L": ");
        message.append(system_message, length);
        while (!message.empty() && (message.back() == L'\r' || message.back() == L'\n')) message.pop_back();
    }
    if (system_message != nullptr) LocalFree(system_message);
    return message;
}

std::optional<std::string> to_utf8(const std::wstring_view value) {
    if (value.empty()) return std::string{};
    if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) return std::nullopt;
    const int source_length = static_cast<int>(value.size());
    const int required = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), source_length, nullptr, 0, nullptr, nullptr);
    if (required <= 0) return std::nullopt;
    std::string bytes(static_cast<std::size_t>(required), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), source_length, bytes.data(), required, nullptr, nullptr) != required) return std::nullopt;
    return bytes;
}

std::optional<std::wstring> from_utf8(const std::string_view bytes) {
    if (bytes.empty()) return std::wstring{};
    if (bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) return std::nullopt;
    const int source_length = static_cast<int>(bytes.size());
    const int required = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), source_length, nullptr, 0);
    if (required <= 0) return std::nullopt;
    std::wstring value(static_cast<std::size_t>(required), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), source_length, value.data(), required) != required) return std::nullopt;
    return value;
}

} // namespace

AtomicSettingsStorage::AtomicSettingsStorage(std::filesystem::path primary_path)
    : primary_path_(std::move(primary_path)),
      backup_path_(primary_path_.wstring() + L".bak"),
      temporary_path_(primary_path_.wstring() + L".tmp") {}

core::SettingsStorageRead AtomicSettingsStorage::read_primary() const {
    return read_file(primary_path_);
}

core::SettingsStorageRead AtomicSettingsStorage::read_backup() const {
    return read_file(backup_path_);
}

core::SettingsStorageRead AtomicSettingsStorage::read_file(const std::filesystem::path& path) {
    const UniqueHandle file(CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr));
    if (file.get() == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return {};
        return {std::nullopt, windows_error(L"Opening the settings file", error)};
    }

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size)) return {std::nullopt, windows_error(L"Reading the settings file size", GetLastError())};
    if (size.QuadPart < 0 || static_cast<unsigned long long>(size.QuadPart) > maximum_utf8_file_size) {
        return {std::nullopt, L"The settings file exceeds the UTF-8 safety limit."};
    }

    std::string bytes(static_cast<std::size_t>(size.QuadPart), '\0');
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto remaining = bytes.size() - offset;
        const DWORD request = static_cast<DWORD>((std::min)(remaining, static_cast<std::size_t>(std::numeric_limits<DWORD>::max())));
        DWORD received = 0;
        if (!ReadFile(file.get(), bytes.data() + offset, request, &received, nullptr)) {
            return {std::nullopt, windows_error(L"Reading the settings file", GetLastError())};
        }
        if (received == 0) return {std::nullopt, L"The settings file ended unexpectedly."};
        offset += received;
    }

    auto document = from_utf8(bytes);
    if (!document) return {std::nullopt, L"The settings file is not valid UTF-8."};
    return {std::move(*document), {}};
}

core::SettingsStorageWrite AtomicSettingsStorage::write_atomically(const std::wstring_view document) {
    const auto bytes = to_utf8(document);
    if (!bytes) return {false, L"The settings contain invalid Unicode."};

    std::error_code directory_error;
    const auto parent = primary_path_.parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, directory_error);
    if (directory_error) return {false, L"The settings directory could not be created."};

    UniqueHandle temporary(CreateFileW(
        temporary_path_.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,
        nullptr));
    if (temporary.get() == INVALID_HANDLE_VALUE) return {false, windows_error(L"Creating the temporary settings file", GetLastError())};

    std::size_t offset = 0;
    while (offset < bytes->size()) {
        const auto remaining = bytes->size() - offset;
        const DWORD request = static_cast<DWORD>((std::min)(remaining, static_cast<std::size_t>(std::numeric_limits<DWORD>::max())));
        DWORD written = 0;
        if (!WriteFile(temporary.get(), bytes->data() + offset, request, &written, nullptr) || written == 0) {
            const auto error = windows_error(L"Writing the temporary settings file", GetLastError());
            temporary.close();
            DeleteFileW(temporary_path_.c_str());
            return {false, error};
        }
        offset += written;
    }
    if (!FlushFileBuffers(temporary.get())) {
        const auto error = windows_error(L"Flushing the temporary settings file", GetLastError());
        temporary.close();
        DeleteFileW(temporary_path_.c_str());
        return {false, error};
    }
    temporary.close();

    const DWORD attributes = GetFileAttributesW(primary_path_.c_str());
    bool replaced = false;
    if (attributes != INVALID_FILE_ATTRIBUTES) {
        replaced = ReplaceFileW(
            primary_path_.c_str(),
            temporary_path_.c_str(),
            backup_path_.c_str(),
            REPLACEFILE_WRITE_THROUGH,
            nullptr,
            nullptr) != FALSE;
    } else {
        replaced = MoveFileExW(
            temporary_path_.c_str(),
            primary_path_.c_str(),
            MOVEFILE_WRITE_THROUGH) != FALSE;
    }
    if (!replaced) {
        const auto error = windows_error(L"Replacing the settings file", GetLastError());
        DeleteFileW(temporary_path_.c_str());
        return {false, error};
    }
    return {true, {}};
}

} // namespace cfclock::platform::windows
