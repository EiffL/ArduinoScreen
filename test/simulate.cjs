// Runs the compiled firmware in an AVR simulator and checks what the panels show.
//   arduino-cli compile -b arduino:avr:uno --output-dir build firmware/screen
//   cd test && npm install && npm test
const a = require('avr8js'), fs = require('fs'), path = require('path'), assert = require('assert');
const MHZ = 16e6;
const memory = new Uint8Array(32768).fill(255);
for (const line of fs.readFileSync(path.join(__dirname, '../build/screen.ino.hex'), 'utf8').split('\n')) {
  if (line[0] !== ':') continue;
  const h = Buffer.from(line.slice(1).trim(), 'hex');
  if (h[3] === 0) memory.set(h.subarray(4, 4 + h[0]), h[1] << 8 | h[2]);
}
const cpu = new a.CPU(new Uint16Array(memory.buffer), 2048);
new a.AVRTimer(cpu, a.timer0Config); new a.AVRTimer(cpu, a.timer1Config);
const port = new a.AVRIOPort(cpu, a.portBConfig), usart = new a.AVRUSART(cpu, a.usart0Config, MHZ);
let output = ''; usart.onByteTransmit = v => output += String.fromCharCode(v);
const spi = new a.AVRSPI(cpu, a.spiConfig, MHZ);
let bytes = [];
spi.onByte = v => { bytes.push(v); if (bytes.length > 7) bytes.shift(); cpu.addClockEvent(() => spi.completeTransfer(0), spi.transferCycles); };

// Light received by each LED: time on, per colour
let light, shown = null, since = 0, latch = 0, frames = 0;
const reset = () => { light = Array.from({length: 8}, () => Array.from({length: 16}, () => [0, 0, 0])); };
const settle = () => {
  if (!shown) return;
  const time = cpu.cycles - since, row = Math.log2(shown[6]);
  if (shown[6]) for (let k = 0; k < 2; k++) for (let c = 0; c < 3; c++) for (let i = 0; i < 8; i++)
    if (shown[k * 3 + c] >> i & 1) light[row][(1 - k) * 8 + i][2 - c] += time;
};
port.addListener(v => { const l = v & 1; if (l && !latch && bytes.length === 7) { settle(); if (bytes[6] === 1 && !(shown && shown[6] === 1)) frames++; shown = [...bytes]; since = cpu.cycles; } latch = l; });
reset();
const queue = [];
const run = seconds => { const end = cpu.cycles + seconds * MHZ; while (cpu.cycles < end) { a.avrInstruction(cpu); cpu.tick(); if (queue.length && !usart.rxBusy) usart.writeByte(queue.shift()); } };
const send = text => queue.push(...Buffer.from(text));
const picture = (seconds = .03) => {
  reset(); since = cpu.cycles; run(seconds); settle(); since = cpu.cycles;
  return light.map(r => [...r].reverse()).reverse().map(   // the panels are mounted upside down
    r => r.map(p => Math.max(...p) > .02 * seconds * MHZ / 8 ? '#' : '.').join(''));
};
const print = (name, p) => console.log(name + '\n' + p.join('\n') + '\n');
const count = p => p.join('').split('#').length - 1;

run(.3);
let p = picture(); print('Idle', p);
assert.deepStrictEqual(p, ['................', '....########....', '....#.####.#....', '..############..', '....########....', '....#.#..#.#....', '....#.#..#.#....', '................']);
const f0 = frames; run(1); console.log('Refreshes per second:', frames - f0); assert(frames - f0 > 80);

send('W'); run(.62); p = picture(); print('Working', p); assert.strictEqual(p[3], '....#######.....');
send('P'); run(.25); p = picture(); print('Permission', p); assert.strictEqual(p[1], '....##########..'.replace('##########..', '########.#..'));
send('D'); run(.3); print('Done, rising', picture()); run(.4); p = picture(); print('Done, hop', p); assert.strictEqual(p[0], '..#.########.#..');
send('#F42'); run(.1); p = picture(); assert.strictEqual(p[1], '....########....'); send('?'); output = ''; run(.1); assert(output.includes('state=#'));
reset(); since = cpu.cycles; run(.5); settle(); since = cpu.cycles; { const [r, g, b] = light[4][8]; console.log('Colour #F42 gives', [r, g, b].map(v => (v / r * 15).toFixed(1)).join(' ')); assert(Math.abs(g / r * 15 - 4) < .4 && Math.abs(b / r * 15 - 2) < .4); }
send('T'); run(.1); p = picture(); print('Test pattern', p); assert.strictEqual(p[0], '.####...........'); send('D'); run(3); p = picture(); assert.strictEqual(p[0], '................');

output = ''; for (let i = 0; i < 100; i++) send('?'); run(.4); send('?'); run(.4);
assert(output.startsWith('ArduinoScreen 1 state=D\r\n'));
send('W'); let got = 0; for (let i = 0; i < 40; i++) { output = ''; send('xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx?'); run(.02); if (output.includes('state=W')) got++; }
console.log('Full-speed bursts understood:', got, 'of 40'); assert.strictEqual(got, 40);

send('9'); run(.05); reset(); since = cpu.cycles; run(.5); settle(); since = cpu.cycles; const hi = light.flat(2).reduce((x, y) => x + y);
send('0'); run(.05); reset(); since = cpu.cycles; const fr = frames; run(.5); settle(); since = cpu.cycles; const lo = light.flat(2).reduce((x, y) => x + y);
console.log('Brightness 0 / 9:', (lo / hi).toFixed(2), ' refreshes per second at 0:', (frames - fr) * 2); assert(lo < hi * .6);
send('6O'); run(.1); assert.strictEqual(count(picture()), 0);
if (process.argv[2] === 'long') { send('W'); run(21); p = picture(); assert.strictEqual(p[3], '..############..'); console.log('Falls back to idle without the computer'); }
console.log('All checks passed');
