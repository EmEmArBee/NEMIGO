# ͶeMig0 SдMpLeЯ (NEMIGO SAMPLER) 0.3

A lo-fi 8 bit sampler for the M-VAVE FM-1, inspired by the way Amigo Sampler works. Original code and graphics,
built on [fm1-base](https://github.com/charlesvestal/fm1-base).

**Status:** tested in the simulator. Not yet compiled for the chip or tried on an FM-1.

## Install

1. Upload the whole content of this folder to a GitHub repository (`.github` included).
2. When the `build` run in **Actions** turns green, the `.fwsc` file is in **Releases** (and in the run's `firmware` artifact).
3. Install it with the fm1-base web installer (Chrome or Edge), as for other firmware.

NEMIGO's sample bank uses flash that other firmware use for their own data: **back up your Jungle Breaker breaks and
projects before installing**.

## Loading samples

In the repository: **Settings > Pages > Source: GitHub Actions**. Then in **Actions** run `sample loader page`
(Run workflow). The page is at `https://<your-user>.github.io/<repository>/`.

Open it in Chrome or Edge, with the FM-1 on USB and PLAY stopped. Up to 32 slots share about 12.6 seconds,
8 bit mono at 22168 Hz. WAV, AIFF, MP3 and what else the browser decodes.

Each slot has a **type**. **LOOP**: bars and 16 slices, played in LOOP. **SAMPLE**: root note and sample loop, played
in NORMAL or CHORDS. Choosing a slot on the FM-1 switches to the style that suits it.

A bank loaded with 0.1 still plays. Its slots have no type: **Read from FM-1**, check the types, **Send to FM-1**.

## Controls

| Control | Function |
| --- | --- |
| SEL | Play style: LOOP, NORMAL, CHORDS |
| HOME | Back to the main screen |
| PRESETS | Next / previous slot that holds a sample |
| K1 K2 K3 K4 | Pitch, attack, release, glide time (turning K4 up from OFF switches portamento on) |
| PLAY | Start / stop the loop |
| EDIT on a LOOP slot | Slice edit: a white key (or SELECT) picks, K1 moves, K2 moves finely, K4 right: autoslice on hits, left: 16 equal parts |
| EDIT on a SAMPLE slot | Loop edit: K1 start, K2 end, K3 fine (the point moved last), K4 loop on / off |
| FX | Effects page (below) |
| SEQ | Chord sequencer (below) |
| GLO | Menu: SELECT picks the row, K1 changes it. The last row, `COLORS`, picks the colour scheme |
| REC (held) | NORMAL: play up to 4 notes and release REC to store the chord. REC alone switches it off |
| OCT- / OCT+ | Octave in NORMAL |
| SAVE | Save settings, slices and chord |

**LOOP:** the 16 white keys are 16 starting points. The sample plays on from there, then restarts in time. With
`LOOP KEYS: SLICE ONLY` a held key repeats its own slice. `ON RELEASE` and `QUANTIZE` are in the menu.

**NORMAL:** chromatic; middle C plays the recorded pitch (change it with `ROOT`).

**CHORDS:** low F to middle F minor chords, middle G to high G major, in the same octave as the lower keys. One minor and one major together: the minor
key's root, fifth, minor seventh, octave. The middle F# is HOLD. For sustained chords switch `SAMPLE LOOP` on.

## Effects (FX)

The 16 white keys: DIVE, RISE, RADIO, CRUSH, LO-FI, DIST, RING, CHOP, GATE, DUCK, PAN, BOOM, JET, METAL, GLITCH,
SHIMMER. An effect is on while its key is held. K1 amount (of the last one touched), K2 rate, K3 sweep length (DIVE,
RISE), K4 latch: with latch on a press switches an effect on or off, and it stays on on the other pages.

## Black keys in LOOP

Held, while the loop plays: ROLL 1/8, ROLL 1/16, ROLL 1/32, REVERSE, GLITCH, HALF SPEED, TAPE STOP, GATE, RANDOM,
FILTER, DUB (left to right). A roll repeats the piece being played, silence included.

## Chord sequencer (SEQ)

Up to 16 steps, 4 patterns. Play a chord and let go: it goes into the step and the next one is selected (one minor
and one major key: the power chord). REC writes a rest. K1 (or SELECT) picks the step, K2 its length in beats,
K3 the number of steps, K4 the pattern, ALGORITHM the tempo. PLAY in CHORDS starts and stops it. SAVE keeps it.

## Limits

- The effects are NEMIGO's own code: same names as Jungle Breaker's, not the same sound.
- Many effects at once have not been measured on the chip: the simulator says nothing about CPU load.
- The loop tempo follows the sample: PITCH changes pitch and speed together, as on an Amiga.
- Slices edited on the FM-1 stay on the FM-1: "Read from FM-1" shows the ones sent by the page.

## Simulator and tests

    git clone https://github.com/charlesvestal/fm1-base ../fm1-base
    python3 ../fm1-base/tools/build.py app --host
    node app/tests/make_bank.mjs /tmp/test.nmg
    app/build/host/nemigo_host app/tests/basic.txt /tmp
    app/build/host/nemigo_host app/tests/more.txt /tmp
    node app/tests/usb.mjs app/build/host/nemigo_host /tmp/test.nmg

MPL-2.0. `web/companion.js` and `web/fm1ports.js` come from fm1-base.
