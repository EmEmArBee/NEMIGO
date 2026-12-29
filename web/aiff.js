// SPDX-License-Identifier: MPL-2.0
// AIFF and AIFF-C (uncompressed), which Chrome and Edge cannot decode. -> {rate, data: Float32Array, mono} or null
export function decodeAIFF(buf) {
  const v = new DataView(buf), id = (o) => String.fromCharCode(...new Uint8Array(buf, o, 4));
  if (buf.byteLength < 12 || id(0) !== "FORM" || !["AIFF", "AIFC"].includes(id(8))) return null;
  let comm, ssnd;
  for (let o = 12; o + 8 <= buf.byteLength; ) {
    const size = v.getUint32(o + 4);
    if (id(o) === "COMM") comm = {
      channels: v.getUint16(o + 8), frames: v.getUint32(o + 10), bits: v.getUint16(o + 14),
      // the rate is an 80 bit float: exponent, then a 64 bit mantissa
      rate: (v.getUint32(o + 18) * 2 ** 32 + v.getUint32(o + 22)) * 2 ** ((v.getUint16(o + 16) & 0x7fff) - 16383 - 63),
      type: id(8) === "AIFC" ? id(o + 26) : "NONE",
    };
    if (id(o) === "SSND") ssnd = { at: o + 16 + v.getUint32(o + 8), end: Math.min(buf.byteLength, o + 8 + size) };
    o += 8 + size + (size & 1);
  }
  if (!comm || !ssnd || !comm.channels || !comm.rate) throw new Error("this AIFF file is incomplete");
  const { channels, bits, type } = comm;
  const float = type.toLowerCase() === "fl32", little = type === "sowt";
  if (!float && !little && type !== "NONE" && type !== "twos") throw new Error(`compressed AIFF (${type}) is not supported`);
  const bytes = float ? 4 : Math.ceil(bits / 8);
  if (bytes < 1 || bytes > 4) throw new Error(`${bits} bit AIFF is not supported`);
  const frames = Math.min(comm.frames, Math.floor((ssnd.end - ssnd.at) / (bytes * channels)));
  const data = new Float32Array(frames);
  for (let i = 0, o = ssnd.at; i < frames; i++) {
    for (let c = 0; c < channels; c++, o += bytes) {
      let x;
      if (float) x = v.getFloat32(o);
      else {
        let n = 0;                                   // left-justified into 32 bits, sign and all
        for (let k = 0; k < bytes; k++) n |= v.getUint8(o + (little ? bytes - 1 - k : k)) << (24 - 8 * k);
        x = n / 2147483648;
      }
      data[i] += x / channels;
    }
  }
  return { rate: comm.rate, data };
}
