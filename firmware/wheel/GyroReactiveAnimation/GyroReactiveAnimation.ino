// GyroReactiveAnimation
// Board: ESP32-Trinity (wheel)
// Roadmap phase 3: panel animations that respond to gyro/rotation data.
//
// Rotating: shows directional marquee text ("Right ->" / "<- Left") tiled and
// scrolling across the whole panel chain, matching the wheel's actual spin
// direction and speed.
// Stationary (rotation below ROTATION_EXIT_DPS): alternates between a slow
// soft-white "breathing" pulse and a quick rainbow line sweep, as an idle
// "invitation" loop.
//
// Display library: Adafruit_Protomatter, not ESP32-HUB75-MatrixPanel-I2S-DMA -
// same swap and same config (bit depth 3, single buffer, no PSRAM on this chip)
// validated in PanelChainDemo_Protomatter (see CLAUDE.md §4a/§12). Protomatter
// has no global setBrightness8()-style dimmer, so brightness here is baked
// directly into each drawn color instead (see scaledWhite()/colorWheel()).
// Single-buffered Protomatter draws into the buffer being actively scanned,
// which can tear/flicker on large full-width redraws (see PanelChainDemo_
// Protomatter's FRAME_DELAY_MS note) - this sketch draws much less per frame
// (mostly text or a thin sweep line, not a full-width rainbow), so it may not
// need the same mitigation, but if flicker shows up here too, FRAME_INTERVAL_MS
// below is the same knob: raise it to cut redraws/sec at the cost of smoothness.
//
// Required libraries (Arduino Library Manager):
//   - Adafruit Protomatter
//   - Adafruit GFX
//   - Adafruit Unified Sensor
//
// IMU library: firmware/libraries/Adafruit_MPU6050_Patched (vendored, clone-chip
// WHO_AM_I fix - see CLAUDE.md §4a). If the IMU doesn't come up here, run
// GyroBringUp.ino first - it has the I2C scan/diagnostic tools.
//
// Build/upload with arduino-cli (CLAUDE.md §5):
//   arduino-cli compile -v --fqbn esp32:esp32:esp32 --libraries firmware/libraries --upload --port COM6 firmware/wheel/GyroReactiveAnimation

#include <Adafruit_Protomatter.h>
#include <Adafruit_MPU6050_Patched.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include <math.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Panel config (CLAUDE.md §6) - fixed Trinity pins, do not reuse these.
// ---------------------------------------------------------------------------
#define PANEL_RES_X 64
#define PANEL_RES_Y 32
// Temporarily 4, not the full 7 - the Trinity has no onboard HUB75 buffer and
// corrupts panel 4 onward on a straight chain (CLAUDE.md §4a/§12). Bump to 7
// once the external 74HCT245 buffer is wired in before panel 1.
#define PANEL_CHAIN 4

uint8_t rgbPins[]  = {25, 26, 27, 14, 12, 13}; // R1, G1, B1, R2, G2, B2
uint8_t addrPins[] = {23, 19, 5, 17};          // A, B, C, D (1/16 scan - no E needed)
uint8_t clockPin   = 16;
uint8_t latchPin   = 4;
uint8_t oePin      = 15;

// IMU I2C pins (CLAUDE.md §6) - GY-521 add-on slot.
#define IMU_SDA_PIN 21
#define IMU_SCL_PIN 22

// ---------------------------------------------------------------------------
// Tuning constants - adjust these to change look/feel without touching logic.
// ---------------------------------------------------------------------------

// Rotation sensing.
constexpr float GYRO_SMOOTHING_ALPHA = 0.25f; // 0-1, lower = smoother but laggier
constexpr float ROTATION_ENTER_DPS = 8.0f;    // must exceed this to start the rotating display
constexpr float ROTATION_EXIT_DPS = 4.0f;     // must drop below this to return to idle (hysteresis, avoids flicker)
// Flip if "Right ->" / "<- Left" come out backwards once this is on the actual
// wheel - the sign<->direction mapping depends on the IMU's final mounting
// orientation and which axis ends up dominant, neither known ahead of time.
constexpr bool INVERT_DIRECTION = true;

// Directional marquee text (shown while rotating).
constexpr uint8_t TEXT_SIZE = 2;          // Adafruit_GFX text size multiplier
constexpr int TEXT_GAP_PX = 24;           // blank gap between repeated copies of the message
constexpr float SCROLL_PX_PER_DPS = 0.6f; // px/sec of scroll per deg/s of rotation speed
constexpr float SCROLL_MIN_PXPS = 20.0f;  // floor - keeps slow rotation clearly visible
constexpr float SCROLL_MAX_PXPS = 260.0f; // ceiling - keeps fast spins from blurring to noise

