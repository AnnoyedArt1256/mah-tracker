/*
mah_tracker: AArt1256's custom SID chiptune tracker
Copyright (C) 2026 AArt1256

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, see
<https://www.gnu.org/licenses/>.
*/

#include <cstdint>
#include <vector>
#include <string>
#include <iostream>

// the current .mah module file format version
#define MAH_CURRENT_VERSION 11

// Magic numbers for file format
#define NOTE_OFF 0xfe // Note off in pattern
#define NOTE_EMPTY 0xff // Empty cell in pattern
#define INS_NO_LOOP 0xff // Telltale if an instrument "loops"
#define ORDER_END 0xff // End of order

// audio properties
#define SAMPLE_RATE 48000
#define BUFFER_SIZE (960) // 44100/60
#define MAX_SID_CHANNELS (6) // for 2SID
#define MAX_SID_CHIPS (2) // 2SID chips == 6 channels

// Pattern editor, for the column cursor position
enum channel_mode {
    nothing = -1,
    note = 0,
    instr = 1, 
    eff_type = 2,
    eff_arg = 3,
    end = 4
};

// Pattern row
struct pat_row {
    //      C-4     01       A        67
    uint8_t note, instr, eff_type, eff_arg;
};

// Pattern data, up to 256 rows each
struct pattern_data {
    pat_row rows[256];
};

// undo properties
#define MAX_UNDO_LEVELS 50
#define UNDO_CHANNELS 6

struct undo_chunk {
    pattern_data ch_rows[UNDO_CHANNELS];
    pattern_data ch_rows_old[UNDO_CHANNELS];
    int changed_patterns[UNDO_CHANNELS];
    int row_cur;
    int row_old;
    int order_cur;
    int order_old;
    int ch_cur;
    int ch_old;
    enum channel_mode selection_cur;
    enum channel_mode selection_old;
};

struct pattern_chunk_copy {
    pattern_data ch_rows[MAX_SID_CHANNELS];
    //int row_start;
    int row_len;
    int col_start;
    int col_len;
};

// Cursor for pattern editor
struct cursor {
    int ch, row;
    enum channel_mode selection;
    int octave;
    int edit_step;
    int latch;
    int order;
    int instr;
    int playing;
    int play_row;
    bool loop;
    bool do_follow;
    bool do_record;
    bool new_file_popup;
    bool new_file_init;
    bool alert_popup;
    std::string alert_str;
    bool chip_mode;
    int drag_pat;
    int drag_x_start;
    int drag_x_end;
    enum channel_mode drag_x_start_sel;
    enum channel_mode drag_x_end_sel;
    int drag_y_start;
    int drag_y_end;
    bool dragging;
    bool already_dragged;
    // TODO: make this less memory-intensive :P
    pattern_chunk_copy pattern_copy_buffer;
    bool is_muted[MAX_SID_CHANNELS];
    int undo_pos;
    // TODO: add 3SID, etc. support, thus requiring this
    // variable to be an int, not a bool.
    bool n_sids;
    bool update_y_scroll;
};


// Instrument
// Max number of commands in an instrument struct is 128
struct instrument {
    std::string name; // instrument name
    uint8_t a, d, s, r; // ADSR envelope
    uint8_t wav_len; // also for arps
    uint8_t wav_loop; // also for arps
    uint8_t wav[128]; // Waveform select
    uint8_t arp[128]; // Arpeggio
    uint8_t filter_len; // also for arps
    uint8_t filter_loop; // also for arps
    uint8_t filter[128]; // Filter intensity
    uint8_t filter_mode[128]; // Low-pass, band-pass, high-pass
    uint8_t filter_res; // Filter resonance
    bool filter_enable; // Filter enable
    bool filter_sweep_mode; // Relative/absolute filter sweep selection
    uint8_t filter_init_cutoff;
    bool duty_reset;
    int duty_start; // Pulse duty start position
    int duty_end; // Pulse duty end position
    int duty_speed; // PWM speed
};


// Song
// Pattern, order table, order length, 128 instruments, and initial speed
struct song {
    pattern_data pattern[MAX_SID_CHANNELS][256];
    uint16_t order_table[MAX_SID_CHANNELS][256];
    uint8_t order_len;
    instrument instr[128];
    uint8_t init_speed;
    uint8_t pitch_bend_shift;
    uint16_t a_frequency;
    uint8_t order_loop;
    uint16_t row_length;
    // TODO: add 3SID, etc. support, thus requiring this
    // variable to be an int, not a bool.
    bool n_sids;
    bool chip_mode;
};

// a macro for getting the channel count of a song struct
#define SONG_CH_COUNT(song) (song->n_sids ? 6 : 3)

extern void pat_shortcut_menu(song *song, cursor *cur_cursor, std::vector<undo_chunk> *undo_chunks);
extern void render_pat(song *song, cursor *cur_cursor, std::vector<undo_chunk> *undo_chunks, bool *enable);
extern void render_orders(song *song, cursor *cur_cursor, bool *enable);
extern void render_instr(song *song, cursor *cur_cursor, bool *enable);
extern void render_eff_list(bool *enable);

extern void set_channel_mute(int ch, bool muted);

// Global settings for the editor itself
struct window_bool {
    float audio_volume;
    bool settings;
    bool imgui_debugger;
    bool pattern;
    bool controls;
    bool orders;
    bool instr;
    bool reg_view;
    bool filter_view;
    bool decimal_rows;
    bool effects_list;
    bool use_flats;
    bool wrap_to_next_pat;
};

extern window_bool visible_windows;

// Rebindable transpose shortcuts (see the Settings window).
// Each bind is an ImGuiKeyChord (ImGuiKey | ImGuiMod_* flags), stored as a plain int
// so this header doesn't need imgui.h.
enum transpose_action {
    TRANSPOSE_SEMI_UP,      // notes +1 semitone
    TRANSPOSE_SEMI_DOWN,    // notes -1 semitone
    TRANSPOSE_OCT_UP,       // notes +12 semitones
    TRANSPOSE_OCT_DOWN,     // notes -12 semitones
    TRANSPOSE_VAL_UP,       // instr/eff. arg values +1
    TRANSPOSE_VAL_DOWN,     // instr/eff. arg values -1
    TRANSPOSE_VAL_UP_16,    // instr/eff. arg values +16
    TRANSPOSE_VAL_DOWN_16,  // instr/eff. arg values -16
    TRANSPOSE_ACTION_COUNT
};

extern int transpose_binds[TRANSPOSE_ACTION_COUNT];                 // main.cpp
extern const int transpose_binds_default[TRANSPOSE_ACTION_COUNT];   // main.cpp
extern const char* transpose_bind_names[TRANSPOSE_ACTION_COUNT];    // main.cpp

extern const char* get_note_name(int semitone);