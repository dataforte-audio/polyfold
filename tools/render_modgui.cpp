/*
 * Renders the modgui images for Polyfold from the same cairo artwork as
 * the plugin UI (plugins/Polyfold/Artwork.hpp).
 *
 *   render_modgui <outdir>        modgui images, icon.html, stylesheet.css
 *                                 and modgui.ttl
 *   render_modgui --preview <file> [scale [v0 v1 ...]]
 *   render_modgui --ui-preview <file> [scale]   (with the UI's preset keys)
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "../plugins/Polyfold/Artwork.hpp"
#include "../plugins/Polyfold/Presets.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace pf_art;

static constexpr double CSS_SCALE = 0.8;
static constexpr double IMG_SCALE = 2.0;
static constexpr int FRAMES = 61;

static bool g_fractional = false;

static std::string px(double design)
{
    const double v = design * CSS_SCALE;
    if (std::fabs(v - std::round(v)) > 1e-6) {
        std::fprintf(stderr, "error: CSS value %g px is not a whole pixel\n", v);
        g_fractional = true;
    }
    char b[32];
    std::snprintf(b, sizeof b, "%gpx", design * CSS_SCALE);
    return b;
}

static std::string place(double x, double y, double w, double h)
{
    return "left: " + px(x - w / 2) + "; top: " + px(y - h / 2) +
           "; width: " + px(w) + "; height: " + px(h) + ";";
}

static std::string film(const char* img, int frames, double w, double h)
{
    return std::string("background-image: url(/resources/") + img +
           "{{{ns}}}); background-repeat: no-repeat; background-size: " +
           px(w * frames) + " " + px(h) + ";";
}

static const char* kSym[P_COUNT] = {
    "dry", "sub2", "sub1", "fifth", "oct1", "oct2",
    "dry_pan", "sub2_pan", "sub1_pan", "fifth_pan", "oct1_pan", "oct2_pan",
    "input", "master", "attack", "filter", "q", "env", "detune", "spread",
    "dry_attack", "dry_filter", "dry_detune", "focus",
    "filter_mode", "env_attack", "env_decay", "trigger",
    "exp_on", "exp_mode", "exp_value", "exp_reverse", "exp_heel", "exp_toe",
    "quality", "left_out", "right_out", "bypass",
};

static State defaultState()
{
    State st;
    for (unsigned i = 0; i < kParamBypass; ++i)
        st.value[i] = preset_data::kDefaults.value[i];
    st.value[kParamBypass] = 0.0f;
    st.preset = preset_data::kDefaults.name;
    return st;
}

static bool write_text(const std::string& path, const std::string& body)
{
    std::ofstream f(path);
    f << body;
    std::printf("wrote %s\n", path.c_str());
    return bool(f);
}

static const char* kJacks = R"(    <div class="mod-pedal-input">
        {{#effect.ports.audio.input}}
        <div class="mod-input mod-input-disconnected" title="{{name}}" mod-role="input-audio-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-input-image"></div>
        </div>
        {{/effect.ports.audio.input}}
        {{#effect.ports.midi.input}}
        <div class="mod-input mod-input-disconnected" title="{{name}}" mod-role="input-midi-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-input-image"></div>
        </div>
        {{/effect.ports.midi.input}}
        {{#effect.ports.cv.input}}
        <div class="mod-input mod-input-disconnected" title="{{name}}" mod-role="input-cv-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-input-image"></div>
        </div>
        {{/effect.ports.cv.input}}
    </div>
    <div class="mod-pedal-output">
        {{#effect.ports.audio.output}}
        <div class="mod-output mod-output-disconnected" title="{{name}}" mod-role="output-audio-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-output-image"></div>
        </div>
        {{/effect.ports.audio.output}}
        {{#effect.ports.midi.output}}
        <div class="mod-output mod-output-disconnected" title="{{name}}" mod-role="output-midi-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-output-image"></div>
        </div>
        {{/effect.ports.midi.output}}
        {{#effect.ports.cv.output}}
        <div class="mod-output mod-output-disconnected" title="{{name}}" mod-role="output-cv-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-output-image"></div>
        </div>
        {{/effect.ports.cv.output}}
    </div>
)";

static void controlImage(const Control& c, const char*& img, int& frames,
                         double& w, double& h)
{
    w = c.w;
    h = c.h;
    frames = FRAMES;
    img = "knob.png";
    if (c.kind == kSlider) {
        img = "slider.png";
    } else if (c.kind == kKnob) {
        if (c.param == P_MASTER)
            img = "master.png";
        else if ((c.param >= P_DRY_PAN && c.param <= P_OCT2_PAN) ||
                 c.param == P_SPREAD)
            img = "pan.png";
    } else if (c.kind == kToggle) {
        if (c.param == P_FOCUS)
            img = "focus.png";
        else if (c.param == P_DRY_ATTACK)
            img = "button_a.png";
        else if (c.param == P_DRY_FILTER)
            img = "button_f.png";
        else
            img = "button_d.png";
        frames = 2;
    } else if (c.kind == kSelector) {
        img = "mode.png";
        frames = 3;
    } else {
        frames = 2;
        img = "led.png";
    }
}

static bool write_modgui_text(const std::string& dir)
{
    std::string html =
        "<div class=\"mod-pedal pf-pedal\">\n"
        "    <div mod-role=\"drag-handle\" class=\"mod-drag-handle\"></div>\n";
    std::string css = "/* generated by tools/render_modgui.cpp from Artwork.hpp -- do not edit */\n";
    css += ".pf-pedal { position: relative; width: " + px(W) + "; height: " + px(H) +
           "; background-image: url(/resources/pedal.png{{{ns}}}); background-size: " +
           px(W) + " " + px(H) + "; background-repeat: no-repeat; }\n";
    css += ".pf-pedal .pf-ctl, .pf-pedal .pf-led, .pf-pedal .pf-foot"
           " { position: absolute; cursor: pointer; z-index: 30; }\n";

    for (const Control& c : kControls) {
        if (c.kind == kFootswitch)
            continue;
        const char* img = nullptr;
        int frames = FRAMES;
        double w = c.w, h = c.h;
        controlImage(c, img, frames, w, h);
        const std::string cls = std::string("pf-") + kSym[c.param];
        html += std::string("    <div class=\"pf-ctl ") + cls +
                "\" mod-role=\"input-control-port\" mod-port-symbol=\"" +
                kSym[c.param] + "\" mod-widget=\"film\"></div>\n";
        css += std::string(".pf-pedal .") + cls + " { " + place(c.x, c.y, w, h) +
               " " + film(img, frames, w, h) + " }\n";
    }

    html +=
        "    <div class=\"pf-led mod-light\" mod-role=\"bypass-light\"></div>\n"
        "    <div class=\"pf-foot mod-footswitch\" mod-role=\"bypass\"></div>\n";
    css += ".mod-pedal.pf-pedal .pf-led { " + place(LED_X, LED_Y, 45, 45) +
           " " + film("led.png", 2, 45, 45) + " background-position: 0px 0px; }\n";
    css += ".mod-pedal.pf-pedal .pf-led.off { background-position: 0px 0px; }\n";
    css += ".mod-pedal.pf-pedal .pf-led.on { background-position: -" + px(45) + " 0px; }\n";
    css += ".pf-pedal .pf-foot { " + place(FOOT_X, FOOT_Y, 90, 90) +
           " border-radius: 50%; }\n";
    css += ".pf-pedal .mod-pedal-input, .pf-pedal .mod-pedal-output { top: " + px(300) +
           "; }\n";
    html += kJacks;
    html += "</div>\n";

    const std::string ttl =
        "@prefix modgui: <http://moddevices.com/ns/modgui#> .\n"
        "@prefix lv2:    <http://lv2plug.in/ns/lv2core#> .\n\n"
        "<http://dataforte.net/plugins/polyfold>\n"
        "    modgui:gui [\n"
        "        modgui:resourcesDirectory <modgui> ;\n"
        "        modgui:iconTemplate <modgui/icon.html> ;\n"
        "        modgui:stylesheet <modgui/stylesheet.css> ;\n"
        "        modgui:screenshot <modgui/screenshot.png> ;\n"
        "        modgui:thumbnail <modgui/thumbnail.png> ;\n"
        "        modgui:brand \"Dataforte\" ;\n"
        "        modgui:label \"Polyfold\" ;\n"
        "    ] .\n";

    return write_text(dir + "/icon.html", html) &&
           write_text(dir + "/stylesheet.css", css) &&
           write_text(dir + "/modgui.ttl", ttl);
}