// Idle "invitation" loop (shown while stationary).
constexpr unsigned long IDLE_PULSE_DURATION_MS = 6000; // soft white pulse phase length
constexpr unsigned long IDLE_SWEEP_DURATION_MS = 3000; // rainbow sweep phase length
constexpr unsigned long IDLE_PULSE_PERIOD_MS = 2400;   // one breathe-in-and-out cycle
constexpr uint8_t IDLE_PULSE_MIN_BRIGHTNESS = 20;      // 0-255
constexpr uint8_t IDLE_PULSE_MAX_BRIGHTNESS = 160;     // 0-255
constexpr float IDLE_SWEEP_PX_PER_SEC = 220.0f;        // rainbow sweep speed - quick, per the brief
constexpr int IDLE_SWEEP_LINE_WIDTH = 2;
constexpr int IDLE_SWEEP_GAP_WIDTH = 6;

constexpr uint8_t DISPLAY_BRIGHTNESS = 90;      // normal (non-pulsing) panel brightness, 0-255
constexpr unsigned long FRAME_INTERVAL_MS = 20; // ~50 FPS animation/gyro-poll cadence
constexpr float FRAME_DT_SEC = FRAME_INTERVAL_MS / 1000.0f;

// ---------------------------------------------------------------------------

// Bit depth 3, single buffer - double buffering doesn't fit on this chip's
// PSRAM-less SRAM at any bit depth tried (see PanelChainDemo_Protomatter).
Adafruit_Protomatter matrix(
  PANEL_RES_X * PANEL_CHAIN, // width of the full chain, single row
  3,                         // bit depth - same as PanelChainDemo_Protomatter
  1, rgbPins,                // # of matrix chains, RGB pin array
  4, addrPins,                // # of address pins (height inferred), address pin array
  clockPin, latchPin, oePin,
  false                      // double buffering disabled - not enough RAM without PSRAM
);

Adafruit_MPU6050 mpu;

enum class DisplayMode { IdlePulse, IdleSweep, Rotating };
DisplayMode mode = DisplayMode::IdlePulse;
unsigned long modeStartMs = 0;
unsigned long lastFrameMs = 0;

bool isRotating = false;
float smoothedDps = 0;
float textOffset = 0;
float idleScrollOffsetF = 0;
bool sweepDirectionRight = true;

// Scales a 0-255 grayscale level by brightness - used for the idle pulse's
// soft white, and for the marquee text (which is otherwise flat white too).
// Protomatter has no global setBrightness8() dimmer, so brightness is baked
// into the color itself instead.
uint16_t scaledWhite(uint8_t brightness) {
  return matrix.color565(brightness, brightness, brightness);
}

// Classic rainbow wheel: pos 0-255 -> a color around the hue circle, scaled
// by brightness (see scaledWhite() note above).
uint16_t colorWheel(uint8_t pos, uint8_t brightness) {
  uint8_t r, g, b;
  if (pos < 85) {
    r = pos * 3; g = 255 - pos * 3; b = 0;
  } else if (pos < 170) {
    pos -= 85;
    r = 255 - pos * 3; g = 0; b = pos * 3;
  } else {
    pos -= 170;
    r = 0; g = pos * 3; b = 255 - pos * 3;
  }
  return matrix.color565((uint16_t)r * brightness / 255,
                          (uint16_t)g * brightness / 255,
                          (uint16_t)b * brightness / 255);
}

// Whichever axis reads largest is presumed to be the wheel's spin axis - same
// approach as GyroBringUp, since mounting orientation can vary wheel to wheel.
float readDominantAxisDps() {
  sensors_event_t accel, gyro, temp;
  mpu.getEvent(&accel, &gyro, &temp);

  float x = gyro.gyro.x * RAD_TO_DEG;
  float y = gyro.gyro.y * RAD_TO_DEG;
  float z = gyro.gyro.z * RAD_TO_DEG;

  float dominant = x;
  if (fabs(y) > fabs(dominant)) dominant = y;
  if (fabs(z) > fabs(dominant)) dominant = z;
  return dominant;
}

