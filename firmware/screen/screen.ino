/*
 * ArduinoScreen: shows what Claude Code is doing on two 8x8 RGB panels.
 *
 * Commands, over USB or Bluetooth at 115200 baud, one character each:
 *   W working   P needs permission   D done   I idle   O off
 *   0-9 brightness   ? status   T test pattern (F at the top left; red, green, blue)
 *   #RGB crab in that colour, one hexadecimal digit each (see tools/color_picker.py)
 * Line endings are ignored. The computer repeats the state every few seconds; if it
 * stops while working or waiting, the display goes back to idle.
 *
 * Board: DFRobot Bluno (ATmega328P). Panels: D11 data, D13 clock, D8 latch.
 */
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <string.h>

const uint8_t W = 16, H = 8;
const bool ROTATED = true;          // the panels are mounted upside down in the case

// ---------------------------------------------------------------- colours
// Red, green, blue, 0-15 each. The orange was picked by eye on the panels with
// tools/color_picker.py; the dim one is exactly a third of it, to keep the same hue.
const uint8_t COLOURS[][3] PROGMEM = {
  {0,0,0}, {5,1,0}, {15,3,0},
  {15,0,0}, {0,15,0}, {0,0,15}};    // pure colours for the test pattern
const uint8_t DIM = 1, FULL = 2, PICKED = 255;
uint8_t picked[3];                  // set by the # command

uint8_t canvas[H][W];               // colour number of each LED

// --------------------------------------------------------- panel refreshing
// One row and one brightness bit per interrupt, so interrupts are never blocked for
// long. Bits 0-3 of a level are shown for 1, 2, 4 and 8 units of time, then the row
// stays dark for `darkUnits` to limit the current.
const uint8_t BITS = 4;
const uint16_t UNIT = 80;           // timer ticks of 0.5 us
uint8_t planes[2][H][BITS][6];         // bytes in sending order: B G R, B G R
volatile uint8_t front = 0;
volatile bool swapWanted = false;
volatile uint8_t darkUnits = 14;

inline void spiSend(uint8_t b) { SPDR = b; while (!(SPSR & _BV(SPIF))); }

ISR(TIMER1_COMPA_vect) {
  static uint8_t row = 0, bit = 0;
  PORTB &= ~_BV(PB0);
  if (bit < BITS) {
    const uint8_t *p = planes[front][row][bit];
    for (uint8_t i = 0; i < 6; i++) spiSend(p[i]);
    spiSend(1 << row);
    OCR1A = (UNIT << bit) - 1;
    bit++;
  } else {
    for (uint8_t i = 0; i < 7; i++) spiSend(0);
    OCR1A = UNIT * darkUnits - 1;
    bit = 0;
    if (++row == H) {
      row = 0;
      if (swapWanted) { front ^= 1; swapWanted = false; }
    }
  }
  PORTB |= _BV(PB0);
}

void beginPanels() {
  DDRB |= _BV(PB0) | _BV(PB2) | _BV(PB3) | _BV(PB5);  // latch, SS, data, clock
  SPCR = _BV(SPE) | _BV(MSTR);
  SPSR = _BV(SPI2X);                                  // 8 MHz
  TCCR1A = 0;
  TCCR1B = _BV(WGM12) | _BV(CS11);                    // count to OCR1A, 16 MHz / 8
  OCR1A = UNIT - 1;
  TIMSK1 = _BV(OCIE1A);
}

void show() {
  while (swapWanted) {}
  uint8_t back = front ^ 1;
  memset(planes[back], 0, sizeof planes[back]);
  for (uint8_t y = 0; y < H; y++)
    for (uint8_t x = 0; x < W; x++) {
      uint8_t colour = canvas[y][x];
      if (!colour) continue;
      uint8_t row = ROTATED ? H - 1 - y : y, col = ROTATED ? W - 1 - x : x;
      uint8_t panel = col < 8 ? 3 : 0;                // the far panel is sent first
      for (uint8_t c = 0; c < 3; c++) {
        uint8_t level = colour == PICKED ? picked[c] : pgm_read_byte(&COLOURS[colour][c]);
        for (uint8_t b = 0; b < BITS; b++)
          if (level >> b & 1) planes[back][row][b][panel + 2 - c] |= 1 << (col & 7);
      }
    }
  swapWanted = true;
}

// ---------------------------------------------------------------- pictures
const uint8_t SPARK[][7] PROGMEM = {                  // 7x7, leftmost LED = bit 6
  {0, 0, 0, 0b0001000, 0, 0, 0},
  {0, 0, 0b0001000, 0b0011100, 0b0001000, 0, 0},
  {0, 0b0001000, 0b0001000, 0b0111110, 0b0001000, 0b0001000, 0},
  {0, 0b0101010, 0b0011100, 0b0111110, 0b0011100, 0b0101010, 0},
  {0b0001000, 0b0101010, 0b0011100, 0b1111111, 0b0011100, 0b0101010, 0b0001000},
  {0b1001001, 0b0101010, 0b0011100, 0b1111111, 0b0011100, 0b0101010, 0b1001001}};
const uint8_t SPARK_ORDER[] PROGMEM = {0, 1, 2, 3, 4, 5, 4, 3, 2, 1};

