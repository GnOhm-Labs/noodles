// the SEQ panel's sequencer, running in Noodles: it follows norns' clock (the DAW's beat and
// its play and stop while the plugin is there) and plays through Lua
#pragma once

#include <functional>

#include "../../../../windows/vst3/seq_engine.h"

// once; changed() is called, on any thread, whenever what the panel shows changes
void seq_start(std::function<void()> changed);
sn_seq seq_get(void);
void seq_op(int op, int value); // a click, from the panel or the DAW plugin
void seq_stop(void);
// the SEQ panel of Noodles' window opened or closed. with it, or the plugin's, the DAW's
// play starts the sequencer
void seq_panel(bool open);