static bool save(cairo_surface_t* s, const std::string& path)
{
    if (cairo_surface_write_to_png(s, path.c_str()) != CAIRO_STATUS_SUCCESS) {
        std::fprintf(stderr, "cannot write %s\n", path.c_str());
        return false;
    }
    std::printf("wrote %s (%dx%d)\n", path.c_str(),
                cairo_image_surface_get_width(s), cairo_image_surface_get_height(s));
    return true;
}

static cairo_surface_t* surface(double w, double h, double scale, cairo_t** cr)
{
    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                    (int)std::lround(w * scale),
                                                    (int)std::lround(h * scale));
    *cr = cairo_create(s);
    cairo_scale(*cr, scale, scale);
    return s;
}

static bool pedal(const std::string& path, unsigned layers, double scale, const State& st,
                  bool presetKeys = false)
{
    cairo_t* cr;
    cairo_surface_t* s = surface(W, H, scale, &cr);
    draw(cr, st, layers, presetKeys);
    cairo_destroy(cr);
    const bool ok = save(s, path);
    cairo_surface_destroy(s);
    return ok;
}

template <typename F>
static bool strip(const std::string& path, int frames, double boxW, double boxH,
                  double scale, F fn)
{
    cairo_t* cr;
    cairo_surface_t* s = surface(boxW * frames, boxH, scale, &cr);
    for (int i = 0; i < frames; ++i) {
        cairo_save(cr);
        cairo_translate(cr, i * boxW + boxW / 2, boxH / 2);
        fn(cr, i);
        cairo_restore(cr);
    }
    cairo_destroy(cr);
    const bool ok = save(s, path);
    cairo_surface_destroy(s);
    return ok;
}

