// the look of every module of this plugin, picked in the "Noodles" module's menu and kept with
// Rack's settings: Noodles' black, black with the sequencer's knobs, or aluminium
#pragma once

#include <rack.hpp>

#include <cmath>
#include <string>
#include <vector>

#include "skin_theme.h" // SKIN_STYLE_*

inline int &sn_look() {
    static int look = SKIN_STYLE_FLAT;
    return look;
}
inline bool sn_silver() { return sn_look() == SKIN_STYLE_DEVICE; }

// what is written on a panel: dark ink on the aluminium
inline NVGcolor sn_ink(NVGcolor c) {
    if (!sn_silver()) return c;
    if (c.r > 0.7f && c.b < 0.5f) return nvgRGB(0x8a, 0x4b, 0x00); // the amber words
    const float l = (c.r + c.g + c.b) / 3;
    return l > 0.8f ? nvgRGB(0x26, 0x28, 0x2c) : l > 0.55f ? nvgRGB(0x3f, 0x42, 0x47) : nvgRGB(0x5c, 0x60, 0x66);
}

// covers the dark panel art in the aluminium look; sections are its plates, in mm
struct SnPaper : rack::widget::TransparentWidget {
    std::vector<rack::math::Rect> sections;
    void draw(const DrawArgs &args) override {
        if (!sn_silver()) return;
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0, 0, box.size.x, box.size.y);
        nvgFillColor(args.vg, nvgRGB(0xcd, 0xd0, 0xd4));
        nvgFill(args.vg);
        for (const rack::math::Rect &s : sections) {
            const rack::math::Vec p = rack::mm2px(s.pos), d = rack::mm2px(s.size);
            nvgBeginPath(args.vg);
            nvgRoundedRect(args.vg, p.x, p.y, d.x, d.y, rack::mm2px(rack::math::Vec(3, 0)).x);
            nvgFillColor(args.vg, nvgRGB(0xbf, 0xc2, 0xc7));
            nvgFill(args.vg);
        }
    }
};

// Rack's black knob, as the new knobs use it, round 0, 0 with radius r. face: how far its light
// has gone round; pointer: the angle of its line from the top, or NULL for an encoder
inline void sn_rack_knob(NVGcontext *vg, float r, float face, const float *pointer) {
    const std::string art = "res/ComponentLibrary/RoundBlackKnob";
    std::shared_ptr<rack::window::Svg> still = APP->window->loadSvg(rack::asset::system(art + "_bg.svg"));
    std::shared_ptr<rack::window::Svg> turns = APP->window->loadSvg(rack::asset::system(art + ".svg"));
    if (!still || !still->handle || !turns || !turns->handle) return;
    const float w = still->handle->width;
    nvgSave(vg);
    nvgScale(vg, 2 * r / w, 2 * r / w);
    nvgSave(vg);
    nvgRotate(vg, face);
    nvgTranslate(vg, -w / 2, -w / 2);
    rack::window::svgDraw(vg, still->handle);
    nvgRestore(vg);
    if (pointer) {
        nvgRotate(vg, *pointer);
        nvgTranslate(vg, -w / 2, -w / 2);
        rack::window::svgDraw(vg, turns->handle);
    }
    nvgRestore(vg);
}

