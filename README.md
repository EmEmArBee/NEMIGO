# ͶeMig0 SдMpLeЯ (NEMIGO SAMPLER)

**A lo-fi 8 bit sampler firmware for the M-VAVE FM-1:** sliced loops, a loop sequencer, chromatic playing, chords on
one key and 16 effects. Inspired by the way the Amigo Sampler plugin works, with its own code and graphics.

![NEMIGO's main screen](docs/screen.png)

**Version 0.4 (beta)** · [Download](../../releases) · [Sample loader](https://ememarbee.github.io/NEMIGO/) ·
MPL-2.0

> Installing custom firmware is at your own risk. NEMIGO's sample bank uses flash memory that other firmware use for
> their own data: **back up your breaks, samples and projects (Jungle Breaker included) before installing.**

## Features

- Up to 32 sample slots sharing about 12.6 seconds (8 bit mono, 22168 Hz), loaded from the browser
- Three play styles: **LOOP** (16 slices on the white keys), **NORMAL** (chromatic), **CHORDS** (one key, one chord)
- Automatic or manual slicing
- Loop points on samples, with crossfade and seamless AUTOLOOP
- Loop sequencer to reshuffle slices, with reverse and pitch per step
- Chord memory and chord sequencer
- LFO on volume or pitch, synced or free
- 16 effects and 11 performance pads
- Glide and portamento
- 6 colour schemes

![Loop sequencer, loop edit and LFO](docs/screens.png)

## Install

1. Download `NEMIGO-x.y.fwsc` from [Releases](../../releases).
2. Connect the FM-1 to the computer with a USB data cable.
3. Install the file with an FM-1 web installer that accepts `.fwsc` files (Chrome or Edge), allowing MIDI access
   when asked. **Do not unplug the cable while it is writing.**

From the command line, with [fm1-base](https://github.com/charlesvestal/fm1-base):

    pip install mido python-rtmidi
    python3 fm1-base/tools/fm1_install.py NEMIGO-x.y.fwsc

**Going back:** M-VAVE's firmware can be downloaded from [m-vave.com/download](https://www.m-vave.com/download) and
installed the same way. If NEMIGO fails to start twice, the FM-1 comes up in a safe mode that the installer can still
reach.

## Loading samples

1. Open the [sample loader](https://ememarbee.github.io/NEMIGO/) in Chrome or Edge.
2. Connect the FM-1 by USB, stop playback and allow MIDI access.
3. Add your files (WAV, AIFF, MP3 and other formats the browser can decode) and set each slot's **type**:
   - **LOOP**: number of bars and 16 slices, played in LOOP.
   - **SAMPLE**: root note and loop, played in NORMAL or CHORDS.
4. Press **Send to FM-1**.

The bar on the page shows how much memory is left. Choosing a slot on the FM-1 switches to the play style that suits
its type. **Read from FM-1** brings the bank back to the page.

## Quick start

1. Load a one or two bar drum loop as **LOOP**.
2. Press **PLAY**, then play the white keys to jump between slices.
3. Hold a black key for a roll, reverse or tape stop.
4. Press **SEQ** and use K2 to change which slice each step plays.
5. Press **FX** and hold a white key.

## Controls

| Control | Function |
| --- | --- |
| SEL | Play style: LOOP, NORMAL, CHORDS |
| HOME | Main screen |
| PRESETS | Next / previous slot holding a sample |
| K1 · K2 · K3 · K4 | Pitch, attack, release, glide time (turn K4 up from OFF to switch portamento on) |
| PLAY | Start / stop the loop (in CHORDS: the chord sequencer) |
| EDIT | Slice edit (LOOP slot) or loop edit (SAMPLE slot) |
| LFO | LFO page |
| SEQ | Loop sequencer (in LOOP) or chord sequencer (in NORMAL and CHORDS) |
| FX | Effects page |
| GLO | Menu: SELECT picks the row, K1 changes it |
| REC | Chord memory (NORMAL), rest (chord sequencer), on / off (loop sequencer) |
| OCT- / OCT+ | Octave in NORMAL |
| SAVE | Save settings, edits, patterns and chord memory |

## Play styles

**LOOP.** The 16 white keys are 16 starting points: the loop plays on from there and then restarts in time. In the
menu, `LOOP KEYS: SLICE ONLY` makes a held key repeat its own slice; `ON RELEASE` and `QUANTIZE` set what happens on
release and how presses snap to the tempo.

**NORMAL.** Chromatic. Middle C plays the recorded pitch (change it with `ROOT` in the menu). To store a chord, hold
**REC**, play up to 4 notes and release REC: every key then plays that shape. Press and release REC alone to clear it.

**CHORDS.** Low F to middle F play minor chords, middle G to high G play major chords, both in the same octave. A
minor and a major key together make a seventh power chord on the minor key's root. The middle F# is HOLD. For
sustained chords, set `SAMPLE LOOP` to ON.

**Black keys in LOOP** (hold while the loop plays), left to right: ROLL 1/8, ROLL 1/16, ROLL 1/32, REVERSE, GLITCH,
HALF SPEED, TAPE STOP, GATE, RANDOM, FILTER, DUB.

## Editing

**Slice edit** (EDIT on a LOOP slot): a white key or SELECT picks a slice, K1 moves it, K2 moves it finely. K4 right:
autoslice on the hits; K4 left: 16 equal parts.

**Loop edit** (EDIT on a SAMPLE slot). While this screen is open, a held key plays only the looped part, pitched.

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| 1 | Start | End | Fade (crossfade end into start) | Loop on / off |
| 2 (EDIT again) | Fine move | AUTOLOOP on / off | Point moved by K1 | |

With **AUTOLOOP** on, start and end snap to rising zero crossings, to avoid clicks.

## Loop sequencer (SEQ in LOOP)

One bar in 16 steps of a sixteenth, with 4 patterns. Press **PLAY** to run it.

| Control | Function |
| --- | --- |
| White keys, K1, SELECT | Pick a step |
| K2 | Slice 1-16, `->` (hold: the previous slice goes on) or `--` (rest) |
| K3 | Forward / reverse |
| K4 | Pitch |
| ALGORITHM | Pattern |
| REC | Sequencer on / off (off: the original loop) |

Changing a step switches the sequencer on.

## Chord sequencer (SEQ in NORMAL or CHORDS)

Up to 16 steps, 4 patterns; opening it switches to CHORDS. Play a chord and release it: it goes into the step and the
next one is selected. REC writes a rest. K1 (or SELECT) picks the step, K2 its length in beats, K3 the number of
steps, K4 the pattern, ALGORITHM the tempo. PLAY starts and stops it.

## LFO

| Knob | Function |
| --- | --- |
| K1 | Wave: sine, square, saw, inverted saw, triangle, random |
| K2 | Speed: 4 bars to 1/32 in time with the tempo, or 0.1 to 20 Hz |
| K3 | Depth |
| K4 | Destination: OFF, VOLUME, PITCH (up to one octave each way) |

## Effects (FX)

The white keys: DIVE, RISE, RADIO, CRUSH, LO-FI, DIST, RING, CHOP, GATE, DUCK, PAN, BOOM, JET, METAL, GLITCH,
SHIMMER. An effect is on while its key is held. K1 amount (of the last effect touched), K2 rate, K3 sweep length
(DIVE, RISE), K4 latch: with latch on, a press switches an effect on or off and it stays on across pages. CHOP and
GLITCH follow the tempo grid.

## Good to know

- Tried on a single FM-1; reports are welcome in [Issues](../../issues).
- As on an Amiga, PITCH changes pitch and speed together.
- Slices edited on the FM-1 stay on the FM-1: **Read from FM-1** shows the ones sent by the page.
- A bank loaded with 0.1 still plays, but its slots have no type: read it, set the types and send it again.

## Building from source

Every push builds the firmware with GitHub Actions (`.github/workflows/build.yml`) and puts it in Releases. The
version comes from `APP_VERSION` in `app/app.h`. To publish the loader in your own fork: **Settings > Pages > Source:
GitHub Actions**, then run `sample loader page` in **Actions**.

Simulator and tests:

    git clone https://github.com/charlesvestal/fm1-base ../fm1-base
    python3 ../fm1-base/tools/build.py app --host
    node app/tests/make_bank.mjs /tmp/test.nmg
    app/build/host/nemigo_host app/tests/basic.txt /tmp
    app/build/host/nemigo_host app/tests/more.txt /tmp
    app/build/host/nemigo_host app/tests/new04.txt /tmp
    node app/tests/usb.mjs app/build/host/nemigo_host /tmp/test.nmg

## Credits and licence

NEMIGO SAMPLER by **drag0n**, released under the [Mozilla Public License 2.0](LICENSE).

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from [Felucca](https://github.com/hugelton/Felucca) by Leo
Kuroshita (Hügelton Instruments). `web/companion.js` and `web/fm1ports.js` come from fm1-base.

M-VAVE and FM-1 are trademarks of their owners. NEMIGO is an independent project, not affiliated with or endorsed by
M-VAVE or by the makers of Amigo Sampler.
