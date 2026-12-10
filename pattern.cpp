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

#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_internal.h"
#include "defines.h"

// Note string definitions.
const char* note_str[12] = {
    "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"
};

// Flat-rendering support. Some people like flats in their trackers.
const char* note_str_flats[12] = {
    "C-", "Db", "D-", "Eb", "E-", "F-", "Gb", "G-", "Ab", "A-", "Bb", "B-"
};

const char* get_note_name(int semitone) {
    semitone %= 12;
    if (semitone < 0) semitone += 12;
    return visible_windows.use_flats ? note_str_flats[semitone] : note_str[semitone];
}

// Piano keys
ImGuiKey piano_keys[] = {
    ImGuiKey_Z, ImGuiKey_S, ImGuiKey_X, ImGuiKey_D, ImGuiKey_C, ImGuiKey_V,
    ImGuiKey_G, ImGuiKey_B, ImGuiKey_H, ImGuiKey_N, ImGuiKey_J, ImGuiKey_M,
    ImGuiKey_Q, ImGuiKey_2, ImGuiKey_W, ImGuiKey_3, ImGuiKey_E, ImGuiKey_R,
    ImGuiKey_5, ImGuiKey_T, ImGuiKey_6, ImGuiKey_Y, ImGuiKey_7, ImGuiKey_U, 
    ImGuiKey_I, ImGuiKey_9, ImGuiKey_O, ImGuiKey_0, ImGuiKey_P
};

// Hex keys
const ImGuiKey hex_keys[16] = {
    ImGuiKey_0, ImGuiKey_1, ImGuiKey_2, ImGuiKey_3, 
    ImGuiKey_4, ImGuiKey_5, ImGuiKey_6, ImGuiKey_7, 
    ImGuiKey_8, ImGuiKey_9, ImGuiKey_A, ImGuiKey_B, 
    ImGuiKey_C, ImGuiKey_D, ImGuiKey_E, ImGuiKey_F, 
};

extern void init_routine(song *song); // player.cpp
extern void play_note_live(song *song, uint8_t ch, uint8_t note, uint8_t instr);
extern void note_off_live(uint8_t ch);

// get render offset for channel select mode
int get_select_offset(enum channel_mode ch_select) {
    switch (ch_select) {
        case note: { return 0; }
        case instr: { return 4; }
        case eff_type: { return 7; }
        case eff_arg: { return 8; }
        default: return 0;
    }
    return 0;
}

// get selection width, idk
// how many spaces something takes up, check what it is and return how many spaces it should have
int get_select_width(enum channel_mode ch_select) {
    switch (ch_select) {
        case note: { return 3; }
        case instr: { return 2; }
        case eff_type: { return 1; }
        case eff_arg: { return 2; }
        default: return 0;
    }
    return 0;
}

void copy_pat(song *song, cursor *cur_cursor) {
    // skip if the cursor has not already dragged an area at the moment
    if (!cur_cursor->already_dragged) {
        int row_len = 1;
        int row_start = cur_cursor->row;
        enum channel_mode ch_select = cur_cursor->selection;
        int col_start = cur_cursor->ch*4+((int)ch_select);
        int col_len = 1;
        cur_cursor->pattern_copy_buffer.row_len = row_len;
        cur_cursor->pattern_copy_buffer.col_start = col_start;
        cur_cursor->pattern_copy_buffer.col_len = col_len;

        for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
            memcpy(cur_cursor->pattern_copy_buffer.ch_rows[ch].rows,
                &song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows[row_start],
                sizeof(pat_row)*row_len);
        }

        return;
    }

    // get the row and column areas (and swap coords if necessary)
    int row_start = cur_cursor->drag_y_start;
    int row_end = cur_cursor->drag_y_end;
    if (row_start > row_end) {
        int temp = row_end;
        row_end = row_start;
        row_start = temp;
    }
    int row_len = (row_end-row_start)+1;

    int col_start = cur_cursor->drag_x_start;
    int col_end = cur_cursor->drag_x_end;
    if (col_start > col_end) {
        int temp = col_end;
        col_end = col_start;
        col_start = temp;
    }
    int col_len = (col_end-col_start)+1;

    cur_cursor->pattern_copy_buffer.row_len = row_len;
    cur_cursor->pattern_copy_buffer.col_start = col_start;
    cur_cursor->pattern_copy_buffer.col_len = col_len;

    for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
        memcpy(cur_cursor->pattern_copy_buffer.ch_rows[ch].rows,
               &song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows[row_start],
               sizeof(pat_row)*row_len);
    }
}

void paste_pat(song *song, cursor *cur_cursor, bool overlap) {
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 char_size_xy = ImGui::CalcTextSize("A");
    char_size_xy.y += io.FontGlobalScale+2;

    pattern_chunk_copy *copy_buffer = &cur_cursor->pattern_copy_buffer;
    int start_ch = cur_cursor->ch;
    int cursor_row = cur_cursor->row;
    for (int row = 0; row < copy_buffer->row_len; row++) {
        if ((row+cursor_row) >= song->row_length) break;
        for (int col = copy_buffer->col_start; col < copy_buffer->col_start+copy_buffer->col_len; col++) {
            // i could use memcpy, but just in case someone's using big-endian or smth...
            int rel_col = col-copy_buffer->col_start;
            if ((start_ch+(rel_col>>2)) >= SONG_CH_COUNT(song)) continue;
            pat_row *cur_pat_rows = song->pattern[start_ch+(rel_col>>2)][song->order_table[start_ch+(rel_col>>2)][cur_cursor->order]].rows;
            switch (col&3) {
                case 0: {
                    uint8_t note = copy_buffer->ch_rows[col>>2].rows[row].note;
                    if (!overlap || note != NOTE_EMPTY) {
                        cur_pat_rows[row+cursor_row].note = note;
                    }
                    break;
                }
                case 1: {
                    uint8_t instr = copy_buffer->ch_rows[col>>2].rows[row].instr;
                    if (!overlap || instr != 0) {
                        cur_pat_rows[row+cursor_row].instr = instr;
                    }
                    break;
                }
                case 2: {
                    uint8_t eff_type = copy_buffer->ch_rows[col>>2].rows[row].eff_type;
                    if (!overlap || eff_type != 0) {
                        cur_pat_rows[row+cursor_row].eff_type = eff_type; 
                    }
                    break;
                }
                case 3: {
                    uint8_t eff_arg = copy_buffer->ch_rows[col>>2].rows[row].eff_arg;
                    if (!overlap || eff_arg != 0) {
                        cur_pat_rows[row+cursor_row].eff_arg = eff_arg;
                    }
                    break;
                }
            }
        }
        cur_cursor->row++;
        if (cur_cursor->row >= song->row_length) cur_cursor->row = song->row_length-1;
    }
}

