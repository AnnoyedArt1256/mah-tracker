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
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "defines.h"

const char magic_string[] = "MAHTRACK";

extern void init_default_song(song *song);
extern void init_default_pats(song *song);
extern void init_player_freq_table(uint16_t a_freq);
extern void SID_set_chip(bool mode);

void load_file(char *filename, song *song, cursor *cur_cursor) {
    FILE *f = fopen(filename, "rb");

    char magic_string_file[8];
    fread(magic_string_file, 1, 8, f);
    if (strncmp(magic_string_file, magic_string, 8) != 0) {
        fclose(f);
        cur_cursor->alert_popup = true;
        cur_cursor->alert_str = "Error while loading file! (invalid magic string)";
        return;
    }

    song->n_sids = false;

    init_default_song(song);
    init_player_freq_table(song->a_frequency);

    song->init_speed = fgetc(f);
    uint16_t version = fgetc(f);
    version |= fgetc(f)<<8;

    if (version > MAH_CURRENT_VERSION) {
        fclose(f);
        cur_cursor->alert_popup = true;
        cur_cursor->alert_str = "Error while loading file! (module version too new)";
        return;
    }

    if (version >= 4) {
        song->pitch_bend_shift = fgetc(f);
        if (version >= 5) {
            song->a_frequency = fgetc(f);
            song->a_frequency |= fgetc(f)<<8;
            if (version >= 6) {
                song->order_loop = fgetc(f);
                if (version >= 7) {
                    song->row_length = fgetc(f);
                    if (song->row_length == 0) song->row_length = 256;
                } else {
                    fseek(f, 1L, SEEK_CUR);
                }
            } else {
                fseek(f, 2L, SEEK_CUR);
            }
        } else {
            song->a_frequency = 440;
            fseek(f, 4L, SEEK_CUR);
        }
    } else {
        song->a_frequency = 440;
        song->pitch_bend_shift = 0;
        song->order_loop = 0;
        fseek(f, 5L, SEEK_CUR);
    }

    init_player_freq_table(song->a_frequency);

    fseek(f, 32L, SEEK_CUR);
    fseek(f, 32L, SEEK_CUR);
    fseek(f, 32L, SEEK_CUR);

    if (version >= 9) {
        song->n_sids = fgetc(f) ? true : false;
        init_default_pats(song);
    } else {
        fseek(f, 1L, SEEK_CUR);
    }
    if (version >= 10) {
        song->chip_mode = fgetc(f) ? true : false;
    } else {
        song->chip_mode = true;
        fseek(f, 1L, SEEK_CUR);
    }
    SID_set_chip(song->chip_mode);
    fseek(f, 14L, SEEK_CUR);

    // orders
    song->order_len = fgetc(f);
    for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
        for (int ord = 0; ord < song->order_len; ord++) {
            song->order_table[ch][ord] = fgetc(f);
        }
    }

    // patterns
    if (version >= 11) {
        // patterns are global, so read a pattern block per channel
        for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
            int max_pat = fgetc(f);
            for (int pat = 0; pat < max_pat+1; pat++) {
                for (int row = 0; row < song->row_length; row++) {
                    song->pattern[ch][pat].rows[row].note = fgetc(f);
                    song->pattern[ch][pat].rows[row].instr = fgetc(f);
                    song->pattern[ch][pat].rows[row].eff_type = fgetc(f);
                    song->pattern[ch][pat].rows[row].eff_arg = fgetc(f);
                    if (version == 0) {
                        // in version 0 modules, all 3xx effects are TIE NOTES (aka 300 / 3..)
                        if (song->pattern[ch][pat].rows[row].eff_type == 3)
                            song->pattern[ch][pat].rows[row].eff_arg = 0;
                    }  
                }
            }
        }
    } else {
        // patterns are global, so read a pattern block only once
        int max_pat = fgetc(f);
        for (int pat = 0; pat < max_pat+1; pat++) {
            for (int row = 0; row < song->row_length; row++) {
                song->pattern[0][pat].rows[row].note = fgetc(f);
                song->pattern[0][pat].rows[row].instr = fgetc(f);
                song->pattern[0][pat].rows[row].eff_type = fgetc(f);
                song->pattern[0][pat].rows[row].eff_arg = fgetc(f);
                if (version == 0) {
                    // in version 0 modules, all 3xx effects are TIE NOTES (aka 300 / 3..)
                    if (song->pattern[0][pat].rows[row].eff_type == 3)
                        song->pattern[0][pat].rows[row].eff_arg = 0;
                }
                // copy the patterns from ch1 (1-based indexing) into the other channels
                for (int ch = 1; ch < SONG_CH_COUNT(song); ch++) {
                    memcpy(&song->pattern[ch][pat].rows[row], &song->pattern[0][pat].rows[row], sizeof(pat_row));
                }     
            }
        }  
    }
    
    // instruments
    for (int inst = 0; inst < 128; inst++) {
        instrument *instr = &song->instr[inst];

        if (version >= 8) {
            // add instrument name
            int ch;
            instr->name = "";
            while ((ch = fgetc(f)) != EOF && ch != '\0') {
                instr->name.push_back((char)ch);
            }
        } else {
            // add a stub name for older modules
            char ins_name_preview[32];
            snprintf(ins_name_preview,32,"Instrument %d",inst);
            instr->name = ins_name_preview;
        }

        instr->a = fgetc(f); // A
        instr->d = fgetc(f); // D
        instr->s = fgetc(f); // S
        instr->r = fgetc(f); // R

        instr->wav_len = fgetc(f);
        instr->wav_loop = fgetc(f);

        for (int col = 0; col < instr->wav_len; col++) instr->arp[col] = fgetc(f);
        for (int col = 0; col < instr->wav_len; col++) instr->wav[col] = fgetc(f);

        instr->duty_start = fgetc(f);
        instr->duty_start |= fgetc(f)<<8;

        instr->duty_end = fgetc(f);
        instr->duty_end |= fgetc(f)<<8;

        int16_t duty_speed = fgetc(f);
        duty_speed |= fgetc(f)<<8;
        instr->duty_speed = duty_speed;

        if (version >= 2) {
            // add duty reset toggle to file format since VERSION 2
            instr->duty_reset = fgetc(f)?true:false;
        } else {
            // stub it to "true" for earlier modules
            instr->duty_reset = true;
        }

        uint8_t filter_res_enable = fgetc(f);
        instr->filter_res = filter_res_enable&0xf;
        instr->filter_enable = filter_res_enable&0x10;
        if (version >= 3) {
            instr->filter_sweep_mode = filter_res_enable&0x20;
        } else {
            instr->filter_sweep_mode = false;
        }

        instr->filter_len = fgetc(f);
        instr->filter_loop = fgetc(f);

        if (version >= 3 && instr->filter_sweep_mode) {
            instr->filter_init_cutoff = fgetc(f);
        }

        for (int col = 0; col < instr->filter_len; col++) instr->filter[col] = fgetc(f);
        for (int col = 0; col < instr->filter_len; col++) instr->filter_mode[col] = fgetc(f);
    }

    fclose(f);

    // init parts of the cursor struct when
    // loading a new module...
    cur_cursor->ch = 0;
    cur_cursor->row = 0;
    cur_cursor->selection = note;
    cur_cursor->order = 0;
    cur_cursor->instr = 1;
    cur_cursor->playing = 0;
    cur_cursor->play_row = 0;
    cur_cursor->do_record = false; // jam
    cur_cursor->update_y_scroll = false;
}

