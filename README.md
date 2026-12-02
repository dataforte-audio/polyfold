# Polyfold

<p align="center"><img src="screenshot.png" width="760" alt="Polyfold pedal face"></p>

**Polyfold** is a six-voice polyphonic octave generator in the spirit of the
Electro-Harmonix POG3: DRY, −2 OCT, −1 OCT, +5TH, +1 OCT and +2 OCT, each with
its own level and stereo pan, plus input gain, a polyphonic attack, a
multimode resonant filter with envelope, detune, stereo spread, freeze and
expression control. LV2 (with modgui), VST3, CLAP and a JACK standalone app,
built with [DPF](https://github.com/DISTRHO/DPF); the GUI is cairo.

Polyfold is not affiliated with or endorsed by Electro-Harmonix. "POG" is
their trademark; it appears here only to describe the pedal this plugin
emulates. The original's algorithms are proprietary (see *Deviations*).

## Features

- **Six voices** — dry plus five pitch-shifted voices at ratios 0.25, 0.5,
  2^(7/12) (a perfect fifth), 2 and 4. Each voice has a 0–10 level and a
  constant-power stereo pan.
- **Correlation-spliced shifters** — the TONE3000 pitch shifter (MIT), five
  instances, one per voice. Low-latency time-domain splicing with
  correlation-chosen jumps, correlation-adaptive fades and onset re-sync;
  no FFT and no block-size dependence. Polyphonic: chords are shifted as a
  whole, with the chord artefacts the engine was designed to minimise.
- **Input gain** 0.5–3× with a soft converter-style clip.
- **Attack** 0–3 s, polyphonic: the input is split into nine phase-coherent
  Linkwitz-Riley 8th-order bands, each with its own slow-attack/fast-release
  envelope, so a new note swells in its own band while sustained notes in
  other bands stay put. The dry voice (when DRY ATTACK is on) uses one
  global swell.
- **Multimode filter** — 12 dB/oct state-variable LP / BP / HP, Q 0.5–12, a
  bipolar envelope (±4 octaves) with attack/decay times and a trigger
  sensitivity; all generated voices go through it, the dry optionally.
- **Detune** — a slow pitch modulation of +1/+2 (and a chorus on the dry when
  enabled).
- **Spread** — short stereo delay lines on +5th/+1/+2 (and the dry when DRY
  DETUNE is on): left up to 50 ms, right 3× that (up to 150 ms).
- **Focus** — the +1/+2 voices are locked to exact octaves when off; with
  Focus on they follow Warp and Freeze (as on the POG3).
- **Expression** — VOL, WRP (0–12 semitone bend), FIL (filter sweep),
  FRG (freeze + glissando), FRV (freeze + volume) and XFD (a full crossfade
  between two stored snapshots of the twenty main controls); heel/toe,
  reverse.
- **Freeze** — a loop of the processed wet output with a playback-rate
  glissando (FRG) or a level control (FRV); the dry stays live.
- **MIDI CC map** — the POG3's CC map (see below).
- **Presets** — 137 programs (14 house, 10 converted EHX factory and 113
  unique pro-pack presets), exported to LV2 `presets.ttl` and to VST3/CLAP.

## Signal path

```
in -> input gain + soft clip
      |-> five spliced shifters (-2, -1, +5th, +1, +2)
      |     -> attack -> detune -> spread -> per-voice pan -> wet L/R
      |-> dry (delayed by the shifter floor) -> attack/detune/spread -> pan
      wet L/R -> SVF filter -> freeze mix --\
      dry L/R -> (optional SVF filter) ------> sum -> expression volume -> master -> L/R
```

The five shifters run on the same mono input. The filter runs on the wet bus
(stereo) with the dry optionally joining it; the freeze captures the
post-filter wet output and leaves the dry live so you can play over the
frozen chord.

**Latency.** The splicer's stable delay is the midpoint of its window:
(2 + N)/2 ms, i.e. 11/16/21/31 ms for the 20/30/40/60 ms QUALITY settings
(16 ms at the default 30 ms). Pick attacks are re-synced to the front of the
buffer, so the felt latency is a few milliseconds. The reported plugin
latency is the main window midpoint; the dry path is delayed by the 2 ms
shifter floor (not the midpoint), so the dry and the re-synced attacks stay
together. The POG3's dry is immediate; that is the one timing deviation.

## Controls

On the face (and the modgui):

| Control | Range | Notes |
|---|---|---|
| DRY, −2, −1, +5, +1, +2 | 0–10 | voice levels |
| PAN (six) | 0–10, 5 = centre | constant-power |
| INPUT | 0–10 | 0.5–3×, log |
| MASTER | 0–10 | unity at 5 |
| ATTACK | 0–10 | 0–3 s, `t = 3·(x/10)²` |
| FILTER | 0–10 | 30 Hz–12 kHz, log |
| Q | 0–10 | 0.5–12 |
| ENV | −5…+5 | bipolar depth, ±4 octaves |
| DETUNE | 0–10 | 0…±30 cents (slow LFO) |
| SPREAD | 0–10 | 0–50 ms left, 3× right |
| DRY A / F / D | on/off | route the dry through attack/filter/detune |
| FOCUS | on/off | +1/+2 follow warp/freeze |
| MODE | LP/BP/HP | filter type |
| EFFECT | footswitch | bypass |

In the host's parameter list (the POG3's OLED menu items):

