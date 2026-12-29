# ͶeMig0 SдMpLeЯ (NEMIGO SAMPLER) 0.1

A lo-fi 8 bit sampler for the M-VAVE FM-1, inspired by the way Amigo Sampler works. Original code and graphics,
built on [fm1-base](https://github.com/charlesvestal/fm1-base).

**Status:** tested in the simulator. Not yet compiled for the chip or tried on an FM-1.

## Install

1. Upload the whole content of this folder to a GitHub repository (`.github` included).
2. In **Actions**, open the latest `build` run and download the `firmware` artifact: the `.fwsc` file is inside.
3. Install it with the fm1-base web installer (Chrome or Edge), as for other firmware.

NEMIGO's sample bank uses flash that other firmware use for their own data: **back up your Jungle Breaker breaks and
projects before installing**.

## Loading samples

In the repository: **Settings > Pages > Source: GitHub Actions**. Then in **Actions** run `sample loader page`
(Run workflow). The page is at `https://<your-user>.github.io/<repository>/`.

Open it in Chrome or Edge, with the FM-1 on USB and PLAY stopped. 5 slots share about 12.7 seconds,
8 bit mono at 22168 Hz.

## Controls

| Control | Function |
| --- | --- |
| HOME | Play style: LOOP, NORMAL, CHORDS |
| PRESETS | Slot 1-5 |
| K1 K2 K3 K4 | Pitch, attack, release, glide time (turning K4 up from OFF switches portamento on) |
| PLAY | Start / stop the loop |
| EDIT | Slice edit: a white key (or SELECT) picks, K1 moves, K2 moves finely, K4 right: autoslice on hits, left: 16 equal parts |
| GLO | Menu: SELECT picks the row, K1 changes it |
| REC (held) | NORMAL: play up to 4 notes and release REC to store the chord. REC alone switches it off |
| OCT- / OCT+ | Octave in NORMAL |
| SAVE | Save settings, slices and chord |

**LOOP:** the 16 white keys are 16 starting points. The sample plays on from there, then restarts in time. With
`LOOP KEYS: SLICE ONLY` a held key repeats its own slice. `ON RELEASE` and `QUANTIZE` are in the menu.

**NORMAL:** chromatic; middle C plays the recorded pitch (change it with `ROOT`).

**CHORDS:** low F to middle F minor chords, middle G to high G major. One minor and one major together: the minor
key's root, fifth, minor seventh, octave. The middle F# is HOLD. For sustained chords switch `SAMPLE LOOP` on.

## Limits of 0.1

- Chord sequencer and effects (FX button) come in 0.2.
- The loop tempo follows the sample: PITCH changes pitch and speed together, as on an Amiga.
- Slices edited on the FM-1 stay on the FM-1: "Read from FM-1" shows the ones sent by the page.

## Simulator and tests

    git clone https://github.com/charlesvestal/fm1-base ../fm1-base
    python3 ../fm1-base/tools/build.py app --host
    node app/tests/make_bank.mjs /tmp/test.nmg
    app/build/host/nemigo_host app/tests/basic.txt /tmp
    node app/tests/usb.mjs app/build/host/nemigo_host /tmp/test.nmg

MPL-2.0. `web/companion.js` and `web/fm1ports.js` come from fm1-base.
