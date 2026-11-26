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

#define GL_GLEXT_PROTOTYPES
#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"
#include <stdio.h>
#include <iostream>
#include <fstream>
#include <SDL.h>
#include <sndfile.hh>
#include <filesystem>
#include <vector>
#include "portable-file-dialogs.h"
#include "defines.h"
#include "defines_ui.h"

namespace fs = std::filesystem;

#if defined(IMGUI_IMPL_OPENGL_ES2)
#include <SDL_opengles2.h>
// TODO: add glext include here
#else
#include <SDL_opengl.h>
#endif

// This example can also compile and run with Emscripten! See 'Makefile.emscripten' for details.
#ifdef __EMSCRIPTEN__
#include "../libs/emscripten/emscripten_mainloop_stub.h"
#endif

#define rightClickable if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ImGui::SetKeyboardFocusHere(-1);

void save_settings();
void load_settings();

window_bool visible_windows;

// Rebindable transpose shortcuts (ImGuiMod_Ctrl maps to Cmd on macOS)
const int transpose_binds_default[TRANSPOSE_ACTION_COUNT] = {
    ImGuiMod_Ctrl | ImGuiKey_F1,                  // notes +1
    ImGuiMod_Ctrl | ImGuiKey_F2,                  // notes -1
    ImGuiMod_Ctrl | ImGuiKey_F3,                  // notes +12
    ImGuiMod_Ctrl | ImGuiKey_F4,                  // notes -12
    ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F1, // values +1
    ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F2, // values -1
    ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F3, // values +16
    ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F4, // values -16
};
int transpose_binds[TRANSPOSE_ACTION_COUNT];
const char* transpose_bind_names[TRANSPOSE_ACTION_COUNT] = {
    "Transpose +1 semitone",
    "Transpose -1 semitone",
    "Transpose +1 octave",
    "Transpose -1 octave",
    "Values +1",
    "Values -1",
    "Values +16",
    "Values -16",
};

// a bind is valid if it's a keyboard key (not a mouse/gamepad key or a lone modifier)
static bool is_valid_transpose_bind(int chord) {
    ImGuiKey key = (ImGuiKey)(chord & ~ImGuiMod_Mask_);
    return key >= ImGuiKey_Keyboard_BEGIN && key < ImGuiKey_Keyboard_END && !ImGui::IsLRModKey(key);
}

// shortcuts already hardcoded in the pattern editor, used for conflict warnings
static bool is_reserved_chord(int chord) {
    const int reserved[] = {
        ImGuiMod_Ctrl | ImGuiKey_A, ImGuiMod_Ctrl | ImGuiKey_C, ImGuiMod_Ctrl | ImGuiKey_V,
        ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_V, ImGuiMod_Ctrl | ImGuiKey_X,
        ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiMod_Ctrl | ImGuiKey_Y,
    };
    for (int r : reserved) if (r == chord) return true;
    return false;
}

// UI for rebinding the transpose shortcuts (drawn inside the Settings window)
static void render_transpose_bind_settings() {
    ImGuiIO& io = ImGui::GetIO();
    static int listening_bind = -1; // index of the bind waiting for a key press, -1 = none

    // capture the next key press for the bind being edited
    if (listening_bind >= 0) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            listening_bind = -1;
        } else {
            for (int k = ImGuiKey_Keyboard_BEGIN; k < ImGuiKey_Keyboard_END; k++) {
                ImGuiKey key = (ImGuiKey)k;
                if (ImGui::IsLRModKey(key)) continue; // wait for a non-modifier key
                if (ImGui::IsKeyPressed(key, false)) {
                    transpose_binds[listening_bind] = key | io.KeyMods;
                    listening_bind = -1;
                    break;
                }
            }
        }
    }

    ImGui::Text("Transpose shortcuts (click to rebind):");
    ImGui::Indent();
    for (int i = 0; i < TRANSPOSE_ACTION_COUNT; i++) {
        ImGui::PushID(i);
        std::string label = (listening_bind == i)
            ? std::string("Press a key... (Esc to cancel)")
            : std::string(ImGui::GetKeyChordName(transpose_binds[i]));
        label += "###bind"; // keep the ID stable while the label changes
        if (ImGui::Button(label.c_str(), ImVec2(220.0f*io.FontGlobalScale, 0.0f))) {
            listening_bind = (listening_bind == i) ? -1 : i;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset")) {
            transpose_binds[i] = transpose_binds_default[i];
            if (listening_bind == i) listening_bind = -1;
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(transpose_bind_names[i]);

        // warnings
        bool conflict = is_reserved_chord(transpose_binds[i]);
        for (int j = 0; j < TRANSPOSE_ACTION_COUNT; j++) {
            if (j != i && transpose_binds[j] == transpose_binds[i]) conflict = true;
        }
        if (conflict) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "(conflict)");
        } else if ((transpose_binds[i] & ImGuiMod_Mask_) == 0) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "(no modifier: may also enter notes)");
        }
        ImGui::PopID();
    }
    if (ImGui::Button("Reset All")) {
        for (int i = 0; i < TRANSPOSE_ACTION_COUNT; i++) transpose_binds[i] = transpose_binds_default[i];
        listening_bind = -1;
    }
    ImGui::Unindent();
}

static bool opt_padding = false; // Is there padding (a blank space) between the window edge and the Dockspace?

extern void init_player_freq_table(uint16_t a_freq);
extern void load_file(char *filename, song *song, cursor *cur_cursor);
extern void save_file(char *filename, song *song);
extern void reset_audio_buffer();
extern uint8_t *get_player_speeds();

cursor cur_cursor;
song c_song; // current song
std::vector<undo_chunk> undo_total;
extern bool audio_paused;

