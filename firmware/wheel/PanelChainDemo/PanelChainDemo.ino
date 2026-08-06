// PanelChainDemo
// Board: ESP32-Trinity (wheel)
// Roadmap phase 1: bench test for a chain of daisy-chained HUB75 panels (up to a full
// wheel's worth, 7), no IMU, no networking. Same rainbow scrolling vertical-line
// animation as StaticPanelDemo, but run across the whole chain to confirm data
// continuity from panel to panel (not just a single panel in isolation).
//
// PANEL_CHAIN is temporarily below 7 - see the note next to it below (CLAUDE.md §12).
//
// Keep StaticPanelDemo as the single-panel test for isolating one bad panel on the
// bench - this sketch is for the assembled multi-panel chain.
//
// Required libraries (Arduino Library Manager):
//   - ESP32-HUB75-MatrixPanel-I2S-DMA (search "ESP32 HUB75 MATRIX")
//   - Adafruit GFX

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

// Panel: P5, 64x32px, 1/16 scan (docs/hardware/LED-Panel-Reference.md).
#define PANEL_RES_X 64
#define PANEL_RES_Y 32
// Temporarily 4, not the full 7 - the Trinity has no onboard HUB75 buffer and corrupts
// panel 4 onward on a straight chain (CLAUDE.md §4a/§12). Panel 4 itself was the first
// one to show corruption in that testing, so it may still glitch here - drop to 3 if
// you want a guaranteed-clean bench while waiting on the buffer. Bump back to 7 once
// the external 74HCT245 buffer is wired in before panel 1.
#define PANEL_CHAIN 4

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

  // Bench test with the external 74HCT245/AHCT245 buffer wired in (CLAUDE.md §4a/§12).
  // Raising latch_blanking past the library default (2) did not converge on a fix -
  // panel 1 still glitches at the buffer's output and the last panels lose sync
  // entirely, which points at ringing/crosstalk from the buffer's fast edges on the
  // unterminated ribbon chain, not a blanking-window problem. Left at default for now.
  mxconfig.latch_blanking = 3;

  dma_display = new MatrixPanel_I2S_DMA(mxconfig);
  dma_display->begin();
  dma_display->setBrightness8(90);
  dma_display->clearScreen();
}

void loop() {
  int chainWidth = dma_display->width(); // PANEL_RES_X * PANEL_CHAIN

  for (int x = 0; x < chainWidth; x++) {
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
