// RS485BenchTest
// Board: Teensy 4.1 (hub)
// Roadmap phase 4: bench test RS-485 receive from a wheel, ahead of HubController.
//
// Receives WheelBus packets on Serial1 (Wheel A, CLAUDE.md §6) and prints them over
// USB Serial for verification. Push-only design (CLAUDE.md §8) - this hub never
// transmits back, so the RS-485 module's DE/RE should be tied low in hardware
// (permanently receive-enabled), not wired to a GPIO.
//
// Build/upload with arduino-cli (see CLAUDE.md §5):
//   arduino-cli compile --fqbn teensy:avr:teensy41 --libraries firmware/libraries --upload --port COM7 firmware/hub/RS485BenchTest

#include <WheelBus.h>

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) {
    // don't hang forever waiting for a USB host if none is attached
  }

  Serial1.begin(WHEEL_BUS_BAUD);

  Serial.println("RS485BenchTest ready - listening on Serial1 (Wheel A).");
}

void loop() {
  WheelPacket packet;
  if (wheelBusReceive(Serial1, packet)) {
    Serial.print("Wheel ");
    Serial.print(packet.wheelId);
    Serial.print(": ");
    Serial.print(packet.angularVelocityDps, 1);
    Serial.print(" deg/s  heartbeat=");
    Serial.println((packet.status & WHEEL_STATUS_HEARTBEAT) ? "1" : "0");
  }
}
