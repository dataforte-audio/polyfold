/*
 * Polyfold - scalable cairo UI (DPF).
 *
 * The pedal is drawn by Artwork.hpp in a fixed design space and scaled to
 * the window, keeping the aspect ratio. Interaction is mapped through the
 * artwork's control table:
 *   sliders/knobs  drag up/down (Shift: fine), mouse wheel, double-click
 *                  resets to the default
 *   selector       click cycles LP/BP/HP
 *   buttons        click toggles
 *   footswitch     click toggles bypass
 *   screen ◀ ▶     previous/next preset (wheel over the screen also steps)
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "DistrhoUI.hpp"
#include "Artwork.hpp"
#include "Presets.hpp"
#include "ProgramName.hpp"

#include <algorithm>
#include <cmath>

START_NAMESPACE_DISTRHO

using DGL_NAMESPACE::CairoGraphicsContext;

static_assert(static_cast<int>(kParamCount) == static_cast<int>(pf_art::P_COUNT),
              "artwork and plugin parameter lists differ");

class UIPolyfold : public UI
{
public:
    UIPolyfold()
        : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT)
    {
        const double s = getScaleFactor();
        if (s != 1.0)
            setSize(static_cast<uint>(pf_art::W * s), static_cast<uint>(pf_art::H * s));
        setGeometryConstraints(static_cast<uint>(pf_art::W * 0.5 * s),
                               static_cast<uint>(pf_art::H * 0.5 * s), true, false);

        for (int i = 0; i < kParamBypass; ++i)
            fState.value[i] = preset_data::kDefaults.value[i];
        fState.value[kParamBypass] = 0.0f;
        for (int i = 0; i < pf_art::P_COUNT; ++i)
            fDefaults[i] = fState.value[i];
        updatePresetName();
    }

protected:
    void parameterChanged(const uint32_t index, const float value) override
    {
        if (index < static_cast<uint32_t>(pf_art::P_COUNT)) {
            fState.value[index] = value;
            // A host echoing the values we just wrote (or restoring the same
            // program) must not turn the name into MANUAL; a value from a
            // different program invalidates the slot.
            if (fProgramIndex >= 0 && index < static_cast<uint32_t>(kParamBypass)) {
                const float v = preset_data::kEntries[fProgramIndex].value[index];
                if (std::fabs(value - v) > 1.0e-4f * std::max(1.0f, std::fabs(v)))
                    fProgramIndex = -1;
            }
            updatePresetName();
            repaint();
        }
    }

    // LV2 UI programs extension (and the equivalent VST3/CLAP callbacks):
    // the host has already loaded the program on the plugin side, so mirror
    // the values in the face without writing them back.
    void programLoaded(const uint32_t index) override
    {
        if (index >= preset_data::kCount)
            return;
        for (uint32_t i = 0; i < kParamBypass; ++i)
            fState.value[i] = preset_data::kEntries[index].value[i];
        fProgramIndex = static_cast<int>(index);
        updatePresetName();
        repaint();
    }

    void onCairoDisplay(const CairoGraphicsContext& context) override
    {
        cairo_t* const cr = context.handle;
        updateTransform();

        cairo_set_source_rgb(cr, 0.06, 0.065, 0.075);
        cairo_paint(cr);

        cairo_save(cr);
        cairo_translate(cr, fOffX, fOffY);
        cairo_scale(cr, fScale, fScale);
        pf_art::draw(cr, fState, 3, true);
        cairo_restore(cr);
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (ev.button != 1)
            return false;

        if (!ev.press) {
            if (fDragging >= 0) {
                editParameter(fDragging, false);
                fDragging = -1;
                return true;
            }
            return false;
        }

        double dx = 0.0, dy = 0.0;
        designPoint(ev.pos.getX(), ev.pos.getY(), dx, dy);
        if (inKey(pf_art::KEY_PREV_X, dx, dy)) {
            stepPreset(-1);
            return true;
        }
        if (inKey(pf_art::KEY_NEXT_X, dx, dy)) {
            stepPreset(1);
            return true;
        }

        const pf_art::Control* c = hit(ev.pos.getX(), ev.pos.getY());
        if (c == nullptr)
            return false;

        if (c->kind == pf_art::kKnob || c->kind == pf_art::kSlider) {
            const bool dbl = c->param == fLastClickParam && ev.time - fLastClickTime < 350;
            fLastClickParam = c->param;
            fLastClickTime = ev.time;
            if (dbl) {
                setValue(c->param, fDefaults[c->param], true);
                return true;
            }
            fDragging = c->param;
            fDragY = ev.pos.getY();
            fDragValue = fState.value[c->param];
            editParameter(c->param, true);
            return true;
        }

        if (c->kind == pf_art::kSelector) {
            const int n = static_cast<int>(c->max - c->min) + 1;
            const int cur = static_cast<int>(std::lround(fState.value[c->param] - c->min));
            const int next = (cur + 1) % n;
            setValue(c->param, static_cast<float>(c->min + next), true);
            return true;
        }

        setValue(c->param, fState.value[c->param] > 0.5f ? 0.0f : 1.0f, true);
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        if (fDragging < 0)
            return false;
        const pf_art::Control* c = control(fDragging);
        const double span = c->max - c->min;
        double pixelsPerTravel = 200.0 * fScale;
        if (ev.mod & kModifierShift)
            pixelsPerTravel *= 10.0;
        const double dv = (fDragY - ev.pos.getY()) / pixelsPerTravel * span;
        setValue(fDragging, static_cast<float>(fDragValue + dv), false);
        return true;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const pf_art::Control* c = hit(ev.pos.getX(), ev.pos.getY());
        if (c == nullptr) {
            double dx = 0.0, dy = 0.0;
            designPoint(ev.pos.getX(), ev.pos.getY(), dx, dy);
            if (dx >= pf_art::DISPLAY_X && dx <= pf_art::DISPLAY_X + pf_art::DISPLAY_W &&
                dy >= pf_art::DISPLAY_Y && dy <= pf_art::DISPLAY_Y + pf_art::DISPLAY_H) {
                stepPreset(ev.delta.getY() > 0 ? -1 : 1);
                return true;
            }
            return false;
        }
        if (c->kind != pf_art::kKnob && c->kind != pf_art::kSlider &&
            c->kind != pf_art::kSelector)
            return false;
        const double step = (c->kind == pf_art::kSelector)
                                ? 1.0
                                : (c->max - c->min) / ((ev.mod & kModifierShift) ? 500.0 : 50.0);
        setValue(c->param, static_cast<float>(fState.value[c->param] + ev.delta.getY() * step),
                 true);
        return true;
    }

private:
    pf_art::State fState;
    float fDefaults[pf_art::P_COUNT] = {};
    double fScale = 1.0, fOffX = 0.0, fOffY = 0.0;
    int fDragging = -1;
    double fDragY = 0.0;
    double fDragValue = 0.0;
    int fProgramIndex = -1;
    int fPresetCursor = 0;
    int fLastClickParam = -1;
    uint fLastClickTime = 0;

    // The display names the preset the controls currently match (see
    // ProgramName.hpp); once a control is moved nothing matches and the
    // display reads MANUAL.
    static bool inKey(const double cx, const double x, const double y)
    {
        return std::abs(x - cx) <= pf_art::KEY_W * 0.5 &&
               std::abs(y - pf_art::KEY_Y) <= pf_art::KEY_H * 0.5;
    }

    void designPoint(const double px, const double py, double& x, double& y)
    {
        updateTransform();
        x = (px - fOffX) / fScale;
        y = (py - fOffY) / fScale;
    }

    // Apply a preset from the table: every parameter (including the hidden
    // expression heel/toe snapshots and the menu values that have no face
    // control) is written to the host, so switching here is the same as
    // selecting the program in the host.
    void applyPreset(const int index)
    {
        const int n = static_cast<int>(preset_data::kCount);
        if (n <= 0)
            return;
        const int p = (index % n + n) % n;
        const float* v = preset_data::kEntries[p].value;
        for (uint32_t i = 0; i < static_cast<uint32_t>(kParamBypass); ++i) {
            fState.value[i] = v[i];
            setParameterValue(i, v[i]);
        }
        fProgramIndex = p;
        fPresetCursor = p;
        updatePresetName();
        repaint();
    }

    void stepPreset(const int delta)
    {
        applyPreset(fPresetCursor + delta);
    }

    void updatePresetName()
    {
        if (fProgramIndex >= 0) {
            // the host selected this program; keep its name even when another
            // entry has the same values (the converted pack has a few)
            fState.preset = preset_data::kEntries[fProgramIndex].name;
            fPresetCursor = fProgramIndex;
            return;
        }
        const int p = pf_preset::match(fState.value);
        fState.preset = p >= 0 ? preset_data::kEntries[p].name : nullptr;
        if (p >= 0)
            fPresetCursor = p;
    }

    void updateTransform()
    {
        const double w = getWidth(), h = getHeight();
        fScale = std::min(w / pf_art::W, h / pf_art::H);
        fOffX = (w - pf_art::W * fScale) / 2.0;
        fOffY = (h - pf_art::H * fScale) / 2.0;
    }

    static const pf_art::Control* control(const int param)
    {
        for (const pf_art::Control& c : pf_art::kControls)
            if (c.param == param)
                return &c;
        return nullptr;
    }

    const pf_art::Control* hit(const double px, const double py)
    {
        updateTransform();
        const double x = (px - fOffX) / fScale;
        const double y = (py - fOffY) / fScale;
        for (const pf_art::Control& c : pf_art::kControls) {
            if (c.kind == pf_art::kKnob || c.kind == pf_art::kFootswitch) {
                const double dx = x - c.x, dy = y - c.y;
                if (dx * dx + dy * dy <= c.r * c.r)
                    return &c;
            } else {
                if (std::abs(x - c.x) <= c.w / 2 && std::abs(y - c.y) <= c.h / 2)
                    return &c;
            }
        }
        return nullptr;
    }

    void setValue(const int param, float value, const bool gesture)
    {
        const pf_art::Control* c = control(param);
        if (c == nullptr)
            return;
        value = std::max(static_cast<float>(c->min), std::min(static_cast<float>(c->max), value));
        if (c->kind == pf_art::kSelector)
            value = static_cast<float>(c->min + std::lround(value - c->min));
        else if (c->kind != pf_art::kKnob && c->kind != pf_art::kSlider)
            value = value > 0.5f ? 1.0f : 0.0f;
        if (gesture)
            editParameter(param, true);
        fState.value[param] = value;
        fProgramIndex = -1;
        updatePresetName();
        setParameterValue(param, value);
        if (gesture)
            editParameter(param, false);
        repaint();
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIPolyfold)
};

UI* createUI()
{
    return new UIPolyfold();
}

END_NAMESPACE_DISTRHO
