#pragma once

// RS-485 wheel <-> hub protocol, shared by wheel (ESP32-Trinity) and hub (Teensy 4.1)
// firmware so the two sides can't drift out of sync (CLAUDE.md §8).
//
// Push-only design: the wheel transmits at a fixed rate, the hub only ever
// receives - simpler than polling over a 2-device half-duplex bus (CLAUDE.md §8).
// Wheel side should hold its transceiver's DE/RE enabled for transmit permanently
// (no direction switching needed); hub side should tie DE/RE low in hardware
// (permanently receive-enabled) rather than wire it to a GPIO at all.

#include <Arduino.h>

// Valid range: 1-4 (CLAUDE.md §7).
typedef uint8_t WheelId;

// Bench-verify over the full slip-ring + cable run before raising this (CLAUDE.md §8).
constexpr uint32_t WHEEL_BUS_BAUD = 19200;

constexpr uint8_t WHEEL_BUS_HEADER = 0xAA;

// Bit flags for WheelPacket::status.
constexpr uint8_t WHEEL_STATUS_HEARTBEAT = 0x01; // toggles every send so the hub can tell the stream is alive

#pragma pack(push, 1)
struct WheelPacket {
  uint8_t header;           // always WHEEL_BUS_HEADER
  WheelId wheelId;          // 1-4
  float angularVelocityDps; // signed, degrees/second
  uint8_t status;           // WHEEL_STATUS_* bit flags
  uint8_t checksum;         // XOR of header..status
};
#pragma pack(pop)

constexpr uint8_t WHEEL_PACKET_SIZE = sizeof(WheelPacket);

uint8_t wheelBusChecksum(const WheelPacket &packet);

// Fills header/checksum and writes the packet to `port`.
void wheelBusSend(Stream &port, WheelId wheelId, float angularVelocityDps, uint8_t status);

// Call repeatedly (e.g. every loop()) - non-blocking. Returns true and fills
// `outPacket` when a full, checksum-valid packet has been read. Resyncs on
// the header byte if the stream is out of frame or a frame fails checksum.
bool wheelBusReceive(Stream &port, WheelPacket &outPacket);
