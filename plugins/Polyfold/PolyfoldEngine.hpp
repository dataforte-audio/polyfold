/*
 * Polyfold DSP engine: five correlation-spliced pitch shifters, dry voice,
 * attack, multimode filter + envelope, detune, spread, freeze and stereo
 * panning. Framework-neutral C++ (used by the DPF wrapper and the tests).
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <cstdint>
#include <memory>

class PolyfoldEngine
{
public:
    PolyfoldEngine();
    ~PolyfoldEngine();

    /** Not real-time: sizes the shifters, delay lines and freeze ring. */
    void prepare(double sampleRate, uint32_t maxFrames);
    /** Not real-time: voice scratch buffers for a new host block size. */
    void setBufferSize(uint32_t maxFrames);
    /** Clears all state (also called on program changes from the wrapper). */
    void reset();
    /** Drops a frozen loop without touching the rest of the state. */
    void resetFreeze();

    /** Raw parameter values in the DistrhoPluginInfo.h order. */
    void setParamValues(const float* values);
    /** Mono in, stereo out. */
    void process(const float* in, float* outL, float* outR, uint32_t frames);

    /** Mean delay of the main shifter window, in samples. */
    uint32_t latencySamples() const;
    double sampleRate() const;

private:
    struct Impl;
    std::unique_ptr<Impl> fImpl;
};