void clear_pat_selection(song *song, cursor *cur_cursor) {
    // skip if the cursor has not already dragged an area at the moment
    if (!cur_cursor->already_dragged) return;

    // get the row and column areas (and swap coords if necessary)
    int row_start = cur_cursor->drag_y_start;
    int row_end = cur_cursor->drag_y_end;
    if (row_start > row_end) {
        int temp = row_end;
        row_end = row_start;
        row_start = temp;
    }
    int row_len = (row_end-row_start)+1;

    int col_start = cur_cursor->drag_x_start;
    int col_end = cur_cursor->drag_x_end;
    if (col_start > col_end) {
        int temp = col_end;
        col_end = col_start;
        col_start = temp;
    }
    int col_len = (col_end-col_start)+1;
    
    int start_ch = col_start>>2;
    int cursor_row = row_start;
    for (int row = 0; row < row_len; row++) {
        if ((row+cursor_row) >= song->row_length) break;
        for (int col = col_start; col < col_start+col_len; col++) {
            // i could use memcpy, but just in case someone's using big-endian or something...
            int rel_col = col-col_start;
            if ((start_ch+(rel_col>>2)) >= SONG_CH_COUNT(song)) continue;
            pat_row *cur_pat_rows = song->pattern[start_ch+(rel_col>>2)][song->order_table[start_ch+(rel_col>>2)][cur_cursor->order]].rows;
            switch (col&3) {
                case 0: cur_pat_rows[row+cursor_row].note = NOTE_EMPTY; break;
                case 1: cur_pat_rows[row+cursor_row].instr = 0; break;
                case 2: cur_pat_rows[row+cursor_row].eff_type = 0; break;
                case 3: cur_pat_rows[row+cursor_row].eff_arg = 0; break;
            }
        }
    }
}

void select_all_pat(song *song, cursor *cur_cursor) {
    // skip if the cursor has not already dragged an area at the moment
    int row_start = cur_cursor->drag_y_start;
    int row_end = cur_cursor->drag_y_end;
    if (row_start > row_end) {
        int temp = row_end;
        row_end = row_start;
        row_start = temp;
    }
    int row_len = (row_end-row_start)+1;

    int col_start = cur_cursor->drag_x_start;
    int col_end = cur_cursor->drag_x_end;
    if (col_start > col_end) {
        int temp = col_end;
        col_end = col_start;
        col_start = temp;
    }
    int col_len = (col_end-col_start)+1;

    if (cur_cursor->already_dragged) {
        cur_cursor->latch = 0;
        if ((col_start%4) == note && (col_end%4) == eff_arg) {
            if (cur_cursor->drag_y_start == 0 && cur_cursor->drag_y_end == song->row_length-1) {
                // fill the entire pattern
                cur_cursor->drag_x_start = 0;
                cur_cursor->drag_x_end = 4*SONG_CH_COUNT(song)-1;
                cur_cursor->drag_x_start_sel = note;
                cur_cursor->drag_x_end_sel = eff_arg;
            } else {
                // fill the entire column
                cur_cursor->drag_y_start = 0;
                cur_cursor->drag_y_end = song->row_length-1;
            }
        } else {
            // try to fill the column positions to the leftmost or rightmost columns of a channel
            float aspect_ratio = float(col_len)/float(row_len);
            bool fill_every_row = cur_cursor->drag_y_start == 0 && cur_cursor->drag_y_end == song->row_length-1;
            if (aspect_ratio <= 1.0f && !fill_every_row) {
                // vertical filling
                cur_cursor->drag_y_start = 0;
                cur_cursor->drag_y_end = song->row_length-1;
            } else {
                // horizontal filling
                cur_cursor->drag_x_start &= ~3; // move it to the note column
                // move it to the eff. arg column
                cur_cursor->drag_x_end &= ~3; 
                cur_cursor->drag_x_end |= 3; 
                cur_cursor->drag_x_start_sel = note;
                cur_cursor->drag_x_end_sel = eff_arg;
            }
        }
    } else {
        cur_cursor->latch = 0;

        enum channel_mode ch_select = cur_cursor->selection;
        cur_cursor->dragging = true;
        cur_cursor->already_dragged = true;
        cur_cursor->drag_x_start = cur_cursor->ch*4+((int)ch_select);
        cur_cursor->drag_x_start_sel = ch_select;
        cur_cursor->drag_x_end = cur_cursor->ch*4+((int)ch_select);
        cur_cursor->drag_x_end_sel = ch_select;
        cur_cursor->drag_y_start = 0;
        cur_cursor->drag_y_end = song->row_length-1;
    }

    // clamp the drag coords
    if ((cur_cursor->drag_x_end/4) >= SONG_CH_COUNT(song)) {
        cur_cursor->drag_x_end = 4*SONG_CH_COUNT(song)-1;
        cur_cursor->drag_x_end_sel = eff_arg;
    }
    if ((cur_cursor->drag_x_end/4) < 0) { // just in case
        cur_cursor->drag_x_end = 0;
        cur_cursor->drag_x_end_sel = note;
    }
    if (cur_cursor->drag_y_end >= song->row_length-1) cur_cursor->drag_y_end = song->row_length-1;
    if (cur_cursor->drag_y_end < 0) cur_cursor->drag_y_end = 0;
}

// transpose notes in the selection (or the note under the cursor) by delta semitones
void transpose_pat_notes(song *song, cursor *cur_cursor, int delta) {
    int row_start, row_end, col_start, col_end;
    if (cur_cursor->already_dragged) {
        row_start = cur_cursor->drag_y_start;
        row_end = cur_cursor->drag_y_end;
        if (row_start > row_end) {
            int temp = row_end;
            row_end = row_start;
            row_start = temp;
        }
        col_start = cur_cursor->drag_x_start;
        col_end = cur_cursor->drag_x_end;
        if (col_start > col_end) {
            int temp = col_end;
            col_end = col_start;
            col_start = temp;
        }
    } else {
        row_start = row_end = cur_cursor->row;
        col_start = col_end = cur_cursor->ch*4; // note column of current channel
    }

    for (int row = row_start; row <= row_end; row++) {
        if (row < 0 || row >= song->row_length) continue;
        for (int col = col_start; col <= col_end; col++) {
            if ((col&3) != 0) continue; // only note columns
            int ch = col>>2;
            if (ch < 0 || ch >= SONG_CH_COUNT(song)) continue;
            pat_row *cur_pat_rows = song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows;
            uint8_t note = cur_pat_rows[row].note;
            if (note == NOTE_EMPTY || note == NOTE_OFF) continue;
            int final_note = (int)note + delta;
            if (final_note < 0) final_note = 0;
            if (final_note > 127) final_note = 127;
            cur_pat_rows[row].note = (uint8_t)final_note;
        }
    }
}

// transpose values in the selection (or the value under the cursor) by delta
void transpose_pat_values(song *song, cursor *cur_cursor, int delta) {
    int row_start, row_end, col_start, col_end;
    if (cur_cursor->already_dragged) {
        row_start = cur_cursor->drag_y_start;
        row_end = cur_cursor->drag_y_end;
        if (row_start > row_end) {
            int temp = row_end;
            row_end = row_start;
            row_start = temp;
        }
        col_start = cur_cursor->drag_x_start;
        col_end = cur_cursor->drag_x_end;
        if (col_start > col_end) {
            int temp = col_end;
            col_end = col_start;
            col_start = temp;
        }
    } else {
        row_start = row_end = cur_cursor->row;
        col_start = col_end = cur_cursor->ch*4+((int)cur_cursor->selection); // column under the cursor
    }

    for (int row = row_start; row <= row_end; row++) {
        if (row < 0 || row >= song->row_length) continue;
        for (int col = col_start; col <= col_end; col++) {
            if ((col&3) == 0 || (col&3) == 2) continue; // skip note and eff. type columns
            int ch = col>>2;
            if (ch < 0 || ch >= SONG_CH_COUNT(song)) continue;
            pat_row *cur_pat_rows = song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows;
            uint8_t value = (col&3) == 1 ? cur_pat_rows[row].instr : cur_pat_rows[row].eff_arg;
            int final_value = (int)value + delta;
            // instruments values should range between $01-$7F
            // while eff. args should range from $00-$FF (a full byte)
            if ((col&3) == 1) {
                if (value != 0) {
                    if (final_value < 0x01) final_value = 0x01;
                    if (final_value > 0x7F) final_value = 0x7F;
                } else {
                    final_value = 0;
                }
                cur_pat_rows[row].instr = (uint8_t)final_value;
            } else {
                if (cur_pat_rows[row].eff_type != 0) {
                    if (final_value < 0x00) final_value = 0x00;
                    if (final_value > 0xFF) final_value = 0xFF;
                } else {
                    final_value = 0;
                }
                cur_pat_rows[row].eff_arg = (uint8_t)final_value;
            }
        }
    }
}

