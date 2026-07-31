// WheelController
// Board: ESP32-Trinity (wheel)
// Roadmap phase 4 (production): gyro -> animation -> RS-485 to hub.
//
// Bench-test stage: sends a synthetic test payload over RS-485 at a fixed rate to
// verify the physical link across the slip ring end-to-end. Gyro integration and
// animation come later - this only proves out the transceiver + protocol + wiring.
//
// Build/upload with arduino-cli (see CLAUDE.md §5), not the IDE's Verify/Upload buttons:
//   arduino-cli compile --fqbn esp32:esp32:d1_mini32 --libraries firmware/libraries --upload --port COM6 firmware/wheel/WheelController

#include <WheelBus.h>

// Set this before flashing each physical unit. Valid range: 1-4.
#define WHEEL_ID 1

// RS-485 UART (CLAUDE.md §6) - remapped off UART0 so USB debug logging and RS-485
// don't fight over the same UART. Reassigned from the GY-521 add-on's unused
// XDA/XCL/AD0 pins (not INT - see CLAUDE.md §6). GPIO34 is input-only, hence RX.
#define RS485_RX_PIN 34    // was AD0
#define RS485_TX_PIN 32    // was XDA
#define RS485_DE_RE_PIN 33 // was XCL

HardwareSerial rs485(1); // UART1

const unsigned long SEND_INTERVAL_MS = 100;
unsigned long lastSendTime = 0;
bool heartbeat = false;

void setup() {
  pinMode(RS485_DE_RE_PIN, OUTPUT);
  digitalWrite(RS485_DE_RE_PIN, HIGH); // push-only design - hold transmit-enabled permanently (CLAUDE.md §8)

  rs485.begin(WHEEL_BUS_BAUD, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);
}

void loop() {
  if (millis() - lastSendTime >= SEND_INTERVAL_MS) {
    lastSendTime = millis();

    // TODO: replace with real gyro angular velocity once GyroBringUp's reading
    // is integrated here. For now, a synthetic sweep exercises the link end-to-end.
    float testAngularVelocityDps = 45.0f * sin(millis() / 1000.0f);

    heartbeat = !heartbeat;
    uint8_t status = heartbeat ? WHEEL_STATUS_HEARTBEAT : 0;

    wheelBusSend(rs485, WHEEL_ID, testAngularVelocityDps, status);
  }
}
