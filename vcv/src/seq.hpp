// "Noodles SEQ": eight steps of semitones, an octave down to an octave up, snapped to a
// scale. it needs no Noodles: a clock in, V/OCT and GATE out. 0 V is C4. positions in mm, on
// 18 HP
#pragma once

#include <rack.hpp>

#include "panel.hpp"
#include "seq_engine.h"

extern rack::plugin::Plugin *pluginInstance;
extern rack::plugin::Model *modelNoodlesSeq;

static const int SEQ_DIVS = 7;
static const int SEQ_PULSES[SEQ_DIVS] = {1, 2, 3, 4, 6, 8, 16}; // clock pulses to a step
static const float SEQ_W = 91.44f, SEQ_X0 = 7.f, SEQ_DX = 11.06f;
static inline float seqX(int i) { return SEQ_X0 + i * SEQ_DX; }

// the "Noodles" module this one touches, directly or past other add-ons, or NULL
rack::engine::Module *noodlesBeside(rack::engine::Module *m);
static const int HOST_CLOCK = 2, HOST_RESET = 3; // its CLOCK and RESET inputs (Noodles.cpp checks)

struct NoodlesSeq : rack::engine::Module {
    enum { PITCH, STEP = 8, MODE = 16, DIV, ROOT, SCALE, LEN, RANGE, PARAMS };
    enum { CLK, RESET, RUN, TRANSP, INPUTS };
    enum { VOCT, GATE, EOC, OUTPUTS };

    sn_seq s;
    rack::dsp::SchmittTrigger clock, reset, run;
    rack::dsp::PulseGenerator end, blank; // blank: the gate drops between two steps
    int pulses = 0, steps = 0;
    float since = 0, period = 0;
    bool ran = false; // RUN was high
    bool borrowed = false; // the clock is the one patched into "Noodles" beside this
    float quiet = 0, beatTime = 0; // since the last pulse, and between the last two

    NoodlesSeq() {
        config(PARAMS, INPUTS, OUTPUTS, 8);
        sn_seq_init(s);
        for (int i = 0; i < 8; i++) {
            configParam(PITCH + i, -36.f, 36.f, s.pitch[i], rack::string::f("Step %d", i + 1), " semitones");
            paramQuantities[PITCH + i]->snapEnabled = true;
            configSwitch(STEP + i, 0.f, 1.f, 1.f, rack::string::f("Step %d", i + 1), {"Rest", "Plays"});
        }
        configSwitch(MODE, 0.f, SN_SEQ_MODES - 1, 0.f, "Play mode", {"Forward", "Backward", "Ping pong", "Random"});
        configSwitch(DIV, 0.f, SEQ_DIVS - 1, 0.f, "Clock divider", {"/1", "/2", "/3", "/4", "/6", "/8", "/16"});
        std::vector<std::string> roots(SN_NOTE_NAMES, SN_NOTE_NAMES + 12), scales;
        for (const sn_scale &sc : SN_SCALES) scales.push_back(sc.name);
        configSwitch(ROOT, 0.f, 11.f, 0.f, "Root", roots);
        configSwitch(SCALE, 0.f, SN_SCALE_N - 1, 2.f, "Scale", scales);
        configParam(LEN, 1.f, 8.f, 8.f, "Steps used");
        paramQuantities[LEN]->snapEnabled = true;
        configSwitch(RANGE, 1.f, 3.f, 1.f, "Range", {"1 octave", "2 octaves", "3 octaves"});
        setRange(1);
        configInput(CLK, "Clock");
        configInput(RESET, "Reset");
        configInput(RUN, "Run (high: runs; going low: stops and resets; nothing plugged: always)");
        configInput(TRANSP, "Transpose (V/oct)");
        configOutput(VOCT, "V/oct");
        configOutput(GATE, "Gate");
        configOutput(EOC, "End of round");
    }

    int knob(int id) { return (int)std::lround(params[id].getValue()); }

    // the sliders' travel is the range
    void setRange(int octaves) {
        for (int i = 0; i < 8; i++) {
            paramQuantities[PITCH + i]->minValue = -12.f * octaves;
            paramQuantities[PITCH + i]->maxValue = 12.f * octaves;
        }
    }