| Parameter | Range | Notes |
|---|---|---|
| ENV ATTACK / DECAY | 1–101 | filter envelope times |
| TRIGGER | 0–127 | filter envelope sensitivity |
| EXP | on/off | expression enable |
| EXP MODE | VOL/WRP/FIL/FRG/FRV/XFD | see below |
| EXP VALUE | 0–1 | the pedal position |
| EXP REVERSE | on/off | swap heel/toe |
| EXP HEEL / TOE | 0–1 | 0–12 st for WRP/FRG, fraction for FIL |
| QUALITY | 20/30/40/60 ms | shifter window (house addition) |
| LEFT OUT / RIGHT OUT | on/off | output mutes |

### Expression modes

- **VOL** — the expression sets the wet level; the dry is unaffected.
- **WRP** — a whammy bend on every voice except dry. −2/−1/+5th always
  follow; +1/+2 only with FOCUS. HEEL/TOE are 0–12 semitones.
- **FIL** — the expression sweeps the filter cutoff; HEEL/TOE are fractions
  of the FILTER slider range.
- **FRG** — as the pedal leaves the heel the wet is frozen; the pedal then
  sets the frozen loop's playback rate (a tape-style glissando) from the
  HEEL interval to the TOE interval, compressed near the toe so the glide is
  slower there. At the toe it holds; the dry plays over it.
- **FRV** — freeze + volume: the pedal position sets the frozen sound's
  level; full heel clears the loop so the next movement captures a new one.
- **XFD** — crossfade between two complete snapshots of the twenty main
  controls (master, pans, Q, ENV, spread, input, levels, attack, filter and
  detune); the preset pack's heel/toe blocks are stored as hidden
  parameters, so the converted Crossfade presets behave as on the pedal.

## MIDI CC map

The LV2 atom input implements the POG3's CC map (all channels): CC1 detune,
CC4/36 expression (14-bit), CC7 master, CC9 input gain, CC70/71 left/right
output, CC72 ignored (no DIRECT out), CC73 expression enable, CC74 focus,
CC75/76/77 dry attack/filter/detune, CC79 effect enable, CC102–107 pans
(dry, −2, −1, +5, +1, +2), CC108 Q, CC109 ENV, CC110 spread, CC111–116 levels
(dry, −2, −1, +5, +1, +2), CC117 attack, CC118 filter, CC119 detune.
Program changes are handled by the host. MIDI-keyboard mode, CC80–82
(preset save/load) and the expression calibration are not implemented.

## Presets