void init_default_pats(song *song) {
    int ch_count = SONG_CH_COUNT(song); // for 2SID support
    for (int pat = 0; pat < 256; pat++) {
        for (int ch = 0; ch < ch_count; ch++) {
            song->order_table[ch][pat] = 0;
            for (int row = 0; row < 256; row++) {
                song->pattern[ch][pat].rows[row].note = NOTE_EMPTY;
                song->pattern[ch][pat].rows[row].instr = 0;
                song->pattern[ch][pat].rows[row].eff_type = 0;
                song->pattern[ch][pat].rows[row].eff_arg = 0;
            }
        }
    }    

    //                      00 01
    // initial order table: 00 END
    for (int ch = 0; ch < ch_count; ch++) {
        song->order_table[ch][0] = 0;
    }
}


void init_default_song(song *song) {
    int ch_count = SONG_CH_COUNT(song); // for 2SID support
    init_default_pats(song);

    // Default instrument settings for freshly created instrument.
    // 0xFF (128) instruments pre-populated in the editor list
    // >chiptune writers making the best sounds you've ever heard and they're all named "new instrument"

    for (int ins = 0; ins < 128; ins++) {
        // Instrument Name
        char ins_name_preview[32];
        snprintf(ins_name_preview,32,"Instrument %d",ins);
        song->instr[ins].name = ins_name_preview;

        // ADSR
        song->instr[ins].a = 0x0;
        song->instr[ins].d = 0x8;
        song->instr[ins].s = 0x0;
        song->instr[ins].r = 0x0;

        // Arp/Waveform Length
        // INS_NO_LOOP is 0xFF (see defines.h)
        song->instr[ins].wav_len = 0x1;
        song->instr[ins].wav_loop = INS_NO_LOOP;

        memset(song->instr[ins].wav,0x01,128);
        memset(song->instr[ins].arp,48,128);

        // 0x21 in SID parlance is sawtooth
        song->instr[ins].wav[0] = 0x21;

        // No filter by default
        song->instr[ins].filter_enable = 0;
        song->instr[ins].filter_res = 0;
        song->instr[ins].filter_len = 0;
        song->instr[ins].filter_sweep_mode = false; // absolute sweep
        song->instr[ins].filter_loop = INS_NO_LOOP;
        song->instr[ins].filter_init_cutoff = 0;
        memset(song->instr[ins].filter,0,128);
        memset(song->instr[ins].filter_mode,0,128);

        // Duty settings
        song->instr[ins].duty_start = 0x800;
        song->instr[ins].duty_end   = 0x800;
        song->instr[ins].duty_speed = 0;
        song->instr[ins].duty_reset = true;
    }

    song->order_len = 1;
    song->order_loop = 0;
    song->row_length = 64;

    song->init_speed = 6;
    song->pitch_bend_shift = 0;
    song->a_frequency = 440;
}

float get_bpm(float hz, int speed_a, int speed_b) {
    float avg_speed = (((float)speed_a)+((float)speed_b))/2.0f;
    // NOTE: 4 is the number of rows between each highlight per beat
    return 60.0f*hz/(4.0f*avg_speed);
}

void open_file_choose() {
    audio_paused = true;
    auto f = pfd::open_file("Choose a file to read", pfd::path::home(),
                            { "Mah-Tracker Files", "*.mah" },
                            pfd::opt::none).result();

    if (!pfd::settings::available()) {
        // error out if the file picker doesn't work
#if defined(_WIN32) || defined(__APPLE__)
        cur_cursor.alert_popup = true;
        cur_cursor.alert_str = "There are was an error while setting up the file dialog.\n\nPlease report this issue to https://github.com/AnnoyedArt1256/mah-tracker/issues";
#else
        cur_cursor.alert_popup = true;
        cur_cursor.alert_str = "Cannot find Zenity or KDialog! Install either one of these to load/save files.\n\nIf you do have Zenity/KDialog installed please report this issue to https://github.com/AnnoyedArt1256/mah-tracker/issues";
#endif
    } else if (!f.empty()) {
        fs::path path_check = f[0];
        if (path_check.extension() != ".mah")
            path_check.replace_extension("mah");
        load_file((char *)path_check.string().c_str(), &c_song, &cur_cursor);
    } 

    audio_paused = false;
    reset_audio_buffer();
}

void save_file_choose() {
    audio_paused = true;
    auto f = pfd::save_file("Choose a file to write to", pfd::path::home(),
                            { "Mah-Tracker Files", "*.mah" },
                            pfd::opt::none).result();

    if (!pfd::settings::available()) {
        // error out if the file picker doesn't work
#if defined(_WIN32) || defined(__APPLE__)
        cur_cursor.alert_popup = true;
        cur_cursor.alert_str = "There are was an error while setting up the file dialog.\n\nPlease report this issue to https://github.com/AnnoyedArt1256/mah-tracker/issues";
#else
        cur_cursor.alert_popup = true;
        cur_cursor.alert_str = "Cannot find Zenity or KDialog! Install either one of these to load/save files.\n\nIf you do have Zenity/KDialog installed please report this issue to https://github.com/AnnoyedArt1256/mah-tracker/issues";
#endif
    } else if (!f.empty()) {
        fs::path path_check = f;
        if (path_check.extension() != ".mah")
            path_check.replace_extension("mah");
        save_file((char *)path_check.string().c_str(), &c_song);
    }

    audio_paused = false;
    reset_audio_buffer();
}

