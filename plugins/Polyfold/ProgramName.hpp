/*
 * Polyfold - which preset do these parameter values represent?
 *
 * The face names the preset the controls currently match instead of
 * tracking program changes, so it also follows presets loaded by mod-ui,
 * a host state file or a program slot that never notifies the UI.  Kept
 * out of the UI class so the matching (and its tolerance) is testable.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <cmath>

#include "DistrhoPluginInfo.h"
#include "Presets.hpp"

namespace pf_preset {

// Values are compared with a small relative tolerance: hosts restore a
// state through decimal text (TTL/state files) and the round trip is not
// guaranteed to be bit-exact.  Bypass is a host control, not part of a
// preset, so it is not compared.
inline bool valuesMatch(const float* a, const float* b)
{
    for (int i = 0; i < kParamBypass; ++i) {
        const float tol = 1.0e-4f * std::max(1.0f, std::fabs(b[i]));
        if (std::fabs(a[i] - b[i]) > tol)
            return false;
    }
    return true;
}

// Index of the first entry whose values match, or -1 for MANUAL.
inline int match(const float* values)
{
    for (unsigned p = 0; p < preset_data::kCount; ++p)
        if (valuesMatch(values, preset_data::kEntries[p].value))
            return static_cast<int>(p);
    return -1;
}

} // namespace pf_preset
