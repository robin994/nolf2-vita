// The Vita's input layer feeds DirectInput's system keyboard and mouse
// (win32_dinput.cpp) through these, as the hardware does on Windows.
#ifndef NOLF2_VITA_DINPUT_FEED_H
#define NOLF2_VITA_DINPUT_FEED_H

#ifdef __cplusplus
extern "C" {
#endif

// A key (its DirectInput scan code, DIK_*) went down or up
void nolf2_dinput_key(int dik, int down);
// The mouse moved (mickeys) or its wheel turned (120 a notch)
void nolf2_dinput_mouse_move(int dx, int dy, int dz);
// A mouse button (0 left, 1 right, 2 middle, 3) went down or up
void nolf2_dinput_mouse_button(int button, int down);

#ifdef __cplusplus
}
#endif

#endif
