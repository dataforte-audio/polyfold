/*
 * Polyfold - pedal artwork, drawn with cairo.
 *
 * Shared by the scalable plugin UI (UIPolyfold.cpp) and by the modgui
 * renderer (tools/render_modgui.cpp), so the desktop GUI and the modgui
 * look the same. Everything is drawn in a fixed design space of W x H
 * units; callers scale the cairo context.
 *
 * The control set follows the POG3 (six voice sliders with pan knobs,
 * input gain, master, attack/filter/detune sliders with DRY buttons,
 * Q/ENV/SPREAD, FOCUS, a small display and the footswitch), laid out as
 * one wide row of ten sliders so the pedal is wide and short. Our own
 * graphite/bone/oxblood/copper trade dress.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <cairo.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "BrandPath.hpp"
#include "DistrhoPluginInfo.h"

namespace pf_art {

constexpr double W = 1260.0;
constexpr double H = 580.0;

// ---- palette ---------------------------------------------------------
struct RGB { double r, g, b; };
constexpr RGB kCaseTop    { 0.145, 0.156, 0.176 };   // graphite
constexpr RGB kCaseBottom { 0.055, 0.061, 0.073 };
constexpr RGB kPanelTop   { 0.176, 0.188, 0.212 };
constexpr RGB kPanelBot   { 0.105, 0.113, 0.130 };
constexpr RGB kEdge       { 0.36, 0.37, 0.39 };
constexpr RGB kBone       { 0.90, 0.87, 0.80 };
constexpr RGB kBoneDim    { 0.62, 0.60, 0.55 };
constexpr RGB kAmber      { 0.95, 0.62, 0.22 };
constexpr RGB kCopper     { 0.72, 0.45, 0.25 };
constexpr RGB kOxblood    { 0.52, 0.10, 0.12 };
constexpr RGB kOxbloodHi  { 0.72, 0.18, 0.19 };
constexpr RGB kBlack      { 0.035, 0.038, 0.045 };
constexpr RGB kScreenBg   { 0.020, 0.045, 0.033 };
constexpr RGB kScreenInk  { 0.55, 0.98, 0.68 };
constexpr RGB kScreenDim  { 0.25, 0.55, 0.36 };
constexpr RGB kRecess     { 0.055, 0.062, 0.072 };

// ---- controls --------------------------------------------------------
enum Kind { kKnob, kSlider, kToggle, kSelector, kFootswitch };

struct Control {
    int    param;
    Kind   kind;
    double x, y;       // centre
    double r;          // hit radius (knobs, selector, footswitch)
    double w, h;       // hit box / modgui film box (sliders, toggles)
    double travel;     // slider travel in design units (0 for non-sliders)
    double min, max;
};

// Parameter indices mirror DistrhoPluginInfo.h; the face shows a subset.
enum {
    P_DRY = kParamDry, P_SUB2 = kParamSub2, P_SUB1 = kParamSub1,
    P_FIFTH = kParamFifth, P_OCT1 = kParamOct1, P_OCT2 = kParamOct2,
    P_DRY_PAN = kParamDryPan, P_SUB2_PAN = kParamSub2Pan,
    P_SUB1_PAN = kParamSub1Pan, P_FIFTH_PAN = kParamFifthPan,
    P_OCT1_PAN = kParamOct1Pan, P_OCT2_PAN = kParamOct2Pan,
    P_INPUT = kParamInput, P_MASTER = kParamMaster,
    P_ATTACK = kParamAttack, P_FILTER = kParamFilter,
    P_Q = kParamQ, P_ENV = kParamEnv, P_DETUNE = kParamDetune,
    P_SPREAD = kParamSpread, P_DRY_ATTACK = kParamDryAttack,
    P_DRY_FILTER = kParamDryFilter, P_DRY_DETUNE = kParamDryDetune,
    P_FOCUS = kParamFocus, P_FILTER_MODE = kParamFilterMode,
    P_BYPASS = kParamBypass, P_COUNT = kParamCount
};

// Ten slider columns, one row. Every position is snapped so the modgui
// boxes land on whole CSS pixels at the 0.8 CSS scale (1.25 design units
// = 1 px).
constexpr double COL[10] = {
    372.5, 457.5, 542.5, 627.5, 712.5,
    797.5, 882.5, 967.5, 1052.5, 1137.5,
};
constexpr double KNOB_Y = 100.0;
constexpr double PAN_R = 17.0, PAN_BOX = 50.0;
constexpr double SLIDER_Y = 300.0, SLIDER_TRAVEL = 260.0;
constexpr double SLIDER_W = 45.0, SLIDER_H = 290.0;
constexpr double LABEL_Y = 462.0, BUTTON_Y = 505.0;
constexpr double BUTTON_W = 80.0, BUTTON_H = 45.0;
constexpr double MODE_W = 80.0, MODE_H = 25.0, MODE_Y = 137.5;
constexpr double KNOB_R = 12.5, KNOB_BOX = 42.5, KNOB_DX = 21.25;

// left-hand block: display, master/focus, effect LED, footswitch
constexpr double DISPLAY_X = 50.0, DISPLAY_Y = 55.0;
constexpr double DISPLAY_W = 250.0, DISPLAY_H = 110.0;
// preset soft keys, top right inside the screen (drawn by the desktop UI
// and by the previews; the modgui background leaves the screen static)
constexpr double KEY_Y = 73.0;
constexpr double KEY_W = 24.0, KEY_H = 22.0;
constexpr double KEY_PREV_X = 256.0, KEY_NEXT_X = 286.0;
constexpr double MASTER_X = 100.0, MASTER_Y = 210.0, MASTER_R = 28.0;
constexpr double MASTER_BOX = 70.0;
constexpr double FOCUS_X = 230.0, FOCUS_Y = 210.0;
constexpr double LED_X = 100.0, LED_Y = 290.0;
constexpr double FOOT_X = 180.0, FOOT_Y = 400.0, FOOT_R = 44.0;

constexpr Control kControls[] = {
    { P_DRY,    kSlider, COL[0], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_SUB2,   kSlider, COL[1], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_SUB1,   kSlider, COL[2], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_FIFTH,  kSlider, COL[3], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_OCT1,   kSlider, COL[4], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_OCT2,   kSlider, COL[5], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_INPUT,  kSlider, COL[6], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_ATTACK, kSlider, COL[7], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_FILTER, kSlider, COL[8], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_DETUNE, kSlider, COL[9], SLIDER_Y, 0, SLIDER_W, SLIDER_H, SLIDER_TRAVEL, 0, 10 },
    { P_DRY_PAN,   kKnob, COL[0], KNOB_Y, PAN_R, PAN_BOX, PAN_BOX, 0, 0, 10 },
    { P_SUB2_PAN,  kKnob, COL[1], KNOB_Y, PAN_R, PAN_BOX, PAN_BOX, 0, 0, 10 },
    { P_SUB1_PAN,  kKnob, COL[2], KNOB_Y, PAN_R, PAN_BOX, PAN_BOX, 0, 0, 10 },
    { P_FIFTH_PAN, kKnob, COL[3], KNOB_Y, PAN_R, PAN_BOX, PAN_BOX, 0, 0, 10 },
    { P_OCT1_PAN,  kKnob, COL[4], KNOB_Y, PAN_R, PAN_BOX, PAN_BOX, 0, 0, 10 },
    { P_OCT2_PAN,  kKnob, COL[5], KNOB_Y, PAN_R, PAN_BOX, PAN_BOX, 0, 0, 10 },
    { P_MASTER, kKnob, MASTER_X, MASTER_Y, MASTER_R, MASTER_BOX, MASTER_BOX, 0, 0, 10 },
    { P_Q,      kKnob, COL[8] - KNOB_DX, KNOB_Y, KNOB_R, KNOB_BOX, KNOB_BOX, 0, 0, 10 },
    { P_ENV,    kKnob, COL[8] + KNOB_DX, KNOB_Y, KNOB_R, KNOB_BOX, KNOB_BOX, 0, -5, 5 },
    { P_SPREAD, kKnob, COL[9], KNOB_Y, PAN_R, PAN_BOX, PAN_BOX, 0, 0, 10 },
    { P_DRY_ATTACK, kToggle, COL[7], BUTTON_Y, 0, BUTTON_W, BUTTON_H, 0, 0, 1 },
    { P_DRY_FILTER, kToggle, COL[8], BUTTON_Y, 0, BUTTON_W, BUTTON_H, 0, 0, 1 },
    { P_DRY_DETUNE, kToggle, COL[9], BUTTON_Y, 0, BUTTON_W, BUTTON_H, 0, 0, 1 },
    { P_FOCUS,  kToggle, FOCUS_X, FOCUS_Y, 0, 100, 45, 0, 0, 1 },
    { P_FILTER_MODE, kSelector, COL[8], MODE_Y, 0, MODE_W, MODE_H, 0, 0, 2 },
    { P_BYPASS, kFootswitch, FOOT_X, FOOT_Y, FOOT_R, 90, 90, 0, 0, 1 },
};
constexpr int kNumControls = sizeof(kControls) / sizeof(kControls[0]);

struct State {
    float value[P_COUNT] = { 0.0f };
    // name of the preset the values match, or null when the controls differ
    // from every entry (the face then prints MANUAL).  The UI derives it
    // from the parameter values, so it also follows presets set by the
    // host, mod-ui or a state load, not only program changes.
    const char* preset = nullptr;
};

// ---- helpers ---------------------------------------------------------
inline void set(cairo_t* cr, const RGB& c, double a = 1.0)
{
    cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
}

inline void rounded_rect(cairo_t* cr, double x, double y, double w, double h, double r)
{
    const double rr = std::min(r, std::min(w, h) * 0.5);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rr, y + rr, rr, -M_PI / 2, 0);
    cairo_arc(cr, x + w - rr, y + h - rr, rr, 0, M_PI / 2);
    cairo_arc(cr, x + rr, y + h - rr, rr, M_PI / 2, M_PI);
    cairo_arc(cr, x + rr, y + rr, rr, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
}

inline void vgradient(cairo_t* cr, double y0, double y1, const RGB& a, const RGB& b)
{
    cairo_pattern_t* p = cairo_pattern_create_linear(0, y0, 0, y1);
    cairo_pattern_add_color_stop_rgb(p, 0, a.r, a.g, a.b);
    cairo_pattern_add_color_stop_rgb(p, 1, b.r, b.g, b.b);
    cairo_set_source(cr, p);
    cairo_pattern_destroy(p);
}

enum Align { kLeft, kCenter, kRight };

inline void text(cairo_t* cr, const char* s, double x, double y, double size,
                 const RGB& c, Align align = kCenter, bool bold = true,
                 const char* family = "DejaVu Sans Condensed", double fitw = 0.0)
{
    cairo_select_font_face(cr, family, CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t te;
    cairo_text_extents(cr, s, &te);
    const double w = te.x_advance;
    cairo_save(cr);
    double sx = 1.0;
    if (fitw > 0.0 && w > fitw)
        sx = fitw / w;
    double xx = x;
    if (align == kCenter) xx -= 0.5 * w * sx;
    else if (align == kRight) xx -= w * sx;
    cairo_translate(cr, xx, y);
    if (sx != 1.0)
        cairo_scale(cr, sx, 1.0);
    cairo_new_path(cr);
    cairo_move_to(cr, 0, 0);
    set(cr, c);
    cairo_show_text(cr, s);
    cairo_new_path(cr);
    cairo_restore(cr);
}

// ---- drawing pieces --------------------------------------------------
inline void knob_body(cairo_t* cr, double x, double y, double r, double norm,
                      bool small = false)
{
    cairo_save(cr);
    set(cr, kBlack, 0.55);
    cairo_arc(cr, x + 1.5, y + 2.5, r + 1.0, 0, 2 * M_PI);
    cairo_fill(cr);

    cairo_pattern_t* p = cairo_pattern_create_radial(x - r * 0.35, y - r * 0.45, r * 0.15,
                                                     x, y, r * 1.15);
    cairo_pattern_add_color_stop_rgb(p, 0, 0.24, 0.25, 0.27);
    cairo_pattern_add_color_stop_rgb(p, 0.55, 0.09, 0.10, 0.12);
    cairo_pattern_add_color_stop_rgb(p, 1, 0.03, 0.035, 0.045);
    cairo_set_source(cr, p);
    cairo_arc(cr, x, y, r, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(p);

    set(cr, small ? kCopper : kEdge, 0.85);
    cairo_set_line_width(cr, small ? 1.2 : 1.0);
    cairo_arc(cr, x, y, r - 0.5, 0, 2 * M_PI);
    cairo_stroke(cr);

    const int ticks = small ? 18 : 28;
    set(cr, kEdge, 0.25);
    cairo_set_line_width(cr, 0.8);
    for (int i = 0; i < ticks; ++i) {
        const double a = 2 * M_PI * i / ticks;
        cairo_move_to(cr, x + std::cos(a) * (r - 2.2), y + std::sin(a) * (r - 2.2));
        cairo_line_to(cr, x + std::cos(a) * (r - 0.4), y + std::sin(a) * (r - 0.4));
    }
    cairo_stroke(cr);

    // pointer: 7:30 at 0, 12 at 0.5, 4:30 at 1
    const double a = -M_PI / 2.0 + (norm - 0.5) * (3.0 * M_PI / 2.0);
    set(cr, small ? kBone : kAmber, 0.95);
    cairo_set_line_width(cr, small ? 2.4 : 3.0);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, x + std::cos(a) * (r * 0.30), y + std::sin(a) * (r * 0.30));
    cairo_line_to(cr, x + std::cos(a) * (r * 0.80), y + std::sin(a) * (r * 0.80));
    cairo_stroke(cr);
    set(cr, kAmber, 0.9);
    cairo_arc(cr, x + std::cos(a) * (r * 0.30), y + std::sin(a) * (r * 0.30), 1.8, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
    cairo_restore(cr);
}

inline void slider_cap(cairo_t* cr, double x, double y, double w, double norm,
                       double travel)
{
    const double cy = y + travel * (0.5 - norm);
    const double bottom = y + travel * 0.5;
    set(cr, kAmber, 0.30);
    rounded_rect(cr, x - 3.5, std::min(cy, bottom), 7.0, std::fabs(bottom - cy), 3.5);
    cairo_fill(cr);

    set(cr, kOxblood, 0.98);
    rounded_rect(cr, x - w * 0.42, cy - 9.0, w * 0.84, 18.0, 4.0);
    cairo_fill_preserve(cr);
    set(cr, kOxbloodHi, 0.55);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
    set(cr, kOxbloodHi, 0.55);
    rounded_rect(cr, x - w * 0.34, cy - 6.5, w * 0.68, 4.0, 2.0);
    cairo_fill(cr);
    set(cr, kBone, 0.85);
    cairo_set_line_width(cr, 2.0);
    cairo_move_to(cr, x - w * 0.30, cy + 0.5);
    cairo_line_to(cr, x + w * 0.30, cy + 0.5);
    cairo_stroke(cr);
}

inline void button_face(cairo_t* cr, double x, double y, double w, double h,
                        const char* label, bool on)
{
    set(cr, on ? kOxblood : kRecess, 1.0);
    rounded_rect(cr, x - w / 2, y - h / 2, w, h, 8.0);
    cairo_fill_preserve(cr);
    set(cr, on ? kOxbloodHi : kEdge, 0.8);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    set(cr, on ? kAmber : kBoneDim, 0.95);
    cairo_arc(cr, x - w / 2 + 12.0, y, 3.2, 0, 2 * M_PI);
    cairo_fill(cr);

    text(cr, label, x + 4.0, y + 4.2, 11.0, on ? kBone : kBoneDim, kCenter, true,
         "DejaVu Sans Condensed", w - 26.0);
}

inline void led(cairo_t* cr, double x, double y, double r, bool on)
{
    if (on) {
        cairo_pattern_t* p = cairo_pattern_create_radial(x, y, 0.5, x, y, r * 3.2);
        cairo_pattern_add_color_stop_rgba(p, 0, 1.0, 0.45, 0.18, 0.55);
        cairo_pattern_add_color_stop_rgba(p, 1, 1.0, 0.45, 0.18, 0.0);
        cairo_set_source(cr, p);
        cairo_arc(cr, x, y, r * 3.2, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(p);
    }
    set(cr, on ? kAmber : RGB { 0.20, 0.15, 0.12 }, 1.0);
    cairo_arc(cr, x, y, r, 0, 2 * M_PI);
    cairo_fill_preserve(cr);
    set(cr, kBlack, 0.9);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
    if (on) {
        set(cr, RGB { 1.0, 0.9, 0.7 }, 0.9);
        cairo_arc(cr, x - r * 0.25, y - r * 0.3, r * 0.35, 0, 2 * M_PI);
        cairo_fill(cr);
    }
}

inline void mode_switch(cairo_t* cr, double x, double y, double w, double h, int index)
{
    set(cr, kRecess, 0.95);
    rounded_rect(cr, x - w / 2, y - h / 2, w, h, h / 2);
    cairo_fill_preserve(cr);
    set(cr, kBlack, 0.85);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    static const char* names[3] = { "LP", "BP", "HP" };
    for (int i = 0; i < 3; ++i) {
        const double cx = x + (i - 1) * (w / 3.0);
        const bool on = i == index;
        led(cr, cx - 10.0, y, 2.4, on);
        text(cr, names[i], cx + 2.0, y + 3.0, 7.5, on ? kAmber : kBoneDim,
             kCenter, true);
    }
}

inline void footswitch(cairo_t* cr, double x, double y, double r, bool on)
{
    set(cr, kBlack, 0.65);
    cairo_arc(cr, x + 2, y + 3, r + 6, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_t* p = cairo_pattern_create_linear(x - r, y - r, x + r, y + r);
    cairo_pattern_add_color_stop_rgb(p, 0, 0.62, 0.63, 0.65);
    cairo_pattern_add_color_stop_rgb(p, 0.45, 0.30, 0.31, 0.33);
    cairo_pattern_add_color_stop_rgb(p, 0.55, 0.78, 0.79, 0.80);
    cairo_pattern_add_color_stop_rgb(p, 1, 0.36, 0.37, 0.39);
    cairo_set_source(cr, p);
    cairo_arc(cr, x, y, r + 6, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(p);
    cairo_pattern_t* q = cairo_pattern_create_radial(x - r * 0.3, y - r * 0.4, r * 0.1,
                                                     x, y, r);
    cairo_pattern_add_color_stop_rgb(q, 0, 0.22, 0.23, 0.25);
    cairo_pattern_add_color_stop_rgb(q, 1, 0.06, 0.065, 0.075);
    cairo_set_source(cr, q);
    cairo_arc(cr, x, y, r, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(q);
    set(cr, on ? kAmber : kEdge, 0.5);
    cairo_set_line_width(cr, 1.1);
    cairo_arc(cr, x, y, r, 0, 2 * M_PI);
    cairo_stroke(cr);
}

// ---- full artwork ----------------------------------------------------
inline void draw_case(cairo_t* cr)
{
    set(cr, kBlack, 0.9);
    rounded_rect(cr, 8, 10, W - 16, H - 18, 34);
    cairo_fill(cr);
    vgradient(cr, 16, H - 16, kCaseTop, kCaseBottom);
    rounded_rect(cr, 14, 14, W - 28, H - 30, 30);
    cairo_fill_preserve(cr);
    set(cr, kEdge, 0.55);
    cairo_set_line_width(cr, 1.2);
    cairo_stroke(cr);

    vgradient(cr, 34, H - 40, kPanelTop, kPanelBot);
    rounded_rect(cr, 34, 34, W - 68, H - 70, 20);
    cairo_fill_preserve(cr);
    set(cr, kEdge, 0.30);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    const double sx[4] = { 48, W - 48, 48, W - 48 };
    const double sy[4] = { 48, 48, H - 48, H - 48 };
    for (int i = 0; i < 4; ++i) {
        set(cr, kBlack, 0.55);
        cairo_arc(cr, sx[i], sy[i], 4.6, 0, 2 * M_PI);
        cairo_fill(cr);
        set(cr, kEdge, 0.65);
        cairo_set_line_width(cr, 1.0);
        cairo_arc(cr, sx[i], sy[i], 4.2, 0, 2 * M_PI);
        cairo_stroke(cr);
        cairo_move_to(cr, sx[i] - 2.5, sy[i]);
        cairo_line_to(cr, sx[i] + 2.5, sy[i]);
        cairo_stroke(cr);
    }
}

inline void draw_display(cairo_t* cr, const State& st)
{
    set(cr, kBlack, 0.95);
    rounded_rect(cr, DISPLAY_X - 5, DISPLAY_Y - 5, DISPLAY_W + 10, DISPLAY_H + 10, 10);
    cairo_fill(cr);
    vgradient(cr, DISPLAY_Y, DISPLAY_Y + DISPLAY_H, RGB { 0.03, 0.08, 0.055 }, kScreenBg);
    rounded_rect(cr, DISPLAY_X, DISPLAY_Y, DISPLAY_W, DISPLAY_H, 7);
    cairo_fill_preserve(cr);
    set(cr, RGB { 0.18, 0.30, 0.22 }, 0.8);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    set(cr, RGB { 0.10, 0.25, 0.16 }, 0.25);
    cairo_set_line_width(cr, 0.6);
    for (double y = DISPLAY_Y + 4; y < DISPLAY_Y + DISPLAY_H - 2; y += 4)
        cairo_move_to(cr, DISPLAY_X + 4, y);
    cairo_stroke(cr);

    text(cr, "POLYFOLD", DISPLAY_X + 14, DISPLAY_Y + 20, 15, kScreenInk, kLeft, true,
         "DejaVu Sans Mono");
    text(cr, st.preset != nullptr ? st.preset : "MANUAL", DISPLAY_X + 14,
         DISPLAY_Y + 38, 11.5, kScreenInk, kLeft, true, "DejaVu Sans Mono",
         DISPLAY_W - 28.0);
    text(cr, "6 VOICES  POLYPHONIC", DISPLAY_X + 14, DISPLAY_Y + 54, 7.2, kScreenDim,
         kLeft, false, "DejaVu Sans Mono");

    char line[64];
    const float f = st.value[P_FILTER];
    const float hz = 30.0f * std::pow(400.0f, f / 10.0f);
    if (hz >= 1000.0f)
        std::snprintf(line, sizeof line, "FILTER %5.1fk  Q %4.1f", hz / 1000.0f,
                      st.value[P_Q]);
    else
        std::snprintf(line, sizeof line, "FILTER %5.0fHz Q %4.1f", hz, st.value[P_Q]);
    text(cr, line, DISPLAY_X + 14, DISPLAY_Y + 73, 8.5, kScreenInk, kLeft, false,
         "DejaVu Sans Mono");

    const float t = 3.0f * (st.value[P_ATTACK] / 10.0f) * (st.value[P_ATTACK] / 10.0f);
    std::snprintf(line, sizeof line, "ATTACK %4.2fs  MODE %s", t,
                  st.value[P_FILTER_MODE] > 1.5f ? "HP" :
                  (st.value[P_FILTER_MODE] > 0.5f ? "BP" : "LP"));
    text(cr, line, DISPLAY_X + 14, DISPLAY_Y + 91, 8.5, kScreenInk, kLeft, false,
         "DejaVu Sans Mono");

    // maker wordmark, top right of the panel
    set(cr, kBoneDim, 0.9);
    pf_brand::draw(cr, W - 100.0, 54.0, 12.0);
}

inline void draw_preset_keys(cairo_t* cr)
{
    const double xs[2] = { KEY_PREV_X, KEY_NEXT_X };
    for (int k = 0; k < 2; ++k) {
        set(cr, kBlack, 0.55);
        rounded_rect(cr, xs[k] - KEY_W * 0.5, KEY_Y - KEY_H * 0.5, KEY_W, KEY_H, 4.0);
        cairo_fill(cr);
        set(cr, kScreenDim, 0.9);
        cairo_set_line_width(cr, 1.0);
        rounded_rect(cr, xs[k] - KEY_W * 0.5, KEY_Y - KEY_H * 0.5, KEY_W, KEY_H, 4.0);
        cairo_stroke(cr);

        set(cr, kScreenInk, 0.95);
        cairo_new_path(cr);
        if (k == 1) {
            cairo_move_to(cr, xs[k] - 3.5, KEY_Y - 6.0);
            cairo_line_to(cr, xs[k] + 4.5, KEY_Y);
            cairo_line_to(cr, xs[k] - 3.5, KEY_Y + 6.0);
        } else {
            cairo_move_to(cr, xs[k] + 3.5, KEY_Y - 6.0);
            cairo_line_to(cr, xs[k] - 4.5, KEY_Y);
            cairo_line_to(cr, xs[k] + 3.5, KEY_Y + 6.0);
        }
        cairo_close_path(cr);
        cairo_fill(cr);
    }
}

inline void draw_labels(cairo_t* cr)
{
    static const char* names[6] = { "DRY", "-2 OCT", "-1 OCT", "+5TH", "+1 OCT", "+2 OCT" };
    for (int i = 0; i < 6; ++i) {
        text(cr, names[i], COL[i], LABEL_Y, 12.5, kBone, kCenter, true,
             "DejaVu Sans Condensed", 78.0);
        text(cr, "PAN", COL[i], 71.0, 6.0, kBoneDim, kCenter, false);
    }

    text(cr, "GAIN", COL[6], KNOB_Y, 8.0, kBoneDim, kCenter, true);
    text(cr, "INPUT", COL[6], LABEL_Y, 11.0, kBone, kCenter, true,
         "DejaVu Sans Condensed", 78.0);

    text(cr, "ATTACK", COL[7], LABEL_Y, 11.0, kBone, kCenter, true,
         "DejaVu Sans Condensed", 78.0);
    text(cr, "FILTER", COL[8], LABEL_Y, 11.0, kBone, kCenter, true,
         "DejaVu Sans Condensed", 78.0);
    text(cr, "DETUNE", COL[9], LABEL_Y, 11.0, kBone, kCenter, true,
         "DejaVu Sans Condensed", 78.0);

    text(cr, "Q", COL[8] - KNOB_DX, 73.0, 7.0, kBoneDim, kCenter, true);
    text(cr, "ENV", COL[8] + KNOB_DX, 73.0, 7.0, kBoneDim, kCenter, true);
    text(cr, "SPREAD", COL[9], 133.0, 7.5, kBoneDim, kCenter, true);

    text(cr, "MASTER", MASTER_X, MASTER_Y + 34.0, 8.0, kBoneDim, kCenter, true);
    text(cr, "FOCUS", FOCUS_X, FOCUS_Y + 3.5, 10.0, kBoneDim, kCenter, true);
    text(cr, "EFFECT", LED_X, LED_Y + 24.0, 7.0, kBoneDim, kCenter, true);
}

inline void draw_slider_track(cairo_t* cr, double x, double y, double travel, double w)
{
    const double top = y - travel / 2;
    set(cr, kRecess, 0.95);
    rounded_rect(cr, x - 5.5, top - 8, 11, travel + 16, 5.5);
    cairo_fill_preserve(cr);
    set(cr, kBlack, 0.8);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    set(cr, kBoneDim, 0.35);
    cairo_set_line_width(cr, 0.8);
    for (int i = 0; i <= 10; ++i) {
        const double yy = top + travel * (1.0 - i / 10.0);
        const double len = (i == 0 || i == 10) ? 7.0 : 4.0;
        cairo_move_to(cr, x - w * 0.5 + 2, yy);
        cairo_line_to(cr, x - w * 0.5 + 2 + len, yy);
        cairo_move_to(cr, x + w * 0.5 - 2 - len, yy);
        cairo_line_to(cr, x + w * 0.5 - 2, yy);
    }
    cairo_stroke(cr);
}

inline void draw_body(cairo_t* cr, const State& st)
{
    draw_case(cr);
    draw_display(cr, st);

    for (int i = 0; i < 10; ++i)
        draw_slider_track(cr, COL[i], SLIDER_Y, SLIDER_TRAVEL, SLIDER_W);

    draw_labels(cr);

    // button recesses (attack / filter / detune)
    for (int i = 7; i <= 9; ++i) {
        set(cr, kRecess, 0.8);
        rounded_rect(cr, COL[i] - BUTTON_W / 2, BUTTON_Y - BUTTON_H / 2,
                     BUTTON_W, BUTTON_H, 8);
        cairo_fill(cr);
    }
    set(cr, kRecess, 0.8);
    rounded_rect(cr, FOCUS_X - 50, FOCUS_Y - 22.5, 100, 45, 9);
    cairo_fill(cr);

    footswitch(cr, FOOT_X, FOOT_Y, FOOT_R, false);
    set(cr, kRecess, 1.0);
    cairo_arc(cr, LED_X, LED_Y, 8.0, 0, 2 * M_PI);
    cairo_fill(cr);
}

inline void draw_controls(cairo_t* cr, const State& st)
{
    for (const Control& c : kControls) {
        if (c.kind != kSlider)
            continue;
        const double span = c.max - c.min;
        const double norm = span > 0.0 ? (st.value[c.param] - c.min) / span : 0.0;
        slider_cap(cr, c.x, c.y, c.w, norm, c.travel);
    }

    for (int i = 0; i < 6; ++i)
        knob_body(cr, COL[i], KNOB_Y, PAN_R, st.value[P_DRY_PAN + i] / 10.0, true);
    knob_body(cr, MASTER_X, MASTER_Y, MASTER_R, st.value[P_MASTER] / 10.0);
    knob_body(cr, COL[8] - KNOB_DX, KNOB_Y, KNOB_R, st.value[P_Q] / 10.0);
    knob_body(cr, COL[8] + KNOB_DX, KNOB_Y, KNOB_R, (st.value[P_ENV] + 5.0f) / 10.0);
    knob_body(cr, COL[9], KNOB_Y, PAN_R, st.value[P_SPREAD] / 10.0, true);

    mode_switch(cr, COL[8], MODE_Y, MODE_W, MODE_H,
                static_cast<int>(std::lround(st.value[P_FILTER_MODE])));

    button_face(cr, COL[7], BUTTON_Y, BUTTON_W, BUTTON_H, "DRY A",
                st.value[P_DRY_ATTACK] > 0.5f);
    button_face(cr, COL[8], BUTTON_Y, BUTTON_W, BUTTON_H, "DRY F",
                st.value[P_DRY_FILTER] > 0.5f);
    button_face(cr, COL[9], BUTTON_Y, BUTTON_W, BUTTON_H, "DRY D",
                st.value[P_DRY_DETUNE] > 0.5f);
    button_face(cr, FOCUS_X, FOCUS_Y, 100, 45, "FOCUS",
                st.value[P_FOCUS] > 0.5f);

    led(cr, LED_X, LED_Y, 7.0, st.value[P_BYPASS] < 0.5f);
}

inline void draw(cairo_t* cr, const State& st, unsigned layers = 3, bool presetKeys = false)
{
    if (layers & 1u)
        draw_body(cr, st);
    if (layers & 2u) {
        draw_controls(cr, st);
        if (presetKeys)
            draw_preset_keys(cr);
    }
}

} // namespace pf_art