The presets are data: `presets/polyfold.json` → `tools/gen_presets.py` →
`plugins/Polyfold/Presets.hpp`. Edit the JSON and run `make presets`; program
0 is the default state (dry at unity, effects off). There are **137
programs**: 14 house presets, the ten converted EHX factory presets and 113
unique presets from the official pro pack.

### House presets

| Program | Sound |
|---|---|
| Default | clean dry |
| 12-String | dry + octave with detune and spread |
| 18-String | dry + octave + double octave, detune/spread |
| Sub Bass | −1 with a little −2, low-pass |
| Drawbar Organ | −2/−1/+5/+1 through a slow attack and detune |
| Cathedral | attack swell, fifth and upper octaves, spread |
| Synth Lead | −1/+1/+2 with a resonant envelope filter |
| Envelope Bass | −1, low-pass with a strong envelope |
| Freeze Pad | FRG, attack, detune and spread |
| Bend Up | Focus + WRP on +1 |
| Slow Swell | attack, octave, detune |
| Fifths | +5th panned right |
| Hi/Low Split | dry/sub left, +1 right, spread |
| Focus Bends | Focus + WRP on +1/+2 |

### Converted EHX POG3 presets

The **Factory** group is the ten factory presets from the official POG3
preset pack (2024-07-30): `Factory: Deep Sub Env`, `Frozen 5ths`, `Heavenly
Fifths`, `OctaGone`, `Octave Drive`, `Organ Swell`, `Shimmering Bliss`,
`Synth Express`, `Upper Octave Vibrato`, `Pitch Bender`.

The **BR**, **ENG** and **TB** groups are the pro-pack presets by Bill
Ruppert (29), the EHX engineers (15) and Tom Burda (69), labelled with the
author prefix. The pack's 145 files contain 22 exact duplicate copies;
those are dropped, leaving 123 unique records. The values are EHX's and the
source is credited here; names that contained another maker's product
trademark (HOG, Whammy, Q-Tron, POG, B-3, Mellotron) were renamed, and
duplicates within a group get a `(2)` suffix.

The pack's `.preset` files are 116-byte device records. The layout was
recovered from the managed EHXport application (REA analysis of
`Flare.POG3Preset`'s `STATICMAP`, `Flare.ADDRESS` and
`ConvertValueForSet`):

| Offset | Contents |
|---|---|
| 0–23 | name (space padded) |
| 27 | occupied |
| 28 | filter mode (0 LP, 1 BP, 2 HP) |
| 29, 30 | filter envelope attack/decay (stored 0–100 = menu 1–101) |
| 31 | filter envelope trigger (0–127) |
| 36 | buttons: left 1, right 2, direct 4, exp 8, focus 16, dryAttack 32, dryLPFilter 64, dryDetune 128 |
| 40–59 | the 20 knob/fader bytes, stored as 2× the 7-bit value: master, panDry, panM2, panM1, panP5th, panP1, panP2, Q, ENV, spread, input, dry, M2, M1, P5th, P1, P2, attack, filter, detune |
| 60–75 | expression: warp heel/toe + cents, reverse, mode, no-pedal position, filter heel/toe |
| 76–95 | XFD heel snapshot |
| 96–115 | XFD toe snapshot |

The conversion (`tools/convert_pog3_presets.py`) maps the knob/fader bytes
to our 0–10 controls as `v/127×10` (the block stores 2× the 7-bit value),
the bipolar ENV as `(v−64)/64×5` (64 = centre/off), and reads the filter
mode, envelope times, trigger, buttons and expression section directly. The
expression modes are 0 Volume, 1 Crossfade, 2 Warp, 3 Filter, 4 Freeze+Gliss,
5 Freeze+Volume; the pack stores the warp intervals in 0.1-semitone units
(0–120) plus cents, the filter heel/toe in percent and the no-pedal position
as 2× a 0–127 value. The Crossfade (XFD) presets carry their heel and toe
snapshots in hidden parameters and morph the twenty main controls with the
expression. Freeze presets load with the expression at the heel, so the
freeze ring fills before you sweep into it. No settings were invented; the
values are the pack's.

