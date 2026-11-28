/*
 * Copyright (c) 2020 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <zmk/keys.h>
#include <zmk/hid.h>
#include <zmk/endpoints_types.h>

#if IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)

#include <zmk/hid-joystick/joystick.h>
#include <zmk/hid-joystick/hid.h>

struct zmk_hid_joystick_report_body {
    int8_t d_x;
    int8_t d_y;
    int8_t d_z;
    int8_t d_rx;
    int8_t d_ry;
    int8_t d_rz;
    zmk_joystick_button_flags_t buttons;
} __packed;

struct zmk_hid_joystick_report {
    uint8_t report_id;
    struct zmk_hid_joystick_report_body body;
} __packed;

struct zmk_hid_joystick_config {
    uint32_t reg;
    uint8_t hid_binding_num;
    uint8_t report_id;
    uint8_t usage;
    uint8_t button_count;
    uint8_t ble_report_queue_size;
};

struct zmk_hid_joystick_data {
    struct zmk_hid_joystick_report report;
    uint8_t button_press_counts[ZMK_HID_JOYSTICK_NUM_BUTTONS];
    zmk_joystick_button_flags_t explicit_buttons;
};

struct zmk_hid_joystick_instance {
    const struct zmk_hid_joystick_config *config;
    struct zmk_hid_joystick_data *data;
};

extern const struct zmk_hid_joystick_instance *const zmk_hid_joystick_instances[];
extern const size_t zmk_hid_joystick_instance_count;

const struct zmk_hid_joystick_instance *zmk_hid_joystick_instance_get(uint32_t reg);

int zmk_hid_joystick_button_press(const struct zmk_hid_joystick_instance *inst,
                                  zmk_joystick_button_t button);
int zmk_hid_joystick_button_release(const struct zmk_hid_joystick_instance *inst,
                                    zmk_joystick_button_t button);
int zmk_hid_joystick_buttons_press(const struct zmk_hid_joystick_instance *inst,
                                   zmk_joystick_button_flags_t buttons);
int zmk_hid_joystick_buttons_release(const struct zmk_hid_joystick_instance *inst,
                                     zmk_joystick_button_flags_t buttons);
void zmk_hid_joystick_movement_set(const struct zmk_hid_joystick_instance *inst, int16_t x,
                                   int16_t y, int16_t z, int16_t rx, int16_t ry, int16_t rz);
void zmk_hid_joystick_movement_update(const struct zmk_hid_joystick_instance *inst, int16_t x,
                                      int16_t y, int16_t z, int16_t rx, int16_t ry, int16_t rz);
void zmk_hid_joystick_clear(const struct zmk_hid_joystick_instance *inst);
struct zmk_hid_joystick_report *
zmk_hid_joystick_report_get(const struct zmk_hid_joystick_instance *inst);

#endif // IS_ENABLED(CONFIG_ZMK_HID_JOYSTICK)
