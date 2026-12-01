/*
 * Polyfold - CPU benchmark for the DSP core (not part of the plugin).
 *
 * Build/run:
 *   c++ -O3 -ffast-math -std=c++11 -Iplugins/Polyfold -o build/polyfold_cpu \
 *       tests/polyfold_cpu.cpp plugins/Polyfold/PolyfoldEngine.cpp \
 *       plugins/Polyfold/PitchSplicer.cpp
 *   build/polyfold_cpu
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "PolyfoldEngine.hpp"
#include "DistrhoPluginInfo.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

int main()
{
    constexpr double sr = 48000.0;
    constexpr int block = 256;
    constexpr double seconds = 60.0;
    const int blocks = static_cast<int>(seconds * sr / block);

    for (int voices = 0; voices <= 1; ++voices)
    {
        PolyfoldEngine engine;
        float p[kParamCount] = {};
        p[kParamDry] = 10.0f;
        p[kParamInput] = 4.0f;
        p[kParamMaster] = 5.0f;
        p[kParamFilter] = 10.0f;
        p[kParamQuality] = 1.0f;
        p[kParamLeftOut] = 1.0f;
        p[kParamRightOut] = 1.0f;
        for (int i = 0; i < 6; ++i)
            p[kParamDryPan + i] = 5.0f;
        if (voices)
        {
            p[kParamSub2] = p[kParamSub1] = 5.0f;
            p[kParamFifth] = p[kParamOct1] = p[kParamOct2] = 5.0f;
            p[kParamDetune] = 3.0f;
            p[kParamSpread] = 3.0f;
            p[kParamAttack] = 3.0f;
            p[kParamQ] = 5.0f;
            p[kParamEnv] = 3.0f;
            p[kParamDryFilter] = 1.0f;
        }
        engine.setParamValues(p);
        engine.prepare(sr, block);

        std::vector<float> in(block), l(block), r(block);
        double phase = 0.0;
        for (int i = 0; i < block; ++i)
        {
            in[i] = 0.3f * static_cast<float>(std::sin(phase));
            phase += 2.0 * 3.14159265358979323846 * 220.0 / sr;
        }

        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
            engine.process(in.data(), l.data(), r.data(), block);
        const auto t1 = std::chrono::steady_clock::now();
        const double wall = std::chrono::duration<double>(t1 - t0).count();
        std::printf("%s: %.2f %% of one core (%.1f s of audio in %.2f s)\n",
                    voices ? "all voices + effects" : "dry only",
                    100.0 * wall / seconds, seconds, wall);
    }
    return 0;
}