void ShowExampleAppDockSpace(bool* p_open) {

    ImGui::GetIO().ConfigWindowsMoveFromTitleBarOnly = true; // Don't know if there's a better way to do this right now

    // Variables to configure the Dockspace example.
    static ImGuiDockNodeFlags dockspace_flags = ImGuiDockNodeFlags_None; // Config flags for the Dockspace

    // In this example, we're embedding the Dockspace into an invisible parent window to make it more configurable.
    // We set ImGuiWindowFlags_NoDocking to make sure the parent isn't dockable into because this is handled by the Dockspace.
    //
    // ImGuiWindowFlags_MenuBar is to show a menu bar with config options. This isn't necessary to the functionality of a
    // Dockspace, but it is here to provide a way to change the configuration flags interactively.
    // You can remove the MenuBar flag if you don't want it in your app, but also remember to remove the code which actually
    // renders the menu bar, found at the end of this function.
    ImGuiWindowFlags window_flags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;

    // Is the example in Fullscreen mode?
    {
        // If so, get the main viewport:
        const ImGuiViewport* viewport = ImGui::GetMainViewport();

        // Set the parent window's position, size, and viewport to match that of the main viewport. This is so the parent window
        // completely covers the main viewport, giving it a "full-screen" feel.
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);

        // Set the parent window's styles to match that of the main viewport:
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f); // No corner rounding on the window
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f); // No border around the window

        // Manipulate the window flags to make it inaccessible to the user (no titlebar, resize/move, or navigation)
        window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
        window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;
    }

    // When using ImGuiDockNodeFlags_PassthruCentralNode, DockSpace() will render our background
    // and handle the pass-thru hole, so the parent window should not have its own background:
    if (dockspace_flags & ImGuiDockNodeFlags_PassthruCentralNode)
        window_flags |= ImGuiWindowFlags_NoBackground;

    // If the padding option is disabled, set the parent window's padding size to 0 to effectively hide said padding.
    if (!opt_padding)
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

    // Important: note that we proceed even if Begin() returns false (aka window is collapsed).
    // This is because we want to keep our DockSpace() active. If a DockSpace() is inactive,
    // all active windows docked into it will lose their parent and become undocked.
    // We cannot preserve the docking relationship between an active window and an inactive docking, otherwise
    // any change of dockspace/settings would lead to windows being stuck in limbo and never being visible.
    ImGui::Begin("DockSpace Demo", p_open, window_flags);

    // Remove the padding configuration - we pushed it, now we pop it:
    if (!opt_padding)
        ImGui::PopStyleVar();

    // Pop the two style rules set in Fullscreen mode - the corner rounding and the border size.
    ImGui::PopStyleVar(2);

    // Check if Docking is enabled:
    ImGuiIO& io = ImGui::GetIO();
    if (io.ConfigFlags & ImGuiConfigFlags_DockingEnable)
    {
        // If it is, draw the Dockspace with the DockSpace() function.
        // The GetID() function is to give a unique identifier to the Dockspace - here, it's "MyDockSpace".
        ImGuiID dockspace_id = ImGui::GetID("MyDockSpace");
        ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), dockspace_flags);
    } else {
        // Docking is DISABLED - Show a warning message
    }

    // This is to show the menu bar that will change the config settings at runtime.
    // If you copied this demo function into your own code and removed ImGuiWindowFlags_MenuBar at the top of the function,
    // you should remove the below if-statement as well.
    if (ImGui::BeginMenuBar())
    {
        if (ImGui::BeginMenu("file")) {
            // Disabling fullscreen would allow the window to be moved to the front of other windows,
            // which we can't undo at the moment without finer window depth/z control.
            if (ImGui::MenuItem("new file")) {
                cur_cursor.new_file_popup = true;
                reset_audio_buffer();
            }
            if (ImGui::MenuItem("open file")) {
                open_file_choose();
            }
            if (ImGui::MenuItem("save file")) {
                save_file_choose();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("edit")) {
            pat_shortcut_menu(&c_song,&cur_cursor,&undo_total);
            ImGui::EndMenu();
        }

        ImGui::MenuItem("settings", NULL, (bool *)&visible_windows.settings);

        if (ImGui::BeginMenu("windows")) {
            ImGui::MenuItem("ImGui Debugger", NULL, (bool *)&visible_windows.imgui_debugger);
            ImGui::MenuItem("Pattern", NULL, (bool *)&visible_windows.pattern);
            ImGui::MenuItem("Controls", NULL, (bool *)&visible_windows.controls);
            ImGui::MenuItem("Orders", NULL, (bool *)&visible_windows.orders);
            ImGui::MenuItem("Instrument Editor", NULL, (bool *)&visible_windows.instr);
            ImGui::MenuItem("Effect List", NULL, (bool *)&visible_windows.effects_list);
            ImGui::MenuItem("Register View", NULL, (bool *)&visible_windows.reg_view);
            ImGui::MenuItem("Filter & Channel Info", NULL, (bool *)&visible_windows.filter_view);
            ImGui::EndMenu();
        }

        if (cur_cursor.playing) {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0x80,0x80,0x80,0xff));
            uint8_t *speeds = get_player_speeds();
            if (speeds[0] != speeds[1]) ImGui::Text("| Speed %d:%d", speeds[0], speeds[1]);
            else ImGui::Text("| Speed %d", speeds[0]);
            ImGui::SameLine();
            ImGui::Text("(%.2f BPM) | Order %02X/%02X | Row %02X/%02X", get_bpm(50.0f, speeds[0], speeds[1]), cur_cursor.order, c_song.order_len-1, cur_cursor.row, c_song.row_length);
            ImGui::PopStyleColor();
        }

        ImGui::EndMenuBar();
    }

    // End the parent window that contains the Dockspace:
    ImGui::End();
}

