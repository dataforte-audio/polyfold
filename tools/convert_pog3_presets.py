#!/usr/bin/env python3
"""
Convert the EHX POG3 preset pack into Polyfold presets.

The pack's .preset files are 116-byte device preset records.  The layout
was recovered from the managed EHXport application (`Flare.POG3Preset`'s
STATICMAP, `Flare.ADDRESS` and `ConvertValueForSet`):

    0..23    name (24 bytes, space padded)
    27       occupied
    28       filter mode (0 LP, 1 BP, 2 HP)
    29,30    filter envelope attack/decay (stored 0..100 = menu 1..101)
    31       filter envelope trigger (0..127)
    36       button bitfield: left 1, right 2, direct 4, exp 8,
             focus 16, dryAttack 32, dryLPFilter 64, dryDetune 128
    40..59   the 20 knob/fader bytes (stored as 2x the 7-bit value):
             master, panDry, panM2, panM1, panP5th, panP1, panP2,
             LPFilterQ, LPFilterEnv, detuneSpread, inputGain,
             levelDry, levelM2, levelM1, levelP5th, levelP1, levelP2,
             levelAttack, levelLPFilter, levelDetune
    60..75   expression: expWarpHeelCent 62, expWarpToeCent 63,
             expReverse 68, expWarpHeel 69, expWarpToe 70, expMode 71,
             expEmptyPedalPosition 72, expFilterHeel 73, expFilterToe 74
    76..95   XFD heel snapshot (not implemented by Polyfold)
    96..115  XFD toe snapshot

The 20-byte block is stored as twice the 7-bit (0..127) value.  The
bipolar LPFilterEnv uses 64 as its centre; the expression intervals are
0..120 (0.1 semitone units), the filter heel/toe 0..100 %, the no-pedal
position 0..254 (twice the 0..127 value) and the expression mode
0 Volume, 1 Crossfade, 2 Warp, 3 Filter, 4 Freeze+Gliss, 5 Freeze+Volume.

XFD (mode 1) is implemented: the heel/toe blocks are stored in Polyfold's
hidden snapshot parameters and the engine morphs the twenty main controls
with the expression.  Freeze presets load with the expression at the heel
so the freeze ring has content when swept.

Usage:
  tools/convert_pog3_presets.py <pack-dir> [presets/polyfold.json]

<pack-dir> is the extracted "POG3 Presets 2025-04-10" directory.
"""

import hashlib
import json
import os
import sys

PARAMS = [
    "dry", "sub2", "sub1", "fifth", "oct1", "oct2",
    "dry_pan", "sub2_pan", "sub1_pan", "fifth_pan", "oct1_pan", "oct2_pan",
    "input", "master", "attack", "filter", "q", "env", "detune", "spread",
    "dry_attack", "dry_filter", "dry_detune", "focus",
    "filter_mode", "env_attack", "env_decay", "trigger",
    "exp_on", "exp_mode", "exp_value", "exp_reverse", "exp_heel", "exp_toe",
    "quality", "left_out", "right_out",
]

# Names that would put another maker's product trademark in a user-facing
# preset label.
RENAME = {
    "HOG Heaven": "Heavenly Fifths",
    "Whammy-Blammy": "Pitch Bender",
    "Whammy": "Bend Up",
    "Q-Tron Bass": "Envelope Bass",
    "Q-Tron": "Envelope Filter",
    "POG-Tron-2": "Octave Tron 2",
    "POG-Tron": "Octave Tron",
    "POGamento": "Octamento",
    "TEHX": "Textures",
    "B3 Organ": "Drawbar Organ",
    "Mellotron Flute": "Tape Flute",
    "Cathederal": "Cathedral",
    "Octave Turner Overdrive": "Octave Drive",
}

AUTHORS = {
    "Factory Presets": "Factory",
    "Bill Ruppert Video Presets": "BR",
    "Engineerings Presets": "ENG",
    "Tom Burda Presets": "TB",
}

