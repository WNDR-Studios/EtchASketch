// StaticPanelDemo
// Board: ESP32-Trinity (wheel)
// Roadmap phase 1: single HUB75 panel, static/simple animation, no IMU, no networking.
// Bench test: rainbow vertical lines scroll lengthwise across the panel, with black
// gaps between them, to check how the animated effect reads through the diffusive
// panel cover and confirm the Trinity + HUB75-DMA library setup works.
//
// Required libraries (Arduino Library Manager):
//   - ESP32-HUB75-MatrixPanel-I2S-DMA (search "ESP32 HUB75 MATRIX")
//   - Adafruit GFX

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

// Panel: P5, 64x32px, 1/16 scan (docs/hardware/LED-Panel-Reference.md).
#define PANEL_RES_X 64
#define PANEL_RES_Y 32
#define PANEL_CHAIN 1

// Fixed Trinity panel pins (CLAUDE.md §6) - do not reuse these for anything else.
HUB75_I2S_CFG::i2s_pins PANEL_PINS = {
  25, 26, 27,        // R1, G1, B1
  14, 12, 13,        // R2, G2, B2
  23, 19, 5, 17, 18, // A, B, C, D, E
  4, 15, 16          // LAT, OE, CLK
};

MatrixPanel_I2S_DMA *dma_display = nullptr;

// Vertical line pattern: LINE_WIDTH lit columns, then GAP_WIDTH black columns, repeating.
const int LINE_WIDTH = 2;
const int GAP_WIDTH = 6;
const int PERIOD = LINE_WIDTH + GAP_WIDTH;
const int FRAME_DELAY_MS = 40; // medium scroll speed

uint32_t scrollOffset = 0;

// Classic rainbow wheel: pos 0-255 -> a color around the hue circle.
uint16_t colorWheel(uint8_t pos) {
  if (pos < 85) {
    return dma_display->color565(pos * 3, 255 - pos * 3, 0);
  } else if (pos < 170) {
    pos -= 85;
    return dma_display->color565(255 - pos * 3, 0, pos * 3);
  } else {
    pos -= 170;
    return dma_display->color565(0, pos * 3, 255 - pos * 3);
  }
}

void setup() {
  Serial.begin(115200);

  HUB75_I2S_CFG mxconfig(PANEL_RES_X, PANEL_RES_Y, PANEL_CHAIN, PANEL_PINS);
  // TODO (CLAUDE.md §12): if colors come out swapped, try
  // mxconfig.driver = HUB75_I2S_CFG::FM6126A, and/or swap b1/b2 with g1/g2
  // in PANEL_PINS above rather than assuming a bad panel.

  dma_display = new MatrixPanel_I2S_DMA(mxconfig);
  dma_display->begin();
  dma_display->setBrightness8(90);
  dma_display->clearScreen();
}

void loop() {
  for (int x = 0; x < PANEL_RES_X; x++) {
    uint32_t pos = x + scrollOffset;
    uint16_t color = 0; // black gap

    if (pos % PERIOD < LINE_WIDTH) {
      uint32_t lineIndex = pos / PERIOD;
      color = colorWheel((lineIndex * 47) % 256); // spread of varied rainbow hues per line
    }

    dma_display->drawFastVLine(x, 0, PANEL_RES_Y, color);
  }

  scrollOffset++;
  delay(FRAME_DELAY_MS);
}