// save settings
void save_settings() {
    ImGuiIO& io = ImGui::GetIO();
    std::string filename = "mah-tracker.cfg";
    std::ofstream f(filename);
    if (!f) return;
    std::string value;
    f << io.FontGlobalScale << "\n";
    for (int i = 0; i < sizeof(visible_windows); i++) {
        f << (int)(((uint8_t*)&visible_windows)[i]) << "\n";
    }
    // transpose shortcuts (one ImGuiKeyChord per line)
    for (int i = 0; i < TRANSPOSE_ACTION_COUNT; i++) {
        f << transpose_binds[i] << "\n";
    }
}

// load settings
void load_settings() {
    ImGuiIO& io = ImGui::GetIO();
    std::string filename = "mah-tracker.cfg";
    std::ifstream f(filename);
    if (!f) return;
    std::string value;
    getline(f,value); if (!value.empty()) io.FontGlobalScale = std::stof(value);
    for (int i = 0; i < sizeof(visible_windows); i++) {
        getline(f,value); if (!value.empty()) ((uint8_t*)&visible_windows)[i] = std::stoi(value);
    }
    // transpose shortcuts: missing lines (older config files) keep the defaults,
    // invalid values are ignored
    for (int i = 0; i < TRANSPOSE_ACTION_COUNT; i++) {
        if (!getline(f,value) || value.empty()) break;
        try {
            int chord = std::stoi(value);
            if (is_valid_transpose_bind(chord)) transpose_binds[i] = chord;
        } catch (...) {}
    }
}

extern void init_sid(); // player.cpp
extern void init_audio(); // audio.cpp
extern void advance_audio(song *song, cursor *cur_cursor); // audio.cpp
extern void free_audio(); // audio.cpp

extern int advance_sample(song *song, cursor *cur_cursor, int16_t *buffer, int buffer_length, float volume); // player.cpp
extern int player_get_loop_cnt(); // player.cpp
extern void init_routine(song *song); // player.cpp
extern void register_view(song *song, bool *open);
extern void display_filter_info(song *song, cursor *cur_cursor, bool *open);
extern void SID_set_chip(bool mode); // player.cpp

// this is basically just ImGui::StyleColorsDark()
// from before they made the dark theme more grey :p
void StyleColorsDarkOld() {
    ImGuiStyle* style = &ImGui::GetStyle();
    ImVec4* colors = style->Colors;

    colors[ImGuiCol_Text]                   = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_TextDisabled]           = ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
    colors[ImGuiCol_WindowBg]               = ImVec4(0.06f, 0.06f, 0.06f, 0.94f);
    colors[ImGuiCol_ChildBg]                = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_PopupBg]                = ImVec4(0.08f, 0.08f, 0.08f, 0.94f);
    colors[ImGuiCol_Border]                 = ImVec4(0.43f, 0.43f, 0.50f, 0.50f);
    colors[ImGuiCol_BorderShadow]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg]                = ImVec4(0.16f, 0.29f, 0.48f, 0.54f);
    colors[ImGuiCol_FrameBgHovered]         = ImVec4(0.26f, 0.59f, 0.98f, 0.40f);
    colors[ImGuiCol_FrameBgActive]          = ImVec4(0.26f, 0.59f, 0.98f, 0.67f);
    colors[ImGuiCol_TitleBg]                = ImVec4(0.04f, 0.04f, 0.04f, 1.00f);
    colors[ImGuiCol_TitleBgActive]          = ImVec4(0.16f, 0.29f, 0.48f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed]       = ImVec4(0.00f, 0.00f, 0.00f, 0.51f);
    colors[ImGuiCol_MenuBarBg]              = ImVec4(0.14f, 0.14f, 0.14f, 1.00f);
    colors[ImGuiCol_ScrollbarBg]            = ImVec4(0.02f, 0.02f, 0.02f, 0.53f);
    colors[ImGuiCol_ScrollbarGrab]          = ImVec4(0.31f, 0.31f, 0.31f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered]   = ImVec4(0.41f, 0.41f, 0.41f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive]    = ImVec4(0.51f, 0.51f, 0.51f, 1.00f);
    colors[ImGuiCol_CheckMark]              = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    //colors[ImGuiCol_CheckboxSelectedBg]     = ImLerp(colors[ImGuiCol_FrameBg], colors[ImGuiCol_FrameBgHovered], 0.65f);
    colors[ImGuiCol_SliderGrab]             = ImVec4(0.24f, 0.52f, 0.88f, 1.00f);
    colors[ImGuiCol_SliderGrabActive]       = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    colors[ImGuiCol_Button]                 = ImVec4(0.26f, 0.59f, 0.98f, 0.40f);
    colors[ImGuiCol_ButtonHovered]          = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    colors[ImGuiCol_ButtonActive]           = ImVec4(0.06f, 0.53f, 0.98f, 1.00f);
    colors[ImGuiCol_Header]                 = ImVec4(0.26f, 0.59f, 0.98f, 0.31f);
    colors[ImGuiCol_HeaderHovered]          = ImVec4(0.26f, 0.59f, 0.98f, 0.80f);
    colors[ImGuiCol_HeaderActive]           = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    colors[ImGuiCol_Separator]              = colors[ImGuiCol_Border];
    colors[ImGuiCol_SeparatorHovered]       = ImVec4(0.10f, 0.40f, 0.75f, 0.78f);
    colors[ImGuiCol_SeparatorActive]        = ImVec4(0.10f, 0.40f, 0.75f, 1.00f);
    colors[ImGuiCol_ResizeGrip]             = ImVec4(0.26f, 0.59f, 0.98f, 0.20f);
    colors[ImGuiCol_ResizeGripHovered]      = ImVec4(0.26f, 0.59f, 0.98f, 0.67f);
    colors[ImGuiCol_ResizeGripActive]       = ImVec4(0.26f, 0.59f, 0.98f, 0.95f);
    colors[ImGuiCol_InputTextCursor]        = colors[ImGuiCol_Text];
    colors[ImGuiCol_TabHovered]             = colors[ImGuiCol_HeaderHovered];
    colors[ImGuiCol_Tab]                    = ImLerp(colors[ImGuiCol_Header],       colors[ImGuiCol_TitleBgActive], 0.80f);
    colors[ImGuiCol_TabSelected]            = ImLerp(colors[ImGuiCol_HeaderActive], colors[ImGuiCol_TitleBgActive], 0.60f);
    colors[ImGuiCol_TabSelectedOverline]    = colors[ImGuiCol_HeaderActive];
    colors[ImGuiCol_TabDimmed]              = ImLerp(colors[ImGuiCol_Tab],          colors[ImGuiCol_TitleBg], 0.80f);
    colors[ImGuiCol_TabDimmedSelected]      = ImLerp(colors[ImGuiCol_TabSelected],  colors[ImGuiCol_TitleBg], 0.40f);
    colors[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(0.50f, 0.50f, 0.50f, 0.00f);
    colors[ImGuiCol_PlotLines]              = ImVec4(0.61f, 0.61f, 0.61f, 1.00f);
    colors[ImGuiCol_PlotLinesHovered]       = ImVec4(1.00f, 0.43f, 0.35f, 1.00f);
    colors[ImGuiCol_PlotHistogram]          = ImVec4(0.90f, 0.70f, 0.00f, 1.00f);
    colors[ImGuiCol_PlotHistogramHovered]   = ImVec4(1.00f, 0.60f, 0.00f, 1.00f);
    colors[ImGuiCol_TableHeaderBg]          = ImVec4(0.19f, 0.19f, 0.20f, 1.00f);
    colors[ImGuiCol_TableBorderStrong]      = ImVec4(0.31f, 0.31f, 0.35f, 1.00f);   // Prefer using Alpha=1.0 here
    colors[ImGuiCol_TableBorderLight]       = ImVec4(0.23f, 0.23f, 0.25f, 1.00f);   // Prefer using Alpha=1.0 here
    colors[ImGuiCol_TableRowBg]             = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TableRowBgAlt]          = ImVec4(1.00f, 1.00f, 1.00f, 0.06f);
    colors[ImGuiCol_TextLink]               = colors[ImGuiCol_HeaderActive];
    colors[ImGuiCol_TextSelectedBg]         = ImVec4(0.26f, 0.59f, 0.98f, 0.35f);
    colors[ImGuiCol_TreeLines]              = colors[ImGuiCol_Border];
    colors[ImGuiCol_DragDropTarget]         = ImVec4(1.00f, 1.00f, 0.00f, 0.90f);
    colors[ImGuiCol_DragDropTargetBg]       = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_UnsavedMarker]          = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_NavCursor]              = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    colors[ImGuiCol_NavWindowingHighlight]  = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
    colors[ImGuiCol_NavWindowingDimBg]      = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);
    colors[ImGuiCol_ModalWindowDimBg]       = ImVec4(0.80f, 0.80f, 0.80f, 0.35f);
}

