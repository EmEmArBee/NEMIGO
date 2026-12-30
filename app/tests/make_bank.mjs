// SPDX-License-Identifier: MPL-2.0
// A synthetic two-slot bank for the simulator: node app/tests/make_bank.mjs OUT.nmg
import { writeFileSync } from "node:fs";
import * as B from "../../web/bank.js";
const beat = new Float32Array(B.RATE * 2);          // one bar at 120 BPM: kick, hat, snare, hat ...
let seed = 7;
const noise = () => ((seed = (seed * 16807) % 2147483647) / 1073741823.5) - 1;
for (let k = 0; k < 8; k++) {
  const at = k * beat.length / 8;
  for (let i = 0; i < 4000; i++) {
    const env = Math.exp(-i / (k % 2 ? 300 : 1100));
    beat[at + i] += env * (k % 4 === 0 ? Math.sin(2 * Math.PI * 70 * i / B.RATE) : noise() * (k % 2 ? 0.35 : 0.8));
  }
}
const tone = Float32Array.from({ length: B.RATE }, (_, i) =>
  0.5 * Math.sin(2 * Math.PI * 261.63 * i / B.RATE) + 0.2 * Math.sin(2 * Math.PI * 523.25 * i / B.RATE));
const slot = (x, name, loop, type) => { const pcm = B.to8bit(x); return { pcm, name, type, bars: 1, root: 60, loop, loopStart: 0, loopEnd: pcm.length, slices: B.autoSlices(pcm) }; };
const bank = B.encodeBank([slot(beat, "BEAT", false, B.LOOP), slot(tone, "TONE C4", true, B.SAMPLE)]);
const back = B.decodeBank(bank);
if (back[0].pcm.length !== beat.length || back[1].name !== "TONE C4" || back[2]) throw new Error("bank round trip");
writeFileSync(process.argv[2], bank);
