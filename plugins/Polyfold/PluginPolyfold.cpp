/*
 * Polyfold - a polyphonic octave generator in the spirit of the EHX POG3.
 *
 * DPF wrapper: mono in / stereo out, five spliced pitch voices plus dry,
 * attack, multimode filter + envelope, detune, spread, freeze, expression
 * and the POG3 MIDI CC map.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "DistrhoPlugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "PolyfoldEngine.hpp"
#include "Presets.hpp"

START_NAMESPACE_DISTRHO

static_assert(preset_data::kParamCount == static_cast<unsigned>(kParamBypass),
              "presets/polyfold.json parameter list does not match DistrhoPluginInfo.h");

namespace {

void setEnum(Parameter& p, std::initializer_list<const char*> labels)
{
    const uint32_t n = static_cast<uint32_t>(labels.size());
    ParameterEnumerationValue* const values = new ParameterEnumerationValue[n];
    uint32_t i = 0;
    for (const char* label : labels)
    {
        values[i].label = label;
        values[i].value = static_cast<float>(i);
        ++i;
    }
    p.enumValues.count = n;
    p.enumValues.restrictedMode = true;
    p.enumValues.values = values;
}

} // namespace

// --------------------------------------------------------------------

class PluginPolyfold : public Plugin
{
public:
    PluginPolyfold()
        : Plugin(kParamCount, preset_data::kCount, 0)
    {
        for (uint32_t i = 0; i < kParamBypass; ++i)
            fParams[i] = preset_data::kDefaults.value[i];
        fParams[kParamBypass] = 0.0f;

        fEngine.setParamValues(fParams);
        fEngine.prepare(getSampleRate(), std::max<uint32_t>(512, getBufferSize()));
        fDry.resize(std::max<uint32_t>(512, getBufferSize()));
        fFadeStep = 1.0f / (0.010f * static_cast<float>(getSampleRate()));
        fWet = 1.0f;
        setLatency(fEngine.latencySamples());
    }

    ~PluginPolyfold() override = default;

protected:
    const char* getLabel() const override { return "polyfold"; }
    const char* getDescription() const override
    {
        return "Polyfold: a six-voice polyphonic octave generator (dry, -2, -1, "
               "+5th, +1, +2) with per-voice panning, attack, a multimode "
               "resonant filter with envelope, detune, stereo spread, freeze "
               "and expression control.";
    }
    const char* getMaker() const override { return "Dataforte"; }
    const char* getHomePage() const override { return "https://github.com/dataforte-audio/polyfold"; }
    const char* getLicense() const override { return "GPL-2.0-or-later"; }
    uint32_t getVersion() const override { return d_version(0, 1, 1); }
    int64_t getUniqueId() const override { return d_cconst('D', 'P', 'l', 'f'); }

    void initAudioPort(const bool input, const uint32_t index, AudioPort& port) override
    {
        port.groupId = input ? kPortGroupMono : kPortGroupStereo;
        Plugin::initAudioPort(input, index, port);
        if (input)
        {
            port.symbol = "in";
            port.name = "In";
        }
        else if (index == 0)
        {
            port.symbol = "out_l";
            port.name = "Out L";
        }
        else
        {
            port.symbol = "out_r";
            port.name = "Out R";
        }
    }

    void initParameter(const uint32_t index, Parameter& p) override
    {
        // The XFD heel/toe snapshots are hidden parameters: they are not
        // exposed on the face, but the preset programs carry them and the
        // engine morphs the twenty main controls between them.
        if (index >= kParamXfdHeelMaster && index < kParamBypass)
        {
            static const char* const names[20] = {
                "XFD HEEL MASTER", "XFD HEEL DRY PAN", "XFD HEEL -2 PAN",
                "XFD HEEL -1 PAN", "XFD HEEL +5 PAN", "XFD HEEL +1 PAN",
                "XFD HEEL +2 PAN", "XFD HEEL Q", "XFD HEEL ENV",
                "XFD HEEL SPREAD", "XFD HEEL INPUT", "XFD HEEL DRY",
                "XFD HEEL -2", "XFD HEEL -1", "XFD HEEL +5",
                "XFD HEEL +1", "XFD HEEL +2", "XFD HEEL ATTACK",
                "XFD HEEL FILTER", "XFD HEEL DETUNE",
            };
            static const char* const heelSyms[20] = {
                "xfd_heel_master", "xfd_heel_dry_pan", "xfd_heel_sub2_pan",
                "xfd_heel_sub1_pan", "xfd_heel_fifth_pan", "xfd_heel_oct1_pan",
                "xfd_heel_oct2_pan", "xfd_heel_q", "xfd_heel_env",
                "xfd_heel_spread", "xfd_heel_input", "xfd_heel_dry",
                "xfd_heel_sub2", "xfd_heel_sub1", "xfd_heel_fifth",
                "xfd_heel_oct1", "xfd_heel_oct2", "xfd_heel_attack",
                "xfd_heel_filter", "xfd_heel_detune",
            };
            static const char* const toeSyms[20] = {
                "xfd_toe_master", "xfd_toe_dry_pan", "xfd_toe_sub2_pan",
                "xfd_toe_sub1_pan", "xfd_toe_fifth_pan", "xfd_toe_oct1_pan",
                "xfd_toe_oct2_pan", "xfd_toe_q", "xfd_toe_env",
                "xfd_toe_spread", "xfd_toe_input", "xfd_toe_dry",
                "xfd_toe_sub2", "xfd_toe_sub1", "xfd_toe_fifth",
                "xfd_toe_oct1", "xfd_toe_oct2", "xfd_toe_attack",
                "xfd_toe_filter", "xfd_toe_detune",
            };
            const bool toe = index >= kParamXfdToeMaster;
            const int k = static_cast<int>(index -
                        (toe ? kParamXfdToeMaster : kParamXfdHeelMaster));
            p.hints = kParameterIsHidden;
            if (toe)
                p.name = String("XFD TOE ") + names[k];
            else
                p.name = names[k];
            p.symbol = toe ? toeSyms[k] : heelSyms[k];
            p.ranges.min = (k == 8) ? -5.0f : 0.0f;   // ENV is bipolar
            p.ranges.max = (k == 8) ? 5.0f : 10.0f;
            p.ranges.def = preset_data::kDefaults.value[index];
            return;
        }

        p.hints = kParameterIsAutomatable;
        p.ranges.min = 0.0f;
        p.ranges.max = 10.0f;
        p.ranges.def = 5.0f;

        switch (index)
        {
        case kParamDry:        p.name = "DRY";        p.symbol = "dry";        break;
        case kParamSub2:       p.name = "-2 OCT";     p.symbol = "sub2";       break;
        case kParamSub1:       p.name = "-1 OCT";     p.symbol = "sub1";       break;
        case kParamFifth:      p.name = "+5TH";       p.symbol = "fifth";      break;
        case kParamOct1:       p.name = "+1 OCT";     p.symbol = "oct1";       break;
        case kParamOct2:       p.name = "+2 OCT";     p.symbol = "oct2";       break;
        case kParamDryPan:     p.name = "DRY PAN";    p.symbol = "dry_pan";    break;
        case kParamSub2Pan:    p.name = "-2 PAN";     p.symbol = "sub2_pan";   break;
        case kParamSub1Pan:    p.name = "-1 PAN";     p.symbol = "sub1_pan";   break;
        case kParamFifthPan:   p.name = "+5 PAN";     p.symbol = "fifth_pan";  break;
        case kParamOct1Pan:    p.name = "+1 PAN";     p.symbol = "oct1_pan";   break;
        case kParamOct2Pan:    p.name = "+2 PAN";     p.symbol = "oct2_pan";   break;
        case kParamInput:      p.name = "INPUT";      p.symbol = "input";      break;
        case kParamMaster:     p.name = "MASTER";     p.symbol = "master";     break;
        case kParamAttack:     p.name = "ATTACK";     p.symbol = "attack";     break;
        case kParamFilter:     p.name = "FILTER";     p.symbol = "filter";     break;
        case kParamQ:          p.name = "Q";          p.symbol = "q";          break;
        case kParamDetune:     p.name = "DETUNE";     p.symbol = "detune";     break;
        case kParamSpread:     p.name = "SPREAD";     p.symbol = "spread";     break;
        case kParamEnv:
            p.name = "ENV"; p.symbol = "env";
            p.ranges.min = -5.0f;
            p.ranges.max = 5.0f;
            p.ranges.def = 0.0f;
            break;
        case kParamDryAttack:
            p.name = "DRY ATTACK"; p.symbol = "dry_attack";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 0.0f;
            break;
        case kParamDryFilter:
            p.name = "DRY FILTER"; p.symbol = "dry_filter";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 0.0f;
            break;
        case kParamDryDetune:
            p.name = "DRY DETUNE"; p.symbol = "dry_detune";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 0.0f;
            break;
        case kParamFocus:
            p.name = "FOCUS"; p.symbol = "focus";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 0.0f;
            break;
        case kParamFilterMode:
            p.name = "FILTER MODE"; p.symbol = "filter_mode";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 2.0f; p.ranges.def = 0.0f;
            setEnum(p, { "Low-pass", "Band-pass", "High-pass" });
            break;
        case kParamEnvAttack:
            p.name = "ENV ATTACK"; p.symbol = "env_attack";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 1.0f; p.ranges.max = 101.0f; p.ranges.def = 50.0f;
            break;
        case kParamEnvDecay:
            p.name = "ENV DECAY"; p.symbol = "env_decay";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 1.0f; p.ranges.max = 101.0f; p.ranges.def = 50.0f;
            break;
        case kParamTrigger:
            p.name = "TRIGGER"; p.symbol = "trigger";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 127.0f; p.ranges.def = 64.0f;
            break;
        case kParamExpOn:
            p.name = "EXP"; p.symbol = "exp_on";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 0.0f;
            break;
        case kParamExpMode:
            p.name = "EXP MODE"; p.symbol = "exp_mode";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 5.0f; p.ranges.def = 0.0f;
            setEnum(p, { "Volume", "Warp", "Filter", "Freeze+Gliss",
                         "Freeze+Volume", "Crossfade" });
            break;
        case kParamExpValue:
            p.name = "EXP VALUE"; p.symbol = "exp_value";
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 1.0f;
            break;
        case kParamExpReverse:
            p.name = "EXP REVERSE"; p.symbol = "exp_reverse";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 0.0f;
            break;
        case kParamExpHeel:
            p.name = "EXP HEEL"; p.symbol = "exp_heel";
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 0.0f;
            break;
        case kParamExpToe:
            p.name = "EXP TOE"; p.symbol = "exp_toe";
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 1.0f;
            break;
        case kParamQuality:
            p.name = "QUALITY"; p.symbol = "quality";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 3.0f; p.ranges.def = 1.0f;
            setEnum(p, { "20 ms (fast)", "30 ms (normal)", "40 ms (high)", "60 ms (bass)" });
            break;
        case kParamLeftOut:
            p.name = "LEFT OUT"; p.symbol = "left_out";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 1.0f;
            break;
        case kParamRightOut:
            p.name = "RIGHT OUT"; p.symbol = "right_out";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0.0f; p.ranges.max = 1.0f; p.ranges.def = 1.0f;
            break;
        case kParamBypass:
            p.initDesignation(kParameterDesignationBypass);
            p.ranges.min = 0.0f;
            p.ranges.max = 1.0f;
            p.ranges.def = 0.0f;
            break;
        }

        if (index < kParamBypass)
            p.ranges.def = preset_data::kDefaults.value[index];
    }

    void initProgramName(const uint32_t index, String& name) override
    {
        if (index < preset_data::kCount)
            name = preset_data::kEntries[index].name;
    }

    void loadProgram(const uint32_t index) override
    {
        if (index >= preset_data::kCount)
            return;
        for (uint32_t i = 0; i < kParamBypass; ++i)
            fParams[i] = preset_data::kEntries[index].value[i];
        fEngine.setParamValues(fParams);
        fEngine.resetFreeze();
    }

    float getParameterValue(const uint32_t index) const override
    {
        return index < kParamCount ? fParams[index] : 0.0f;
    }

    void setParameterValue(const uint32_t index, const float value) override
    {
        if (index < kParamCount)
            fParams[index] = value;
    }

    void activate() override
    {
        fEngine.setParamValues(fParams);
        fEngine.reset();
        fWet = fParams[kParamBypass] > 0.5f ? 0.0f : 1.0f;
        fLatency = fEngine.latencySamples();
        setLatency(fLatency);
    }

    void deactivate() override {}

    void bufferSizeChanged(const uint32_t newBufferSize) override
    {
        fEngine.setBufferSize(newBufferSize);
        fDry.resize(std::max<uint32_t>(512, newBufferSize));
    }

    void sampleRateChanged(const double newSampleRate) override
    {
        fEngine.prepare(newSampleRate, std::max<uint32_t>(512, getBufferSize()));
        fEngine.setParamValues(fParams);
        fFadeStep = 1.0f / (0.010f * static_cast<float>(newSampleRate));
        fLatency = fEngine.latencySamples();
        setLatency(fLatency);
    }

    void run(const float** inputs, float** outputs, const uint32_t frames,
             const MidiEvent* midiEvents, const uint32_t midiEventCount) override
    {
        if (frames == 0)
            return;

        handleMidi(midiEvents, midiEventCount);

        const float* const in = inputs[0];
        float* const outL = outputs[0];
        float* const outR = outputs[1];

        const uint32_t latency = fEngine.latencySamples();
        if (latency != fLatency)
        {
            fLatency = latency;
            setLatency(fLatency);
        }

        // keep the dry input for bypass and the crossfade; a host may run
        // in place, so copy before the engine writes the outputs
        std::memcpy(fDry.data(), in, sizeof(float) * frames);

        fEngine.setParamValues(fParams);
        fEngine.process(in, outL, outR, frames);

        const float target = fParams[kParamBypass] > 0.5f ? 0.0f : 1.0f;
        if (target == 1.0f && fWet == 1.0f)
            return;

        for (uint32_t i = 0; i < frames; ++i)
        {
            if (fWet < target)
                fWet = std::min(target, fWet + fFadeStep);
            else if (fWet > target)
                fWet = std::max(target, fWet - fFadeStep);

            const float d = fDry[i];
            outL[i] = d + fWet * (outL[i] - d);
            outR[i] = d + fWet * (outR[i] - d);
        }
    }

private:
    PolyfoldEngine fEngine;
    float fParams[kParamCount] = {};
    std::vector<float> fDry;
    float fWet = 1.0f;
    float fFadeStep = 0.002f;
    uint32_t fLatency = 0;

    // ---- MIDI CC map (POG3 manual, pp. 19-21) -----------------------
    void applyCC(const uint8_t cc, const uint8_t val)
    {
        const float n = static_cast<float>(val) / 127.0f;
        switch (cc)
        {
        case 1:   fParams[kParamDetune] = n * 10.0f; break;              // mod wheel
        case 4:                                                          // exp MSB
            fExpMsb = static_cast<uint16_t>(val);
            fParams[kParamExpValue] = static_cast<float>(fExpMsb * 128 + fExpLsb) / 16383.0f;
            break;
        case 36:                                                         // exp LSB
            fExpLsb = static_cast<uint16_t>(val);
            fParams[kParamExpValue] = static_cast<float>(fExpMsb * 128 + fExpLsb) / 16383.0f;
            break;
        case 7:   fParams[kParamMaster] = n * 10.0f; break;
        case 9:   fParams[kParamInput] = n * 10.0f; break;
        case 70:  fParams[kParamLeftOut] = val == 0 ? 0.0f : 1.0f; break;
        case 71:  fParams[kParamRightOut] = val == 0 ? 0.0f : 1.0f; break;
        case 72:  break;                                                 // DIRECT, not exposed
        case 73:  fParams[kParamExpOn] = val == 0 ? 0.0f : 1.0f; break;
        case 74:  fParams[kParamFocus] = val == 0 ? 0.0f : 1.0f; break;
        case 75:  fParams[kParamDryAttack] = val == 0 ? 0.0f : 1.0f; break;
        case 76:  fParams[kParamDryFilter] = val == 0 ? 0.0f : 1.0f; break;
        case 77:  fParams[kParamDryDetune] = val == 0 ? 0.0f : 1.0f; break;
        case 79:  fParams[kParamBypass] = val == 0 ? 1.0f : 0.0f; break;
        case 102: fParams[kParamDryPan] = n * 10.0f; break;
        case 103: fParams[kParamSub2Pan] = n * 10.0f; break;
        case 104: fParams[kParamSub1Pan] = n * 10.0f; break;
        case 105: fParams[kParamFifthPan] = n * 10.0f; break;
        case 106: fParams[kParamOct1Pan] = n * 10.0f; break;
        case 107: fParams[kParamOct2Pan] = n * 10.0f; break;
        case 108: fParams[kParamQ] = n * 10.0f; break;
        case 109: fParams[kParamEnv] = n * 10.0f - 5.0f; break;
        case 110: fParams[kParamSpread] = n * 10.0f; break;
        case 111: fParams[kParamDry] = n * 10.0f; break;
        case 112: fParams[kParamSub2] = n * 10.0f; break;
        case 113: fParams[kParamSub1] = n * 10.0f; break;
        case 114: fParams[kParamFifth] = n * 10.0f; break;
        case 115: fParams[kParamOct1] = n * 10.0f; break;
        case 116: fParams[kParamOct2] = n * 10.0f; break;
        case 117: fParams[kParamAttack] = n * 10.0f; break;
        case 118: fParams[kParamFilter] = n * 10.0f; break;
        case 119: fParams[kParamDetune] = n * 10.0f; break;
        default: break;
        }
    }

    void handleMidi(const MidiEvent* events, const uint32_t count)
    {
        if (events == nullptr)
            return;
        for (uint32_t i = 0; i < count; ++i)
        {
            const MidiEvent& e = events[i];
            if (e.size < 2)
                continue;
            const uint8_t status = e.data[0] & 0xF0u;
            if (status == 0xB0u && e.size >= 3)
                applyCC(e.data[1], e.data[2]);
        }
    }

    uint16_t fExpMsb = 127, fExpLsb = 127;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginPolyfold)
};

Plugin* createPlugin()
{
    return new PluginPolyfold();
}

END_NAMESPACE_DISTRHO
