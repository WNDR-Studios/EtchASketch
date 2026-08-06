// PanelChainDemo_Protomatter
// Board: ESP32-Trinity (wheel)
// Bench-test variant of PanelChainDemo that swaps ESP32-HUB75-MatrixPanel-I2S-DMA
// for Adafruit_Protomatter, driving the exact same 7-panel chain and rainbow
// scrolling vertical-line pattern. Purpose: isolate whether panel-chain
// corruption (CLAUDE.md §12) is caused by something specific to the I2S-DMA
// library's hardware-timed clock generation, or is a real electrical/hardware
// problem in the signal path. Protomatter drives the classic ESP32 (this board's
// chip, not S2/S3) via bit-banged GPIO instead of the I2S/DMA peripheral - a
// completely different timing-generation mechanism on the same wiring. If the
// same corruption pattern shows up here too, that points hard at hardware, not
// the other library.
//
// Required libraries (Arduino Library Manager):
//   - Adafruit Protomatter
//   - Adafruit GFX

#include <Adafruit_Protomatter.h>

// Panel: P5, 64x32px, 1/16 scan (docs/hardware/LED-Panel-Reference.md).
#define PANEL_RES_X 64
#define PANEL_RES_Y 32
#define PANEL_CHAIN 7

// Fixed Trinity panel pins (CLAUDE.md §6) - do not reuse these for anything else.
uint8_t rgbPins[]  = {25, 26, 27, 14, 12, 13}; // R1, G1, B1, R2, G2, B2
uint8_t addrPins[] = {23, 19, 5, 17};          // A, B, C, D (1/16 scan - no E needed)
uint8_t clockPin   = 16;
uint8_t latchPin   = 4;
uint8_t oePin      = 15;

// Double buffering doesn't fit on this chip at any bit depth we tried (4 and 3 both
// returned PROTOMATTER_ERR_MALLOC, status 2) - the Trinity's chip is a plain
// ESP32-WROOM-32E with no PSRAM (only WROVER modules do), unlike whatever the
// Matrix Portal S3 build ran on. Single-buffered at bit depth 3 fits and runs, but
// draws directly into the buffer being actively scanned, which tears/flickers.
// This board is a stopgap for bench visuals until wheel hardware moves to a Matrix
// Portal S3 (which has PSRAM and can run double-buffered) - not worth chasing a
// from-scratch fix here. Frame-rate cap below (see FRAME_DELAY_MS) is the interim
// mitigation: fewer redraws/sec means fewer visible tears/sec, at the cost of a
// choppier scroll.
Adafruit_Protomatter matrix(
  PANEL_RES_X * PANEL_CHAIN, // width of the full chain, single row
  3,                         // bit depth - reduced from 4 to fit without PSRAM
  1, rgbPins,                // # of matrix chains, RGB pin array
  4, addrPins,                // # of address pins (height inferred), address pin array
  clockPin, latchPin, oePin,
  false                      // double buffering disabled - not enough RAM without PSRAM
);

// Vertical line pattern: LINE_WIDTH lit columns, then GAP_WIDTH black columns, repeating.
// Same parameters as PanelChainDemo.ino so the two are a fair visual comparison.
const int LINE_WIDTH = 2;
const int GAP_WIDTH = 6;
const int PERIOD = LINE_WIDTH + GAP_WIDTH;
// TEST: raised from 40ms - slower redraws mean fewer visible single-buffer tears/sec
// (see the double-buffer note above). Tune down toward 40 if this reads too choppy,
// or up further if flicker is still visible at 100.
const int FRAME_DELAY_MS = 100;

uint32_t scrollOffset = 0;

// Classic rainbow wheel: pos 0-255 -> a color around the hue circle.
uint16_t colorWheel(uint8_t pos) {
  if (pos < 85) {
    return matrix.color565(pos * 3, 255 - pos * 3, 0);
  } else if (pos < 170) {
    pos -= 85;
    return matrix.color565(255 - pos * 3, 0, pos * 3);
  } else {
    pos -= 170;
    return matrix.color565(0, pos * 3, 255 - pos * 3);
  }
}

void setup() {
  Serial.begin(115200);

  ProtomatterStatus status = matrix.begin();
  Serial.print("Protomatter begin() status: ");
  Serial.println((int)status);
  if (status != PROTOMATTER_OK) {
    for (;;); // Halt if the matrix failed to initialize
  }

  matrix.fillScreen(0);
  matrix.show();
}

void loop() {
  int chainWidth = matrix.width(); // PANEL_RES_X * PANEL_CHAIN

  for (int x = 0; x < chainWidth; x++) {
    uint32_t pos = x + scrollOffset;
    uint16_t color = 0; // black gap

    if (pos % PERIOD < LINE_WIDTH) {
      uint32_t lineIndex = pos / PERIOD;
      color = colorWheel((lineIndex * 47) % 256); // spread of varied rainbow hues per line
    }

    matrix.drawFastVLine(x, 0, PANEL_RES_Y, color);
  }

  matrix.show();

  scrollOffset++;
  delay(FRAME_DELAY_MS);
}
