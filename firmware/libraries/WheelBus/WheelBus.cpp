#include "WheelBus.h"

#include <string.h>

uint8_t wheelBusChecksum(const WheelPacket &packet) {
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&packet);
  uint8_t sum = 0;
  for (uint8_t i = 0; i < WHEEL_PACKET_SIZE - 1; i++) { // exclude the checksum field itself
    sum ^= bytes[i];
  }
  return sum;
}

void wheelBusSend(Stream &port, WheelId wheelId, float angularVelocityDps, uint8_t status) {
  WheelPacket packet;
  packet.header = WHEEL_BUS_HEADER;
  packet.wheelId = wheelId;
  packet.angularVelocityDps = angularVelocityDps;
  packet.status = status;
  packet.checksum = 0;
  packet.checksum = wheelBusChecksum(packet);

  port.write(reinterpret_cast<const uint8_t *>(&packet), WHEEL_PACKET_SIZE);
}

bool wheelBusReceive(Stream &port, WheelPacket &outPacket) {
  if (port.available() <= 0) {
    return false;
  }

  if (port.peek() != WHEEL_BUS_HEADER) {
    port.read(); // discard non-header byte, resync
    return false;
  }

  if (port.available() < WHEEL_PACKET_SIZE) {
    return false; // wait for the rest of the packet to arrive
  }

  uint8_t buffer[WHEEL_PACKET_SIZE];
  port.readBytes(buffer, WHEEL_PACKET_SIZE);

  WheelPacket candidate;
  memcpy(&candidate, buffer, WHEEL_PACKET_SIZE);

  if (wheelBusChecksum(candidate) != candidate.checksum) {
    return false; // corrupt frame, drop it - resyncs on next header byte
  }

  outPacket = candidate;
  return true;
}
