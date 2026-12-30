// the 8-step sequencer, without any drawing or timing: Noodles, the DAW plugin and the Rack
// module share it. a step holds a number of semitones, up to one, two or three octaves down
// or up (the range), which is snapped to the scale when it is shown and played
#pragma once

#include <stdint.h>
#include <stdlib.h>

enum { SN_SEQ_FWD, SN_SEQ_BWD, SN_SEQ_PING, SN_SEQ_RND, SN_SEQ_MODES };

struct sn_scale {
    const char *name;
    uint16_t notes; // bit n: n semitones above the root
};
static const sn_scale SN_SCALES[] = {
    {"Chromatic", 0xfff},      {"Major", 0xab5},          {"Minor", 0x5ad},
    {"Harmonic min", 0x9ad},   {"Melodic min", 0xaad},    {"Dorian", 0x6ad},
    {"Phrygian", 0x5ab},       {"Lydian", 0xad5},         {"Mixolydian", 0x6b5},
    {"Major penta", 0x295},    {"Minor penta", 0x4a9},    {"Blues", 0x4e9},
};
static const int SN_SCALE_N = (int)(sizeof(SN_SCALES) / sizeof(SN_SCALES[0]));
static const char *const SN_NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// what a click or drag asks for: an op and a value
enum {
    SN_SEQ_HERE = 0, // the DAW plugin's panel is open (said again and again)
    SN_SEQ_PITCH = 1, // 1-8: step's pitch, value 0-72 (36: the root)
    SN_SEQ_STEP = 11, // 11-18: step on or off
    SN_SEQ_MODE = 20, // value: a mode
    SN_SEQ_DIV = 21,  // value: -1 or 1, the next one
    SN_SEQ_ROOT = 22,
    SN_SEQ_SCALE = 23,
    SN_SEQ_OUT = 24,
    SN_SEQ_RUN = 25,  // run or stop
    SN_SEQ_RESET = 26,
    SN_SEQ_LEN = 27,  // how many steps are used: value -1 or 1
    SN_SEQ_RANGE = 28, // octaves each way: value -1 or 1
};

struct sn_seq {
    int8_t pitch[8];
    uint8_t on[8];
    uint8_t mode, div, root, scale, out, run;
    int8_t at;   // the step playing, -1: none yet
    int8_t back; // ping pong is on its way back
    // older files end before these two
    uint8_t len;   // steps used, 1-8
    uint8_t range; // octaves each way, 1-3
};

static inline void sn_seq_init(sn_seq &s) {
    static const int8_t first[8] = {0, 3, 7, 12, -2, -5, -12, 5};
    for (int i = 0; i < 8; i++) s.pitch[i] = first[i], s.on[i] = 1;
    s.mode = SN_SEQ_FWD, s.div = 3, s.root = 0, s.scale = 2, s.out = 0, s.run = 0, s.at = -1, s.back = 0, s.len = 8, s.range = 1;
}

// the nearest note of the scale, the lower one when two are as near
static inline int sn_seq_snap(int semi, int scale, int range) {
    const int lim = 12 * range;
    semi = semi < -lim ? -lim : semi > lim ? lim : semi; // set wider than the range is now
    const uint16_t notes = SN_SCALES[scale].notes;
    for (int d = 0; d < 12; d++) {
        if (notes >> (((semi - d) % 12 + 12) % 12) & 1 && semi - d >= -lim) return semi - d;
        if (notes >> (((semi + d) % 12 + 12) % 12) & 1 && semi + d <= lim) return semi + d;
    }
    return semi;
}

// semitones from the root's octave, root included
static inline int sn_seq_note(const sn_seq &s, int step) { return s.root + sn_seq_snap(s.pitch[step], s.scale, s.range); }

static inline void sn_seq_advance(sn_seq &s) {
    const int n = s.len;
    if (s.at >= n) s.at = (int8_t)(n - 1); // it was made shorter
    if (n == 1) {
        s.at = 0;
    } else if (s.mode == SN_SEQ_RND) {
        s.at = (int8_t)(rand() % n);
    } else if (s.mode == SN_SEQ_BWD) {
        s.at = (int8_t)(s.at <= 0 ? n - 1 : s.at - 1);
    } else if (s.mode == SN_SEQ_PING) { // the ends play once
        if (s.at < 0) {
            s.at = 0, s.back = 0;
            return;
        }
        if (s.at >= n - 1) s.back = 1;
        if (s.at <= 0) s.back = 0;
        s.at = (int8_t)(s.at + (s.back ? -1 : 1));
    } else {
        s.at = (int8_t)((s.at + 1) % n);
    }
}

// divisions: how many of them `divs` has (they differ: note lengths here, clock pulses in Rack)
static inline void sn_seq_apply(sn_seq &s, int op, int value, int divs, int outs) {
    auto next = [value](int now, int n) { return (uint8_t)(((now + (value < 0 ? -1 : 1)) % n + n) % n); };
    if (op >= SN_SEQ_PITCH && op < SN_SEQ_PITCH + 8) {
        const int v = value - 36, lim = 12 * s.range;
        s.pitch[op - SN_SEQ_PITCH] = (int8_t)(v < -lim ? -lim : v > lim ? lim : v);
    } else if (op >= SN_SEQ_STEP && op < SN_SEQ_STEP + 8) {
        s.on[op - SN_SEQ_STEP] ^= 1;
    } else if (op == SN_SEQ_MODE && value >= 0 && value < SN_SEQ_MODES) {
        s.mode = (uint8_t)value;
    } else if (op == SN_SEQ_DIV) {
        s.div = next(s.div, divs);
    } else if (op == SN_SEQ_ROOT) {
        s.root = next(s.root, 12);
    } else if (op == SN_SEQ_SCALE) {
        s.scale = next(s.scale, SN_SCALE_N);
    } else if (op == SN_SEQ_OUT) {
        s.out = next(s.out, outs);
    } else if (op == SN_SEQ_RUN) {
        s.run ^= 1;
    } else if (op == SN_SEQ_LEN) {
        const int n = s.len + (value < 0 ? -1 : 1);
        s.len = (uint8_t)(n < 1 ? 1 : n > 8 ? 8 : n);
    } else if (op == SN_SEQ_RANGE) {
        const int n = s.range + (value < 0 ? -1 : 1);
        s.range = (uint8_t)(n < 1 ? 1 : n > 3 ? 3 : n);
    } else if (op == SN_SEQ_RESET) {
        s.at = -1, s.back = 0;
    }
}

// a state read from a file or from another program
static inline bool sn_seq_sane(const sn_seq &s, int divs, int outs) {
    for (int i = 0; i < 8; i++)
        if (s.pitch[i] < -36 || s.pitch[i] > 36) return false;
    return s.mode < SN_SEQ_MODES && s.div < divs && s.root < 12 && s.scale < SN_SCALE_N && s.out < outs && s.at >= -1 &&
           s.at < 8 && s.len >= 1 && s.len <= 8 && s.range >= 1 && s.range <= 3;
}