// undo registering code
void register_undo(song *song, cursor *cur_cursor, std::vector<undo_chunk> *undo_chunks, undo_chunk *cur_undo) {
    // if the current patterns have been edited,
    // then save it in the undo buffer
    cur_undo->order_cur = cur_cursor->order;
    cur_undo->row_cur = cur_cursor->row;
    cur_undo->ch_cur = cur_cursor->ch;
    cur_undo->selection_cur = cur_cursor->selection;
    for (int ch = 0; ch < UNDO_CHANNELS; ch++) {
        int cur_pat = song->order_table[ch][cur_cursor->order];
        memcpy(&cur_undo->ch_rows[ch], &song->pattern[ch][cur_pat], sizeof(pattern_data));
        cur_undo->changed_patterns[ch] = cur_pat;
    }
    int cur_size = undo_chunks->size();
    for (int i = cur_cursor->undo_pos; i < cur_size; i++) {
        undo_chunks->pop_back();
    }
    if (undo_chunks->size() >= MAX_UNDO_LEVELS) {
        undo_chunks->erase(undo_chunks->begin());
    }
    undo_chunks->push_back(*cur_undo);
    cur_cursor->undo_pos = undo_chunks->size();

    // update cur_undo for subsequent undo buffer writes
    for (int ch = 0; ch < UNDO_CHANNELS; ch++) {
        int cur_pat = song->order_table[ch][cur_cursor->order];
        memcpy(&cur_undo->ch_rows_old[ch], &song->pattern[ch][cur_pat], sizeof(pattern_data));
        cur_undo->changed_patterns[ch] = cur_pat;
    }
    cur_undo->order_old = cur_cursor->order;
    cur_undo->row_old = cur_cursor->row;
    cur_undo->ch_old = cur_cursor->ch;
    cur_undo->selection_old = cur_cursor->selection;
}

