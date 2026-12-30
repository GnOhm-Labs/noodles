// the SEQ panel: its drawing and its mouse, the same in Noodles' window and the DAW plugin's
#pragma once

#include <cairo.h>
#include <math.h>
#include <stdio.h>

#include <map>
#include <string>

#include "device_skin.h"
#include "seq_engine.h"
#include "skin_theme.h"

#define SN_SEQ_W 860
#define SN_SEQ_H 490
#define SN_SEQ_DIVS 6
static const char *const SN_SEQ_DIV_NAMES[SN_SEQ_DIVS] = {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32"};
static const double SN_SEQ_DIV_BEATS[SN_SEQ_DIVS] = {4, 2, 1, 0.5, 0.25, 0.125};
#define SN_SEQ_OUTS 5
static const char *const SN_SEQ_OUT_NAMES[SN_SEQ_OUTS] = {"Script", "MIDI 1", "MIDI 2", "MIDI 3", "MIDI 4"};

namespace sn_seq_look {
const double COL = 68, COL_W = 100, TOP = 94, LEN = 200, STEP_Y = 342, PICK_Y = 414, BOX_H = 34;
struct box {
    double x, w;
};
const box PICK[4] = {{294, 110}, {422, 88}, {528, 170}, {716, 122}}; // divide, root, scale, sends to

inline void rgb(cairo_t *cr, unsigned c) {
    cairo_set_source_rgb(cr, (c >> 16) / 255.0, (c >> 8 & 255) / 255.0, (c & 255) / 255.0);
}
// the panel itself is silver in the aluminium look (its keys stay dark, as on the hardware),
// and what is written on it dark
inline unsigned paper() { return skin_look() == SKIN_STYLE_DEVICE ? 0xcdd0d4 : 0x161618; }
inline unsigned ink(unsigned c) {
    if (skin_look() != SKIN_STYLE_DEVICE) return c;
    return c == 0xeeeeee ? 0x26282c : c == 0x9a9aa0 ? 0x3f4247 : 0x5c6066;
}
inline void round_rect(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
}
// drawing text is slow here (a whole redraw of it took 60 ms, and dragging a slider fell
// behind), so each label is drawn once as a mask and stamped from then on
struct label {
    cairo_surface_t *mask;
    double left, top, w, h; // the ink's box against the pen, in device pixels
};
inline const label &made(const char *text, double size) {
    static std::map<std::string, label> kept;
    char key[64];
    snprintf(key, sizeof(key), "%.2f|%s", size, text);
    auto found = kept.find(key);
    if (found != kept.end()) return found->second;
    if (kept.size() > 600) { // many window sizes: start over
        for (auto &k : kept) cairo_surface_destroy(k.second.mask);
        kept.clear();
    }
    static cairo_font_face_t *const face =
        cairo_toy_font_face_create("Arial", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_surface_t *probe = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
    cairo_t *cr = cairo_create(probe);
    cairo_set_font_face(cr, face);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t e;
    cairo_text_extents(cr, text, &e);
    cairo_destroy(cr);
    cairo_surface_destroy(probe);
    label l = {cairo_image_surface_create(CAIRO_FORMAT_A8, (int)e.width + 4, (int)e.height + 4), e.x_bearing, e.y_bearing,
               e.width, e.height};
    cr = cairo_create(l.mask);
    cairo_set_font_face(cr, face);
    cairo_set_font_size(cr, size);
    cairo_move_to(cr, 2 - e.x_bearing, 2 - e.y_bearing);
    cairo_show_text(cr, text);
    cairo_destroy(cr);
    return kept.emplace(key, l).first->second;
}
inline void words(cairo_t *cr, double x, double y, const char *text, double size, unsigned c, bool middle = true) {
    cairo_matrix_t m;
    cairo_get_matrix(cr, &m);
    const label &l = made(text, size * m.xx);
    cairo_user_to_device(cr, &x, &y);
    const double px = middle ? x - l.w / 2 : x + l.left, py = y - l.h / 2;
    cairo_save(cr);
    cairo_identity_matrix(cr);
    rgb(cr, c);
    cairo_mask_surface(cr, l.mask, floor(px - 2 + 0.5), floor(py - 2 + 0.5));
    cairo_restore(cr);
}
inline void key(cairo_t *cr, double x, double y, double w, double h, const char *text, bool lit) {
    round_rect(cr, x, y, w, h, 8);
    rgb(cr, lit ? 0xffab3d : 0x303034);
    cairo_fill_preserve(cr);
    rgb(cr, 0x0d0d0e);
    cairo_set_line_width(cr, 3);
    cairo_stroke(cr);
    words(cr, x + w / 2, y + h / 2, text, 12, lit ? 0x201200 : 0xc4c4ca);
}
} // namespace sn_seq_look

// draws into a w x h window, keeping its shape
static inline void sn_seq_draw(cairo_t *cr, int w, int h, const sn_seq &s) {
    using namespace sn_seq_look;
    rgb(cr, paper());
    cairo_paint(cr);
    const double k = w / (double)SN_SEQ_W < h / (double)SN_SEQ_H ? w / (double)SN_SEQ_W : h / (double)SN_SEQ_H;
    cairo_save(cr);
    cairo_translate(cr, (w - SN_SEQ_W * k) / 2, 0);
    cairo_scale(cr, k, k);
    words(cr, 40, 34, "SEQ", 18, ink(0xeeeeee), false);
    char count[8];
    snprintf(count, sizeof(count), "%d oct", s.range);
    words(cr, 344, 35, "RANGE", 11, ink(0x9a9aa0), false);
    key(cr, 394, 18, 100, 34, count, false);
    words(cr, 408, 35, "<", 13, 0x80808a);
    words(cr, 480, 35, ">", 13, 0x80808a);
    snprintf(count, sizeof(count), "%d", s.len);
    words(cr, 514, 35, "STEPS", 11, ink(0x9a9aa0), false);
    key(cr, 562, 18, 100, 34, count, false);
    words(cr, 576, 35, "<", 13, 0x80808a);
    words(cr, 648, 35, ">", 13, 0x80808a);
    key(cr, 694, 18, 70, 34, s.run ? "RUN" : "STOPPED", s.run);
    key(cr, 772, 18, 66, 34, "RESET", false);
    for (int i = 0; i < 8; i++) {
        const double x = COL + i * COL_W, mid = TOP + LEN / 2;
        const int v = sn_seq_snap(s.pitch[i], s.scale, s.range);
        const double y = mid - v / (12.0 * s.range) * LEN / 2;
        cairo_arc(cr, x, TOP - 20, 5, 0, 2 * M_PI);
        rgb(cr, i == s.at ? 0xffab3d : 0x333336);
        cairo_fill(cr);
        round_rect(cr, x - 4, TOP, 8, LEN, 4);
        rgb(cr, 0x2b2b2f);
        cairo_fill(cr);
        rgb(cr, 0xffab3d);
        cairo_rectangle(cr, x - 4, y < mid ? y : mid, 8, fabs(y - mid));
        cairo_fill(cr);
        rgb(cr, 0x66666e);
        cairo_rectangle(cr, x - 12, mid - 1, 24, 2);
        cairo_fill(cr);
        round_rect(cr, x - 19, y - 9, 38, 18, 5);
        rgb(cr, 0x55555c);
        cairo_fill_preserve(cr);
        rgb(cr, 0x0d0d0e);
        cairo_set_line_width(cr, 2);
        cairo_stroke(cr);
        char text[8];
        snprintf(text, sizeof(text), "%+d", v);
        words(cr, x, TOP + LEN + 17, v ? text : "0", 13, ink(0xeeeeee));
        const int n = 48 + sn_seq_note(s, i); // C3
        snprintf(text, sizeof(text), "%s%d", SN_NOTE_NAMES[n % 12], n / 12 - 1);
        words(cr, x, TOP + LEN + 34, text, 11, ink(0x9a9aa0));
        snprintf(text, sizeof(text), "%d", i + 1);
        key(cr, x - 24, STEP_Y, 48, 30, text, s.on[i]);
        if (i >= s.len) { // not used
            const unsigned p = paper();
            cairo_set_source_rgba(cr, (p >> 16) / 255.0, (p >> 8 & 255) / 255.0, (p & 255) / 255.0, 0.72);
            cairo_rectangle(cr, x - 34, TOP - 30, 68, STEP_Y + 34 - TOP + 30);
            cairo_fill(cr);
        }
    }
    words(cr, 22, 400, "PLAY MODE", 11, ink(0x9a9aa0), false);
    static const char *const mode[SN_SEQ_MODES] = {"FWD", "BWD", "PING", "RND"};
    for (int i = 0; i < SN_SEQ_MODES; i++) key(cr, 22 + i * 62, PICK_Y, 58, BOX_H, mode[i], s.mode == i);
    char divide[8], root[8];
    snprintf(divide, sizeof(divide), "%s", SN_SEQ_DIV_NAMES[s.div]);
    snprintf(root, sizeof(root), "%s", SN_NOTE_NAMES[s.root]);
    const char *label[4] = {"STEP LENGTH", "ROOT", "SCALE", "SENDS TO"};
    const char *value[4] = {divide, root, SN_SCALES[s.scale].name, SN_SEQ_OUT_NAMES[s.out]};
    for (int i = 0; i < 4; i++) {
        words(cr, PICK[i].x, 400, label[i], 11, ink(0x9a9aa0), false);
        key(cr, PICK[i].x, PICK_Y, PICK[i].w, BOX_H, value[i], false);
        words(cr, PICK[i].x + 14, PICK_Y + BOX_H / 2, "<", 13, 0x80808a);
        words(cr, PICK[i].x + PICK[i].w - 14, PICK_Y + BOX_H / 2, ">", 13, 0x80808a);
    }
    words(cr, SN_SEQ_W / 2, 470, "Steps follow Noodles' clock. A dark step button is a rest.", 11, ink(0x77777f));
    cairo_restore(cr);
}

// the mouse, in window pixels. each call gives back an op for sn_seq_apply (0: none)
struct sn_seq_mouse {
    int drag = -1; // the slider held
    int range = 1; // octaves each way now: set it before down() and move()

    static void units(int w, int h, double &x, double &y) {
        const double k = w / (double)SN_SEQ_W < h / (double)SN_SEQ_H ? w / (double)SN_SEQ_W : h / (double)SN_SEQ_H;
        x = (x - (w - SN_SEQ_W * k) / 2) / k;
        y /= k;
    }
    int pitch_at(double y) const {
        using namespace sn_seq_look;
        const int lim = 12 * range, v = (int)lrint((TOP + LEN / 2 - y) / (LEN / 2) * lim);
        return (v < -lim ? -lim : v > lim ? lim : v) + 36;
    }
    int down(int w, int h, double x, double y, int &value) {
        using namespace sn_seq_look;
        units(w, h, x, y);
        value = 0;
        if (y >= 18 && y <= 52 && x >= 394 && x <= 494) {
            value = x < 444 ? -1 : 1;
            return SN_SEQ_RANGE;
        }
        if (y >= 18 && y <= 52 && x >= 562 && x <= 662) {
            value = x < 612 ? -1 : 1;
            return SN_SEQ_LEN;
        }
        if (y >= 18 && y <= 52) return x >= 694 && x <= 764 ? SN_SEQ_RUN : x >= 772 && x <= 838 ? SN_SEQ_RESET : 0;
        for (int i = 0; i < 8; i++) {
            if (fabs(x - (COL + i * COL_W)) > 30) continue;
            if (y >= TOP - 10 && y <= TOP + LEN + 10) {
                drag = i;
                value = pitch_at(y);
                return SN_SEQ_PITCH + i;
            }
            if (y >= STEP_Y && y <= STEP_Y + 30) return SN_SEQ_STEP + i;
        }
        if (y < PICK_Y || y > PICK_Y + BOX_H) return 0;
        for (int i = 0; i < SN_SEQ_MODES; i++) {
            if (x >= 22 + i * 62 && x <= 80 + i * 62) {
                value = i;
                return SN_SEQ_MODE;
            }
        }
        for (int i = 0; i < 4; i++) { // the left half: the one before
            if (x < PICK[i].x || x > PICK[i].x + PICK[i].w) continue;
            value = x < PICK[i].x + PICK[i].w / 2 ? -1 : 1;
            return SN_SEQ_DIV + i;
        }
        return 0;
    }
    int move(int w, int h, double x, double y, int &value) {
        if (drag < 0) return 0;
        units(w, h, x, y);
        value = pitch_at(y);
        return SN_SEQ_PITCH + drag;
    }
    void up() { drag = -1; }
};