// Main code
int main(int argc, char *argv[]) {
    visible_windows.imgui_debugger = false;
    visible_windows.controls = true;
    visible_windows.instr = true;
    visible_windows.orders = true;
    visible_windows.pattern = true;
    visible_windows.settings = true;
    visible_windows.audio_volume = 1.0f;
    visible_windows.reg_view = true;
    visible_windows.filter_view = true;
    visible_windows.decimal_rows = true;
    visible_windows.effects_list = true;
    visible_windows.use_flats = false;
    visible_windows.wrap_to_next_pat = true;
    for (int i = 0; i < TRANSPOSE_ACTION_COUNT; i++) transpose_binds[i] = transpose_binds_default[i];

    // Setup SDL
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0)
    {
        printf("Error: %s\n", SDL_GetError());
        return -1;
    }

    // Decide GL+GLSL versions
#if defined(IMGUI_IMPL_OPENGL_ES2)
    // GL ES 2.0 + GLSL 100 (WebGL 1.0)
    const char* glsl_version = "#version 100";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#elif defined(IMGUI_IMPL_OPENGL_ES3)
    // GL ES 3.0 + GLSL 300 es (WebGL 2.0)
    const char* glsl_version = "#version 300 es";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#elif defined(__APPLE__)
    // GL 3.2 Core + GLSL 150
    const char* glsl_version = "#version 150";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG); // Always required on Mac
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#else
    // GL 3.0 + GLSL 130
    const char* glsl_version = "#version 130";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif

    // From 2.0.18: Enable native IME.
#ifdef SDL_HINT_IME_SHOW_UI
    SDL_SetHint(SDL_HINT_IME_SHOW_UI, "1");