// Row/column controls
void do_pat_keyboard(song *song, cursor *cur_cursor, std::vector<undo_chunk> *undo_chunks) {
    static uint8_t last_eff_type;
    static uint8_t last_eff_arg;

    // init the current undo struct
    undo_chunk cur_undo;
    bool pats_changed = false;
    cur_undo.order_old = cur_cursor->order;
    cur_undo.row_old = cur_cursor->row;
    cur_undo.ch_old = cur_cursor->ch;
    cur_undo.selection_old = cur_cursor->selection;
    for (int ch = 0; ch < UNDO_CHANNELS; ch++) {
        int cur_pat = song->order_table[ch][cur_cursor->order];
        memcpy(&cur_undo.ch_rows_old[ch], &song->pattern[ch][cur_pat], sizeof(pattern_data));
        cur_undo.changed_patterns[ch] = cur_pat;
    }

    ImGuiIO& io = ImGui::GetIO();
    ImVec2 char_size_xy = ImGui::CalcTextSize("A");
    char_size_xy.y += io.FontGlobalScale+2;
    if (ImGui::IsKeyPressed(ImGuiKey_Space)) {
        // set jam/record mode
        cur_cursor->do_record = !cur_cursor->do_record;
    }

    // read special key inputs for shortcuts
    bool ctrl_pressed = ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl);
    bool delete_pressed = ImGui::IsKeyPressed(ImGuiKey_Backspace) || ImGui::IsKeyPressed(ImGuiKey_Delete);
    bool shift_pressed = ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift);

    bool cut_shortcut_pressed = false;

    // Copy-paste functions
    if (ctrl_pressed) {
        if (ImGui::IsKeyPressed(ImGuiKey_A)) {
            // select all (ctrl+a)
            select_all_pat(song, cur_cursor);
        } else if (ImGui::IsKeyPressed(ImGuiKey_C)) {
            // copy (ctrl+c)
            copy_pat(song, cur_cursor);
        } else if (ImGui::IsKeyPressed(ImGuiKey_V)) {
            // paste (ctrl+v)
            paste_pat(song, cur_cursor, shift_pressed);
            register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
            ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
        } else if (ImGui::IsKeyPressed(ImGuiKey_X)) {
            if (cur_cursor->already_dragged) {
                // cut (ctrl+x)
                copy_pat(song, cur_cursor);
                clear_pat_selection(song, cur_cursor);
                register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
            } else {
                copy_pat(song, cur_cursor);
                cut_shortcut_pressed = true;
            }
        } else if (ImGui::IsKeyPressed(ImGuiKey_Z)) {
            // undo (ctrl+z)
            if (cur_cursor->undo_pos != 0) {
                undo_chunk cur_undo_chunk = undo_chunks->at(cur_cursor->undo_pos-1);
                for (int ch = 0; ch < UNDO_CHANNELS; ch++) {
                    int cur_pat = cur_undo_chunk.changed_patterns[ch];
                    memcpy(&song->pattern[ch][cur_pat], &cur_undo_chunk.ch_rows_old[ch], sizeof(pattern_data));
                }
                cur_cursor->row = cur_undo_chunk.row_old;
                cur_cursor->order = cur_undo_chunk.order_old;
                cur_cursor->ch = cur_undo_chunk.ch_old;
                cur_cursor->selection = cur_undo_chunk.selection_old;
                ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
                cur_cursor->undo_pos--;
            }
        } else if (ImGui::IsKeyPressed(ImGuiKey_Y)) {
            // redo (ctrl+y)
            if (cur_cursor->undo_pos != undo_chunks->size()) {
                undo_chunk cur_undo_chunk = undo_chunks->at(cur_cursor->undo_pos);
                for (int ch = 0; ch < UNDO_CHANNELS; ch++) {
                    int cur_pat = cur_undo_chunk.changed_patterns[ch];
                    memcpy(&song->pattern[ch][cur_pat], &cur_undo_chunk.ch_rows[ch], sizeof(pattern_data));
                }
                cur_cursor->row = cur_undo_chunk.row_cur;
                cur_cursor->order = cur_undo_chunk.order_cur;
                cur_cursor->ch = cur_undo_chunk.ch_cur;
                cur_cursor->selection = cur_undo_chunk.selection_cur;
                ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
                cur_cursor->undo_pos++;
            }
        }
    }

    // Transpose notes (and values) using the rebindable shortcuts (Settings window).
    // IsKeyChordPressed requires the modifiers to match exactly, so e.g. Ctrl+F1
    // won't fire while Ctrl+Shift+F1 is held.
    struct transpose_bind_action { int delta; bool values; };
    static const transpose_bind_action transpose_actions[TRANSPOSE_ACTION_COUNT] = {
        { -1,  false }, // TRANSPOSE_SEMI_DOWN
        { +1,  false }, // TRANSPOSE_SEMI_UP
        { -12, false }, // TRANSPOSE_OCT_DOWN
        { +12, false }, // TRANSPOSE_OCT_UP
        { -1,  true  }, // TRANSPOSE_VAL_DOWN
        { +1,  true  }, // TRANSPOSE_VAL_UP
        { -16, true  }, // TRANSPOSE_VAL_DOWN_16
        { +16, true  }, // TRANSPOSE_VAL_UP_16
    };
    for (int i = 0; i < TRANSPOSE_ACTION_COUNT; i++) {
        if (ImGui::IsKeyChordPressed(visible_windows.transpose_binds[i], ImGuiInputFlags_Repeat)) {
            if (transpose_actions[i].values) {
                transpose_pat_values(song, cur_cursor, transpose_actions[i].delta);
            } else {
                transpose_pat_notes(song, cur_cursor, transpose_actions[i].delta);
            }
            register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
            break;
        }
    }
    
    // Down one row
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && !ctrl_pressed) {
        cur_cursor->latch = 0;
        cur_cursor->already_dragged = false;
        cur_cursor->dragging = false;
        if ((cur_cursor->row+1) >= song->row_length && visible_windows.wrap_to_next_pat) {
            cur_cursor->order = (cur_cursor->order+1)%song->order_len;
        }
        cur_cursor->row = (cur_cursor->row+1)%song->row_length;
        ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
    }

    // Up one row
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && !ctrl_pressed) {
        cur_cursor->latch = 0;
        cur_cursor->already_dragged = false;
        cur_cursor->dragging = false;
        cur_cursor->row--;
        if (cur_cursor->row < 0) {
            cur_cursor->row = song->row_length-1;
            if (visible_windows.wrap_to_next_pat) {
                cur_cursor->order--;
                if (cur_cursor->order < 0) {
                    cur_cursor->order = song->order_len;
                }
            }
        }
        ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
    }

    // Column right
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && !ctrl_pressed) {
        cur_cursor->latch = 0;
        cur_cursor->already_dragged = false;
        cur_cursor->dragging = false;
        switch (cur_cursor->selection) {
            case note: {
                cur_cursor->selection = instr;
                break;
            }
            case instr: {
                cur_cursor->selection = eff_type;
                break;
            }
            case eff_type: {
                cur_cursor->selection = eff_arg;
                break;
            }
            case eff_arg: {
                cur_cursor->selection = note;
                cur_cursor->ch = (cur_cursor->ch+1)%SONG_CH_COUNT(song);
                break;
            }
            default: break;
        }
    }

    // Column left
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && !ctrl_pressed) {
        cur_cursor->latch = 0;
        cur_cursor->already_dragged = false;
        cur_cursor->dragging = false;
        switch (cur_cursor->selection) {
            case note: {
                cur_cursor->selection = eff_arg;
                if (--cur_cursor->ch < 0) {
                    cur_cursor->ch = SONG_CH_COUNT(song)-1;
                }
                break;
            }
            case instr: {
                cur_cursor->selection = note;
                break;
            }
            case eff_type: {
                cur_cursor->selection = instr;
                break;
            }
            case eff_arg: {
                cur_cursor->selection = eff_type;
                break;
            }
            default: break;
        }
    }

    if (delete_pressed && cur_cursor->already_dragged) {
        // clear dragged selection if backspace is pressed (thx theduccinator for the advice!)
        clear_pat_selection(song, cur_cursor);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }

    pat_row *cur_pattern_rows = song->pattern[cur_cursor->ch][song->order_table[cur_cursor->ch][cur_cursor->order]].rows;

    if (cur_cursor->selection == note) {
        for (int key_ind = 0; key_ind < sizeof(piano_keys)/sizeof(ImGuiKey); key_ind++) {
            if (ImGui::IsKeyPressed(piano_keys[key_ind], cur_cursor->do_record) && !ctrl_pressed) {
                if (cur_cursor->do_record) {
                    cur_pattern_rows[cur_cursor->row].note = 
                        cur_cursor->octave*12+key_ind;
                    cur_pattern_rows[cur_cursor->row].instr = 
                        cur_cursor->instr;
                    cur_cursor->row = (cur_cursor->row+cur_cursor->edit_step)%song->row_length;
                    register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                    ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
                }
                cur_cursor->latch = 0;
                cur_cursor->already_dragged = false;
                cur_cursor->dragging = false;
                play_note_live(song,cur_cursor->ch,cur_cursor->octave*12+key_ind,cur_cursor->instr);
            }
            if (ImGui::IsKeyReleased(piano_keys[key_ind])) {
                note_off_live(cur_cursor->ch);
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_1)) {
            if (cur_cursor->do_record) {
                cur_pattern_rows[cur_cursor->row].note = 
                    NOTE_OFF;
                cur_cursor->row = (cur_cursor->row+cur_cursor->edit_step)%song->row_length;
                cur_cursor->latch = 0;
                cur_cursor->already_dragged = false;
                cur_cursor->dragging = false;
                register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
            }   
        }
        if ((delete_pressed || cut_shortcut_pressed) && !cur_cursor->already_dragged) {
            cur_pattern_rows[cur_cursor->row].note = 
                NOTE_EMPTY;
            if (!cut_shortcut_pressed) cur_pattern_rows[cur_cursor->row].instr = 0;
            register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
            cur_cursor->latch = 0;
            //cur_cursor->row = (cur_cursor->row+1)%64;
            //ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
        }
    }
    if (cur_cursor->selection == instr) {
        for (int key = 0; key < 16; key++) {
            if (ImGui::IsKeyPressed(hex_keys[key]) && cur_cursor->do_record && !ctrl_pressed) {
                cur_cursor->already_dragged = false;
                cur_cursor->dragging = false;
                if (cur_cursor->latch) {
                    cur_pattern_rows[cur_cursor->row].instr <<= 4;
                    cur_pattern_rows[cur_cursor->row].instr |= key;
                    cur_cursor->latch = 0;
                    cur_cursor->row = (cur_cursor->row+cur_cursor->edit_step)%song->row_length;
                    ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
                } else {
                    cur_pattern_rows[cur_cursor->row].instr = key;
                    cur_cursor->latch = 1;
                }
                register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
            }
        }
        if ((delete_pressed || cut_shortcut_pressed) && !cur_cursor->already_dragged) {
            cur_pattern_rows[cur_cursor->row].instr = 0;
            register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
            cur_cursor->latch = 0;
        }
    }
    if (cur_cursor->selection == eff_type) {
        for (int key = 0; key < 16; key++) {
            if (ImGui::IsKeyPressed(hex_keys[key]) && cur_cursor->do_record && !ctrl_pressed) {
                cur_cursor->already_dragged = false;
                cur_cursor->dragging = false;
                cur_pattern_rows[cur_cursor->row].eff_type = key;
                if (last_eff_type == key) {
                    cur_pattern_rows[cur_cursor->row].eff_arg = last_eff_arg;
                } else {
                    last_eff_arg = 0;
                }
                last_eff_type = key;
                cur_cursor->latch = 0;
                cur_cursor->row = (cur_cursor->row+cur_cursor->edit_step)%song->row_length;
                register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
            }
        }
        if ((delete_pressed || cut_shortcut_pressed) && !cur_cursor->already_dragged) {
            cur_pattern_rows[cur_cursor->row].eff_type = 0;
            register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
            cur_cursor->latch = 0;
        }
    }
    if (cur_cursor->selection == eff_arg) {
        for (int key = 0; key < 16; key++) {
            if (ImGui::IsKeyPressed(hex_keys[key]) && cur_cursor->do_record && !ctrl_pressed) {
                cur_cursor->already_dragged = false;
                cur_cursor->dragging = false;
                if (cur_cursor->latch) {
                    cur_pattern_rows[cur_cursor->row].eff_arg <<= 4;
                    cur_pattern_rows[cur_cursor->row].eff_arg |= key;
                    last_eff_arg = cur_pattern_rows[cur_cursor->row].eff_arg;
                    cur_cursor->latch = 0;
                    cur_cursor->row = (cur_cursor->row+cur_cursor->edit_step)%song->row_length;
                    register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                    ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
                } else {
                    last_eff_arg = cur_pattern_rows[cur_cursor->row].eff_arg = key;
                    cur_cursor->latch = 1;
                    register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                }
            }
        }
        if ((delete_pressed || cut_shortcut_pressed) && !cur_cursor->already_dragged) {
            cur_pattern_rows[cur_cursor->row].eff_arg = 0;
            cur_cursor->latch = 0;
            register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
        }
    }
}