## Building

```sh
git submodule update --init --recursive
make                     # LV2 + VST3 + CLAP + JACK into bin/
make NOUI=true           # DSP only (no cairo/X11)
make install             # LV2 bundle into $INSTALL_DIR (default /usr/lib/lv2)
make install-all         # also VST3/CLAP/standalone
```

Needs a C++11 compiler, `make`, pkg-config and cairo (`libcairo2-dev`) for
the UI. The DSP binary does not link cairo/X11 (`lv2_sep`).

## Testing

```sh
make test          # raw LV2 C harness: pitch, polyphony, pan, bypass,
                   # latency, filter, attack, freeze, expression, spread, MIDI CC
make test-clap     # CLAP load/process/parameter list
make test-ui       # real cairo UI under Xvfb + XTest
make test-modgui   # headless Chrome vs the cairo artwork, per control
make test-all
```

The DSP harness checks each voice's frequency (E1…E5, 44.1–192 kHz), the
dry level and centre, hard pans, sample-exact bypass, the reported latency,
silence, the low-pass, the attack swell, freeze sustain/release, the warp
and filter expression mappings, the 50/150 ms spread delay and a MIDI CC.

`make cpu` runs the core alone: **≈2.3 % of one x86-64 core** with all five
voices and the effects active (60 s of 48 kHz audio in 128-sample-equivalent
work; measured on the development host). On a Pi 4 that is roughly 10–15 %
of one core **[estimate]**; the five correlation searches dominate, so
`QUALITY` 20 ms is cheaper than 60 ms.

## Deviations and estimates

- **The original algorithms are proprietary.** EHX does not publish the POG
  octave algorithm or the Pitch Fork algorithm. Polyfold uses one open
  engine for all voices; FOCUS changes the +1/+2 geometry and gates
  warp/freeze rather than switching to a second algorithm.
- **Attack** is a nine-band approximation of the POG3's per-note attack, not
  a note tracker. A new note in a band that already carries a sustained
  note (including filterbank leakage) does not get its own fade-in, and the
  dry voice uses one global swell. Notes that fall in separate bands do
  swell independently; the implementation is tested with a low note held
  while a high note is added.
- **Freeze** loops the processed wet output and glides its playback rate;
  the original glides between successive frozen notes. The gesture and the
  "play dry over it" behaviour are preserved, not a note-by-note resynthesis.
- **XFD** uses two hidden snapshots of the twenty main controls; the
  converted XFD presets load the pack's heel/toe blocks. The freeze presets
  load at the heel so the loop has content when you sweep.
- **DIRECT output** is omitted: the plugin is one input / two outputs. The
  POG3's buffered direct out would need a third audio output.
- **Ranges that the manual does not give** are estimates: filter 30 Hz–12 kHz
  and Q 0.5–12; detune rate 0.7 Hz and depth ±30 cents; envelope attack
  1 ms–2 s and decay 5 ms–4 s; trigger −60…−20 dB; attack law
  `3·(x/10)²`. They are chosen to match the documented behaviour and are
  marked as estimates here.
- **Latency** is 16 ms mean at the default 30 ms window (11 ms at 20 ms,
  31 ms at 60 ms). The POG3's POG algorithm is faster; QUALITY is the
  trade-off.
- The −2 octave is the engine's hardest case on bass (a 30 ms window is
  grainy; 40–60 ms is cleaner). Use QUALITY 40/60 ms for bass.
- **Pan law** is constant power (centre −3 dB/channel); the POG3's law is
  not published.
- **MIDI keyboard mode**, CC80–82 preset save/load and expression
  calibration are omitted.

## GUI