def clamp(x, lo, hi):
    return max(lo, min(hi, x))

def seven(b, off):
    return b[off] / 2.0

def pct(b, off):
    return clamp(seven(b, off) / 127.0 * 10.0, 0.0, 10.0)

def convert(b, author, fallback_name):
    name = b[:24].decode("latin1").rstrip(" \x00")
    if name.startswith("~"):
        name = name[1:]
    name = RENAME.get(name, name)
    label = AUTHORS.get(author, author) + ": " + name

    v = {}
    v["master"] = pct(b, 40)
    v["dry_pan"] = pct(b, 41)
    v["sub2_pan"] = pct(b, 42)
    v["sub1_pan"] = pct(b, 43)
    v["fifth_pan"] = pct(b, 44)
    v["oct1_pan"] = pct(b, 45)
    v["oct2_pan"] = pct(b, 46)
    v["q"] = pct(b, 47)
    # LPFilterEnv is a bipolar knob position with 64 = centre (off).
    v["env"] = clamp((seven(b, 48) - 64.0) / 64.0 * 5.0, -5.0, 5.0)
    v["spread"] = pct(b, 49)
    v["input"] = pct(b, 50)
    v["dry"] = pct(b, 51)
    v["sub2"] = pct(b, 52)
    v["sub1"] = pct(b, 53)
    v["fifth"] = pct(b, 54)
    v["oct1"] = pct(b, 55)
    v["oct2"] = pct(b, 56)
    v["attack"] = pct(b, 57)
    v["filter"] = pct(b, 58)
    v["detune"] = pct(b, 59)

    v["filter_mode"] = clamp(b[28], 0, 2)
    v["env_attack"] = clamp(b[29] + 1, 1, 101)
    v["env_decay"] = clamp(b[30] + 1, 1, 101)
    v["trigger"] = clamp(b[31], 0, 127)

    btn = b[36]
    v["left_out"] = 1.0 if (btn & 1) else 0.0
    v["right_out"] = 1.0 if (btn & 2) else 0.0
    v["focus"] = 1.0 if (btn & 16) else 0.0
    v["dry_attack"] = 1.0 if (btn & 32) else 0.0
    v["dry_filter"] = 1.0 if (btn & 64) else 0.0
    v["dry_detune"] = 1.0 if (btn & 128) else 0.0

    # expression
    rev = b[68] != 0
    wh, wt = b[69], b[70]
    whc, wtc = b[62], b[63]
    fh, ft = b[73] / 100.0, b[74] / 100.0
    np = clamp(b[72] / 2.0, 0.0, 127.0) / 127.0  # stored as twice 0..127
    mode = b[71]
    exp_on = bool(btn & 8)
    snap_keys = ["master", "dry_pan", "sub2_pan", "sub1_pan", "fifth_pan",
                 "oct1_pan", "oct2_pan", "q", "env", "spread", "input",
                 "dry", "sub2", "sub1", "fifth", "oct1", "oct2", "attack",
                 "filter", "detune"]
    current_snap = {k: v[k] for k in snap_keys}

    def read_snap(base):
        out = {}
        for i, k in enumerate(snap_keys):
            off = base + i
            if k == "env":
                out[k] = clamp((seven(b, off) - 64.0) / 64.0 * 5.0, -5.0, 5.0)
            else:
                out[k] = pct(b, off)
        return out

    if mode == 1:                       # Crossfade (XFD)
        mapped = 5
        heel = 0.0
        toe = 1.0
        heel_snap = read_snap(76)
        toe_snap = read_snap(96)
    elif mode == 0:
        mapped = 0
        heel, toe = 0.0, 1.0
        heel_snap = toe_snap = current_snap
    elif mode == 2:                     # Warp
        mapped = 1
        heel = clamp((wh / 10.0 + whc / 100.0) / 12.0, 0.0, 1.0)
        toe = clamp((wt / 10.0 + wtc / 100.0) / 12.0, 0.0, 1.0)
        heel_snap = toe_snap = current_snap
    elif mode == 3:                     # Filter
        mapped = 2
        heel, toe = fh, ft
        heel_snap = toe_snap = current_snap
    elif mode == 4:                     # Freeze+Gliss
        mapped = 3
        heel = clamp((wh / 10.0 + whc / 100.0) / 12.0, 0.0, 1.0)
        toe = clamp((wt / 10.0 + wtc / 100.0) / 12.0, 0.0, 1.0)
        heel_snap = toe_snap = current_snap
    else:                               # Freeze+Volume
        mapped = 4
        heel, toe = 0.0, 1.0
        heel_snap = toe_snap = current_snap

    for k in snap_keys:
        v["xfd_heel_" + k] = heel_snap[k]
        v["xfd_toe_" + k] = toe_snap[k]

    v["exp_on"] = 1.0 if exp_on else 0.0
    v["exp_mode"] = float(mapped)
    v["exp_reverse"] = 1.0 if rev else 0.0
    v["exp_heel"] = heel
    v["exp_toe"] = toe
    # Freeze effects need content in the ring; load them unfrozen so the
    # player can sweep into the freeze.  XFD follows the stored no-pedal
    # position; other modes keep it too.
    v["exp_value"] = 0.0 if mapped in (3, 4) else np
    v["quality"] = 1.0

    return {"name": label, "source": "EHX POG3 preset pack (2025-04-10), converted",
            "author": AUTHORS.get(author, author), "values": v}