// effect color palette directly yoinked from furnace :)
const ImU32 effect_cols[16] = {
    IM_COL32(255, 255, 255, 255), // .../0xx: default color
    IM_COL32(226, 226, 76, 255), // 1xx: pitch-related color (yellow)
    IM_COL32(226, 226, 76, 255), // 2xx: pitch-related color (yellow)
    IM_COL32(226, 226, 76, 255), // 3xx: pitch-related color (yellow)
    IM_COL32(226, 226, 76, 255), // 4xx: pitch-related color (yellow)
    IM_COL32(154, 239, 74, 255), // 5xx: control-related color (green-ish lime color)
    IM_COL32(154, 239, 74, 255), // 6xx: control-related color (green-ish lime color)
    IM_COL32(154, 239, 74, 255), // 7xx: control-related color (green-ish lime color)
    IM_COL32(154, 239, 74, 255), // 8xx: control-related color (green-ish lime color)
    IM_COL32(154, 239, 74, 255), // 9xx: control-related color (green-ish lime color)
    IM_COL32(154, 239, 74, 255), // Axx: control-related color (green-ish lime color)
    IM_COL32(255, 255, 255, 255), // Bxx: default color
    IM_COL32(114, 244, 74, 255), // Cxx: misc. color (green)
    IM_COL32(232, 51, 35, 255), // Dxx: pattern-related color (red)
    IM_COL32(227, 50, 241, 255), // Exx: speed-related color (magenta)
    IM_COL32(227, 50, 241, 255), // Fxx: speed-related color (magenta)
};

struct effect_info {
    bool implemented; // set to true if the effect is implemented
    bool nibble_arg; // set to true if the effect uses two seperate nibbles for arguments
    std::string description; // a basic description of said effect
};

// a lookup array for effect info
const effect_info all_effect_info[16] = {
    {false, false, ""}, // 0xx
    {true,  false, "Pitch slide up"}, // 1xx
    {true,  false, "Pitch slide down"}, // 2xx
    {true,  false, "Portamento"}, // 3xx
    {true,  true,  "Vibrato (x: speed, y: depth)"}, // 4xy
    {true,  true,  "Set attack/decay to XY (x: attack, y: decay)"}, // 5xy
    {true,  true,  "Set sustain/release to XY (x: sustain, y: release)"}, // 6xy
    {false, false, ""}, // 7xx
    {false, false, ""}, // 8xx
    {true,  false, "Set filter cutoff"}, // 9xx
    {false, false, ""}, // Axx
    {false, false, ""}, // Bxx
    {true,  false, "Set channel transpose"}, // Cxx
    {true,  false, "Jump to next pattern"}, // Dxx
    {true,  true,  "Set two alternating speeds (x: speed 1, y: speed 2)"}, // Exy
    {true,  false, "Set speed"}, // Fxx
};

std::string KeyChordToString(ImGuiKeyChord chord) {
    if (chord == ImGuiKey_None) {
        return "";
    }

    std::string result;
#if defined(__APPLE__)
    if (chord & ImGuiMod_Ctrl)  result += "Cmd+";
#else
    if (chord & ImGuiMod_Ctrl)  result += "Ctrl+";
#endif
    if (chord & ImGuiMod_Shift) result += "Shift+";
    if (chord & ImGuiMod_Alt)   result += "Alt+";
    if (chord & ImGuiMod_Super) result += "Super+";

    ImGuiKey key = static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_);
    if (key != ImGuiKey_None) {
        result += ImGui::GetKeyName(key);
    } else {
        result.pop_back(); // remove the trailing "+" character at the end
    }

    return result;
}

