#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

#include "clock.h"
#include "clocks/clock_host.h"
#include "event_types.h"
#include "events.h"

#include "seq_win.h"
#include "../../../../windows/vst3/remote_protocol.h"
#include "../../../../windows/vst3/seq_view.h"

namespace {

std::mutex lock;
sn_seq s;
std::function<void()> on_change;
sn_seq *shared; // for the DAW plugin's window
int sounding = -1, sounding_out;
double off_at;
std::atomic<bool> panel_open{false};
std::atomic<DWORD> plugin_seen{0}; // the DAW plugin's panel says it is there

void note_line(int out, int note, int velocity) {
    char line[64];
    snprintf(line, sizeof(line), "_norns.seq_note(%d, %d, %d)", out, note, velocity);
    union event_data *ev = event_data_new(EVENT_EXEC_CODE_LINE);
    ev->exec_code_line.line = strdup(line);
    event_post(ev);
}

void note_off() {
    if (sounding >= 0) note_line(sounding_out, sounding, 0);
    sounding = -1;
}

std::wstring file() {
    const wchar_t *home = _wgetenv(L"HOME");
    return std::wstring(home ? home : L".") + L"\\dust\\data\\noodles_seq.bin";
}

void save() {
    FILE *f = _wfopen(file().c_str(), L"wb");
    if (!f) return;
    fwrite(&s, sizeof(s), 1, f);
    fclose(f);
}

void load() {
    sn_seq_init(s);
    FILE *f = _wfopen(file().c_str(), L"rb");
    if (!f) return;
    sn_seq was = s; // files from before the step count and the range are shorter
    if (fread(&was, 1, sizeof(was), f) >= sizeof(was) - 2 && sn_seq_sane(was, SN_SEQ_DIVS, SN_SEQ_OUTS)) s = was;
    fclose(f);
    s.run = 0, s.at = -1, s.back = 0;
}

void publish() {
    if (shared) *shared = s;
}

void play() {
    long long last = 0;
    bool was = false, played = false;
    int div = -1;
    for (;;) {
        Sleep(1);
        bool moved = false;
        {
            std::lock_guard<std::mutex> hold(lock);
            const int host = clock_host_get_state();
            const bool playing = host & CLOCK_HOST_PLAYING;
            if (playing != played) { // the DAW's play starts from step 1, its stop goes back there
                played = playing;
                const bool watched = panel_open || (plugin_seen && GetTickCount() - plugin_seen < 2500);
                if (!playing || watched) {
                    note_off();
                    s.run = playing, s.at = -1, s.back = 0;
                    was = false;
                    publish();
                    moved = true;
                }
            }
            const double len = SN_SEQ_DIV_BEATS[s.div];
            const double beats = host & CLOCK_HOST_CONNECTED ? clock_host_get_beat() : clock_get_beats();
            const long long at = (long long)floor(beats / len);
            if (sounding >= 0 && (!s.run || beats >= off_at || beats < off_at - len)) note_off();
            if (s.run && (!was || div != s.div)) last = at - (was ? 0 : 1); // starting: at once
            was = s.run;
            div = s.div;
            if (s.run && at != last) {
                last = at;
                note_off();
                sn_seq_advance(s);
                if (s.on[s.at]) {
                    sounding = 48 + sn_seq_note(s, s.at);
                    sounding_out = s.out;
                    off_at = (at + 0.5) * len;
                    note_line(s.out, sounding, 100);
                }
                publish();
                moved = true;
            }
        }
        if (moved && on_change) on_change();
    }
}

} // namespace

void seq_start(std::function<void()> changed) {
    on_change = changed;
    load();
    HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(sn_seq), SN_SEQ_NAME);
    if (map) shared = (sn_seq *)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(sn_seq));
    publish();
    std::thread(play).detach();
}

sn_seq seq_get(void) {
    std::lock_guard<std::mutex> hold(lock);
    return s;
}

void seq_panel(bool open) {
    panel_open = open;
}

void seq_op(int op, int value) {
    if (op == SN_SEQ_HERE) {
        plugin_seen = GetTickCount();
        return;
    }
    {
        std::lock_guard<std::mutex> hold(lock);
        const sn_seq was = s;
        sn_seq_apply(s, op, value, SN_SEQ_DIVS, SN_SEQ_OUTS);
        if (!memcmp(&was, &s, sizeof(s))) return; // a drag within one semitone
        publish();
        if (op != SN_SEQ_RUN && op != SN_SEQ_RESET) save();
    }
    if (on_change) on_change();
}

void seq_stop(void) {
    if (seq_get().run) seq_op(SN_SEQ_RUN, 0);
}