def main():
    if len(sys.argv) < 2:
        sys.exit("usage: convert_pog3_presets.py <pack-dir> [presets/polyfold.json]")
    pack = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else "presets/polyfold.json"

    with open(out) as f:
        data = json.load(f)

    house = [p for p in data["presets"]
             if not str(p.get("source", "")).startswith("EHX POG3")]

    seen = set()
    used = {}
    converted = []
    for author in ("Factory Presets", "Bill Ruppert Video Presets",
                   "Engineerings Presets", "Tom Burda Presets"):
        d = os.path.join(pack, author)
        if not os.path.isdir(d):
            sys.exit("missing pack directory: " + d)
        for fn in sorted(os.listdir(d)):
            if not fn.endswith(".preset"):
                continue
            p = os.path.join(d, fn)
            b = open(p, "rb").read()
            if len(b) != 116:
                sys.exit("%s: unexpected size %d" % (p, len(b)))
            digest = hashlib.sha256(b).hexdigest()
            if digest in seen:          # exact duplicate copies in the pack
                continue
            seen.add(digest)
            entry = convert(b, author, fn[:-7])
            label = entry["name"]
            if label in used:
                used[label] += 1
                entry["name"] = "%s (%d)" % (label, used[label])
            else:
                used[label] = 1
            converted.append(entry)

    # Program 0 is the house default; then the house presets, then the pack.
    data["presets"] = house + converted
    data["$comment"] = (
        "Source of truth for the Polyfold presets. Edit this file and run "
        "'make presets' to regenerate plugins/Polyfold/Presets.hpp (DPF "
        "programs, exported to LV2 presets.ttl and to VST3/CLAP). The "
        "parameter order below must match the Parameters enum in "
        "DistrhoPluginInfo.h; program 0 must equal 'defaults'. The house "
        "presets are our settings; the 'Factory', 'BR', 'ENG' and 'TB' "
        "entries are converted from the EHX POG3 preset pack (2025-04-10) "
        "with tools/convert_pog3_presets.py. The pack's 116-byte record "
        "layout was recovered from EHXport (see the tool and README); the "
        "XFD presets carry their heel/toe snapshots in hidden parameters.")
    with open(out, "w") as f:
        json.dump(data, f, indent=2)
        f.write("\n")
    print("kept %d house presets, converted %d pack presets -> %d total"
          % (len(house), len(converted), len(house) + len(converted)))

if __name__ == "__main__":
    main()
