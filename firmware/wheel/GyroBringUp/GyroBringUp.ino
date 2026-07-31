// GyroBringUp
// Board: ESP32-Trinity (wheel)
// Roadmap phase 2: bring up the GY-521/MPU6050 over I2C, confirm clean rotation readings on the bench.
// Serial output prints angular velocity on all 3 axes plus the dominant axis' speed
// (deg/s and RPM) and sign, so rotation speed/direction can be confirmed by hand-spinning
// the bench-mounted wheel and watching the Serial Monitor.
//
// Required libraries (Arduino Library Manager):
//   - Adafruit Unified Sensor
//
// IMU library: firmware/libraries/Adafruit_MPU6050_Patched (vendored in this repo,
// NOT the Library Manager's Adafruit MPU6050). Our GY-521 boards are a clone chip
// reporting WHO_AM_I 0x72 instead of the genuine MPU6050's 0x68 (register-compatible,
// just a different ID byte - see CLAUDE.md §4a). The vendored copy's begin() accepts
// both IDs.
//
// Build/upload with arduino-cli, not the IDE's Verify/Upload buttons, so this
// resolves without changing Arduino's global Sketchbook location - see CLAUDE.md §5:
//   arduino-cli compile --fqbn esp32:esp32:d1_mini32 --libraries firmware/libraries --upload --port COM6 firmware/wheel/GyroBringUp

#include <Adafruit_MPU6050_Patched.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>

// IMU I2C pins (CLAUDE.md §6) - GY-521 add-on slot.
#define IMU_SDA_PIN 21
#define IMU_SCL_PIN 22

Adafruit_MPU6050 mpu;

// Standard I2C scan: reports every address that ACKs, to distinguish a wiring/power
// problem (nothing found) from an address mismatch (found, but not at 0x68).
void scanI2CBus() {
  byte foundCount = 0;
  for (byte addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print("  Found device at 0x");
      if (addr < 16) Serial.print("0");
      Serial.println(addr, HEX);
      foundCount++;
    }
  }
  if (foundCount == 0) {
    Serial.println("  No I2C devices found.");
  }
}

// Reads the WHO_AM_I chip-ID register (0x75) directly, bypassing Adafruit_MPU6050's
// own identity check, so we can see the raw ID when begin() fails despite a clean ACK.
uint8_t readWhoAmI(uint8_t address) {
  Wire.beginTransmission(address);
  Wire.write(0x75);
  Wire.endTransmission(false);
  Wire.requestFrom(address, (uint8_t)1);
  return Wire.read();
}

void setup() {
  Serial.begin(115200);
  while (!Serial) delay(10);

  Wire.begin(IMU_SDA_PIN, IMU_SCL_PIN);

  if (!mpu.begin()) {
    Serial.println("MPU6050 not found at default address (0x68). Scanning I2C bus...");
    scanI2CBus();
    Serial.print("WHO_AM_I @ 0x68 = 0x");
    Serial.println(readWhoAmI(0x68), HEX);
    Serial.println("Expected 0x68 for a genuine MPU6050. A different value usually means");
    Serial.println("this GY-521 board has a different/clone sensor chip on it.");
    while (1) delay(10);
  }

  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  Serial.println("MPU6050 ready.");
}

void loop() {
  sensors_event_t accel, gyro, temp;
  mpu.getEvent(&accel, &gyro, &temp);

  float xDegPerSec = gyro.gyro.x * RAD_TO_DEG;
  float yDegPerSec = gyro.gyro.y * RAD_TO_DEG;
  float zDegPerSec = gyro.gyro.z * RAD_TO_DEG;

  // Whichever axis reads largest is presumed to be the wheel's spin axis -
  // mounting orientation isn't finalized yet, so don't assume which one ahead of time.
  float dominant = xDegPerSec;
  char axisLabel = 'X';
  if (fabs(yDegPerSec) > fabs(dominant)) { dominant = yDegPerSec; axisLabel = 'Y'; }
  if (fabs(zDegPerSec) > fabs(dominant)) { dominant = zDegPerSec; axisLabel = 'Z'; }

  float rpm = dominant / 6.0; // deg/s -> RPM

  Serial.print("X: "); Serial.print(xDegPerSec, 1); Serial.print(" deg/s  ");
  Serial.print("Y: "); Serial.print(yDegPerSec, 1); Serial.print(" deg/s  ");
  Serial.print("Z: "); Serial.print(zDegPerSec, 1); Serial.print(" deg/s   ");
  Serial.print("-> "); Serial.print(axisLabel);
  Serial.print(" axis: "); Serial.print(rpm, 1); Serial.print(" RPM (");
  Serial.print(dominant >= 0 ? "+" : "-");
  Serial.println(")");

  delay(150);
}
