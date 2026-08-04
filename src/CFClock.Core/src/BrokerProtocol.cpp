// SPDX-License-Identifier: GPL-3.0-only
#include "CFClock/Core/BrokerProtocol.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

namespace cfclock::core {
namespace {
constexpr std::array<std::uint8_t, 4> magic{'C', 'F', 'C', 'B'};
void put16(std::vector<std::uint8_t>& out, std::uint16_t value) { out.push_back(static_cast<std::uint8_t>(value)); out.push_back(static_cast<std::uint8_t>(value >> 8U)); }
void put32(std::vector<std::uint8_t>& out, std::uint32_t value) { for (unsigned s = 0; s < 32; s += 8) out.push_back(static_cast<std::uint8_t>(value >> s)); }
void put64(std::vector<std::uint8_t>& out, std::uint64_t value) { for (unsigned s = 0; s < 64; s += 8) out.push_back(static_cast<std::uint8_t>(value >> s)); }
std::uint16_t get16(std::span<const std::uint8_t> b, std::size_t o) { return static_cast<std::uint16_t>(b[o] | (static_cast<std::uint16_t>(b[o + 1]) << 8U)); }
std::uint32_t get32(std::span<const std::uint8_t> b, std::size_t o) { std::uint32_t v{}; for (unsigned i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(b[o + i]) << (i * 8U); return v; }
std::uint64_t get64(std::span<const std::uint8_t> b, std::size_t o) { std::uint64_t v{}; for (unsigned i = 0; i < 8; ++i) v |= static_cast<std::uint64_t>(b[o + i]) << (i * 8U); return v; }
std::uint32_t checksum(std::span<const std::uint8_t> bytes) { std::uint32_t value = 2'166'136'261U; for (auto byte : bytes) value = (value ^ byte) * 16'777'619U; return value; }
bool known(BrokerCommand command) { return command >= BrokerCommand::hello && command <= BrokerCommand::shutdown; }
}

std::vector<std::uint8_t> BrokerProtocol::encode(const BrokerMessage& message) {
    if (message.payload_utf8.size() > BrokerMessage::maximum_payload_size) throw std::length_error("broker payload exceeds limit");
    const auto payload = std::span(reinterpret_cast<const std::uint8_t*>(message.payload_utf8.data()), message.payload_utf8.size());
    std::vector<std::uint8_t> out;
    out.reserve(header_size + payload.size());
    out.insert(out.end(), magic.begin(), magic.end());
    put16(out, message.protocol_version);
    put16(out, static_cast<std::uint16_t>(message.command));
    put64(out, message.request_id);
    put32(out, static_cast<std::uint32_t>(payload.size()));
    put32(out, checksum(payload));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

BrokerDecodeResult BrokerProtocol::decode(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < header_size) return {false, {}, "message is shorter than the fixed header"};
    if (!std::equal(magic.begin(), magic.end(), bytes.begin())) return {false, {}, "message magic is invalid"};
    BrokerMessage message;
    message.protocol_version = get16(bytes, 4);
    message.command = static_cast<BrokerCommand>(get16(bytes, 6));
    message.request_id = get64(bytes, 8);
    const auto size = get32(bytes, 16);
    const auto expected = get32(bytes, 20);
    if (message.protocol_version != BrokerMessage::current_protocol_version) return {false, {}, "protocol version is unsupported"};
    if (!known(message.command)) return {false, {}, "command is unknown"};
    if (size > BrokerMessage::maximum_payload_size) return {false, {}, "payload exceeds limit"};
    if (bytes.size() != header_size + size) return {false, {}, "message length does not match payload length"};
    const auto payload = bytes.subspan(header_size);
    if (checksum(payload) != expected) return {false, {}, "payload checksum is invalid"};
    message.payload_utf8.assign(reinterpret_cast<const char*>(payload.data()), payload.size());
    return {true, std::move(message), {}};
}

void BrokerHealthModel::enter_backoff(std::uint64_t now) noexcept {
    snapshot_.state = BrokerHealthState::backoff;
    snapshot_.missed_heartbeats = 0;
    snapshot_.consecutive_failures = (std::min)(snapshot_.consecutive_failures + 1U, 32U);
    const auto exponent = (std::min)(snapshot_.consecutive_failures - 1U, 6U);
    const auto delay = (std::min)(1'000ULL << exponent, 60'000ULL);
    snapshot_.retry_at_milliseconds = now > std::numeric_limits<std::uint64_t>::max() - delay ? std::numeric_limits<std::uint64_t>::max() : now + delay;
}

void BrokerHealthModel::record(BrokerHealthEvent event, std::uint64_t now) noexcept {
    switch (event) {
    case BrokerHealthEvent::stop_requested: snapshot_ = {}; break;
    case BrokerHealthEvent::start_requested: if (snapshot_.state == BrokerHealthState::stopped || retry_due(now)) snapshot_.state = BrokerHealthState::starting; break;
    case BrokerHealthEvent::heartbeat_ok: snapshot_ = {BrokerHealthState::healthy, 0, 0, 0}; break;
    case BrokerHealthEvent::heartbeat_missed:
        if (snapshot_.state == BrokerHealthState::healthy || snapshot_.state == BrokerHealthState::degraded) {
            if (++snapshot_.missed_heartbeats >= 3) enter_backoff(now); else snapshot_.state = BrokerHealthState::degraded;
        }
        break;
    case BrokerHealthEvent::protocol_error:
    case BrokerHealthEvent::explorer_restarted:
    case BrokerHealthEvent::process_exited: enter_backoff(now); break;
    }
}

bool BrokerHealthModel::retry_due(std::uint64_t now) const noexcept { return snapshot_.state == BrokerHealthState::backoff && now >= snapshot_.retry_at_milliseconds; }
} // namespace cfclock::core