void pat_shortcut_menu(song *song, cursor *cur_cursor, std::vector<undo_chunk> *undo_chunks) {
    // init the current undo struct
    undo_chunk cur_undo;
    bool pats_changed = false;
    cur_undo.order_old = cur_cursor->order;
    cur_undo.row_old = cur_cursor->row;
    cur_undo.ch_old = cur_cursor->ch;
    cur_undo.selection_old = cur_cursor->selection;
    for (int ch = 0; ch < UNDO_CHANNELS; ch++) {
        int cur_pat = song->order_table[ch][cur_cursor->order];
        memcpy(&cur_undo.ch_rows_old[ch], &song->pattern[ch][cur_pat], sizeof(pattern_data));
        cur_undo.changed_patterns[ch] = cur_pat;
    }

    if (ImGui::MenuItem("cut", KeyChordToString(ImGuiMod_Ctrl | ImGuiKey_X).c_str())) {
        if (cur_cursor->already_dragged) {
            copy_pat(song, cur_cursor);
            clear_pat_selection(song, cur_cursor);
            register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
        }
    }
    if (ImGui::MenuItem("copy", KeyChordToString(ImGuiMod_Ctrl | ImGuiKey_C).c_str())) {
        copy_pat(song, cur_cursor);
    }
    if (ImGui::MenuItem("paste", KeyChordToString(ImGuiMod_Ctrl | ImGuiKey_V).c_str())) {
        paste_pat(song, cur_cursor, false);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
        cur_cursor->update_y_scroll = true;
    }
    if (ImGui::MenuItem("paste mix", KeyChordToString(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_V).c_str())) {
        paste_pat(song, cur_cursor, true);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
        cur_cursor->update_y_scroll = true;
    }
    if (ImGui::MenuItem("delete", KeyChordToString(ImGuiKey_Backspace).c_str())) {
        if (!cur_cursor->already_dragged) {
            pat_row *cur_pattern_rows = song->pattern[cur_cursor->ch][song->order_table[cur_cursor->ch][cur_cursor->order]].rows;
            switch (cur_cursor->selection) {
                case note:
                    cur_pattern_rows[cur_cursor->row].note = 
                        NOTE_EMPTY;
                    cur_pattern_rows[cur_cursor->row].instr = 0;
                    register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                    cur_cursor->latch = 0;
                    break;

                case instr:
                    cur_pattern_rows[cur_cursor->row].instr = 0;
                    register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                    cur_cursor->latch = 0;
                    break;

                case eff_type:
                    cur_pattern_rows[cur_cursor->row].eff_type = 0;
                    register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                    cur_cursor->latch = 0;
                    break;

                case eff_arg:
                    cur_pattern_rows[cur_cursor->row].eff_arg = 0;
                    register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
                    cur_cursor->latch = 0;
                    break;

                default: break;
            }
        } else {
            // clear dragged selection if backspace is pressed (thx theduccinator for the advice!)
            clear_pat_selection(song, cur_cursor);
            register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
        }
    }
    ImGui::Separator();
    if (ImGui::MenuItem("note up", KeyChordToString(ImGuiMod_Ctrl | ImGuiKey_F2).c_str())) {
        transpose_pat_notes(song, cur_cursor, 1);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }
    if (ImGui::MenuItem("note down", KeyChordToString(ImGuiMod_Ctrl | ImGuiKey_F1).c_str())) {
        transpose_pat_notes(song, cur_cursor, -1);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }
    if (ImGui::MenuItem("octave up", KeyChordToString(ImGuiMod_Ctrl | ImGuiKey_F4).c_str())) {
        transpose_pat_notes(song, cur_cursor, 12);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }
    if (ImGui::MenuItem("octave down", KeyChordToString(ImGuiMod_Ctrl | ImGuiKey_F3).c_str())) {
        transpose_pat_notes(song, cur_cursor, -12);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }
    ImGui::Separator();
    if (ImGui::MenuItem("values up", KeyChordToString(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F2).c_str())) {
        transpose_pat_values(song, cur_cursor, 1);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }
    if (ImGui::MenuItem("values down", KeyChordToString(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F1).c_str())) {
        transpose_pat_values(song, cur_cursor, -1);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }
    if (ImGui::MenuItem("values up (+16)", KeyChordToString(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F4).c_str())) {
        transpose_pat_values(song, cur_cursor, 16);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }
    if (ImGui::MenuItem("values down (-16)", KeyChordToString(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F3).c_str())) {
        transpose_pat_values(song, cur_cursor, -16);
        register_undo(song, cur_cursor, undo_chunks, &cur_undo); // add to undo buffer
    }
}