int main(int argc, char** argv)
{
    if (argc >= 3 && std::string(argv[1]) == "--ui-preview") {
        const double scale = argc >= 4 ? std::atof(argv[3]) : 1.0;
        return pedal(argv[2], 3, scale, defaultState(), true) ? 0 : 1;
    }
    if (argc >= 3 && std::string(argv[1]) == "--preview") {
        const double scale = argc >= 4 ? std::atof(argv[3]) : 1.0;
        State st = defaultState();
        for (int i = 4; i < argc && i - 4 < P_COUNT; ++i)
            st.value[i - 4] = static_cast<float>(std::atof(argv[i]));
        return pedal(argv[2], 3, scale, st) ? 0 : 1;
    }
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <outdir> | --preview <file.png> [scale [values...]]\n",
                     argv[0]);
        return 1;
    }
    const std::string dir = argv[1];
    const double sc = CSS_SCALE * IMG_SCALE;
    bool ok = true;

    ok &= pedal(dir + "/pedal.png", 1, sc, defaultState());

    // one slider strip for all ten columns
    ok &= strip(dir + "/slider.png", FRAMES, SLIDER_W, SLIDER_H, sc,
                [](cairo_t* cr, int i) {
                    slider_cap(cr, 0, 0, 34, i / double(FRAMES - 1), SLIDER_TRAVEL);
                });

    ok &= strip(dir + "/pan.png", FRAMES, PAN_BOX, PAN_BOX, sc,
                [](cairo_t* cr, int i) {
                    knob_body(cr, 0, 0, PAN_R, i / double(FRAMES - 1), true);
                });
    ok &= strip(dir + "/knob.png", FRAMES, KNOB_BOX, KNOB_BOX, sc,
                [](cairo_t* cr, int i) {
                    knob_body(cr, 0, 0, KNOB_R, i / double(FRAMES - 1));
                });
    ok &= strip(dir + "/master.png", FRAMES, MASTER_BOX, MASTER_BOX, sc,
                [](cairo_t* cr, int i) {
                    knob_body(cr, 0, 0, MASTER_R, i / double(FRAMES - 1));
                });

    ok &= strip(dir + "/button_a.png", 2, BUTTON_W, BUTTON_H, sc, [](cairo_t* cr, int i) {
        button_face(cr, 0, 0, BUTTON_W, BUTTON_H, "DRY A", i == 1);
    });
    ok &= strip(dir + "/button_f.png", 2, BUTTON_W, BUTTON_H, sc, [](cairo_t* cr, int i) {
        button_face(cr, 0, 0, BUTTON_W, BUTTON_H, "DRY F", i == 1);
    });
    ok &= strip(dir + "/button_d.png", 2, BUTTON_W, BUTTON_H, sc, [](cairo_t* cr, int i) {
        button_face(cr, 0, 0, BUTTON_W, BUTTON_H, "DRY D", i == 1);
    });
    ok &= strip(dir + "/focus.png", 2, 100, 45, sc, [](cairo_t* cr, int i) {
        button_face(cr, 0, 0, 100, 45, "FOCUS", i == 1);
    });
    ok &= strip(dir + "/mode.png", 3, MODE_W, MODE_H, sc, [](cairo_t* cr, int i) {
        mode_switch(cr, 0, 0, MODE_W, MODE_H, i);
    });
    ok &= strip(dir + "/led.png", 2, 45, 45, sc, [](cairo_t* cr, int i) {
        led(cr, 0, 0, 7.0, i == 1);
    });

    ok &= pedal(dir + "/screenshot.png", 3, CSS_SCALE, defaultState());
    ok &= pedal(dir + "/thumbnail.png", 3, CSS_SCALE * 0.3, defaultState());

    ok &= write_modgui_text(dir);
    if (g_fractional) {
        std::fprintf(stderr, "error: fix the layout in Artwork.hpp "
                             "(positions must snap to 1.25 design units)\n");
        return 1;
    }
    return ok ? 0 : 1;
}