    void restart() {
        s.at = -1, s.back = 0;
        pulses = steps = 0;
    }

    void onReset() override { restart(); }

    void process(const ProcessArgs &args) override {
        for (int i = 0; i < 8; i++) {
            s.pitch[i] = (int8_t)knob(PITCH + i);
            s.on[i] = knob(STEP + i) != 0;
        }
        s.mode = knob(MODE), s.root = knob(ROOT), s.scale = knob(SCALE), s.len = knob(LEN);
        if (s.range != knob(RANGE)) s.range = knob(RANGE), setRange(s.range);
        // with no cable of its own: what "Noodles" beside it is given
        rack::engine::Module *host = inputs[CLK].isConnected() ? NULL : noodlesBeside(this);
        borrowed = host && host->inputs[HOST_CLOCK].isConnected();
        float resetIn = inputs[RESET].getVoltage();
        if (borrowed && !inputs[RESET].isConnected()) resetIn = host->inputs[HOST_RESET].getVoltage();
        if (reset.process(resetIn, 0.1f, 1.f)) restart();
        const float clockIn = borrowed ? host->inputs[HOST_CLOCK].getVoltage() : inputs[CLK].getVoltage();
        run.process(inputs[RUN].getVoltage(), 0.1f, 1.f);
        const bool running = !inputs[RUN].isConnected() || run.isHigh();
        if (ran && !running) restart(); // stopped: back to step 1
        ran = running;
        since += args.sampleTime;
        quiet += args.sampleTime;
        const bool pulse = clock.process(clockIn, 0.1f, 1.f);
        if (pulse) beatTime = s.at < 0 && pulses == 0 ? 0 : quiet, quiet = 0;
        // the borrowed clock stopped (as "Noodles" judges it): back to step 1
        if (borrowed && s.at >= 0 && beatTime > 0 && (quiet > 2.f || quiet > beatTime * 2.5f)) restart(), beatTime = 0;
        if (pulse && running) {
            const int div = SEQ_PULSES[knob(DIV)];
            if (pulses % div == 0) {
                const int was = s.at;
                sn_seq_advance(s);
                // a round: back where it starts from; as many steps as are used when random
                bool round = false;
                if (s.mode == SN_SEQ_RND) round = steps > 0 && steps % s.len == 0;
                else if (s.len == 1) round = was >= 0;
                else if (s.mode == SN_SEQ_FWD) round = was >= 0 && s.at == 0;
                else if (s.mode == SN_SEQ_BWD) round = was == 0;
                else round = was == 1 && s.at == 0;
                if (round) end.trigger(1e-3f);
                steps++;
                period = was < 0 ? 0 : since;
                since = 0;
                blank.trigger(1e-3f);
            }
            pulses = (pulses + 1) % div;
        }
        const bool gap = blank.process(args.sampleTime);
        bool gate = false;
        if (s.at >= 0) {
            const float transpose = std::round(inputs[TRANSP].getVoltage() * 12.f) / 12.f;
            outputs[VOCT].setVoltage(sn_seq_note(s, s.at) / 12.f + transpose);
            // half a step long; 50 ms until a step has been timed
            gate = running && s.on[s.at] && !gap && since < (period > 0 ? period / 2 : 0.05f);
        }
        outputs[GATE].setVoltage(gate ? 10.f : 0.f);
        outputs[EOC].setVoltage(end.process(args.sampleTime) ? 10.f : 0.f);
        for (int i = 0; i < 8; i++) lights[i].setBrightness(s.at == i ? 1.f : 0.f);
    }
};

// what the module browser shows, with no module behind it
static const int SEQ_SHOWN[8] = {0, 3, 7, 12, -2, -5, -12, 5};

struct SeqKnob : SnKnob {
    SeqKnob() {
        box.size = rack::mm2px(rack::math::Vec(9.8f, 9.8f));
        black = 0.88f, fresh = 1.f, silver = 0.96f;
    }
};

