#ifndef CTTR_PC_SETTINGS_H
#define CTTR_PC_SETTINGS_H

enum {
    PC_FULLSCREEN, PC_WIDESCREEN, PC_WINDOW_WIDTH, PC_WINDOW_HEIGHT,
    PC_RENDER_SCALE, PC_VSYNC, PC_SHOW_FPS, PC_MASTER_VOLUME,
    PC_MUTE_BACKGROUND, PC_KEYBOARD, PC_LEFT_DEADZONE, PC_RIGHT_DEADZONE,
    PC_INVERT_CAMERA_Y, PC_FRAME_RATE_LIMIT, PC_SETTING_COUNT
};

int cttr_pc_settings(int edit);
int cttr_pc_settings_get(unsigned index);
int cttr_pc_settings_save(const int values[PC_SETTING_COUNT]);

#endif