void save_file(char *filename, song *song) {
    FILE *f = fopen(filename, "wb");

    // header
    fwrite(magic_string, 1, 8, f); // header
    fputc(song->init_speed, f); // init. speed

    uint16_t version = MAH_CURRENT_VERSION;
    fputc(version&0xff, f);
    fputc((version>>8)&0xff, f);

    fputc(song->pitch_bend_shift, f);
    
    fputc(song->a_frequency&0xff, f);
    fputc((song->a_frequency>>8)&0xff, f);

    fputc(song->order_loop, f);

    fputc(song->row_length&0xff, f);

    for (int i = 0; i < 32; i++) fputc(0,f); // reserved
    for (int i = 0; i < 32; i++) fputc(0,f); // reserved
    for (int i = 0; i < 32; i++) fputc(0,f); // reserved
    
    // TODO: edit this line when n_sids becomes an int
    fputc(song->n_sids ? 1 : 0, f); // SID count - 1
    fputc(song->chip_mode ? 1 : 0, f); // SID model (0: 6581, 1: 8580)
    for (int i = 0; i < 14; i++) fputc(0,f); // reserved

    // orders
    fputc(song->order_len,f); // table length
    for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
        for (int ord = 0; ord < song->order_len; ord++) {
            fputc(song->order_table[ch][ord], f);
        }
    }

    // patterns
    for (int ch = 0; ch < SONG_CH_COUNT(song); ch++) {
        int max_pat = 0;
        for (int ord = 0; ord < song->order_len; ord++) {
            if (song->order_table[ch][ord] >= max_pat)
                max_pat = song->order_table[ch][ord];
        }
        fputc(max_pat&0xff, f);
        // write the patterns (for each channel)
        for (int pat = 0; pat < max_pat+1; pat++) {
            for (int row = 0; row < song->row_length; row++) {
                fputc(song->pattern[ch][pat].rows[row].note, f);
                fputc(song->pattern[ch][pat].rows[row].instr, f);
                fputc(song->pattern[ch][pat].rows[row].eff_type, f);
                fputc(song->pattern[ch][pat].rows[row].eff_arg, f);
            }
        }  
    }

    // instruments
    for (int inst = 0; inst < 128; inst++) {
        instrument *instr = &song->instr[inst];

        fwrite(instr->name.c_str(), sizeof(char), instr->name.length(), f);
        fputc(0, f); // zero-terminator

        // i know i could group two nibbles, but i want to futureproof it i guess?
        fputc(instr->a, f); // A
        fputc(instr->d, f); // D
        fputc(instr->s, f); // S
        fputc(instr->r, f); // R

        fputc(instr->wav_len, f);
        fputc(instr->wav_loop, f);

        for (int col = 0; col < instr->wav_len; col++) fputc(instr->arp[col], f);
        for (int col = 0; col < instr->wav_len; col++) fputc(instr->wav[col], f);

        fputc(instr->duty_start&0xff, f);
        fputc(instr->duty_start>>8&0xff, f);

        fputc(instr->duty_end&0xff, f);
        fputc(instr->duty_end>>8&0xff, f);

        fputc(instr->duty_speed&0xff, f);
        fputc(instr->duty_speed>>8&0xff, f);

        fputc(instr->duty_reset?1:0, f);

        fputc((instr->filter_res&0xf)|(instr->filter_enable?0x10:0)|(instr->filter_sweep_mode?0x20:0), f);
        fputc(instr->filter_len, f);
        fputc(instr->filter_loop, f);

        if (instr->filter_sweep_mode) {
            fputc(instr->filter_init_cutoff, f);
        }

        for (int col = 0; col < instr->filter_len; col++) fputc(instr->filter[col], f);
        for (int col = 0; col < instr->filter_len; col++) fputc(instr->filter_mode[col], f);
    }

    fclose(f);
}