struct SeqSlider : rack::app::SliderKnob {
    int index = 0;
    SeqSlider() {
        horizontal = false;
        speed = 1.5f;
    }
    void draw(const DrawArgs &args) override {
        rack::engine::ParamQuantity *q = getParamQuantity();
        const int scale = module ? (int)std::lround(module->params[NoodlesSeq::SCALE].getValue()) : 2;
        const int range = module ? (int)std::lround(module->params[NoodlesSeq::RANGE].getValue()) : 1;
        const int v = sn_seq_snap(q ? (int)std::lround(q->getValue()) : SEQ_SHOWN[index], scale, range);
        const bool used = !module || index < (int)std::lround(module->params[NoodlesSeq::LEN].getValue());
        nvgGlobalAlpha(args.vg, used ? 1.f : 0.3f);
        const float x = box.size.x / 2, cap = 6, mid = box.size.y / 2, y = mid - v / (12.f * range) * (mid - cap);
        NornsPanel::slab(args.vg, x - 3, 0, 6, box.size.y, 3, nvgRGB(0x2b, 0x2b, 0x2f));
        NornsPanel::slab(args.vg, x - 3, std::min(y, mid), 6, std::fabs(y - mid), 0, nvgRGB(0xff, 0xab, 0x3d));
        NornsPanel::slab(args.vg, x - 8, mid - 0.5f, 16, 1, 0, nvgRGB(0x66, 0x66, 0x6e));
        NornsPanel::slab(args.vg, 1, y - cap, box.size.x - 2, 2 * cap, 3, nvgRGB(0x55, 0x55, 0x5c));
    }
};

struct SeqStep : rack::app::Switch {
    int number = 0;
    void draw(const DrawArgs &args) override {
        rack::engine::ParamQuantity *q = getParamQuantity();
        const bool on = !q || q->getValue() > 0.5f;
        const bool used = !module || number <= (int)std::lround(module->params[NoodlesSeq::LEN].getValue());
        nvgGlobalAlpha(args.vg, used ? 1.f : 0.3f);
        NornsPanel::slab(args.vg, 0, 0, box.size.x, box.size.y, 4, on ? nvgRGB(0xff, 0xab, 0x3d) : nvgRGB(0x30, 0x30, 0x34));
        NornsPanel::words(args.vg, box.size.div(2), 11, on ? nvgRGB(0x20, 0x12, 0x00) : nvgRGB(0xc4, 0xc4, 0xca),
                          std::to_string(number).c_str());
    }
};

// the printing, the step's values and what the knobs stand at
struct SeqWords : rack::widget::TransparentWidget {
    NoodlesSeq *module = NULL;

    void draw(const DrawArgs &args) override {
        using rack::math::Vec;
        using rack::mm2px;
        const NVGcolor soft = sn_ink(nvgRGB(0x9a, 0x9d, 0xa3));
        NornsPanel::words(args.vg, mm2px(Vec(SEQ_W / 2, 6.f)), 14, sn_ink(nvgRGB(0xff, 0xff, 0xff)), "Noodles SEQ");
        const char *knob[6] = {"STEPS", "RANGE", "MODE", "DIV", "ROOT", "SCALE"};
        for (int i = 0; i < 6; i++) NornsPanel::words(args.vg, mm2px(Vec(8.8f + i * 14.77f, 75.5f)), 9, soft, knob[i]);
        const char *in[4] = {"CLK", "RESET", "RUN", "TRANSP"};
        for (int i = 0; i < 4; i++) NornsPanel::words(args.vg, mm2px(Vec(14.f + i * 21.1f, 95.5f)), 9, soft, in[i]);
        if (module && module->borrowed) {
            NornsPanel::words(args.vg, mm2px(Vec(SEQ_W / 2, 11.f)), 8, sn_ink(nvgRGB(0xff, 0xb0, 0x40)), "clock from Noodles");
        }
        const char *out[3] = {"V/OCT", "GATE", "EOC"};
        for (int i = 0; i < 3; i++) NornsPanel::words(args.vg, mm2px(Vec(24.f + i * 21.7f, 110.5f)), 9, soft, out[i]);
    }

