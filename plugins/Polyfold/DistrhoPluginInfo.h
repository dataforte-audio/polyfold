/*
 * Polyfold - a polyphonic octave generator in the spirit of the EHX POG3.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "Dataforte"
#define DISTRHO_PLUGIN_NAME    "Polyfold"
#define DISTRHO_PLUGIN_URI     "http://dataforte.net/plugins/polyfold"
#define DISTRHO_PLUGIN_CLAP_ID "net.dataforte.polyfold"

#define DISTRHO_PLUGIN_BRAND_ID  Dfte
#define DISTRHO_PLUGIN_UNIQUE_ID Plyf

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
// one mono input, stereo output (the pedal's LEFT/RIGHT jacks)
#define DISTRHO_PLUGIN_NUM_INPUTS      1
#define DISTRHO_PLUGIN_NUM_OUTPUTS     2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
#define DISTRHO_PLUGIN_WANT_PROGRAMS   1
#define DISTRHO_PLUGIN_WANT_LATENCY    1
// static modgui shipped in modgui/ (rendered from Artwork.hpp)
#define DISTRHO_PLUGIN_USES_MODGUI        1
#define DISTRHO_PLUGIN_USES_CUSTOM_MODGUI 1

#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:EffectPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect"

#define DISTRHO_UI_USE_CAIRO       1
#define DISTRHO_UI_USER_RESIZABLE  1
#define DISTRHO_UI_DEFAULT_WIDTH   1260
#define DISTRHO_UI_DEFAULT_HEIGHT  580

// Parameter order matches the engine and presets/polyfold.json.
// Bypass is always last (DPF convention; the preset table excludes it).
enum Parameters {
    // voices: level, then pan (0..10, 5 = centre)
    kParamDry,
    kParamSub2,
    kParamSub1,
    kParamFifth,
    kParamOct1,
    kParamOct2,
    kParamDryPan,
    kParamSub2Pan,
    kParamSub1Pan,
    kParamFifthPan,
    kParamOct1Pan,
    kParamOct2Pan,
    // global
    kParamInput,        // 0..10 -> 0.5..3x
    kParamMaster,       // 0..10 -> 0..2x, unity at 5
    // effects
    kParamAttack,       // 0..10 -> 0..3 s
    kParamFilter,       // 0..10 -> 30 Hz..12 kHz
    kParamQ,            // 0..10 -> 0.5..12
    kParamEnv,          // -5..+5, 0 = off
    kParamDetune,       // 0..10 -> 0..30 cents
    kParamSpread,       // 0..10 -> 0..50 ms L (R = 3x)
    // buttons
    kParamDryAttack,
    kParamDryFilter,
    kParamDryDetune,
    kParamFocus,
    // filter / envelope menu
    kParamFilterMode,   // 0 LP, 1 BP, 2 HP
    kParamEnvAttack,    // 1..101
    kParamEnvDecay,     // 1..101
    kParamTrigger,      // 0..127
    // expression
    kParamExpOn,
    kParamExpMode,      // 0 VOL, 1 WRP, 2 FIL, 3 FRG, 4 FRV (XFD appended later)
    kParamExpValue,     // 0..1
    kParamExpReverse,
    kParamExpHeel,      // 0..1 (0..12 st for WRP/FRG, fraction for FIL)
    kParamExpToe,
    // house / output
    kParamQuality,      // 0 20 ms, 1 30 ms, 2 40 ms, 3 60 ms
    kParamLeftOut,
    kParamRightOut,

    // XFD heel/toe snapshots.  These are hidden parameters: the POG3's
    // Crossfade expression morphs the twenty knob/fader values between two
    // complete snapshots, so the presets carry both sets and the host
    // programs apply them.  The order is the pack's snapshot layout:
    // master, six pans, Q, ENV, spread, input, six levels, attack, filter,
    // detune.
    kParamXfdHeelMaster,
    kParamXfdHeelDryPan, kParamXfdHeelSub2Pan, kParamXfdHeelSub1Pan,
    kParamXfdHeelFifthPan, kParamXfdHeelOct1Pan, kParamXfdHeelOct2Pan,
    kParamXfdHeelQ, kParamXfdHeelEnv, kParamXfdHeelSpread,
    kParamXfdHeelInput,
    kParamXfdHeelDry, kParamXfdHeelSub2, kParamXfdHeelSub1,
    kParamXfdHeelFifth, kParamXfdHeelOct1, kParamXfdHeelOct2,
    kParamXfdHeelAttack, kParamXfdHeelFilter, kParamXfdHeelDetune,

    kParamXfdToeMaster,
    kParamXfdToeDryPan, kParamXfdToeSub2Pan, kParamXfdToeSub1Pan,
    kParamXfdToeFifthPan, kParamXfdToeOct1Pan, kParamXfdToeOct2Pan,
    kParamXfdToeQ, kParamXfdToeEnv, kParamXfdToeSpread,
    kParamXfdToeInput,
    kParamXfdToeDry, kParamXfdToeSub2, kParamXfdToeSub1,
    kParamXfdToeFifth, kParamXfdToeOct1, kParamXfdToeOct2,
    kParamXfdToeAttack, kParamXfdToeFilter, kParamXfdToeDetune,

    kParamBypass,
    kParamCount
};

#endif // DISTRHO_PLUGIN_INFO_H_INCLUDED
