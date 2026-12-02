/*
 * Polyfold DSP engine.
 *
 * Signal flow:
 *   input gain -> soft clip
 *     -> five PitchSplicer voices (-2, -1, +5th, +1, +2) -> attack
 *     -> spread taps -> per-voice pan -> wet L/R
 *   dry (delayed by the shifter floor) -> attack/detune/spread -> pan
 *     -> wet/dry filter (optional dry) -> freeze mix -> master -> L/R
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "PolyfoldEngine.hpp"

#include "PolyfoldParams.hpp"
#include "PitchSplicer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

constexpr int kNumVoices = 5;
constexpr float kPi = polyfold::kPi;
constexpr float kBaseSemitones[kNumVoices] = { -24.0f, -12.0f, 7.0f, 12.0f, 24.0f };

// The twenty controls a POG3 Crossfade (XFD) snapshot contains, in the
// pack's snapshot order (which is also the hidden-parameter order).
constexpr int kXfdMainParam[20] = {
    kParamMaster,
    kParamDryPan, kParamSub2Pan, kParamSub1Pan,
    kParamFifthPan, kParamOct1Pan, kParamOct2Pan,
    kParamQ, kParamEnv, kParamSpread, kParamInput,
    kParamDry, kParamSub2, kParamSub1, kParamFifth, kParamOct1, kParamOct2,
    kParamAttack, kParamFilter, kParamDetune,
};
constexpr int kExpXFD = 5;

enum VoiceIndex { kSub2 = 0, kSub1, kFifth, kOct1, kOct2 };

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline float softClip(float x)
{
    // gentle converter-style saturation; unity slope at 0, tanh knee
    return std::tanh(x);
}

struct OnePole
{
    float z = 0.0f;
    float a = 0.0f;
    float process(float x) { z += a * (x - z); return z; }
};

// TPT state-variable filter (Zavalishin); all state is double.
struct SVF
{
    double ic1 = 0.0, ic2 = 0.0;
    double g = 0.0, k = 1.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;

    void set(double cutoff, double q, double sr)
    {
        cutoff = clampd(cutoff, 10.0, sr * 0.49);
        g = std::tan(kPi * cutoff / sr);
        k = 1.0 / std::max(0.05, q);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void process(double x, double& lp, double& bp, double& hp)
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
    }

    void clear() { ic1 = ic2 = 0.0; }
};

struct MonoDelay
{
    std::vector<float> buf;
    uint32_t mask = 0;
    uint32_t w = 0;

    void init(int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 8)
            n <<= 1;
        buf.assign(static_cast<size_t>(n), 0.0f);
        mask = static_cast<uint32_t>(n) - 1;
        w = 0;
    }

    void clear()
    {
        std::fill(buf.begin(), buf.end(), 0.0f);
        w = 0;
    }

    void write(float x) { buf[w & mask] = x; ++w; }

    float read(float delaySamples) const
    {
        if (delaySamples <= 0.0f)
            return buf[(w - 1) & mask];
        const double pos = static_cast<double>(w - 1) - static_cast<double>(delaySamples);
        const int64_t i = static_cast<int64_t>(std::floor(pos));
        const float t = static_cast<float>(pos - static_cast<double>(i));
        const float a = buf[static_cast<uint32_t>(i) & mask];
        const float b = buf[static_cast<uint32_t>(i + 1) & mask];
        return a + (b - a) * t;
    }
};

// Fourth-order Butterworth biquad; two cascaded pairs make the
// Linkwitz-Riley 8th-order crossover used by the polyphonic attack.
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    void set(double fc, double q, double sr, bool highpass)
    {
        const double w0 = 2.0 * kPi * fc / sr;
        const double cw = std::cos(w0);
        const double sw = std::sin(w0);
        const double alpha = sw / (2.0 * q);
        const double a0 = 1.0 + alpha;
        if (highpass)
        {
            b0 = static_cast<float>((1.0 + cw) * 0.5 / a0);
            b1 = static_cast<float>(-(1.0 + cw) / a0);
            b2 = b0;
        }
        else
        {
            b0 = static_cast<float>((1.0 - cw) * 0.5 / a0);
            b1 = static_cast<float>((1.0 - cw) / a0);
            b2 = b0;
        }
        a1 = static_cast<float>(-2.0 * cw / a0);
        a2 = static_cast<float>((1.0 - alpha) / a0);
    }

    float process(float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void clear() { z1 = z2 = 0.0f; }
};

// One Linkwitz-Riley 8th-order crossover: a 4th-order Butterworth pair
// squared.  The LP and HP outputs are in phase and sum to an allpass at
// unity, which is what keeps the attack neutral when it is disabled.
struct Xover
{
    Biquad lp[4], hp[4];

    void set(double fc, double sr)
    {
        static constexpr double q[2] = { 0.541196100146197, 1.306562964876377 };
        for (int k = 0; k < 4; ++k)
        {
            lp[k].set(fc, q[k & 1], sr, false);
            hp[k].set(fc, q[k & 1], sr, true);
        }
    }
    void clear()
    {
        for (auto& b : lp) b.clear();
        for (auto& b : hp) b.clear();
    }
};

// Stereo ring for the freeze loop (absolute positions, 64-bit so the loop
// arithmetic never wraps in a session).
struct FreezeRing
{
    std::vector<float> l, r;
    uint64_t mask = 0;
    uint64_t w = 0;

    void init(int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 8)
            n <<= 1;
        l.assign(static_cast<size_t>(n), 0.0f);
        r.assign(static_cast<size_t>(n), 0.0f);
        mask = static_cast<uint64_t>(n) - 1;
        w = 0;
    }

    void clear()
    {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
        w = 0;
    }

    void write(float a, float b) { l[w & mask] = a; r[w & mask] = b; ++w; }

    static float read(const std::vector<float>& b, uint64_t mask, double pos)
    {
        const uint64_t i = static_cast<uint64_t>(std::floor(pos));
        const float t = static_cast<float>(pos - static_cast<double>(i));
        const float x = b[i & mask];
        const float y = b[(i + 1) & mask];
        return x + (y - x) * t;
    }
};

} // namespace

// ====================================================================

struct PolyfoldEngine::Impl
{
    double sr = 48000.0;
    uint32_t maxFrames = 512;

    std::array<PitchSplicer, kNumVoices> splicers;
    std::array<std::vector<float>, kNumVoices> voiceBuf;
    std::vector<float> inBuf;    // dry/raw input
    std::vector<float> wetBuf;   // band-enveloped input fed to the shifters

    float params[kParamCount] = {};
    bool needSnap = true;

    // block-smoothed controls
    float smInput = 1.0f, smMaster = 1.0f, smLeft = 1.0f, smRight = 1.0f;
    std::array<float, kNumVoices> smLevel {};
    std::array<float, kNumVoices> smPan {};
    float smDryLevel = 0.0f, smDryPan = 0.5f;
    float smCutoffBase = 12000.0f, smQ = 0.707f, smEnvDepth = 0.0f;
    float smDetune = 0.0f, smSpreadMs = 0.0f;
    float smFreezeMix = 0.0f, smFreezeRate = 1.0f;
    float smModeW[3] = { 1.0f, 0.0f, 0.0f };
    float blockCoef = 0.2f, modeCoef = 0.002f, freezeCoef = 0.002f;
    float attackGain = 1.0f, attackCoefA = 1.0f, attackCoefR = 0.01f;
    float attackThreshold = 0.0032f; // -50 dB

    // per-sample states
    OnePole levelFollower;
    float dcState = 0.0f, dcCoef = 0.0f;

    // Polyphonic attack: a phase-coherent nine-band filterbank on the
    // input.  Each band has its own slow-attack/fast-release envelope, so
    // a new note swells in its own band while a sustained note in another
    // band stays put.  The bands sum to the input exactly at unity gain.
    static constexpr int kAttackBands = 9;
    static constexpr int kAttackCrossovers = kAttackBands - 1;
    std::array<Xover, kAttackCrossovers> xovers;
    std::array<float, kAttackBands> bandLevel {}, bandEnv {};
    float bandLevelCoef = 0.004f;
    float bandTotalLevel = 0.0f;
    float attackTimeSec = 0.0f;
    static constexpr float kBandAttackThreshold = 0.001f;
    float levelCoef = 0.004f;
    bool attackGate = false, filterGate = false;
    float filterEnv = 0.0f;
    int filterStage = 0; // 0 idle, 1 attack, 2 decay
    float filterAttackInc = 0.0f, filterDecayInc = 0.0f;
    float triggerThreshold = 0.01f;

    double lfoPhase = 0.0;
    double chorusPhase = 0.0;

    SVF wetFilter[2];
    SVF dryFilter[2];

    MonoDelay dryAlign;
    MonoDelay dryChorus;
    MonoDelay spreadFifth, spreadOct1, spreadOct2, spreadDry;

    FreezeRing freezeRing;
    bool frozen = false;
    uint32_t loopLen = 0;
    uint32_t loopXfade = 0;
    double loopPos = 0.0;
    uint64_t loopStart = 0;
    float freezeRateTarget = 1.0f;
    float freezeTarget = 0.0f;

    int qualityIndex = 1;
    PitchSplicer::Window mainWindow = PitchSplicer::Window::ms30;

    // ----- helpers ---------------------------------------------------

    void updateSplicerWindows()
    {
        mainWindow = polyfold::windowFromQuality(qualityIndex);
    }

    void snapControls()
    {
        const float* p = params;
        smInput = polyfold::inputGain(p[kParamInput]);
        smMaster = polyfold::masterGain(p[kParamMaster]);
        smLeft = p[kParamLeftOut] > 0.5f ? 1.0f : 0.0f;
        smRight = p[kParamRightOut] > 0.5f ? 1.0f : 0.0f;

        for (int v = 0; v < kNumVoices; ++v)
        {
            smLevel[static_cast<size_t>(v)] = polyfold::levelGain(p[kParamSub2 + v]);
            smPan[static_cast<size_t>(v)] = polyfold::panPosition(p[kParamSub2Pan + v]);
        }
        smDryLevel = polyfold::levelGain(p[kParamDry]);
        smDryPan = polyfold::panPosition(p[kParamDryPan]);

        smCutoffBase = polyfold::cutoffHz(p[kParamFilter]);
        smQ = polyfold::filterQ(p[kParamQ]);
        smEnvDepth = polyfold::envDepthOctaves(p[kParamEnv]);
        smDetune = polyfold::detuneCents(p[kParamDetune]);
        smSpreadMs = polyfold::spreadLeftMs(p[kParamSpread]);
        smFreezeMix = 0.0f;
        smFreezeRate = 1.0f;

        const int mode = static_cast<int>(std::lround(p[kParamFilterMode]));
        for (int m = 0; m < 3; ++m)
            smModeW[m] = (m == mode) ? 1.0f : 0.0f;

        attackGain = 1.0f;
        filterEnv = 0.0f;
        filterStage = 0;
        attackGate = filterGate = false;
        levelFollower.z = 0.0f;
        needSnap = false;
    }

    void updateBlockParams(uint32_t frames)
    {
        const float* p = params;
        if (needSnap)
            snapControls();

        blockCoef = 1.0f - std::exp(-static_cast<float>(frames) / (0.010f * static_cast<float>(sr)));
        modeCoef  = 1.0f - std::exp(-1.0f / (0.010f * static_cast<float>(sr)));
        freezeCoef = 1.0f - std::exp(-1.0f / (0.010f * static_cast<float>(sr)));
        levelCoef = 1.0f - std::exp(-1.0f / (0.005f * static_cast<float>(sr)));
        dcCoef = 1.0f - std::exp(-2.0f * kPi * 5.0f / static_cast<float>(sr));

        // expression value (reverse before use)
        const bool expOn = p[kParamExpOn] > 0.5f;
        float e = p[kParamExpValue];
        if (p[kParamExpReverse] > 0.5f)
            e = 1.0f - e;
        e = clampf(e, 0.0f, 1.0f);
        const int expMode = static_cast<int>(std::lround(p[kParamExpMode]));
        const float heel = p[kParamExpHeel];
        const float toe = p[kParamExpToe];

        // XFD: morph the twenty main controls between the stored heel and
        // toe snapshots.  With the EXP button off the live values are used.
        auto mainValue = [&](const int idx) -> float {
            if (!expOn || expMode != kExpXFD)
                return p[idx];
            for (int k = 0; k < 20; ++k)
            {
                if (kXfdMainParam[k] == idx)
                {
                    const float h = p[kParamXfdHeelMaster + k];
                    const float t = p[kParamXfdToeMaster + k];
                    return h + (t - h) * e;
                }
            }
            return p[idx];
        };

        const float inGain = polyfold::inputGain(mainValue(kParamInput));
        const float master = polyfold::masterGain(mainValue(kParamMaster));
        smInput += (inGain - smInput) * blockCoef;
        smMaster += (master - smMaster) * blockCoef;
        smLeft += ((p[kParamLeftOut] > 0.5f ? 1.0f : 0.0f) - smLeft) * blockCoef;
        smRight += ((p[kParamRightOut] > 0.5f ? 1.0f : 0.0f) - smRight) * blockCoef;

        for (int v = 0; v < kNumVoices; ++v)
        {
            const float lvl = polyfold::levelGain(mainValue(kParamSub2 + v));
            const float pan = polyfold::panPosition(mainValue(kParamSub2Pan + v));
            smLevel[static_cast<size_t>(v)] += (lvl - smLevel[static_cast<size_t>(v)]) * blockCoef;
            smPan[static_cast<size_t>(v)] += (pan - smPan[static_cast<size_t>(v)]) * blockCoef;
        }
        smDryLevel += (polyfold::levelGain(mainValue(kParamDry)) - smDryLevel) * blockCoef;
        smDryPan += (polyfold::panPosition(mainValue(kParamDryPan)) - smDryPan) * blockCoef;

        // filter cutoff: the FIL expression replaces the slider
        float cutoffPos = mainValue(kParamFilter);
        if (expOn && expMode == 2)
            cutoffPos = (heel + (toe - heel) * e) * 10.0f;
        cutoffPos = clampf(cutoffPos, 0.0f, 10.0f);

        const float cut = polyfold::cutoffHz(cutoffPos);
        const float q = polyfold::filterQ(mainValue(kParamQ));
        const float depth = polyfold::envDepthOctaves(mainValue(kParamEnv));
        smCutoffBase += (cut - smCutoffBase) * blockCoef;
        smQ += (q - smQ) * blockCoef;
        smEnvDepth += (depth - smEnvDepth) * blockCoef;

        const float det = polyfold::detuneCents(mainValue(kParamDetune));
        const float spr = polyfold::spreadLeftMs(mainValue(kParamSpread));
        smDetune += (det - smDetune) * blockCoef;
        smSpreadMs += (spr - smSpreadMs) * blockCoef;

        const int mode = static_cast<int>(std::lround(p[kParamFilterMode]));
        for (int m = 0; m < 3; ++m)
        {
            const float t = (m == mode) ? 1.0f : 0.0f;
            smModeW[m] += (t - smModeW[m]) * blockCoef;
        }

        // attack coefficients (time to ~95% = T -> tau = T/3)
        const float attackT = polyfold::attackTime(mainValue(kParamAttack));
        if (attackT < 0.0005f)
        {
            attackGain = 1.0f;
            attackCoefA = 1.0f;
        }
        else
        {
            const float tau = std::max(0.0005f, attackT / 3.0f);
            attackCoefA = 1.0f - std::exp(-1.0f / (tau * static_cast<float>(sr)));
        }
        attackCoefR = 1.0f - std::exp(-1.0f / (0.050f * static_cast<float>(sr)));
        attackTimeSec = attackT;
        bandLevelCoef = 1.0f - std::exp(-1.0f / (0.005f * static_cast<float>(sr)));

        const float envA = polyfold::filterEnvAttackSeconds(p[kParamEnvAttack]);
        const float envD = polyfold::filterEnvDecaySeconds(p[kParamEnvDecay]);
        filterAttackInc = 1.0f / (std::max(0.001f, envA) * static_cast<float>(sr));
        filterDecayInc = 1.0f / (std::max(0.005f, envD) * static_cast<float>(sr));
        triggerThreshold = polyfold::dbToAmp(polyfold::triggerDb(p[kParamTrigger]));

        // ---- pitch ratios ----
        float warp = 0.0f;
        if (expOn && expMode == 1)
            warp = (heel + (toe - heel) * e) * 12.0f;

        const float detuneSemis = smDetune * 0.01f;
        const bool focus = p[kParamFocus] > 0.5f;
        const float lfo0 = std::sin(static_cast<float>(lfoPhase));
        const float lfo1 = std::sin(static_cast<float>(lfoPhase) + kPi * 0.5f);

        for (int v = 0; v < kNumVoices; ++v)
        {
            float st = kBaseSemitones[v];
            if (v == kOct1 || v == kOct2)
            {
                if (focus)
                    st += warp;
                st += detuneSemis * (v == kOct1 ? lfo0 : lfo1);
            }
            else
            {
                st += warp;
            }

            PitchSplicer::Params sp;
            sp.semitones = st;
            sp.window = (focus && (v == kOct1 || v == kOct2))
                            ? PitchSplicer::Window::ms40
                            : mainWindow;
            splicers[static_cast<size_t>(v)].setParams(sp);
        }

        lfoPhase += 2.0 * kPi * 0.7 * static_cast<double>(frames) / sr;
        chorusPhase += 2.0 * kPi * 0.5 * static_cast<double>(frames) / sr;
        if (lfoPhase > 2.0 * kPi * 1024.0) lfoPhase -= 2.0 * kPi * 1024.0;
        if (chorusPhase > 2.0 * kPi * 1024.0) chorusPhase -= 2.0 * kPi * 1024.0;

        // ---- freeze ----
        const bool freezeMode = (expMode == 3 || expMode == 4);
        const bool wantFreeze = expOn && freezeMode && e > 0.02f;
        freezeTarget = 0.0f;
        float rate = 1.0f;
        if (wantFreeze)
        {
            if (expMode == 4) // FRV: pedal sets the frozen level
            {
                freezeTarget = e;
                rate = 1.0f;
            }
            else // FRG: pedal sets the gliss pitch (compressed near the toe)
            {
                freezeTarget = 1.0f;
                const float g = std::pow(e, 0.6f);
                const float semis = (heel + (toe - heel) * g) * 12.0f;
                rate = std::exp2(semis / 12.0f);
                if (rate < 1.0f) rate = 1.0f;
                if (rate > 4.0f) rate = 4.0f;
            }
        }
        freezeRateTarget = rate;

        if (wantFreeze && !frozen)
        {
            // capture the most recent second of the wet output
            const uint64_t maxLen = static_cast<uint64_t>(sr * 1.0);
            loopLen = static_cast<uint32_t>(std::min<uint64_t>(maxLen, freezeRing.w));
            loopXfade = static_cast<uint32_t>(std::min<uint64_t>(static_cast<uint64_t>(sr * 0.020),
                                                                 loopLen / 2));
            if (loopLen < 8)
            {
                loopLen = 0;
                frozen = false;
            }
            else
            {
                loopStart = freezeRing.w - loopLen;
                loopPos = static_cast<double>(loopLen > 2 * loopXfade
                                                ? loopLen - 2 * loopXfade : 0);
                frozen = true;
                smFreezeMix = 0.0f;
                smFreezeRate = freezeRateTarget;
            }
        }
        else if (!wantFreeze && frozen)
        {
            frozen = false;
            // the mix fades to 0; the loop is dropped once silent
        }
        if (!frozen && smFreezeMix < 1.0e-4f)
            loopLen = 0;

        const float fRate = freezeRateTarget;
        smFreezeRate += (fRate - smFreezeRate) * blockCoef;
    }

    float freezeRead(uint64_t pos) const
    {
        if (loopLen == 0)
            return 0.0f;
        return FreezeRing::read(freezeRing.l, freezeRing.mask, static_cast<double>(pos));
    }

    float freezeReadR(uint64_t pos) const
    {
        if (loopLen == 0)
            return 0.0f;
        return FreezeRing::read(freezeRing.r, freezeRing.mask, static_cast<double>(pos));
    }

    void updateBand(int b, float v)
    {
        const float lvl = std::fabs(v);
        bandLevel[static_cast<size_t>(b)] +=
            (lvl - bandLevel[static_cast<size_t>(b)]) * bandLevelCoef;
        if (attackTimeSec < 0.0005f)
        {
            bandEnv[static_cast<size_t>(b)] = 1.0f;
            return;
        }
        // A band only opens when it carries a meaningful part of the
        // input, not the first-order filterbank's leakage from another
        // band.  The floor also keeps very quiet bands from chattering.
        const float threshold = std::max(kBandAttackThreshold, 0.15f * bandTotalLevel);
        const float target = bandLevel[static_cast<size_t>(b)] > threshold
                                 ? 1.0f : 0.0f;
        float& env = bandEnv[static_cast<size_t>(b)];
        if (target > env)
            env += (1.0f - env) * attackCoefA;
        else
            env += (0.0f - env) * attackCoefR;
    }

    float bandAttack(float x)
    {
        bandTotalLevel += (std::fabs(x) - bandTotalLevel) * bandLevelCoef;
        float res = x;
        float wet = 0.0f;
        for (int b = 0; b < kAttackCrossovers; ++b)
        {
            Xover& xo = xovers[static_cast<size_t>(b)];
            float lp = res;
            for (int k = 0; k < 4; ++k) lp = xo.lp[k].process(lp);
            float hp = res;
            for (int k = 0; k < 4; ++k) hp = xo.hp[k].process(hp);
            updateBand(b, lp);
            wet += lp * bandEnv[static_cast<size_t>(b)];
            res = hp;
        }
        updateBand(kAttackCrossovers, res);
        wet += res * bandEnv[static_cast<size_t>(kAttackCrossovers)];
        return wet;
    }

    void process(const float* in, float* outL, float* outR, uint32_t frames)
    {
        if (frames == 0)
            return;
        if (frames > maxFrames)
            frames = maxFrames;

        updateBlockParams(frames);

        const float inGain = smInput;
        for (uint32_t i = 0; i < frames; ++i)
        {
            const float x = in[i] * inGain;
            dcState += (x - dcState) * dcCoef;
            inBuf[i] = softClip(x - dcState);
            wetBuf[i] = bandAttack(inBuf[i]);
        }

        for (int v = 0; v < kNumVoices; ++v)
        {
            const float* ins[1] = { wetBuf.data() };
            float* outs[1] = { voiceBuf[static_cast<size_t>(v)].data() };
            splicers[static_cast<size_t>(v)].process(ins, outs, static_cast<int>(frames), 1);
        }

        const float alignSamples = static_cast<float>(PitchSplicer::minDelaySamples(sr));
        const float spreadL = smSpreadMs * 0.001f * static_cast<float>(sr);
        const float spreadR = spreadL * 3.0f;
        const float chorusDepthMs = 5.0f;
        const float chorusBaseMs = 8.0f;
        const float chorusInc = 2.0f * kPi * 0.5f / static_cast<float>(sr);

        const bool dryAttack = params[kParamDryAttack] > 0.5f;
        const bool dryFilterOn = params[kParamDryFilter] > 0.5f;
        const bool dryDetune = params[kParamDryDetune] > 0.5f;
        const bool useDetune = smDetune > 0.05f;

        // per-voice pan gains
        float gl[kNumVoices], gr[kNumVoices];
        for (int v = 0; v < kNumVoices; ++v)
        {
            const float p = smPan[static_cast<size_t>(v)] * kPi * 0.5f;
            gl[v] = std::cos(p);
            gr[v] = std::sin(p);
        }
        const float dryPan = smDryPan * kPi * 0.5f;
        const float dryGL = std::cos(dryPan), dryGR = std::sin(dryPan);

        for (uint32_t i = 0; i < frames; ++i)
        {
            const float x = inBuf[i];

            // input level / gates
            levelFollower.a = levelCoef;
            const float lvl = levelFollower.process(std::fabs(x));
            const bool aGate = lvl > attackThreshold;
            if (aGate && !attackGate)
                attackGate = true;
            else if (!aGate && lvl < attackThreshold * 0.5f)
                attackGate = false;

            if (lvl > triggerThreshold && !filterGate)
            {
                filterGate = true;
                filterStage = 1;
                filterEnv = 0.0f;
            }
            else if (filterGate && lvl < triggerThreshold * 0.5f)
            {
                filterGate = false;
            }

            if (filterStage == 1)
            {
                filterEnv += filterAttackInc;
                if (filterEnv >= 1.0f) { filterEnv = 1.0f; filterStage = 2; }
            }
            else if (filterStage == 2)
            {
                filterEnv -= filterDecayInc;
                if (filterEnv <= 0.0f) { filterEnv = 0.0f; filterStage = 0; }
            }

            // attack gain
            const float aTarget = attackGate ? 1.0f : 0.0f;
            if (attackCoefA >= 1.0f)
                attackGain = 1.0f;
            else if (attackGain < aTarget)
                attackGain += (1.0f - attackGain) * attackCoefA;
            else
                attackGain += (0.0f - attackGain) * attackCoefR;
            if (attackGain < 1.0e-5f) attackGain = 0.0f;

            // dry path
            dryAlign.write(x);
            float dry = dryAlign.read(alignSamples);
            if (dryAttack)
                dry *= attackGain;

            if (dryDetune && useDetune)
            {
                dryChorus.write(dry);
                const float mod = 0.5f + 0.5f * std::sin(static_cast<float>(chorusPhase) +
                                                          static_cast<float>(i) * chorusInc);
                const float dMs = chorusBaseMs + chorusDepthMs * mod;
                const float wet = dryChorus.read(dMs * 0.001f * static_cast<float>(sr));
                dry = 0.5f * dry + 0.5f * wet;
            }

            float dryL = dry, dryR = dry;
            if (dryDetune)
            {
                spreadDry.write(dry);
                dryL = spreadDry.read(spreadL);
                dryR = spreadDry.read(spreadR);
            }

            // wet voices
            float wetL = 0.0f, wetR = 0.0f;
            for (int v = 0; v < kNumVoices; ++v)
            {
                float s = voiceBuf[static_cast<size_t>(v)][i];
                float sl = s, sr2 = s;
                switch (v)
                {
                case kFifth:
                    spreadFifth.write(s);
                    sl = spreadFifth.read(spreadL);
                    sr2 = spreadFifth.read(spreadR);
                    break;
                case kOct1:
                    spreadOct1.write(s);
                    sl = spreadOct1.read(spreadL);
                    sr2 = spreadOct1.read(spreadR);
                    break;
                case kOct2:
                    spreadOct2.write(s);
                    sl = spreadOct2.read(spreadL);
                    sr2 = spreadOct2.read(spreadR);
                    break;
                default:
                    break;
                }
                const float lv = smLevel[static_cast<size_t>(v)];
                wetL += sl * gl[v] * lv;
                wetR += sr2 * gr[v] * lv;
            }
            wetL += dryL * dryGL * smDryLevel;
            wetR += dryR * dryGR * smDryLevel;

            // filter coefficients (control rate) and the filter itself
            if ((i & 7u) == 0u)
            {
                const float cut = smCutoffBase * std::exp2(smEnvDepth * filterEnv);
                wetFilter[0].set(cut, smQ, sr);
                wetFilter[1].set(cut, smQ, sr);
                dryFilter[0].set(cut, smQ, sr);
                dryFilter[1].set(cut, smQ, sr);
            }

            double lp, bp, hp;
            double wl = 0.0, wr = 0.0, dl = 0.0, dr = 0.0;
            wetFilter[0].process(static_cast<double>(wetL), lp, bp, hp);
            wl = lp * smModeW[0] + bp * smModeW[1] + hp * smModeW[2];
            wetFilter[1].process(static_cast<double>(wetR), lp, bp, hp);
            wr = lp * smModeW[0] + bp * smModeW[1] + hp * smModeW[2];

            dryFilter[0].process(static_cast<double>(dryL), lp, bp, hp);
            dl = lp * smModeW[0] + bp * smModeW[1] + hp * smModeW[2];
            dryFilter[1].process(static_cast<double>(dryR), lp, bp, hp);
            dr = lp * smModeW[0] + bp * smModeW[1] + hp * smModeW[2];

            // freeze (captures the post-filter wet; the dry stays live)
            float wetOutL = static_cast<float>(wl);
            float wetOutR = static_cast<float>(wr);
            if (!frozen)
                freezeRing.write(wetOutL, wetOutR);

            const float targetMix = frozen ? freezeTarget : 0.0f;
            smFreezeMix += (targetMix - smFreezeMix) * freezeCoef;
            smFreezeMix = clampf(smFreezeMix, 0.0f, 1.0f);

            if (frozen && loopLen > 0)
            {
                const uint64_t p = loopStart + static_cast<uint64_t>(loopPos);
                float fl = freezeRead(p);
                float fr = freezeReadR(p);
                if (loopXfade > 0 && loopPos > static_cast<double>(loopLen - loopXfade))
                {
                    const double j = loopPos - static_cast<double>(loopLen - loopXfade);
                    const float t0 = static_cast<float>(j / static_cast<double>(loopXfade));
                    const float t = t0 * t0 * (3.0f - 2.0f * t0);
                    const uint64_t q = loopStart + static_cast<uint64_t>(j);
                    fl = fl * (1.0f - t) + freezeRead(q) * t;
                    fr = fr * (1.0f - t) + freezeReadR(q) * t;
                }
                wetOutL = wetOutL * (1.0f - smFreezeMix) + fl * smFreezeMix;
                wetOutR = wetOutR * (1.0f - smFreezeMix) + fr * smFreezeMix;

                loopPos += static_cast<double>(smFreezeRate);
                const double wrap = static_cast<double>(loopLen) -
                                    (loopXfade > 0 ? static_cast<double>(loopXfade) : 0.0);
                if (loopPos >= static_cast<double>(loopLen))
                    loopPos -= wrap;
                if (loopPos < 0.0)
                    loopPos = 0.0;
            }

            // expression volume, dry add, master, output enables
            float vol = 1.0f;
            if (params[kParamExpOn] > 0.5f &&
                static_cast<int>(std::lround(params[kParamExpMode])) == 0)
            {
                float e = params[kParamExpValue];
                if (params[kParamExpReverse] > 0.5f)
                    e = 1.0f - e;
                vol = clampf(e, 0.0f, 1.0f);
            }

            float outl = wetOutL * vol;
            float outr = wetOutR * vol;
            if (dryFilterOn)
            {
                outl += static_cast<float>(dl) * dryGL * smDryLevel;
                outr += static_cast<float>(dr) * dryGR * smDryLevel;
            }
            else
            {
                outl += dryL * dryGL * smDryLevel;
                outr += dryR * dryGR * smDryLevel;
            }
            outl *= smMaster * smLeft;
            outr *= smMaster * smRight;

            outL[i] = outl;
            outR[i] = outr;
        }
    }

    uint32_t latencySamples() const
    {
        return static_cast<uint32_t>(PitchSplicer::latencySamples(mainWindow, sr));
    }

    void prepare(double sampleRate, uint32_t frames)
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        maxFrames = frames > 0 ? frames : 512;

        for (int v = 0; v < kNumVoices; ++v)
        {
            splicers[static_cast<size_t>(v)].prepare(sr);
            splicers[static_cast<size_t>(v)].setEnabled(true);
            voiceBuf[static_cast<size_t>(v)].assign(maxFrames, 0.0f);
        }
        inBuf.assign(maxFrames, 0.0f);
        wetBuf.assign(maxFrames, 0.0f);

        static constexpr float kBandCutoffs[kAttackCrossovers] = {
            80.0f, 160.0f, 320.0f, 640.0f, 1280.0f, 2560.0f, 5120.0f, 10240.0f
        };
        for (int b = 0; b < kAttackCrossovers; ++b)
            xovers[static_cast<size_t>(b)].set(kBandCutoffs[b], sr);

        const int maxDelay = static_cast<int>(sr * 0.155) + 8;
        spreadFifth.init(maxDelay);
        spreadOct1.init(maxDelay);
        spreadOct2.init(maxDelay);
        spreadDry.init(maxDelay);
        dryAlign.init(static_cast<int>(sr * 0.010) + 8);
        dryChorus.init(static_cast<int>(sr * 0.040) + 8);
        freezeRing.init(static_cast<int>(sr * 2.0) + 8);

        qualityIndex = static_cast<int>(std::lround(params[kParamQuality]));
        updateSplicerWindows();
        reset();
    }

    void setBufferSize(uint32_t frames)
    {
        if (frames == 0 || frames == maxFrames)
            return;
        maxFrames = frames;
        for (int v = 0; v < kNumVoices; ++v)
            voiceBuf[static_cast<size_t>(v)].assign(maxFrames, 0.0f);
        inBuf.assign(maxFrames, 0.0f);
        wetBuf.assign(maxFrames, 0.0f);
    }

    void reset()
    {
        for (auto& s : splicers)
            s.setEnabled(false);
        for (auto& s : splicers)
        {
            s.prepare(sr);
            s.setEnabled(true);
        }
        for (auto& b : voiceBuf)
            std::fill(b.begin(), b.end(), 0.0f);
        std::fill(inBuf.begin(), inBuf.end(), 0.0f);
        std::fill(wetBuf.begin(), wetBuf.end(), 0.0f);
        for (auto& x : xovers) x.clear();
        bandLevel.fill(0.0f);
        bandEnv.fill(0.0f);
        bandTotalLevel = 0.0f;

        spreadFifth.clear();
        spreadOct1.clear();
        spreadOct2.clear();
        spreadDry.clear();
        dryAlign.clear();
        dryChorus.clear();
        freezeRing.clear();

        for (auto& f : wetFilter) f.clear();
        for (auto& f : dryFilter) f.clear();

        levelFollower.z = 0.0f;
        attackGate = filterGate = false;
        attackGain = 1.0f;
        filterEnv = 0.0f;
        filterStage = 0;
        frozen = false;
        loopLen = 0;
        loopXfade = 0;
        loopPos = 0.0;
        loopStart = 0;
        smFreezeMix = 0.0f;
        needSnap = true;
    }

    void resetFreeze()
    {
        frozen = false;
        loopLen = 0;
        loopXfade = 0;
        loopPos = 0.0;
        loopStart = 0;
        smFreezeMix = 0.0f;
    }
};

// ====================================================================

PolyfoldEngine::PolyfoldEngine() : fImpl(new Impl()) {}
PolyfoldEngine::~PolyfoldEngine() = default;

void PolyfoldEngine::prepare(double sampleRate, uint32_t maxFrames)
{
    fImpl->prepare(sampleRate, maxFrames);
}

void PolyfoldEngine::setBufferSize(uint32_t maxFrames)
{
    fImpl->setBufferSize(maxFrames);
}

void PolyfoldEngine::reset()
{
    fImpl->reset();
}

void PolyfoldEngine::resetFreeze()
{
    fImpl->resetFreeze();
}

void PolyfoldEngine::setParamValues(const float* values)
{
    for (unsigned i = 0; i < kParamCount; ++i)
        fImpl->params[i] = values[i];
    const int q = static_cast<int>(std::lround(fImpl->params[kParamQuality]));
    if (q != fImpl->qualityIndex)
    {
        fImpl->qualityIndex = std::max(0, std::min(3, q));
        fImpl->updateSplicerWindows();
    }
}

void PolyfoldEngine::process(const float* in, float* outL, float* outR, uint32_t frames)
{
    fImpl->process(in, outL, outR, frames);
}

uint32_t PolyfoldEngine::latencySamples() const
{
    return fImpl->latencySamples();
}

double PolyfoldEngine::sampleRate() const
{
    return fImpl->sr;
}
