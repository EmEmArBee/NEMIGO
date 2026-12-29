// SPDX-License-Identifier: MPL-2.0
// The web page's own transfer code against the simulator: node app/tests/usb.mjs app/build/host/nemigo_host BANK.nmg
import { spawn } from "node:child_process";
import { readFileSync } from "node:fs";
import { createInterface } from "node:readline";
import { Companion } from "../../web/companion.js";

const sim = spawn(process.argv[2], ["--serve", "/tmp"], { stdio: ["pipe", "pipe", "inherit"] });
let listener, pending;
createInterface({ input: sim.stdout }).on("line", (l) => {
  if (l.startsWith("sx ")) listener?.({ data: Uint8Array.from(l.slice(3).match(/[0-9a-f]{2}/gi), (h) => parseInt(h, 16)) });
});
const run = (line) => sim.stdin.write(line + "\nrun 5\n");
const input = { addEventListener: (_, f) => { listener = f; }, removeEventListener: () => {} };
const output = { send: (b) => run("sx " + Array.from(b, (x) => x.toString(16).padStart(2, "0")).join("")) };
sim.stdin.write("run 700\n");
const fm1 = new Companion(input, output);
const hello = await fm1.hello();
const file = (await fm1.files()).find((f) => f.name === "BANK");
const bank = new Uint8Array(readFileSync(process.argv[3]));
await fm1.write(file.index, bank);
const back = await fm1.read(file.index);
const same = back.length === bank.length && back.every((v, i) => v === bank[i]);
console.log(`${hello.name}: bank room ${file.room}, wrote ${bank.length}, read back ${same ? "identical" : "DIFFERENT"}`);
fm1.close();
sim.stdin.end("quit\n");
process.exit(same && hello.name === "NEMIGO" ? 0 : 1);