#endif

    // Create window with graphics context
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_WindowFlags window_flags = (SDL_WindowFlags)(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI| SDL_WINDOW_MAXIMIZED);
    SDL_Window* window = SDL_CreateWindow("Mah-Tracker -- Under Construction", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, window_flags); // mah tracker baybeee!!11
    if (window == nullptr)
    {
        printf("Error: SDL_CreateWindow(): %s\n", SDL_GetError());
        return -1;
    }

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    if (gl_context == nullptr)
    {
        printf("Error: SDL_GL_CreateContext(): %s\n", SDL_GetError());
        return -1;
    }

    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1); // Enable vsync

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.Fonts->AddFontDefaultBitmap();
    //io.Fonts->AddFontFromFileTTF("res/fontawesome.otf", 12.0f);
    //io.Fonts->AddFontFromFileTTF("IBMPlexMono-Regular.ttf", 25.0f); // FOINISS FONT OH MAI GAHHHH

    io.FontGlobalScale = 1.0f;
    //io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    //io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;         // Enable Docking

    // Setup Dear ImGui style
    StyleColorsDarkOld();
    //ImGui::StyleColorsLight(); What kind of soulless monster would use a LIGHT THEME?!

    // Setup Platform/Renderer backends
    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init(glsl_version);

    // Our state
    ImVec4 clear_color = ImVec4(0.45f, 0.45f, 0.45f, 1.00f);

    if (!std::filesystem::exists("imgui.ini")) reset_layout();

    load_settings();
    save_settings(); // for updating config files from older versions

    // Define some variables for cursor operations
    cur_cursor.ch = 0;
    cur_cursor.row = 0;
    cur_cursor.selection = note;
    cur_cursor.octave = 3;
    cur_cursor.edit_step = 1;
    cur_cursor.latch = 0;
    cur_cursor.order = 0;
    cur_cursor.instr = 1;
    cur_cursor.playing = 0;
    cur_cursor.play_row = 0;
    cur_cursor.loop = false;
    cur_cursor.do_record = false; // jam
    cur_cursor.do_follow = true; // enable follow-play
    cur_cursor.new_file_popup = false;
    cur_cursor.new_file_init = false;
    cur_cursor.alert_popup = false;
    cur_cursor.alert_str = "";
    cur_cursor.dragging = false;
    cur_cursor.already_dragged = false;
    cur_cursor.update_y_scroll = false;
    for (int ch = 0; ch < MAX_SID_CHANNELS; ch++) {
        cur_cursor.is_muted[ch] = false;
    }

    cur_cursor.pattern_copy_buffer.row_len = 0;
    cur_cursor.pattern_copy_buffer.col_start = 0;
    cur_cursor.pattern_copy_buffer.col_len = 0;
    for (int ch = 0; ch < MAX_SID_CHANNELS; ch++) {
        for (int row = 0; row < 256; row++) {
            cur_cursor.pattern_copy_buffer.ch_rows[ch].rows[row].note = NOTE_EMPTY;
            cur_cursor.pattern_copy_buffer.ch_rows[ch].rows[row].instr = 0;
            cur_cursor.pattern_copy_buffer.ch_rows[ch].rows[row].eff_arg = 0;
            cur_cursor.pattern_copy_buffer.ch_rows[ch].rows[row].eff_type = 0;
        }
    }
    cur_cursor.undo_pos = 0;

    // Main loop
    bool done = false;
    int cur_frame = 0;
    cur_cursor.n_sids = false;
    c_song.n_sids = false;
    c_song.chip_mode = true; // 8580 SID
    cur_cursor.chip_mode = true; // 8580 SID
    init_default_song(&c_song);

    // process args in argv
    int argc_pos = 1;
    bool file_opened_args = false;
    bool save_wav_args = false;
    std::string save_wav_str = "";
    while (argc_pos < argc) {
        std::string arg_str = std::string(argv[argc_pos]);
        if (arg_str == "-o") {
            argc_pos++;
            save_wav_str = std::string(argv[argc_pos]);
            fs::path path_check = save_wav_str;
            if (path_check.extension() == ".wav") {
                printf("save .wav audio file %s\n",save_wav_str.c_str());
                save_wav_args = true;
            }
        } else if (!file_opened_args) {
            file_opened_args = true;
            printf("loaded file %s\n",argv[argc_pos]);
            load_file(argv[argc_pos], &c_song, &cur_cursor);
        }
        argc_pos++;
    }

    audio_paused = false;

    init_sid();
    init_audio();
    init_routine(&c_song);
    SID_set_chip(c_song.chip_mode);    

    if (save_wav_args) {
        SndfileHandle wav_file = SndfileHandle(save_wav_str, SFM_WRITE, SF_FORMAT_WAV | SF_FORMAT_PCM_16, 1, SAMPLE_RATE);
        cur_cursor.playing = 1;
        cur_cursor.play_row = 0;
        cur_cursor.latch = 0;
        int16_t sample_buf[1024];
        while (player_get_loop_cnt() < 1) {
            memset(sample_buf, 0, 1024*sizeof(int16_t));
            int samp_len = advance_sample(&c_song, &cur_cursor, sample_buf, 1024, 2.5f);
            wav_file.write(sample_buf, samp_len);
        }
        done = true;
    }

    bool do_reset_layout = false;

#ifdef __EMSCRIPTEN__
    // For an Emscripten build we are disabling file-system access, so let's not attempt to do a fopen() of the imgui.ini file.
    // You may manually call LoadIniSettingsFromMemory() to load settings from your own storage.
    io.IniFilename = nullptr;
    EMSCRIPTEN_MAINLOOP_BEGIN
