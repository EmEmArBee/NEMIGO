// SPDX-License-Identifier: MPL-2.0
// The sample bank, as app/bank.h reads it: up to 32 slots in one block of signed 8 bit mono at 22168 Hz.
export const RATE = 22168, BYTES = 0x45000, HEAD = 3584, REC = 96, NSLOT = 32, NSLICE = 16;
export const CAPACITY = BYTES - HEAD;               // samples, shared freely by the slots
const MAGIC = 0x32474d4e;                           // "NMG2"
const OLD = { magic: 0x31474d4e, head: 512, slots: 5 };   // "NMG1", NEMIGO 0.1: still read
export const LOOP = 1, SAMPLE = 2;                  // a slot's type

export function encodeBank(slots) {                 // slots: up to 32 x (null | {pcm: Int8Array, name, type, bars, root, loop, loopStart, loopEnd, slices})
  const total = HEAD + slots.reduce((n, s) => n + (s ? s.pcm.length : 0), 0);
  if (total > BYTES) throw new Error(`too many samples: ${((total - BYTES) / RATE).toFixed(1)} s over`);
  const out = new Uint8Array(total), v = new DataView(out.buffer);
  v.setUint32(0, MAGIC, true);
  v.setUint32(4, total, true);
  let off = HEAD;
  slots.forEach((s, i) => {
    if (!s) return;
    const r = 8 + i * REC, len = s.pcm.length;
    v.setUint32(r, off, true);
    v.setUint32(r + 4, len, true);
    out[r + 8] = s.bars; out[r + 9] = s.root; out[r + 10] = s.loop ? 1 : 0; out[r + 11] = s.type || 0;
    v.setUint32(r + 12, Math.min(s.loopStart || 0, Math.max(0, len - 17)), true);
    for (let k = 0; k < NSLICE; k++) v.setUint32(r + 16 + 4 * k, Math.min(s.slices[k] || 0, len - 1), true);
    v.setUint32(r + 92, s.loopEnd > 0 && s.loopEnd <= len ? s.loopEnd : 0, true);
    [...(s.name || "").toUpperCase().slice(0, 12)].forEach((c, k) => { out[r + 80 + k] = c.charCodeAt(0) & 127; });
    out.set(new Uint8Array(s.pcm.buffer, s.pcm.byteOffset, len), off);
    off += len;
  });
  return out;
}

export function decodeBank(b) {
  const slots = Array(NSLOT).fill(null);
  if (b.length < OLD.head) return slots;
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const magic = v.getUint32(0, true), old = magic === OLD.magic;
  if (!old && magic !== MAGIC) return slots;
  const head = old ? OLD.head : HEAD;
  for (let i = 0; i < (old ? OLD.slots : NSLOT); i++) {
    const r = 8 + i * REC, off = v.getUint32(r, true), len = v.getUint32(r + 4, true);
    if (len < 32 || off < head || off + len > b.length) continue;
    let name = "";
    for (let k = 0; k < 12 && b[r + 80 + k]; k++) name += String.fromCharCode(b[r + 80 + k]);
    slots[i] = {
      pcm: new Int8Array(b.slice(off, off + len).buffer), name, type: b[r + 11], bars: b[r + 8], root: b[r + 9], loop: !!b[r + 10],
      loopStart: v.getUint32(r + 12, true), loopEnd: (!old && v.getUint32(r + 92, true)) || len,
      slices: Array.from({ length: NSLICE }, (_, k) => v.getUint32(r + 16 + 4 * k, true)),
    };
  }
  return slots;
}

export function to8bit(x, normalize = true) {       // floats -1..1
  let peak = 0;
  if (normalize) for (const s of x) peak = Math.max(peak, Math.abs(s));
  const g = normalize && peak ? 127 / peak : 127;
  return Int8Array.from(x, (s) => Math.max(-127, Math.min(127, Math.round(s * g))));
}

export const equalSlices = (len) => Array.from({ length: NSLICE }, (_, i) => Math.floor(len / NSLICE) * i);

export function autoSlices(pcm) {                   // the sharpest rises in level (as app/bank.h slice_auto)
  const W = 256, n = Math.floor(pcm.length / W), gap = Math.floor(pcm.length / 40 / W) + 1;
  const onset = new Array(n).fill(0);
  for (let w = 0, prev = 0; w < n; w++) {
    let e = 0;
    for (let i = 0; i < W; i++) e += Math.abs(pcm[w * W + i]);
    onset[w] = Math.max(0, e - prev);
    prev = e;
  }
  const pick = [0];
  while (pick.length < NSLICE) {
    let best = 0, at = 0;
    for (let w = 1; w < n; w++)
      if (onset[w] > best && !pick.some((p) => Math.abs(w - Math.floor(p / W)) < gap)) { best = onset[w]; at = w; }
    if (best < W) break;
    pick.push(at * W);
  }
  while (pick.length < NSLICE) {
    let longLen = 0, longAt = 0;
    for (const p of pick) {
      const next = Math.min(pcm.length, ...pick.filter((q) => q > p));
      if (next - p > longLen) { longLen = next - p; longAt = p; }
    }
    pick.push(longAt + Math.floor(longLen / 2));
  }
  return pick.sort((a, b) => a - b);
}

export function guessBars(len) {                    // the bar count that puts the tempo nearest 120..170
  const s = len / RATE;
  return [1, 2, 4, 8].reduce((best, b) => Math.abs(Math.log((b * 240 / s) / 140)) < Math.abs(Math.log((best * 240 / s) / 140)) ? b : best, 1);
}
