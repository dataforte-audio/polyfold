/*
 * Polyfold control laws.
 *
 * The POG3 documents its control *semantics* but not most of its internal
 * ranges. Values marked ESTIMATE are musical choices, documented in the
 * README; the documented ones are noted.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <cmath>
#include <cstdint>

#include "DistrhoPluginInfo.h"
#include "PitchSplicer.h"

namespace polyfold {

constexpr float kPi = 3.14159265358979323846f;

// --- documented ---------------------------------------------------------
// POG3 manual: INPUT GAIN 0.5-3x; ATTACK max 3 s; SPREAD L max 50 ms and
// R max 150 ms (right is 3x the left); expression WRP intervals 0-120
// "decades" = 0-12 semitones.

inline float inputGain(float v) { return 0.5f * std::pow(6.0f, v / 10.0f); }
inline float masterGain(float v) { return v / 5.0f; }
inline float attackTime(float v) { const float t = v / 10.0f; return 3.0f * t * t; }
inline float spreadLeftMs(float v) { return (v / 10.0f) * 50.0f; }

// --- estimates ----------------------------------------------------------
inline float cutoffHz(float v) { return 30.0f * std::pow(400.0f, v / 10.0f); }
inline float filterQ(float v) { return 0.5f * std::pow(24.0f, v / 10.0f); }
inline float envDepthOctaves(float v) { return (v / 5.0f) * 4.0f; }
inline float detuneCents(float v) { return (v / 10.0f) * 30.0f; }
inline float filterEnvAttackSeconds(float v) { return 0.001f * std::pow(2000.0f, (v - 1.0f) / 100.0f); }
inline float filterEnvDecaySeconds(float v) { return 0.005f * std::pow(800.0f, (v - 1.0f) / 100.0f); }
inline float triggerDb(float v) { return -60.0f + (v / 127.0f) * 40.0f; }
inline float dbToAmp(float db) { return std::pow(10.0f, db / 20.0f); }

inline float levelGain(float v) { return v / 10.0f; }
inline float panPosition(float v) { return v / 10.0f; }

inline PitchSplicer::Window windowFromQuality(int q)
{
    switch (q)
    {
    case 0: return PitchSplicer::Window::ms20;
    case 1: return PitchSplicer::Window::ms30;
    case 2: return PitchSplicer::Window::ms40;
    default: return PitchSplicer::Window::ms60;
    }
}

} // namespace polyfold