void render_pat(song *song, cursor *cur_cursor, std::vector<undo_chunk> *undo_chunks, bool *enable) {
    // init window and table
    ImGuiIO& io = ImGui::GetIO();
    ImGui::Begin("Pattern", enable);

    // This is run so that ImGui doesn't fuck up whenever the column count changes
    // (e.g. when switching from 1SID to 2SIDs)
    ImGui::PushID(SONG_CH_COUNT(song));

    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,ImVec2(0.0f,0.0f));
    // only render the table if it's on screen...
    bool render_table = ImGui::BeginTable("patview",SONG_CH_COUNT(song)+2,ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_ScrollX|ImGuiTableFlags_ScrollY|ImGuiTableFlags_NoPadInnerX); 
    ImVec2 char_size_xy = ImGui::CalcTextSize("A");
    float char_size = char_size_xy.x; // from furnace
    char_size_xy.y += io.FontGlobalScale+2;
    const float ch_row_len = 12.0; // C-4 69 420

    if (!render_table) {
        // this is so the program doesn't crash when the pattern window is a hidden tab
        ImGui::PopStyleVar();
        ImGui::PopID();
        ImGui::End();
        return;
    }

    ImGui::TableSetupColumn("row_pos",ImGuiTableColumnFlags_WidthFixed,4.0*char_size);
    for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
        char ch_id[16];
        snprintf(ch_id,16,"ch%d",ch);
        ImGui::TableSetupColumn(ch_id,ImGuiTableColumnFlags_WidthFixed,ch_row_len*char_size-1);
    }
    ImGui::TableSetupColumn("row_end",ImGuiTableColumnFlags_WidthFixed,char_size);

    ImGui::TableSetupScrollFreeze(0, 1);

    const float table_origin_x = ImGui::GetCursorScreenPos().x;

    // channel mute headers (click to toggle mute)
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers, char_size_xy.y);

    bool button_header_hovered = false;
    float cell_pad_y = ImGui::GetStyle().CellPadding.y;
    float header_top = ImGui::GetCursorScreenPos().y - cell_pad_y;

    static ImGuiID queue_click_ch = 0;
    static double queue_click_tick = 0;

    ImGui::TableNextColumn();
    ImGui::TableNextColumn();
    for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
        char label[16];
        snprintf(label, sizeof(label), "SID%d", ch + 1);

        ImGui::PushID(ch);
        bool muted = cur_cursor->is_muted[ch];
        if (muted) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.35f, 0.35f, 0.35f, 1.0f});
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.6f, 0.6f, 0.6f, 1.0f});
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.67f, 0.67f, 0.67f, 1.0f});
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));

        ImGui::Button(label, ImVec2(-FLT_MIN, char_size_xy.y));

        if (ImGui::IsItemHovered()) {
            button_header_hovered = true;
        }
     
        bool flip_mute = ImGui::IsItemClicked(ImGuiMouseButton_Right);

        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            double tick_delay = ImGui::GetTime() - queue_click_tick;
            if (queue_click_ch == ch && tick_delay > 0.0f && tick_delay < 0.3f) {
                flip_mute = true;
                queue_click_tick -= 0.3f - tick_delay;
            } else {
                queue_click_ch = ch;
                queue_click_tick = ImGui::GetTime();
                cur_cursor->is_muted[ch] = !muted;
                set_channel_mute(ch, cur_cursor->is_muted[ch]);
            }
        }
    
        if (flip_mute) {
            bool any_muted = false;
            for (int i = 0; i < SONG_CH_COUNT(song); i++) {
                if (cur_cursor->is_muted[i] && i != ch) {
                    any_muted = true;
                    break;
                }
            }
            if (any_muted) {
                // unsolo: unmute all channels
                for (int i = 0; i < SONG_CH_COUNT(song); i++) {
                    if (cur_cursor->is_muted[i]) {
                        cur_cursor->is_muted[i] = false;
                        set_channel_mute(i, false);
                    }
                }
            } else {
                // solo: mute every channel except the one clicked
                for (int i = 0; i < SONG_CH_COUNT(song); i++) {
                    bool mute = (i != ch);
                    cur_cursor->is_muted[i] = mute;
                    set_channel_mute(i, mute);
                }
            }
        }

        ImGui::PopStyleVar();
        if (muted) {
            ImGui::PopStyleColor(3);
        }
        ImGui::PopID();
        ImGui::TableNextColumn();
    }

    ImGui::TableNextRow();
    float header_bottom = ImGui::GetCursorScreenPos().y - cell_pad_y;

    // get the amount of dummy rows
    int dummy_row_cnt = (int)(ImGui::GetWindowSize().y/(2.0*char_size_xy.y));

    ImGui::TableNextRow(0,char_size_xy.y);
    ImVec2 body_origin = ImGui::GetCursorScreenPos();
    body_origin.x = table_origin_x;
    const float body_y0 = body_origin.y + char_size_xy.y * dummy_row_cnt;

    // get mouse
    if (ImGui::IsWindowFocused()) {
        // get the absolute coords OF THE WINDOW
        float x = ImGui::GetMousePos().x+ImGui::GetScrollX()+1.0;
        float y = ImGui::GetMousePos().y+ImGui::GetScrollY();
        x -= ImGui::GetWindowPos().x;
        y -= ImGui::GetWindowPos().y;
        x -= char_size_xy.x*5.0;
        int char_x = (int)floorf(x/char_size_xy.x);
        int char_y = (int)floorf(y/char_size_xy.y);
        char_y -= dummy_row_cnt+1;

        // get channel selection type
        int ch = char_x/12;
        enum channel_mode ch_select = nothing;
        switch (char_x%12) {
            case 0:
            case 1:
            case 2:
            case 3: {
                ch_select = note;
                break;
            }
            case 4:
            case 5: 
            case 6: {
                ch_select = instr;
                break;
            }
            case 7: {
                ch_select = eff_type;
                break;
            }
            case 8:
            case 9: 
            case 10: {
                ch_select = eff_arg;
            }
            default: break; // wtf
        }

        //printf("%02d %02d %d\n",ch,char_y,ch_select);
        if (ch >= 0 && ch < SONG_CH_COUNT(song) && char_y >= 0 && char_y < song->row_length
            && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
            if (ImGui::IsMouseClicked(0)) {
                cur_cursor->ch = ch;
                cur_cursor->row = char_y;
                cur_cursor->selection = ch_select;
                cur_cursor->latch = 0;
                cur_cursor->dragging = false;
                cur_cursor->already_dragged = false;
                cur_cursor->drag_x_start = ch*4+((int)ch_select);
                cur_cursor->drag_y_start = char_y;
                cur_cursor->drag_x_start_sel = ch_select;
                ImGui::SetScrollY(char_y*char_size_xy.y);
            }
 	        // double-click instrument column to select it in the instrument editor
	        if (ImGui::IsMouseDoubleClicked(0) && ch_select == instr) {
	            uint8_t cell_instr = song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows[char_y].instr;
                if (cell_instr != 0) cur_cursor->instr = cell_instr;
	        }
        }
        // the mouse dragging code (for copy+paste)
        if (ImGui::IsMouseDragging(0) && (!ImGui::IsMouseClicked(0))) {
            if (ch_select != nothing) {
                cur_cursor->dragging = true;
                cur_cursor->already_dragged = true;
                cur_cursor->drag_x_end = ch*4+((int)ch_select);
                cur_cursor->drag_y_end = char_y;
                cur_cursor->drag_x_end_sel = ch_select;  
                // clamp the drag coords
                if ((cur_cursor->drag_x_end/4) >= SONG_CH_COUNT(song)) {
                    cur_cursor->drag_x_end = 4*SONG_CH_COUNT(song)-1;
                    cur_cursor->drag_x_end_sel = eff_arg;
                }
                if ((cur_cursor->drag_x_end/4) < 0) { // just in case
                    cur_cursor->drag_x_end = 0;
                    cur_cursor->drag_x_end_sel = note;
                }
                if (cur_cursor->drag_y_end >= song->row_length-1) cur_cursor->drag_y_end = song->row_length-1;
                if (cur_cursor->drag_y_end < 0) cur_cursor->drag_y_end = 0;
            }
            if ((ImGui::GetMousePos().y-ImGui::GetWindowPos().y) >= (ImGui::GetWindowHeight()-char_size_xy.y*1.5)
                && (fabs(io.MouseDelta.y) > 0 || fabs(io.MouseDelta.x) > 0)) {
                cur_cursor->latch = 0;
                if (cur_cursor->row < song->row_length-1) cur_cursor->row++;
                ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
            }
            if ((ImGui::GetMousePos().y-ImGui::GetWindowPos().y) <= char_size_xy.y*1.5
                && (fabs(io.MouseDelta.y) > 0 || fabs(io.MouseDelta.x) > 0)) {
                cur_cursor->latch = 0;
                if (cur_cursor->row > 0) cur_cursor->row--;
                ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
            }
        }
        if (ImGui::IsMouseReleased(0) && cur_cursor->dragging) {
            cur_cursor->dragging = false;
            cur_cursor->ch = cur_cursor->drag_x_end/4;
            cur_cursor->selection = cur_cursor->drag_x_end_sel;
            cur_cursor->row = cur_cursor->drag_y_end;
        }
    }

    if (ImGui::IsWindowFocused()) {
        do_pat_keyboard(song, cur_cursor, undo_chunks);
        if (cur_cursor->update_y_scroll) {
            ImGui::SetScrollY(cur_cursor->row*char_size_xy.y);
            cur_cursor->update_y_scroll = false;
        }
    }

    for (int dummy_row = 0; dummy_row < dummy_row_cnt; dummy_row++) {
        ImGui::TableNextColumn();
        ImGui::TableNextColumn();
        for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
            ImGui::TableNextColumn();
        }
        ImGui::TableNextRow(0,char_size_xy.y);
    }

    for (int row = 0; row < song->row_length; row++) {
        ImGui::TableNextColumn();
        if (visible_windows.decimal_rows) {
            ImGui::Text("%3d ", row);
        } else {
            ImGui::Text(" %02X ", row);
        }
        ImGui::TableNextColumn();
        for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
            // C-4 01 4xx
            char cur_note[4] = "...";
            char cur_ins[3] = "..";
            char cur_eff[4] = "...";
            uint8_t note     = song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows[row].note;
            uint8_t instr    = song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows[row].instr;
            uint8_t eff_type = song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows[row].eff_type;
            uint8_t eff_arg  = song->pattern[ch][song->order_table[ch][cur_cursor->order]].rows[row].eff_arg;
            if (note != NOTE_EMPTY) {
                if (note != NOTE_OFF) {
                    memcpy(cur_note,get_note_name(note%12),2);
                    cur_note[2] = "0123456789ABCDEF"[(note-(note%12))/12];
                } else {
                    memcpy(cur_note,"OFF",3);
                }
            }
            if (instr != 0) {
                const char *hex_str = "0123456789ABCDEF";
                cur_ins[0] = hex_str[instr>>4];
                cur_ins[1] = hex_str[instr&0xf];
            }
            if (eff_type != 0) {
                const char *hex_str = "0123456789ABCDEF";
                cur_eff[0] = hex_str[eff_type&0xf];
            }
            if (eff_arg != 0) {
                const char *hex_str = "0123456789ABCDEF";
                cur_eff[1] = hex_str[eff_arg>>4];
                cur_eff[2] = hex_str[eff_arg&0xf];
            }
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
            ImGui::Text(" %s",cur_note);
            ImGui::PopStyleColor();

            ImGui::SameLine(0.0f, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, instr ? IM_COL32(115, 167, 236, 255) : IM_COL32(255, 255, 255, 255));
            ImGui::Text(" %s",cur_ins);
            ImGui::PopStyleColor();

            ImGui::SameLine(0.0f, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, effect_cols[eff_type]);
            ImGui::Text(" %s ",cur_eff);
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
        }
        ImGui::TableNextRow(0,char_size_xy.y);
    }

    for (int dummy_row = 0; dummy_row < dummy_row_cnt; dummy_row++) {
        ImGui::TableNextColumn();
        ImGui::TableNextColumn();
        for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
            ImGui::TableNextColumn();
        }
        ImGui::TableNextRow(0,char_size_xy.y);
    }

    // do follow-play (cursor follows currently playing row) when enabled
    if (cur_cursor->do_follow && cur_cursor->playing) {
        cur_cursor->row = cur_cursor->play_row;
        ImGui::SetScrollY(cur_cursor->row*char_size_xy.y); 
    }

    ImGui::EndTable();
    ImGui::PopStyleVar();
    ImGui::PopID();

    ImDrawList* draw_list = ImGui::GetWindowDrawList();

    // draw row highlights
    ImVec2 c = ImVec2(body_origin.x + char_size_xy.x*4.0f, body_y0);
    for (int row = 0; row < song->row_length; row += 4) {
        draw_list->AddRectFilled(ImVec2(c.x, c.y), 
                                 ImVec2(c.x+char_size_xy.x*(ch_row_len*((float)SONG_CH_COUNT(song))),c.y+char_size_xy.y),
                                 IM_COL32(0x20,0x2c,0x35,0xff));
        c.y += char_size_xy.y*4.0;
    }

    if (cur_cursor->playing) {
        c = ImVec2(body_origin.x + char_size_xy.x*4.0f, body_y0);
        if (cur_cursor->do_follow && cur_cursor->playing) {
            c.y += char_size_xy.y*cur_cursor->row;
        } else {
            c.y += char_size_xy.y*cur_cursor->play_row;
        }

        draw_list->AddRectFilled(ImVec2(c.x, c.y), 
                                 ImVec2(c.x+char_size_xy.x*(ch_row_len*((float)SONG_CH_COUNT(song))),c.y+char_size_xy.y),
                                 IM_COL32(0x40,0x4c,0x55,0xff));
    }

    if (cur_cursor->do_record) {
        c = ImVec2(body_origin.x + char_size_xy.x*4.0f, body_y0);
        c.y += char_size_xy.y*cur_cursor->row;

        draw_list->AddRectFilled(ImVec2(c.x, c.y), 
                                 ImVec2(c.x+char_size_xy.x*(ch_row_len*((float)SONG_CH_COUNT(song))),c.y+char_size_xy.y),
                                 IM_COL32(0x30,0x1b,0x1b,0xff));
    }

    if (cur_cursor->already_dragged) {
        // Normalize to min/max so every drag direction covers the full rectangle.
        int drag_x0 = cur_cursor->drag_x_start;
        int drag_x1 = cur_cursor->drag_x_end;
        int drag_y0 = cur_cursor->drag_y_start;
        int drag_y1 = cur_cursor->drag_y_end;
        enum channel_mode sel0 = cur_cursor->drag_x_start_sel;
        enum channel_mode sel1 = cur_cursor->drag_x_end_sel;
        if (drag_x0 > drag_x1) {
            int tmp = drag_x0; drag_x0 = drag_x1; drag_x1 = tmp;
            enum channel_mode tmp_sel = sel0; sel0 = sel1; sel1 = tmp_sel;
        }
        if (drag_y0 > drag_y1) {
            int tmp = drag_y0; drag_y0 = drag_y1; drag_y1 = tmp;
        }

        ImVec2 c_min = ImVec2(body_origin.x + char_size_xy.x*5.0f, body_y0);
        c_min.x += get_select_offset(sel0)*char_size_xy.x+1.0;
        c_min.x += floorf(drag_x0/4)*12*char_size_xy.x;
        c_min.y += drag_y0*char_size_xy.y;

        ImVec2 c_max = ImVec2(body_origin.x + char_size_xy.x*5.0f, body_y0);
        c_max.x += get_select_offset(sel1)*char_size_xy.x+1.0;
        c_max.x += floorf(drag_x1/4)*12*char_size_xy.x;
        c_max += ImVec2(get_select_width(sel1)*char_size_xy.x, (drag_y1+1)*char_size_xy.y);

        draw_list->AddRectFilled(c_min, c_max,
                                 IM_COL32(0x66,0x66,0x72,0x67));
    }

    if (cur_cursor->ch >= 0 && cur_cursor->ch < SONG_CH_COUNT(song)) {
        // render SELECTED cursor
        ImVec2 c = ImVec2(body_origin.x + char_size_xy.x*5.0f, body_y0);
        c.x += get_select_offset(cur_cursor->selection)*char_size_xy.x+1.0;
        c.x += (cur_cursor->ch*12)*char_size_xy.x;
        c.y += cur_cursor->row*char_size_xy.y;
        draw_list->AddRectFilled(ImVec2(c.x, c.y), 
                                 ImVec2(c.x+get_select_width(cur_cursor->selection)*char_size_xy.x,
                                        c.y+char_size_xy.y),
                                 IM_COL32(0x28,0x4c,0x7c,0xff));
    }

    ImGuiViewport* cur_viewport = ImGui::GetMainViewport();
    float max_window_y = cur_viewport->WorkPos.y + cur_viewport->WorkSize.y - (char_size_xy.y * 14.25f / 2.0f);
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetMousePos().x, std::min(ImGui::GetMousePos().y, max_window_y)), ImGuiCond_Appearing, ImVec2(0.0f, 0.5f));

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && !button_header_hovered) {
        ImGui::OpenPopup("pattern_shortcuts");
    }

    if (ImGui::BeginPopupContextWindow("pattern_shortcuts", ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings)) {
        pat_shortcut_menu(song, cur_cursor, undo_chunks);
        ImGui::EndPopup();
    }

    ImGui::End();
}