    void drawLayer(const DrawArgs &args, int layer) override {
        using rack::math::Vec;
        using rack::mm2px;
        if (layer != 1) return;
        const int mode = module ? module->knob(NoodlesSeq::MODE) : 0, div = module ? module->knob(NoodlesSeq::DIV) : 0;
        const int root = module ? module->knob(NoodlesSeq::ROOT) : 0, scale = module ? module->knob(NoodlesSeq::SCALE) : 2;
        for (int i = 0; i < 8; i++) {
            const int range = module ? module->knob(NoodlesSeq::RANGE) : 1;
            const int v = sn_seq_snap(module ? module->knob(NoodlesSeq::PITCH + i) : SEQ_SHOWN[i], scale, range);
            const std::string t = v ? rack::string::f("%+d", v) : "0";
            NornsPanel::words(args.vg, mm2px(Vec(seqX(i), 60.5f)), 10, sn_ink(nvgRGB(0xf2, 0xf3, 0xf5)), t.c_str());
        }
        static const char *const modes[] = {"FWD", "BWD", "PING", "RND"};
        static const char *const divs[] = {"/1", "/2", "/3", "/4", "/6", "/8", "/16"};
        const std::string len = std::to_string(module ? module->knob(NoodlesSeq::LEN) : 8);
        const std::string range = std::to_string(module ? module->knob(NoodlesSeq::RANGE) : 1) + " oct";
        const char *value[6] = {len.c_str(), range.c_str(), modes[mode], divs[div], SN_NOTE_NAMES[root], SN_SCALES[scale].name};
        for (int i = 0; i < 6; i++) {
            NornsPanel::words(args.vg, mm2px(Vec(8.8f + i * 14.77f, 91.f)), i == 5 ? 7.5f : 10, sn_ink(nvgRGB(0xff, 0xb0, 0x40)), value[i]);
        }
    }
};

struct NoodlesSeqWidget : rack::app::ModuleWidget {
    NoodlesSeqWidget(NoodlesSeq *module) {
        using rack::math::Vec;
        using rack::mm2px;
        using namespace rack::componentlibrary;
        setModule(module);
        setPanel(rack::createPanel(rack::asset::plugin(pluginInstance, "res/NoodlesSeq.svg")));
        SnPaper *paper = new SnPaper;
        paper->box.size = box.size;
        paper->sections.push_back(rack::math::Rect(rack::math::Vec(1.8f, 107.0f), rack::math::Vec(87.84f, 18.0f)));
        addChild(paper);
        SeqWords *words = new SeqWords;
        words->module = module;
        words->box.size = box.size;
        addChild(words);
        for (int i = 0; i < 8; i++) {
            addChild(rack::createLightCentered<SmallLight<YellowLight>>(mm2px(Vec(seqX(i), 13.f)), module, i));
            SeqSlider *slider = rack::createParam<SeqSlider>(mm2px(Vec(seqX(i) - 3.5f, 17.f)), module, NoodlesSeq::PITCH + i);
            slider->index = i;
            slider->box.size = mm2px(Vec(7.f, 40.f));
            addParam(slider);
            SeqStep *step = rack::createParam<SeqStep>(mm2px(Vec(seqX(i) - 4.2f, 63.5f)), module, NoodlesSeq::STEP + i);
            step->box.size = mm2px(Vec(8.4f, 7.5f));
            step->number = i + 1;
            addParam(step);
        }
        for (int i = 0; i < 4; i++) {
            addInput(rack::createInputCentered<PJ301MPort>(mm2px(Vec(14.f + i * 21.1f, 101.5f)), module, i));
        }
        for (int i = 0; i < 6; i++) {
            const int id = i == 0 ? (int)NoodlesSeq::LEN : i == 1 ? (int)NoodlesSeq::RANGE : NoodlesSeq::MODE + i - 2;
            addParam(rack::createParamCentered<SeqKnob>(mm2px(Vec(8.8f + i * 14.77f, 83.8f)), module, id));
        }
        for (int i = 0; i < 3; i++) {
            addOutput(rack::createOutputCentered<PJ301MPort>(mm2px(Vec(24.f + i * 21.7f, 117.f)), module, i));
        }
    }
};