#else
    // Main loop
    while (!done) {
#endif
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            switch (event.type) {
                case SDL_QUIT:
                    done = true;
                    break;
            }
        }
        advance_audio(&c_song,&cur_cursor);

        cur_frame++;
        if (cur_frame == (50*60)) { // 3000?
            cur_frame = 0; //I would guess this is out-of-bounds protection
            save_settings();
        }

        // Start the Dear ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        if (do_reset_layout) {
            reset_layout();
            do_reset_layout = false;
        }

        if (!io.WantTextInput && !(cur_cursor.new_file_popup || cur_cursor.new_file_init)) {
            if (ImGui::IsKeyPressed(ImGuiKey_Enter)) {
                if (ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) {
                    cur_cursor.playing ^= 1;
                    cur_cursor.play_row = cur_cursor.row;
                    cur_cursor.latch = 0;
                    init_routine(&c_song);
                } else {
                    cur_cursor.playing ^= 1;
                    cur_cursor.play_row = 0;
                    cur_cursor.latch = 0;
                    init_routine(&c_song);
                }
            }
        }
        ShowExampleAppDockSpace((bool*)false);

        bool ctrl_pressed = ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl);
        if (ctrl_pressed) {
            if (ImGui::IsKeyPressed(ImGuiKey_N)) { // ctrl+n: new song
                cur_cursor.new_file_popup = true;
                reset_audio_buffer();
            } else if (ImGui::IsKeyPressed(ImGuiKey_O)) { // ctrl+o: load song
                open_file_choose();
            } else if (ImGui::IsKeyPressed(ImGuiKey_S)) { // ctrl+s: save song
                save_file_choose();
            }
        }
    
        if (cur_cursor.order >= c_song.order_len)
            cur_cursor.order = c_song.order_len-1;

        if (cur_cursor.alert_popup && !cur_cursor.alert_str.empty()) {
            ImGui::OpenPopup("Alert");
            if (ImGui::BeginPopupModal("Alert")) {
                ImGui::SetItemDefaultFocus();
                ImGui::TextWrapped("%s",cur_cursor.alert_str.c_str());
                if (ImGui::Button("OK")) {
                    cur_cursor.alert_popup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
    
        if (cur_cursor.new_file_popup) {
            ImGui::OpenPopup("Warning");
            if (ImGui::BeginPopupModal("Warning")) {
                ImGui::SetItemDefaultFocus();
                ImGui::TextUnformatted("Are you sure you want to create a new song?");
                if (ImGui::Button("Yes")) {
                    cur_cursor.new_file_init = true;
                    cur_cursor.new_file_popup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("No")) {
                    cur_cursor.new_file_popup = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }

        if (cur_cursor.new_file_init) {
            ImGui::OpenPopup("New Song");
            if (ImGui::BeginPopupModal("New Song")) {
                ImGui::SetItemDefaultFocus();
                ImGui::TextUnformatted("Choose your module settings:");
                ImGui::Separator();
                ImGui::Checkbox("Use 2 SIDs", (bool *)&cur_cursor.n_sids);
                ImGui::TextUnformatted("SID model:");
                ImGui::Indent();
                if (ImGui::RadioButton("6581 (old SID)", cur_cursor.chip_mode == false)) {
                    cur_cursor.chip_mode = false;
                }
                if (ImGui::RadioButton("8580 (new SID)", cur_cursor.chip_mode == true)) {
                    cur_cursor.chip_mode = true;
                }    
                ImGui::Unindent();
                if (ImGui::Button("OK")) {
                    cur_cursor.new_file_init = false;
                    c_song.n_sids = cur_cursor.n_sids;
                    init_default_song(&c_song);
                    init_player_freq_table(c_song.a_frequency);
                    init_routine(&c_song);

                    // init parts of the cursor struct when
                    // creating a new file...
                    cur_cursor.ch = 0;
                    cur_cursor.row = 0;
                    cur_cursor.selection = note;
                    cur_cursor.octave = 3;
                    cur_cursor.edit_step = 1;
                    cur_cursor.order = 0;
                    cur_cursor.instr = 1;
                    cur_cursor.playing = 0;
                    cur_cursor.play_row = 0;
                    cur_cursor.loop = false;
                    cur_cursor.do_record = false; // jam
                    cur_cursor.do_follow = true; // enable follow-play
                    cur_cursor.update_y_scroll = false;

                    cur_cursor.latch = 0;
                    c_song.chip_mode = cur_cursor.chip_mode;
                    SID_set_chip(c_song.chip_mode);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) {
                    cur_cursor.new_file_init = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }

        if (visible_windows.settings) {
            // Settings
            ImGui::Begin("Settings",(bool *)&visible_windows.settings);
            ImGui::SliderFloat("UI Scaling Factor", &io.FontGlobalScale, 0.5f, 3.0f); rightClickable
            ImGui::SliderFloat("Master Audio Volume", &visible_windows.audio_volume, 0.0f, 3.0f); rightClickable
            ImGui::Text("Pattern row number format:");
            ImGui::Indent();
            if (ImGui::RadioButton("Decimal", visible_windows.decimal_rows == true)) {
                visible_windows.decimal_rows = true;
            }
            if (ImGui::RadioButton("Hexadecimal", visible_windows.decimal_rows == false)) {
                visible_windows.decimal_rows = false;
            }
            ImGui::Unindent();
            ImGui::Text("Note accidentals:");
            ImGui::Indent();
            if (ImGui::RadioButton("Sharps (C#)", visible_windows.use_flats == false)) {
                visible_windows.use_flats = false;
            }
            if (ImGui::RadioButton("Flats (Db)", visible_windows.use_flats == true)) {
                visible_windows.use_flats = true;
            }
            ImGui::Unindent();
            ImGui::Separator();
            render_transpose_bind_settings();
            ImGui::Separator();
            ImGui::Checkbox("Wrap cursor to next pattern", &visible_windows.wrap_to_next_pat);
            ImGui::Separator();
            ImGui::MenuItem("Padding", NULL, &opt_padding);
            ImGui::Separator();
            if (ImGui::MenuItem("Save Settings Manually")) save_settings();
            if (ImGui::MenuItem("Load Settings Manually")) load_settings();
            ImGui::Separator();
            if (ImGui::Button("Reset Layout")) {
                do_reset_layout = true;
            }
            ImGui::Separator();
            ImGui::End();
        }

        if (visible_windows.pattern) {
            render_pat(&c_song,&cur_cursor,&undo_total,(bool *)&visible_windows.pattern);
        }

        if (visible_windows.effects_list) {
            render_eff_list((bool *)&visible_windows.effects_list);
        }

        if (visible_windows.controls) {
            ImGui::Begin("Controls", (bool *)&visible_windows.controls);
            //ImGui::SetNextItemWidth(ImGui::GetWindowSize().x * 0.2f);
            uint8_t one = 1;
            uint16_t one_16 = 1;

            // Out-of-bounds protection for octave and edit step.
            ImGui::SetNextItemWidth(ImGui::GetWindowSize().x * 0.5f);
            if (ImGui::InputInt("Octave",&cur_cursor.octave)) {
                if (cur_cursor.octave < 0) cur_cursor.octave = 0; // put it back to 0
                else if (cur_cursor.octave > 7) cur_cursor.octave = 7; // put it back to 7
            }
    
            ImGui::SetNextItemWidth(ImGui::GetWindowSize().x * 0.5f);
            if (ImGui::InputInt("Step",&cur_cursor.edit_step)) {
                if (cur_cursor.edit_step < 0) cur_cursor.edit_step = 0; // put it back to 0
                else if (cur_cursor.edit_step > 63) cur_cursor.edit_step = 63; // put it back to 63
            }

            ImGui::Checkbox("Follow Pattern",&cur_cursor.do_follow);
            ImGui::Checkbox("Loop Pattern",&cur_cursor.loop);

            ImGui::Separator();

            // Toggle cursor state between record and jam
            if (ImGui::Button(cur_cursor.do_record?"Jam":"Record")) {
                cur_cursor.do_record = !cur_cursor.do_record;
            }

            ImGui::SameLine();

            // Play controls
            if (ImGui::Button(cur_cursor.playing?"Stop":"Play")) {
                cur_cursor.playing ^= 1; // Xor toggle
                cur_cursor.play_row = 0;
                cur_cursor.latch = 0;
                init_routine(&c_song);
            }
            
            ImGui::SameLine();

            if (ImGui::Button("From Cursor")) {
                cur_cursor.playing = 1;
                cur_cursor.play_row = cur_cursor.row;
                cur_cursor.latch = 0;
                init_routine(&c_song);
            }

            if (cur_cursor.playing) {
                uint8_t *speeds = get_player_speeds();
                ImGui::Text("%.2f BPM", get_bpm(50.0f, speeds[0], speeds[1]));
            } else {
                ImGui::Text("%.2f BPM", get_bpm(50.0f, c_song.init_speed, c_song.init_speed));
            }

            ImGui::Separator();

            // Out-of-bounds protection for speed.
            ImGui::PushItemWidth(ImGui::GetWindowSize().x * 0.5f);
            if (ImGui::InputScalar("Speed",ImGuiDataType_U8,&c_song.init_speed,&one)) {
                if (c_song.init_speed < 1) c_song.init_speed = 1; // No speedcore for you
                else if (c_song.init_speed > 127) c_song.init_speed = 127; // If you need more than 127 speed there's something wrong
            }
            if (ImGui::InputScalar("Pitch Bend Shift",ImGuiDataType_U8,&c_song.pitch_bend_shift,&one)) {
                if (c_song.pitch_bend_shift < 0) c_song.pitch_bend_shift = 0;
                else if (c_song.pitch_bend_shift > 3) c_song.pitch_bend_shift = 3;
            }
            if (ImGui::InputScalar("Tuning",ImGuiDataType_U16,&c_song.a_frequency,&one_16)) {
                if (c_song.a_frequency < 20) c_song.a_frequency = 20;
                else if (c_song.a_frequency > 32767) c_song.a_frequency = 32767;
                init_player_freq_table(c_song.a_frequency);
            }
            ImGui::PopItemWidth();

            ImGui::Text("SID model select");
            ImGui::SameLine();
            if (ImGui::Button(c_song.chip_mode?"8580 (new)":"6581 (old)")) {
                c_song.chip_mode = !c_song.chip_mode;
                cur_cursor.chip_mode = c_song.chip_mode;
                SID_set_chip(c_song.chip_mode);
            }

            ImGui::PushItemWidth(ImGui::GetWindowSize().x * 0.5f);
            if (ImGui::InputScalar("Order Loop",ImGuiDataType_U8,&c_song.order_loop,&one)) {
                if (c_song.order_loop < 0) c_song.order_loop = 0;
                else if (c_song.order_loop >= c_song.order_len) c_song.order_loop = c_song.order_len-1;
            }

            if (ImGui::InputScalar("Pattern Length",ImGuiDataType_U16,&c_song.row_length,&one_16)) {
                if (c_song.row_length < 1) c_song.row_length = 1;
                else if (c_song.row_length >= 256) c_song.row_length = 256;
                if (cur_cursor.row >= c_song.row_length) cur_cursor.row = c_song.row_length-1;
                if (cur_cursor.play_row >= c_song.row_length) cur_cursor.play_row = c_song.row_length-1;
            }
            ImGui::PopItemWidth();

            //ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x/20.0,0.0f));
            //ImGui::NewLine();

            ImGui::SameLine();
    
            ImGui::End();
        }

        // Checking if windows are visible, if not, then don't waste time rendering them
        if (visible_windows.orders) {
            render_orders(&c_song,&cur_cursor,(bool *)&visible_windows.pattern);
        }

        if (visible_windows.instr) {
            render_instr(&c_song,&cur_cursor,(bool *)&visible_windows.instr);
        }

        if (visible_windows.reg_view) {
            register_view(&c_song, &visible_windows.reg_view);
        }

        if (visible_windows.filter_view) {
            display_filter_info(&c_song, &cur_cursor, &visible_windows.filter_view);
        }

        if (visible_windows.imgui_debugger) {
            ImGui::ShowMetricsWindow((bool *)&visible_windows.imgui_debugger);
        }

        ImGui::Render();

        glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
        glClearColor(clear_color.x * clear_color.w, clear_color.y * clear_color.w, clear_color.z * clear_color.w, clear_color.w);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }
#ifdef __EMSCRIPTEN__
    EMSCRIPTEN_MAINLOOP_END;
#endif

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    free_audio();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    
    return 0;
}
