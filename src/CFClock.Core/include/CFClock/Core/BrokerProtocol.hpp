// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace cfclock::core {

enum class BrokerCommand : std::uint16_t { hello = 1, heartbeat = 2, update_clock = 3, configure = 4, shutdown = 5 };

struct BrokerMessage final {
    static constexpr std::uint16_t current_protocol_version = 1;
    static constexpr std::size_t maximum_payload_size = 16'384;
    std::uint16_t protocol_version{current_protocol_version};
    BrokerCommand command{BrokerCommand::hello};
    std::uint64_t request_id{};
    std::string payload_utf8{};
    [[nodiscard]] bool operator==(const BrokerMessage&) const = default;
};

struct BrokerDecodeResult final { bool succeeded{false}; BrokerMessage message{}; std::string error{}; };

class BrokerProtocol final {
public:
    static constexpr std::size_t header_size = 24;
    [[nodiscard]] static std::vector<std::uint8_t> encode(const BrokerMessage& message);
    [[nodiscard]] static BrokerDecodeResult decode(std::span<const std::uint8_t> bytes);
};

enum class BrokerHealthState { stopped, starting, healthy, degraded, backoff };
enum class BrokerHealthEvent { start_requested, heartbeat_ok, heartbeat_missed, protocol_error, explorer_restarted, process_exited, stop_requested };
struct BrokerHealthSnapshot final {
    BrokerHealthState state{BrokerHealthState::stopped};
    std::uint32_t consecutive_failures{};
    std::uint32_t missed_heartbeats{};
    std::uint64_t retry_at_milliseconds{};
};

class BrokerHealthModel final {
public:
    void record(BrokerHealthEvent event, std::uint64_t now_milliseconds) noexcept;
    [[nodiscard]] const BrokerHealthSnapshot& snapshot() const noexcept { return snapshot_; }
    [[nodiscard]] bool retry_due(std::uint64_t now_milliseconds) const noexcept;
private:
    void enter_backoff(std::uint64_t now_milliseconds) noexcept;
    BrokerHealthSnapshot snapshot_{};
};

} // namespace cfclock::core