void drawRow(int8_t x, int8_t y, uint16_t bits, uint8_t width, uint8_t colour) {
  if (y < 0 || y >= H) return;
  for (uint8_t i = 0; i < width; i++) {
    int8_t cx = x + i;
    if ((bits >> (width - 1 - i) & 1) && cx >= 0 && cx < W) canvas[y][cx] = colour;
  }
}

void drawSpark(uint32_t t) {
  uint8_t shape = pgm_read_byte(&SPARK_ORDER[t / 143 % 10]);
  for (uint8_t y = 0; y < 7; y++) drawRow(4, y, pgm_read_byte(&SPARK[shape][y]), 7, FULL);
}

// The crab, drawn on the whole display with simulator/crab.html; leftmost LED = bit 15
const uint16_t CRAB[H] PROGMEM = {
  0b0000000000000000,
  0b0000111111110000,
  0b0000101111010000,
  0b0001111111111000,
  0b0001111111111000,
  0b0000111111110000,
  0b0000101001010000,
  0b0000101001010000};
const uint8_t EYE_ROW = 2, CLAW_TOP = 1, CLAW_BOTTOM = 2;
const uint16_t EYES = 0b0000010000100000;             // dark, lit in a blink
const uint16_t LEFT_CLAW = 0b0010000000000000, RIGHT_CLAW = 0b0000000000000100;
const uint8_t LEFT_UP = 1, RIGHT_UP = 2, BLINK = 4;

void drawCrab(int8_t down, uint8_t pose, uint8_t colour) {   // moved down by this many LEDs
  for (uint8_t y = 0; y < H; y++) {
    uint16_t bits = pgm_read_word(&CRAB[y]);
    if (y == EYE_ROW && (pose & BLINK)) bits |= EYES;
    if (y >= CLAW_TOP && y <= CLAW_BOTTOM) {
      if (pose & LEFT_UP) bits |= LEFT_CLAW;
      if (pose & RIGHT_UP) bits |= RIGHT_CLAW;
    }
    drawRow(0, y + down, bits, W, colour);
  }
}

// ------------------------------------------------------------------ states
const uint32_t HOST_TIMEOUT = 20000;    // no word from the computer
const uint32_t DONE_TIME = 30000;       // then idle
const uint32_t SLEEP_TIME = 600000;     // idle this long: dark

char state = 'I';
uint32_t stateStart = 0, lastCommand = 0;

void setState(char s) {
  if (s != state) { state = s; stateStart = millis(); }
}

void draw(uint32_t t) {
  memset(canvas, 0, sizeof canvas);
  switch (state) {
    case 'W': drawSpark(t); break;
    case 'P':                            // waves one claw, then the other
      drawCrab(0, (t / 1200 & 1) ? (t / 200 & 1 ? LEFT_UP : 0)
                                 : (t / 200 & 1 ? RIGHT_UP : 0), FULL);
      break;
    case 'D':
      if (t < 600)       drawCrab(7 - t * 7 / 600, LEFT_UP | RIGHT_UP, FULL);
      else if (t < 3000) drawCrab((t - 600) % 800 < 400 ? -1 : 0, LEFT_UP | RIGHT_UP, FULL);
      else               drawCrab(0, t % 3000 < 200 ? BLINK : 0, FULL);
      break;
    case '#': drawCrab(0, 0, PICKED); break;
    case 'T':
      for (uint8_t y = 0; y < 7; y++) drawRow(1, y, y == 0 ? 0b1111 : y == 3 ? 0b1110 : 0b1000, 4, FULL);
      for (uint8_t i = 0; i < 3; i++)
        for (uint8_t y = 2; y < 5; y++) drawRow(7 + 3 * i, y, 0b11, 2, FULL + 1 + i);
      break;
    case 'I':
      if (t < SLEEP_TIME) drawCrab(0, t % 5000 < 250 ? BLINK : 0, DIM);
      break;
  }
}

void handle(char c) {
  static uint8_t digits = 0;           // still to come after #
  if (digits) {
    if (!isxdigit(c)) { digits = 0; return; }
    picked[3 - digits] = c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
    if (!--digits) { setState('#'); lastCommand = millis(); }
    return;
  }
  if (c == '#') { digits = 3; return; }
  if (c >= 'a' && c <= 'z') c -= 32;
  if (strchr("WPDIOT", c) && c) {
    // The computer keeps repeating D; only a new state restarts the hops
    static char last = 0;
    if (c != last || c == 'W' || c == 'P' || c == 'O' || c == 'T') setState(c);
    last = c;
    lastCommand = millis();
  } else if (c >= '0' && c <= '9') {
    darkUnits = 2 + (uint8_t)('9' - c) * 4;
  } else if (c == '?') {
    Serial.print(F("ArduinoScreen 1 state="));
    Serial.println(state);
  }
}

void setup() {
  Serial.begin(115200);
  beginPanels();
}

void loop() {
  while (Serial.available()) handle(Serial.read());
  uint32_t now = millis(), t = now - stateStart;
  if ((state == 'W' || state == 'P' || state == '#') && now - lastCommand > HOST_TIMEOUT) setState('I');
  if (state == 'D' && t > DONE_TIME) setState('I');
  static uint32_t nextFrame = 0;
  if ((int32_t)(now - nextFrame) >= 0) {
    nextFrame = now + 40;
    draw(millis() - stateStart);
    show();
  }
}