The pedal face is drawn with cairo in `plugins/Polyfold/Artwork.hpp` and
shared by the plugin UI and the modgui renderer. The UI scales and
letterboxes the face, keeps the aspect ratio, supports HiDPI and is
resizable from 0.5×; sliders and knobs drag (Shift = fine), the wheel steps,
double-click resets, the selector cycles, the buttons toggle, the screen's
soft keys step presets (see Display) and the footswitch bypasses. Linux hosts use `ui:X11UI`; Wayland works through
XWayland (LV2 has no Wayland UI type).

### Display

The screen on the left of the face prints the Polyfold wordmark, the
**current preset name**, the voice count and the filter/attack readouts.
The name is derived from the parameter values rather than tracked from
program changes, so it follows presets chosen in any host (LV2 programs,
VST3/CLAP program lists, mod-ui's preset menu) and restored session state;
the first control move turns it into `MANUAL`. A program selected through
the LV2 UI programs interface keeps the name its slot has, even where two
entries share the same values (the converted pack contains a few such
pairs). The modgui's screen is a static image, so it always shows the
default preset name.

Two soft keys at the top right of the screen step through the presets —
`◀` previous, `▶` next, wrapping at the ends; the mouse wheel over the
screen does the same. A step writes **every** parameter through the host,
including the menu values and the hidden expression heel/toe snapshots
that have no face control, so the sound matches a host program load
exactly. The host's own program slot is not changed (LV2 has no
"select program" call from the UI), but the parameters are saved with the
session as usual. The keys belong to the desktop UI — the modgui screen is
a static image and mod-ui has its own preset browser — so `screenshot.png`
shows them while `modgui/pedal.png` does not.

The modgui is generated from the same drawing code (`make modgui`): film
strips for the ten sliders, the ten knobs, the four DRY/FOCUS buttons, the
mode selector and the bypass light. Controls are above mod-ui's drag handle
(`z-index`), and the bypass light out-specifies mod-ui's own `.mod-light`
rules. The maker wordmark is the Bitcount Grid Double outline baked into
`BrandPath.hpp` (`make brand`, font under `fonts/`, SIL OFL 1.1).

## Layout

```
polyfold/
  Makefile                    build, tests, presets, modgui, install
  dpf/                        DPF submodule (pinned)
  plugins/Polyfold/           DPF wrapper, engine, PitchSplicer, artwork, UI
  presets/polyfold.json       preset source of truth
  tools/                      gen_presets.py, gen_brand.py, render_modgui.cpp
  tests/                      LV2/CLAP/UI/modgui harnesses
  modgui/                     generated modgui bundle
  .github/workflows/          release workflow
```

## Licence

Polyfold is GPL-2.0-or-later. The pitch-shift engine is TONE3000's
`PitchShift.cpp` via the MOD `PitchSplicer` port, MIT licensed; the copyright
and permission notice is kept in `plugins/Polyfold/PitchSplicer.cpp` and
`LICENSE-TONE3000` ships with the source and in the LV2 bundle. The wordmark
font (Bitcount Grid Double) is SIL OFL 1.1; see `plugins/Polyfold/fonts/`.

## Research

- POG3 owner's manual: <https://www.ehx.com/wp-content/uploads/2024/07/POG3_manual_web_v1.pdf>
- POG3 product page: <https://www.ehx.com/products/pog3/>
- POG3 preset pack: <https://www.ehx.com/wp-content/uploads/2025/04/POG3-Presets-2025-04-10.zip>
- POG2 manual (attack/detune/filter lineage): <https://www.ehx.com/wp-content/uploads/2020/10/pog2-manual.pdf>
- TONE3000 pitch-shift research: `tone-3000/tone3000-plugin`, `plugin/docs/pitch-shift.md` (MIT)
- MOD pitch shifter port: <https://github.com/mod-audio/mod-pitchshifter>
- MOD splice shifter: <https://github.com/mod-audio/mod-splice-shifter>
- Sound on Sound POG3 review (Nov 2025): <https://www.soundonsound.com/reviews/electro-harmonix-pog3>
- KVR thread on the POG/HOG algorithm (2008): <https://www.kvraudio.com/forum/viewtopic.php?t=208046>