void renderRotatingText(float dps) {
  bool spinningRight = INVERT_DIRECTION ? (dps < 0) : (dps > 0);
  const char *text = spinningRight ? "Right ->" : "<- Left";

  float speed = constrain(fabs(dps) * SCROLL_PX_PER_DPS, SCROLL_MIN_PXPS, SCROLL_MAX_PXPS);
  textOffset += (spinningRight ? speed : -speed) * FRAME_DT_SEC;

  int16_t textPixelWidth = strlen(text) * 6 * TEXT_SIZE; // default GFX font: 5px glyph + 1px spacing, per size step
  int16_t unitWidth = textPixelWidth + TEXT_GAP_PX;
  textOffset = fmodf(textOffset, (float)unitWidth);
  if (textOffset < 0) textOffset += unitWidth;

  int16_t chainWidth = matrix.width();
  int16_t textY = (PANEL_RES_Y - (7 * TEXT_SIZE)) / 2;

  matrix.fillScreen(0);
  matrix.setTextSize(TEXT_SIZE);
  matrix.setTextColor(scaledWhite(DISPLAY_BRIGHTNESS));
  for (int16_t x = -unitWidth; x < chainWidth + unitWidth; x += unitWidth) {
    matrix.setCursor(x + (int16_t)textOffset, textY);
    matrix.print(text);
  }
  matrix.show();
}

void renderIdlePulse(unsigned long now) {
  float phase = (now % IDLE_PULSE_PERIOD_MS) / (float)IDLE_PULSE_PERIOD_MS;
  float s = (sinf(phase * 2 * PI) + 1.0f) / 2.0f; // 0-1 breathing curve
  uint8_t brightness = IDLE_PULSE_MIN_BRIGHTNESS + (uint8_t)(s * (IDLE_PULSE_MAX_BRIGHTNESS - IDLE_PULSE_MIN_BRIGHTNESS));

  matrix.fillScreen(scaledWhite(brightness));
  matrix.show();
}

void renderIdleSweep() {
  const int period = IDLE_SWEEP_LINE_WIDTH + IDLE_SWEEP_GAP_WIDTH;
  int16_t chainWidth = matrix.width();

  idleScrollOffsetF += IDLE_SWEEP_PX_PER_SEC * FRAME_DT_SEC;
  idleScrollOffsetF = fmodf(idleScrollOffsetF, (float)(period * 256));
  uint32_t offset = (uint32_t)idleScrollOffsetF;

  for (int16_t x = 0; x < chainWidth; x++) {
    uint32_t pos = sweepDirectionRight ? (x + offset) : (chainWidth - x + offset);
    uint16_t color = 0; // black gap
    if (pos % period < (uint32_t)IDLE_SWEEP_LINE_WIDTH) {
      uint32_t lineIndex = pos / period;
      color = colorWheel((lineIndex * 47) % 256, DISPLAY_BRIGHTNESS);
    }
    matrix.drawFastVLine(x, 0, PANEL_RES_Y, color);
  }
  matrix.show();
}

void updateIdlePhase(unsigned long now) {
  unsigned long elapsed = now - modeStartMs;
  if (mode == DisplayMode::IdlePulse && elapsed >= IDLE_PULSE_DURATION_MS) {
    mode = DisplayMode::IdleSweep;
    modeStartMs = now;
    sweepDirectionRight = !sweepDirectionRight; // alternate sweep direction each cycle
  } else if (mode == DisplayMode::IdleSweep && elapsed >= IDLE_SWEEP_DURATION_MS) {
    mode = DisplayMode::IdlePulse;
    modeStartMs = now;
  }
}

void setup() {
  Serial.begin(115200);

  Wire.begin(IMU_SDA_PIN, IMU_SCL_PIN);
  if (!mpu.begin()) {
    Serial.println("MPU6050 not found - check wiring, or run GyroBringUp.ino to diagnose.");
    while (1) delay(10);
  }
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  ProtomatterStatus status = matrix.begin();
  Serial.print("Protomatter begin() status: ");
  Serial.println((int)status);
  if (status != PROTOMATTER_OK) {
    while (1) delay(10); // Halt if the matrix failed to initialize
  }
  matrix.setTextWrap(false);
  matrix.fillScreen(0);
  matrix.show();

  modeStartMs = millis();
  lastFrameMs = millis();
}

void loop() {
  unsigned long now = millis();
  if (now - lastFrameMs < FRAME_INTERVAL_MS) return;
  lastFrameMs = now;

  float rawDps = readDominantAxisDps();
  smoothedDps += GYRO_SMOOTHING_ALPHA * (rawDps - smoothedDps);
  float absDps = fabs(smoothedDps);

  if (isRotating) {
    if (absDps < ROTATION_EXIT_DPS) isRotating = false;
  } else if (absDps > ROTATION_ENTER_DPS) {
    isRotating = true;
  }

  if (isRotating) {
    if (mode != DisplayMode::Rotating) {
      mode = DisplayMode::Rotating;
    }
    renderRotatingText(smoothedDps);
  } else {
    if (mode == DisplayMode::Rotating) {
      mode = DisplayMode::IdlePulse;
      modeStartMs = now;
    }
    updateIdlePhase(now);
    if (mode == DisplayMode::IdlePulse) {
      renderIdlePulse(now);
    } else {
      renderIdleSweep();
    }
  }
}
