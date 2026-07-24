#pragma once

// RS-485 wheel <-> hub protocol, shared by wheel (ESP32-Trinity) and hub (Teensy 4.1)
// firmware so the two sides can't drift out of sync. Packet format is placeholder
// until Phase 4 (CLAUDE.md §8) formalizes it.

#include <stdint.h>

// Valid range: 1-4 (CLAUDE.md §7).
typedef uint8_t WheelId;

// TODO: confirm over full slip-ring + cable run bench test (CLAUDE.md §8).
constexpr uint32_t WHEEL_BUS_BAUD = 19200;

// TODO: define framing header byte.
constexpr uint8_t WHEEL_BUS_HEADER = 0x00;

// TODO: fields per CLAUDE.md §8 - WHEEL_ID, angle/angular velocity, status/heartbeat, checksum.
struct WheelPacket {
};