// the aluminium knob round 0, 0: its knurl turned by face; line: the pointer's angle, or NULL
inline void sn_silver_knob(NVGcontext *vg, float r, float face, const float *line) {
    auto disc = [&](float y, float rad, NVGpaint paint) {
        nvgBeginPath(vg);
        nvgCircle(vg, 0, y, rad);
        nvgFillPaint(vg, paint);
        nvgFill(vg);
    };
    nvgBeginPath(vg);
    nvgCircle(vg, 0, r * 0.08f, r);
    nvgFillColor(vg, nvgRGBAf(0, 0, 0, 0.22f));
    nvgFill(vg);
    disc(0, r, nvgLinearGradient(vg, 0, -r, 0, r, nvgRGB(0xe6, 0xe8, 0xeb), nvgRGB(0x8c, 0x91, 0x99)));
    nvgBeginPath(vg);
    for (int i = 0; i < 40; i++) {
        const float t = face + i * (float)M_PI / 20;
        nvgMoveTo(vg, std::cos(t) * r * 0.82f, std::sin(t) * r * 0.82f);
        nvgLineTo(vg, std::cos(t) * r * 0.98f, std::sin(t) * r * 0.98f);
    }
    nvgStrokeWidth(vg, r * 0.05f);
    nvgStrokeColor(vg, nvgRGBAf(0, 0, 0, 0.22f));
    nvgStroke(vg);
    disc(0, r * 0.78f, nvgLinearGradient(vg, 0, -r, 0, r, nvgRGB(0xf8, 0xf8, 0xfa), nvgRGB(0xc2, 0xc4, 0xc9)));
    if (line) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, std::sin(*line) * r * 0.3f, -std::cos(*line) * r * 0.3f);
        nvgLineTo(vg, std::sin(*line) * r * 0.68f, -std::cos(*line) * r * 0.68f);
        nvgLineCap(vg, NVG_ROUND);
        nvgStrokeWidth(vg, r * 0.13f);
        nvgStrokeColor(vg, nvgRGB(0x26, 0x28, 0x2c));
        nvgStroke(vg);
        nvgLineCap(vg, NVG_BUTT);
    }
}

// a knob that holds a value (CC, the sequencer's), drawn after the look
struct SnKnob : rack::app::Knob {
    float black = 1, fresh = 0.84f, silver = 0.92f; // of half the box, per look
    SnKnob() { speed = 1.f; }

    void draw(const DrawArgs &args) override {
        NVGcontext *vg = args.vg;
        rack::engine::ParamQuantity *q = getParamQuantity();
        const float v = q ? q->getScaledValue() : 0.f, half = box.size.x / 2, turn = (v - 0.5f) * 1.5f * (float)M_PI;
        nvgSave(vg);
        nvgTranslate(vg, half, half);
        if (sn_look() == SKIN_STYLE_KNOBS) {
            const float angle = (v - 0.5f) * 1.66f * (float)M_PI;
            sn_rack_knob(vg, half * fresh, 0, &angle);
        } else if (sn_silver()) {
            sn_silver_knob(vg, half * silver, 0, &turn);
        } else { // the black look's: the scale lit up to the value
            const float r = half * black, from = 0.75f * (float)M_PI, to = from + v * 1.5f * (float)M_PI;
            nvgLineCap(vg, NVG_ROUND);
            auto arc = [&](float end, unsigned c) {
                nvgBeginPath(vg);
                nvgArc(vg, 0, 0, r, from, end, NVG_CW);
                nvgStrokeWidth(vg, 1.6f);
                nvgStrokeColor(vg, nvgRGB(c >> 16, (c >> 8) & 255, c & 255));
                nvgStroke(vg);
            };
            arc(from + 1.5f * (float)M_PI, 0x34343b);
            if (v > 0) arc(to, 0xffb04a);
            nvgBeginPath(vg);
            nvgCircle(vg, 0, 0, r - 2.5f);
            nvgFillPaint(vg, nvgLinearGradient(vg, 0, -r, 0, r, nvgRGB(0x45, 0x45, 0x4d), nvgRGB(0x20, 0x20, 0x25)));
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgMoveTo(vg, std::cos(to) * r * 0.25f, std::sin(to) * r * 0.25f);
            nvgLineTo(vg, std::cos(to) * (r - 4.5f), std::sin(to) * (r - 4.5f));
            nvgStrokeWidth(vg, 2.f);
            nvgStrokeColor(vg, nvgRGB(0xff, 0xb0, 0x4a));
            nvgStroke(vg);
        }
        nvgRestore(vg);
    }
};