void render_eff_list(bool *enable) {
    // init window and table
    ImGuiIO& io = ImGui::GetIO();
    ImGui::Begin("Effect List", enable);

    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,ImVec2(0.0f,0.0f));
    // only render the table if it's on screen...
    bool render_table = ImGui::BeginTable("effect_table",2,ImGuiTableFlags_ScrollY); 
    ImVec2 char_size_xy = ImGui::CalcTextSize("A");
    float char_size = char_size_xy.x; // from furnace
    char_size_xy.y += io.FontGlobalScale+2;
    ImDrawList* draw_list = ImGui::GetWindowDrawList();

    if (!render_table) {
        // this is so the program doesn't crash when the effect list window is a hidden tab
        ImGui::PopStyleVar();
        ImGui::End();
        return;
    }

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("eff_name",ImGuiTableColumnFlags_WidthFixed,5.0*char_size);
    ImGui::TableSetupColumn("eff_desc",ImGuiTableColumnFlags_WidthStretch);

    ImGui::TableNextRow(ImGuiTableRowFlags_Headers, char_size_xy.y);
    ImGui::TableNextColumn();
    ImGui::Text("Name");
    ImGui::TableNextColumn();
    ImGui::Text("Description");
    ImGui::TableNextRow(ImGuiTableRowFlags_None, char_size_xy.y/8.0f);
    ImGui::TableNextRow(ImGuiTableRowFlags_None, char_size_xy.y);

    for (int eff = 0; eff < 16; eff++) {
        if (all_effect_info[eff].implemented) {
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, effect_cols[eff]);
            ImGui::TextAligned(0.25f, 5.0*char_size, "%Xxx", eff);
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", all_effect_info[eff].description.c_str()); 
            ImGui::TableNextRow(ImGuiTableRowFlags_None, char_size_xy.y);
        }
    }

    ImGui::EndTable();
    ImGui::PopStyleVar();
    ImGui::End();
}
