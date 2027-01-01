/*
 * ArduinoScreen: shows what Claude Code is doing on two 8x8 RGB panels.
 *
 * Commands, over USB or Bluetooth at 115200 baud, one character each:
 *   W working   P needs permission   D done   I idle   O off
 *   0-9 brightness   ? status   T test pattern (F at the top left; red, green, blue)
 *   Sa-So play one idle scene over and over, in the order of the list below
 *   #RGB crab in that colour, one hexadecimal digit each (see tools/color_picker.py)
 * Line endings are ignored. The computer repeats the state every few seconds; if it
 * stops while working or waiting, the display goes back to idle. When idle, the crab
 * stands dim and now and then plays a little scene.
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
  {15,0,0}, {0,15,0}, {0,0,15},     // pure colours for the test pattern
  {0,2,12}, {1,9,0}, {12,6,0}, {7,5,4}};   // for the idle scenes; not yet tuned by eye
const uint8_t DIM = 1, FULL = 2, RED = 3, BLUE = 6, GREEN = 7, YELLOW = 8, WHITE = 9, PICKED = 255;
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
const uint16_t LEFT_EYE = 0b0000010000000000, RIGHT_EYE = 0b0000000000100000;   // dark, lit when shut
const uint16_t LEFT_CLAW = 0b0010000000000000, RIGHT_CLAW = 0b0000000000000100;
const uint8_t LEFT_UP = 1, RIGHT_UP = 2, LEFT_SHUT = 4, RIGHT_SHUT = 8, BLINK = LEFT_SHUT | RIGHT_SHUT;

const uint16_t FEET[] PROGMEM = {                     // bottom row: standing, two steps
  0b0000101001010000, 0b0000100001000000, 0b0000001000010000};

// y: moved down by this many LEDs, x: to the right; lean moves all but the legs
void drawCrab(int8_t y, uint8_t pose, uint8_t colour = FULL, int8_t x = 0, int8_t lean = 0, uint8_t step = 0) {
  for (uint8_t r = 0; r < H; r++) {
    uint16_t bits = pgm_read_word(r == H - 1 ? &FEET[step] : &CRAB[r]);
    if (r == EYE_ROW) {
      if (pose & LEFT_SHUT) bits |= LEFT_EYE;
      if (pose & RIGHT_SHUT) bits |= RIGHT_EYE;
    }
    if (r >= CLAW_TOP && r <= CLAW_BOTTOM) {
      if (pose & LEFT_UP) bits |= LEFT_CLAW;
      if (pose & RIGHT_UP) bits |= RIGHT_CLAW;
    }
    drawRow(r < 6 ? x + lean : x, r + y, bits, W, colour);
  }
}

// ------------------------------------------------------------- idle scenes
// Designed in simulator/animations.html, and drawn the same way; times in milliseconds.
enum Scene : uint8_t {WINK, LOOK, STROLL, SNOOZE, BUBBLES, STRETCH, BUTTERFLY, SNOWFALL,
                      UMBRELLA, TIDE, FISHING, TEA, MUSIC, FRIEND, NIGHT, SCENES};
const uint16_t SCENE_TIME[SCENES] PROGMEM = {4000, 5000, 5200, 6000, 6000, 5000, 8000, 8000,
                                             4000, 8000, 8000, 6000, 4800, 8000, 8000};
const uint16_t CALM = 1 << SNOOZE | 1 << NIGHT;       // the dim ones
// In these the crab stands at the left, so it walks there first and back afterwards
const uint16_t AT_LEFT = CALM | 1 << FISHING | 1 << TEA | 1 << MUSIC | 1 << FRIEND;
const uint16_t WALK_TIME = 375;

const uint8_t SMALL_Z[] PROGMEM = {0b110, 0b010, 0b011};
const uint8_t BIG_Z[] PROGMEM = {0b1111, 0b0010, 0b0100, 0b1111};
const uint8_t WINGS[][2] PROGMEM = {{0b101, 0b010}, {0b010, 0b010}};
const uint8_t FISH[] PROGMEM = {0b010, 0b111, 0b010, 0b101};
const uint8_t MUG[] PROGMEM = {0b1110, 0b1111, 0b1110};
const uint8_t NOTE[] PROGMEM = {0b011, 0b010, 0b010, 0b110};
const uint8_t SMALL_CRAB[] PROGMEM = {0b11111, 0b10101, 0b11111};
const uint8_t MOON[] PROGMEM = {0b011, 0b110, 0b110, 0b011};
const uint8_t PILE[] PROGMEM = {7, 9, 5, 10, 6, 8, 4, 11};       // where snow lands on the head
const uint8_t STARS[][2] PROGMEM = {{10,1}, {11,4}, {15,5}, {13,6}, {10,7}, {0,0}, {15,1}};
// Random starting points of bubbles, flakes, drops and stars, out of 256
const uint8_t PHASE[] PROGMEM = {42, 148, 200, 148, 128, 15, 6, 76, 0, 167, 94, 199, 244, 202, 175};
const uint8_t SNOW_PHASE[] PROGMEM = {162, 215, 99, 33, 133, 36, 208, 250, 223, 98, 0};

void put(int8_t x, int8_t y, uint8_t colour) {
  if (x >= 0 && x < W && y >= 0 && y < H) canvas[y][x] = colour;
}
void drawSprite(const uint8_t *rows, uint8_t height, uint8_t width, int8_t x, int8_t y, uint8_t colour) {
  for (uint8_t r = 0; r < height; r++) drawRow(x, y + r, pgm_read_byte(rows + r), width, colour);
}
bool during(uint16_t t, uint16_t a, uint16_t b) { return t >= a && t < b; }
uint8_t blinkAt(uint16_t t, uint16_t a) { return during(t, a, a + 200) ? BLINK : 0; }
uint8_t flip(uint16_t t, uint16_t every) { return t / every & 1; }
int8_t ramp(uint16_t t, uint16_t a, uint16_t b, uint8_t n) {     // from 0 at a to n at b
  if (t <= a) return 0;
  if (t >= b) return n;
  return ((uint32_t)(t - a) * n + (b - a) / 2) / (b - a);
}
// Where something that crosses the display `times` times per scene is, out of 256
uint8_t travel(const uint8_t *phase, uint16_t t, uint8_t times, uint16_t length) {
  return pgm_read_byte(phase) + (uint32_t)t * times * 256 / length;
}

void drawScene(uint8_t scene, uint16_t t) {
  switch (scene) {
    case WINK:
      drawCrab(0, (during(t, 2000, 2500) ? RIGHT_SHUT : blinkAt(t, 800)) |
                  (during(t, 1900, 3000) && !flip(t - 1900, 200) ? RIGHT_UP : 0));
      break;
    case LOOK:
      drawCrab(0, blinkAt(t, 1300) | blinkAt(t, 2800) | blinkAt(t, 4000) | blinkAt(t, 4350), FULL, 0,
               during(t, 800, 1900) ? -1 : during(t, 2300, 3400) ? 1 : 0);
      break;
    case STROLL: {                       // out at the right, back in at the left
      uint8_t n = t < 1600 ? 0 : min((t - 1600) / 125, 25);
      drawCrab(0, blinkAt(t, 700), FULL, n < 13 ? n : n - 25, 0, n && n < 25 ? n % 2 + 1 : 0);
      break;
    }
    case SNOOZE:
      drawCrab(flip(t, 1500), BLINK, DIM, -3);
      if (during(t, 300, 2600)) drawSprite(SMALL_Z, 3, 3, 10, 4 - ramp(t, 300, 2600, 3), WHITE);
      if (during(t, 2600, 5800)) drawSprite(BIG_Z, 4, 4, 12, 3 - ramp(t, 2600, 5800, 7), WHITE);
      break;
    case BUBBLES:
      for (uint8_t k = 0; k < 8; k++) {
        uint8_t u = travel(PHASE + k, t, 1 + k % 2, 6000);
        int8_t wobble = sin(u * (12 / 256.0) + k) > .5;
        put(k < 4 ? k % 3 + wobble : 15 - k % 3 - wobble, 8 - (u * 9 + 128) / 256, BLUE);
      }
      drawCrab(0, blinkAt(t, 1500) | blinkAt(t, 4500));
      break;
    case STRETCH: {
      bool tall = during(t, 1700, 3100);
      drawCrab(tall ? -1 : during(t, 1000, 1700), (tall ? LEFT_UP | RIGHT_UP : 0) |
               (during(t, 1200, 2900) ? BLINK : blinkAt(t, 4000)));
      if (tall) drawRow(0, 7, pgm_read_word(&FEET[0]), W, FULL);
      break;
    }
    case BUTTERFLY: {
      bool sits = during(t, 2500, 5000);
      int8_t x = 16 - ramp(t, 0, 2500, 10) - ramp(t, 5000, 7500, 10);
      drawCrab(1, blinkAt(t, 3200) | blinkAt(t, 3600) | blinkAt(t, 7600), FULL, 0,
               during(t, 500, 1800) ? 1 : during(t, 5800, 7300) ? -1 : 0);
      drawSprite(WINGS[flip(t, sits ? 500 : 120)], 2, 3, x, x > 11 || x < 2 ? flip(t, 240) * 2 : 0, YELLOW);
      break;
    }
    case SNOWFALL: {
      for (uint8_t k = 0; k < 11; k++)
        put(k * 7 % 16, (travel(SNOW_PHASE + k, t, 2 + k % 2, 8000) * 9 + 128) / 256 - 1, WHITE);
      bool shake = during(t, 6000, 6800);
      drawCrab(0, shake ? BLINK : blinkAt(t, 2000) | blinkAt(t, 4500), FULL, 0, shake ? (flip(t, 120) ? 1 : -1) : 0);
      if (t < 6000)
        for (uint8_t i = 0; i < min(t / 667, 8); i++) put(pgm_read_byte(&PILE[i]), 0, WHITE);
      else if (t < 6600)                 // the pile flies off to both sides
        for (uint8_t d = 0; d < 3; d++) {
          uint8_t r = (t - 6000) / 111 + d, y = d + r * 3 / 5;
          put(3 - r, y, WHITE);
          put(12 + r, y, WHITE);
        }
      break;
    }
    case UMBRELLA:
      for (uint8_t k = 0; k < 8; k++) {
        uint8_t edge = k % 4 / 2;        // rain only falls beside the umbrella
        put(k % 2 ? 15 - edge : edge, (travel(PHASE + 7 + k, t, 4 + k % 2, 4000) * 9 + 128) / 256 - 1, BLUE);
      }
      drawCrab(2, RIGHT_UP | blinkAt(t, 1500), FULL, -1);
      put(12, 2, WHITE);
      drawRow(4, 0, 0b11111111, 8, RED);
      drawRow(2, 1, 0b111111111111, 12, RED);
      break;
    case TIDE: {
      float height = 2.8 - 1.8 * cos(t * (PI / 4000));
      drawCrab(0, height > 3.6 ? LEFT_UP | RIGHT_UP : blinkAt(t, 800) | blinkAt(t, 7000));
      for (uint8_t x = 0; x < W; x++)
        for (int8_t y = lround(8 - height + .6 * sin(x * .8 + t * (PI / 1000))); y < H; y++) put(x, y, BLUE);
      break;
    }
    case FISHING: {
      int8_t out = ramp(t, 3800, 4300, 5) - ramp(t, 6200, 6500, 5);
      bool bite = during(t, 2800, 3800) && flip(t, 200);
      drawCrab(during(t, 4400, 5600) && flip(t, 200) ? -1 : 0, RIGHT_UP | blinkAt(t, 1200) | blinkAt(t, 5800), FULL, -3);
      drawRow(11, 0, 0b111, 3, WHITE);   // rod and line
      for (uint8_t y = 1; y < (out ? 7 - out : 5); y++) put(13, y, WHITE);
      if (out) drawSprite(FISH, 4, 3, 12, 7 - out, GREEN);
      else put(13, bite ? 6 : 5, RED);
      for (uint8_t x = 10; x < W; x++) {
        if (!bite || x != 13) put(x, 6, BLUE);
        put(x, 7, BLUE);
      }
      break;
    }
    case TEA: {
      bool sip = during(t, 3000, 4600);
      drawCrab(0, sip ? BLINK : blinkAt(t, 1400) | blinkAt(t, 5200), FULL, -3);
      if (!sip)                          // steam
        for (uint8_t i = 0; i < 4; i++)
          if ((i + t / 250) % 4) put(12 + ((t / 500 + i) & 1), 4 - i, DIM);
      drawSprite(MUG, 3, 4, sip ? 7 : 11, sip ? 3 : 5, WHITE);
      break;
    }
    case MUSIC: {
      uint8_t beat = flip(t, 400);
      drawCrab(0, during(t, 1600, 3200) ? BLINK : 0, FULL, -3, beat, beat + 1);
      for (uint8_t k = 0; k < 2; k++) {
        uint16_t u = (t + k * 2400) % 4800;
        drawSprite(NOTE, 4, 3, 12 + flip(u, 600), 8 - (int8_t)((u + 200) / 400), k ? YELLOW : GREEN);
      }
      break;
    }
    case FRIEND: {
      int8_t x = 16 - ramp(t, 1000, 2000, 5) + ramp(t, 5600, 6600, 5);
      bool walks = during(t, 1000, 2000) || during(t, 5600, 6600), wave = during(t, 2300, 5300);
      drawCrab(0, (wave && flip(t, 250) ? RIGHT_UP : 0) | blinkAt(t, 400) | blinkAt(t, 5500) | blinkAt(t, 7300), FULL, -3);
      int8_t y = wave && !flip(t, 250) ? 3 : 4;
      drawSprite(SMALL_CRAB, 3, 5, x, y, YELLOW);
      drawRow(x, y + 3, walks && flip(t, 120) ? 0b01010 : 0b10001, 5, YELLOW);
      break;
    }
    case NIGHT:
      for (uint8_t k = 0; k < 7; k++)
        if (travel(PHASE + k, t, 2, 8000) < 166) put(pgm_read_byte(&STARS[k][0]), pgm_read_byte(&STARS[k][1]), WHITE);
      drawCrab(0, blinkAt(t, 1500) | blinkAt(t, 6500), DIM, -3);
      drawSprite(MOON, 4, 3, 12, 0, YELLOW);
      if (during(t, 4000, 5000))         // a shooting star
        for (uint8_t i = 0; i < 4; i++) put(11 - (int8_t)((t - 4000) * 2 / 125) + i, 0, WHITE);
      break;
  }
}

// ------------------------------------------------------------------ states
const uint32_t HOST_TIMEOUT = 20000;    // no word from the computer
const uint32_t DONE_TIME = 30000;       // then idle
const uint32_t SCENE_GAP_MIN = 45000, SCENE_GAP_MAX = 75000;   // between two idle scenes
const uint32_t CALM_TIME = 1800000;     // idle this long: only the dim scenes

char state = 'I';
uint32_t stateStart = 0, lastCommand = 0;

uint8_t scene = 0;
bool playing = false;
uint32_t sceneStart = SCENE_GAP_MIN;    // of this scene or the next, counted from stateStart

void setState(char s) {
  if (s == state) return;
  state = s;
  stateStart = millis();
  playing = false;
  randomSeed(micros());                 // commands arrive at unpredictable moments
  sceneStart = random(SCENE_GAP_MIN, SCENE_GAP_MAX);
}

// Picks a scene at random, without repeats until all have been played
uint8_t pickScene(bool calm) {
  static uint16_t played = 0;
  uint16_t choice = calm ? CALM : (1U << SCENES) - 1;
  if (!(choice & ~played)) played &= ~choice;
  uint8_t n;
  do n = random(SCENES); while (!((choice & ~played) >> n & 1));
  played |= 1 << n;
  return n;
}

void drawIdle(uint32_t t) {
  if (t >= sceneStart) {
    if (!playing) { scene = pickScene(t > CALM_TIME); playing = true; }
    uint16_t length = pgm_read_word(&SCENE_TIME[scene]), walk = AT_LEFT >> scene & 1 ? WALK_TIME : 0;
    uint32_t u = t - sceneStart;
    if (u < length + 2 * walk) {
      uint8_t colour = CALM >> scene & 1 ? DIM : FULL;
      if (u < walk) drawCrab(0, 0, colour, -1 - (int8_t)(u / 125), 0, u / 125 % 2 + 1);
      else if (u < walk + length) drawScene(scene, u - walk);
      else drawCrab(0, 0, colour, (int8_t)((u - walk - length) / 125) - 2, 0, (u - walk - length) / 125 % 2 + 1);
      return;
    }
    playing = false;
    sceneStart = t + random(SCENE_GAP_MIN, SCENE_GAP_MAX);
  }
  drawCrab(0, t % 5000 < 250 ? BLINK : 0, DIM);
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
    case 'S': drawScene(scene, t % pgm_read_word(&SCENE_TIME[scene])); break;
    case 'I': drawIdle(t); break;
  }
}

void handle(char c) {
  static uint8_t digits = 0;           // still to come after #
  static bool sceneNext = false;       // S was received
  static char last = 0;
  if (sceneNext) {
    sceneNext = false;
    uint8_t n = (c | 32) - 'a';
    if (n >= SCENES) return;
    if (state != 'S' || n != scene) { state = 0; setState('S'); scene = n; }
    last = 'S';
    lastCommand = millis();
    return;
  }
  if (digits) {
    if (!isxdigit(c)) { digits = 0; return; }
    picked[3 - digits] = c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
    if (!--digits) { setState('#'); lastCommand = millis(); }
    return;
  }
  if (c == '#') { digits = 3; return; }
  if (c >= 'a' && c <= 'z') c -= 32;
  if (c == 'S') { sceneNext = true; return; }
  if (strchr("WPDIOT", c) && c) {
    // The computer keeps repeating D; only a new state restarts the hops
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
  if ((state == 'W' || state == 'P' || state == '#' || state == 'S') && now - lastCommand > HOST_TIMEOUT) setState('I');
  if (state == 'D' && t > DONE_TIME) setState('I');
  static uint32_t nextFrame = 0;
  if ((int32_t)(now - nextFrame) >= 0) {
    nextFrame = now + 40;
    draw(millis() - stateStart);
    show();
  }
}
