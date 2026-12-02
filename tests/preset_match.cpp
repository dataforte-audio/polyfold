/*
 * Unit test for ProgramName.hpp: the face names the preset whose values
 * the controls match, and says MANUAL once they differ.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "../plugins/Polyfold/ProgramName.hpp"

#include <cstdio>

static int failures = 0;

static void
check(bool ok, const char* msg)
{
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", msg);
    if (!ok)
        ++failures;
}

int
main()
{
    float v[kParamCount];

    // every preset matches itself, or an earlier entry with identical values
    // (the converted pack has a few duplicates, so the first name wins)
    bool all = true;
    for (unsigned p = 0; p < preset_data::kCount; ++p) {
        for (unsigned i = 0; i < preset_data::kParamCount; ++i)
            v[i] = preset_data::kEntries[p].value[i];
        const int got = pf_preset::match(v);
        bool expected = false;
        for (unsigned q = 0; q <= p && !expected; ++q)
            expected = pf_preset::valuesMatch(v, preset_data::kEntries[q].value);
        if (!expected || got < 0 || got > static_cast<int>(p)) {
            std::printf("  preset %u (%s) matched %d\n", p,
                        preset_data::kEntries[p].name, got);
            all = false;
        }
    }
    check(all, "every preset's values match an entry");

    // defaults are a preset too
    for (int i = 0; i < kParamCount; ++i)
        v[i] = 0.0f;
    for (unsigned i = 0; i < preset_data::kParamCount; ++i)
        v[i] = preset_data::kDefaults.value[i];
    const int def = pf_preset::match(v);
    check(def >= 0, "the defaults name a preset");

    // one control moved far enough to be another setting -> MANUAL
    for (int i = 0; i < kParamCount; ++i)
        v[i] = 0.0f;
    for (unsigned i = 0; i < preset_data::kParamCount; ++i)
        v[i] = preset_data::kEntries[1].value[i];
    v[kParamAttack] += 0.5f;
    check(pf_preset::match(v) == -1, "an edited control reads MANUAL");

    // ...but a value that only differs by restore rounding still matches
    v[kParamAttack] -= 0.5f;
    v[kParamFilter] += 0.0005f;
    check(pf_preset::match(v) >= 0, "restore rounding still matches");

    // bypass is not part of a preset
    v[kParamBypass] = 1.0f;
    check(pf_preset::match(v) >= 0, "bypass does not affect the name");

    std::printf(failures ? "PRESET NAME TESTS FAILED\n" : "ALL PRESET NAME TESTS PASSED\n");
    return failures ? 1 : 0;
}
